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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k0l4kdl3ghn_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4933b0isai_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9e77sirqdh_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ka997j1pdm7_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_khp5ombcao0_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kkficfa4906_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kljsjmkahn1_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klppibq7t5f_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kpkad8jkh61_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { unsigned __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_t9p38b040grms;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9p38b040grms) == 32 && _Alignof(gm_t9p38b040grms) == 16 && offsetof(gm_t9p38b040grms, f0) == 0 && offsetof(gm_t9p38b040grms, f1) == 16, "layout of `?u128`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 f0; unsigned __int128 f1; } gm_tou0girmhri5g;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(u8, u32)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_tcmkompbl09il f0; uint8_t f1; uint8_t pe[7]; } gm_t57euh612ligr;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_t15hmfia7l7vj f0; } gm_t9qn66h8f0ski;
typedef struct { gm_tkaapcii86udk f0; uint8_t f1; uint8_t pe[7]; } gm_tab260m0n3sqj;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_tkaapcii86udk f0; uint64_t f1; } gm_to6glrduves6o;
_Static_assert(sizeof(gm_tou0girmhri5g) == 32 && _Alignof(gm_tou0girmhri5g) == 16 && offsetof(gm_tou0girmhri5g, f0) == 0 && offsetof(gm_tou0girmhri5g, f1) == 16, "layout of `([]u8, u128)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t57euh612ligr) == 32 && _Alignof(gm_t57euh612ligr) == 8 && offsetof(gm_t57euh612ligr, f0) == 0 && offsetof(gm_t57euh612ligr, f1) == 24, "layout of `?BitsLayout`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { unsigned __int128 v0; double v1; uint8_t v2; void * v3; gm_tkaapcii86udk v4; gm_to6glrduves6o v5; void * v6; void * v7; void * v8; gm_ttggq7ng4kp3p v9; uint32_t v10; gm_ttggq7ng4kp3p v11; gm_ttggq7ng4kp3p v12; } f1; } gm_t6evimt84lndq;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9qn66h8f0ski) == 12 && _Alignof(gm_t9qn66h8f0ski) == 4 && offsetof(gm_t9qn66h8f0ski, f0) == 0, "layout of `(Builtin,)`");
_Static_assert(sizeof(gm_tab260m0n3sqj) == 32 && _Alignof(gm_tab260m0n3sqj) == 8 && offsetof(gm_tab260m0n3sqj, f0) == 0 && offsetof(gm_tab260m0n3sqj, f1) == 24, "layout of `?Place`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_to6glrduves6o) == 32 && _Alignof(gm_to6glrduves6o) == 8 && offsetof(gm_to6glrduves6o, f0) == 0 && offsetof(gm_to6glrduves6o, f1) == 24, "layout of `(start: Place, len: u64)`");
typedef struct { void * f0; uint8_t p1[8]; gm_t6evimt84lndq f1; } gm_t2i13nq5toap9;
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_t6evimt84lndq) == 48 && _Alignof(gm_t6evimt84lndq) == 16 && offsetof(gm_t6evimt84lndq, f0) == 0 && offsetof(gm_t6evimt84lndq, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
typedef struct { uint64_t f0; uint8_t p1[8]; gm_t6evimt84lndq f1; } gm_thf8as07kj3uj;
typedef struct { gm_t6evimt84lndq f0; uint8_t f1; uint8_t pe[15]; } gm_tjoi8o798ne9k;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_tbil905j7kv47 f0; uint8_t f1; uint8_t pe[7]; } gm_tttf9il9dihkp;
_Static_assert(sizeof(gm_t2i13nq5toap9) == 64 && _Alignof(gm_t2i13nq5toap9) == 16 && offsetof(gm_t2i13nq5toap9, f0) == 0 && offsetof(gm_t2i13nq5toap9, f1) == 16, "layout of `(frame: ^Frame, value: Value)`");
typedef struct { gm_t5sshbe29di0m f0; uint8_t f1; uint8_t pe[7]; } gm_t4i3pu9sf6271;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
typedef struct { void * f0; uint32_t f1; uint8_t p2[4]; gm_tjoi8o798ne9k f2; } gm_ta160mkacvukc;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_tjoi8o798ne9k f1; } gm_tbnj1edh31eaa;
_Static_assert(sizeof(gm_thf8as07kj3uj) == 64 && _Alignof(gm_thf8as07kj3uj) == 16 && offsetof(gm_thf8as07kj3uj, f0) == 0 && offsetof(gm_thf8as07kj3uj, f1) == 16, "layout of `(usize, Value)`");
_Static_assert(sizeof(gm_tjoi8o798ne9k) == 64 && _Alignof(gm_tjoi8o798ne9k) == 16 && offsetof(gm_tjoi8o798ne9k, f0) == 0 && offsetof(gm_tjoi8o798ne9k, f1) == 48, "layout of `?Value`");
_Static_assert(sizeof(gm_tttf9il9dihkp) == 56 && _Alignof(gm_tttf9il9dihkp) == 8 && offsetof(gm_tttf9il9dihkp, f0) == 0 && offsetof(gm_tttf9il9dihkp, f1) == 48, "layout of `?Int`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_ta160mkacvukc v0; gm_tbl8il92l97ut v1; gm_t2i13nq5toap9 v2; gm_tbnj1edh31eaa v3; void * v4; gm_tbgd14esf0jvi v5; } f1; } gm_t39uai1ajk3qv;
_Static_assert(sizeof(gm_t4i3pu9sf6271) == 104 && _Alignof(gm_t4i3pu9sf6271) == 8 && offsetof(gm_t4i3pu9sf6271, f0) == 0 && offsetof(gm_t4i3pu9sf6271, f1) == 96, "layout of `?Rat`");
_Static_assert(sizeof(gm_ta160mkacvukc) == 80 && _Alignof(gm_ta160mkacvukc) == 16 && offsetof(gm_ta160mkacvukc, f0) == 0 && offsetof(gm_ta160mkacvukc, f1) == 8 && offsetof(gm_ta160mkacvukc, f2) == 16, "layout of `(frame: ^Frame, label: u32, value: ?Value)`");
_Static_assert(sizeof(gm_tbnj1edh31eaa) == 80 && _Alignof(gm_tbnj1edh31eaa) == 16 && offsetof(gm_tbnj1edh31eaa, f0) == 0 && offsetof(gm_tbnj1edh31eaa, f1) == 16, "layout of `(with_id: u32, value: ?Value)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; double v1; } f1; } gm_t26jhpkpc0sda;
_Static_assert(sizeof(gm_t39uai1ajk3qv) == 96 && _Alignof(gm_t39uai1ajk3qv) == 16 && offsetof(gm_t39uai1ajk3qv, f0) == 0 && offsetof(gm_t39uai1ajk3qv, f1) == 16, "layout of `Flow`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; gm_tkaapcii86udk v1; } f1; } gm_t5kq49rr2n9f8;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; gm_b16_8 v1; } f1; } gm_t65n7r6ql4pgd;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; unsigned __int128 v1; } f1; } gm_t8carr7mku484;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; } f1; } gm_t9j082e6qvnjj;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; gm_t6evimt84lndq v1; } f1; } gm_ttk92ufj2f6eh;
_Static_assert(sizeof(gm_t26jhpkpc0sda) == 112 && _Alignof(gm_t26jhpkpc0sda) == 16 && offsetof(gm_t26jhpkpc0sda, f0) == 0 && offsetof(gm_t26jhpkpc0sda, f1) == 16, "layout of `Flow!f64`");
_Static_assert(sizeof(gm_t5kq49rr2n9f8) == 112 && _Alignof(gm_t5kq49rr2n9f8) == 16 && offsetof(gm_t5kq49rr2n9f8, f0) == 0 && offsetof(gm_t5kq49rr2n9f8, f1) == 16, "layout of `Flow!Place`");
_Static_assert(sizeof(gm_t65n7r6ql4pgd) == 112 && _Alignof(gm_t65n7r6ql4pgd) == 16 && offsetof(gm_t65n7r6ql4pgd, f0) == 0 && offsetof(gm_t65n7r6ql4pgd, f1) == 16, "layout of `Flow![]Value`");
_Static_assert(sizeof(gm_t8carr7mku484) == 112 && _Alignof(gm_t8carr7mku484) == 16 && offsetof(gm_t8carr7mku484, f0) == 0 && offsetof(gm_t8carr7mku484, f1) == 16, "layout of `Flow!u128`");
_Static_assert(sizeof(gm_t9j082e6qvnjj) == 112 && _Alignof(gm_t9j082e6qvnjj) == 16 && offsetof(gm_t9j082e6qvnjj, f0) == 0 && offsetof(gm_t9j082e6qvnjj, f1) == 16, "layout of `Flow!()`");
_Static_assert(sizeof(gm_ttk92ufj2f6eh) == 112 && _Alignof(gm_ttk92ufj2f6eh) == 16 && offsetof(gm_ttk92ufj2f6eh, f0) == 0 && offsetof(gm_ttk92ufj2f6eh, f1) == 16, "layout of `Flow!Value`");
struct gm_fr_abs_4us7vu2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_abs_v7cf214 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_add_420lj6o {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_add_rukn8ev {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_b0_1 ret;
};
struct gm_fr_append_sajo2rq {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_big_float_jmiufgl {
    gm_frame h;
    gm_tbil905j7kv47 l1; /* i */
    double ret;
};
struct gm_fr_big_of_1cq0qao {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_bit_9c3d4rf {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_bits128_jigkui4 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    unsigned __int128 ret;
};
struct gm_fr_bits_lr3of4i {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    uint64_t ret;
};
struct gm_fr_builtin_psq6ql3 {
    gm_frame h;
    void * l0; /* m */
    gm_t15hmfia7l7vj l1; /* op */
    gm_b16_8 l2; /* args */
    void * l3; /* e */
    void * l4; /* tys */
    gm_tl874t2atnlh3 l5; /* span */
    uint8_t l6; /* ok */
    gm_t6evimt84lndq l7; /* msg */
    gm_b16_8 l8; /* text */
    gm_b16_8 l9; /* vals */
    gm_t6evimt84lndq l10; /* x */
    gm_t88rcucg1b7uk l11; /* at */
    unsigned __int128 l12; /* bits */
    gm_t6evimt84lndq l13; /* v */
    uint8_t l14; /* b */
    double l15; /* f */
    uint32_t l16; /* i */
    gm_tbil905j7kv47 l17; /* tag */
    unsigned __int128 l18; /* raw */
    unsigned __int128 l19; /* bits */
    double l20; /* f */
    gm_tbil905j7kv47 l21; /* i */
    unsigned __int128 l22; /* bits */
    gm_tbil905j7kv47 l23; /* v */
    gm_t5sshbe29di0m l24; /* r */
    gm_t88rcucg1b7uk l25; /* t */
    unsigned __int128 l26; /* bits */
    gm_tbil905j7kv47 l27; /* v */
    gm_t5sshbe29di0m l28; /* r */
    double l29; /* f */
    gm_t5sshbe29di0m l30; /* q */
    gm_t5sshbe29di0m l31; /* r */
    gm_t5sshbe29di0m l32; /* r */
    gm_tbil905j7kv47 l33; /* v */
    unsigned __int128 l34; /* bits */
    double l35; /* f */
    gm_t5sshbe29di0m l36; /* q */
    gm_t6evimt84lndq l37; /* y */
    unsigned __int128 l38; /* a */
    unsigned __int128 l39; /* b */
    int32_t l40; /* c */
    double l41; /* a */
    double l42; /* b */
    unsigned __int128 l43; /* v */
    unsigned __int128 l44; /* lo */
    unsigned __int128 l45; /* hi */
    gm_tbil905j7kv47 l46; /* a */
    unsigned __int128 l47; /* bits */
    gm_tbil905j7kv47 l48; /* v */
    gm_t5sshbe29di0m l49; /* r */
    gm_tbil905j7kv47 l50; /* a */
    double l51; /* f */
    unsigned __int128 l52; /* a */
    unsigned __int128 l53; /* b */
    gm_tbil905j7kv47 l54; /* d */
    gm_t9qkh0rsooc8d l55; /* flavor */
    unsigned __int128 l56; /* base */
    unsigned __int128 l57; /* n */
    gm_tbil905j7kv47 l58; /* exact */
    gm_t88rcucg1b7uk l59; /* t */
    gm_t5sshbe29di0m l60; /* r */
    uint8_t l61; /* fits */
    gm_b16_8 l62; /* text */
    double l63; /* f */
    double l64; /* f */
    double l65; /* f */
    double l66; /* f */
    uint32_t l67; /* i */
    gm_tbil905j7kv47 l68; /* tag */
    uint64_t l69; /* n */
    gm_tab260m0n3sqj l70; /* start */
    void * l71; /* a */
    gm_to6glrduves6o l72; /* sl */
    unsigned __int128 l73; /* bits */
    __int128 l74; /* i */
    uint64_t l75; /* k */
    gm_tkaapcii86udk l76; /* pl */
    gm_tkaapcii86udk l77; /* pl */
    gm_tkaapcii86udk l78; /* pl */
    void * l79; /* a */
    gm_t6evimt84lndq l80; /* v */
    gm_to6glrduves6o l81; /* d */
    gm_to6glrduves6o l82; /* s */
    gm_trqfvmjtt4sij l83; /* elems */
    uint64_t l84; /* <tmp> */
    uint64_t l85; /* <tmp> */
    uint64_t l86; /* k */
    gm_b16_8 l87; /* <tmp> */
    uint64_t l88; /* <tmp> */
    uint64_t l89; /* k */
    gm_t6evimt84lndq l90; /* v */
    unsigned __int128 l91; /* bits */
    gm_trqfvmjtt4sij l92; /* path */
    double l93; /* f */
    unsigned __int128 l94; /* raw */
    gm_ttovhfee8mf28 l95; /* info */
    uint32_t l96; /* n */
    unsigned __int128 l97; /* v */
    gm_closure l98; /* bit */
    unsigned __int128 l99; /* r */
    uint32_t l100; /* c */
    uint32_t l101; /* c */
    uint32_t l102; /* c */
    uint32_t l103; /* <tmp> */
    uint32_t l104; /* <tmp> */
    uint32_t l105; /* i */
    uint32_t l106; /* <tmp> */
    uint32_t l107; /* <tmp> */
    uint32_t l108; /* i */
    uint32_t l109; /* <tmp> */
    uint32_t l110; /* <tmp> */
    uint32_t l111; /* i */
    unsigned __int128 l112; /* amount_bits */
    gm_tbil905j7kv47 l113; /* amount */
    uint32_t l114; /* k */
    uint32_t l115; /* <tmp> */
    uint32_t l116; /* <tmp> */
    uint32_t l117; /* i */
    unsigned __int128 l118; /* seed */
    uint64_t l119; /* h */
    gm_t15hmfia7l7vj l120; /* other */
    gm_ttk92ufj2f6eh l121;
    gm_t6evimt84lndq l122;
    gm_ttk92ufj2f6eh l123;
    gm_th2lqbo77pvsc l124;
    gm_b16_8 l125;
    gm_t65n7r6ql4pgd l126;
    gm_ttk92ufj2f6eh l127;
    gm_ttk92ufj2f6eh l128;
    gm_ttk92ufj2f6eh l129;
    gm_tlehlk3mrhb8h l130;
    gm_t26jhpkpc0sda l131;
    uint8_t l132;
    gm_t57euh612ligr l133;
    gm_tjoi8o798ne9k l134;
    unsigned __int128 l135;
    gm_t26jhpkpc0sda l136;
    gm_tttf9il9dihkp l137;
    uint8_t l138;
    gm_t57euh612ligr l139;
    gm_t9p38b040grms l140;
    gm_ttk92ufj2f6eh l141;
    gm_tlehlk3mrhb8h l142;
    gm_t26jhpkpc0sda l143;
    gm_tlehlk3mrhb8h l144;
    gm_t26jhpkpc0sda l145;
    gm_tttf9il9dihkp l146;
    gm_ttk92ufj2f6eh l147;
    uint8_t l148;
    gm_ttk92ufj2f6eh l149;
    gm_tlehlk3mrhb8h l150;
    gm_ttk92ufj2f6eh l151;
    uint8_t l152;
    gm_t4i3pu9sf6271 l153;
    uint8_t l154;
    gm_t4i3pu9sf6271 l155;
    gm_tbil905j7kv47 l156;
    gm_ttk92ufj2f6eh l157;
    gm_ttk92ufj2f6eh l158;
    gm_ttk92ufj2f6eh l159;
    gm_ttk92ufj2f6eh l160;
    gm_ttk92ufj2f6eh l161;
    gm_ttk92ufj2f6eh l162;
    gm_ttk92ufj2f6eh l163;
    gm_ttk92ufj2f6eh l164;
    gm_ttk92ufj2f6eh l165;
    gm_ttk92ufj2f6eh l166;
    gm_ttk92ufj2f6eh l167;
    double l168;
    uint8_t l169;
    uint8_t l170;
    gm_ttk92ufj2f6eh l171;
    gm_ttk92ufj2f6eh l172;
    gm_ttk92ufj2f6eh l173;
    gm_ttk92ufj2f6eh l174;
    uint8_t l175;
    gm_ttk92ufj2f6eh l176;
    gm_t8carr7mku484 l177;
    gm_ttk92ufj2f6eh l178;
    gm_ttk92ufj2f6eh l179;
    uint8_t l180;
    gm_ttk92ufj2f6eh l181;
    gm_ttk92ufj2f6eh l182;
    gm_ttk92ufj2f6eh l183;
    gm_tttf9il9dihkp l184;
    __int128 l185;
    uint8_t l186;
    gm_t5kq49rr2n9f8 l187;
    gm_t6evimt84lndq l188;
    gm_ttk92ufj2f6eh l189;
    gm_ttk92ufj2f6eh l190;
    gm_thf8as07kj3uj l191;
    gm_t9j082e6qvnjj l192;
    gm_ttk92ufj2f6eh l193;
    gm_ttk92ufj2f6eh l194;
    gm_t26jhpkpc0sda l195;
    gm_ttk92ufj2f6eh l196;
    uint64_t l197;
    gm_tf5srh4mp4b3i l198;
    gm_ttk92ufj2f6eh l199;
    gm_t9j082e6qvnjj l200;
    gm_ttk92ufj2f6eh ret;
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
struct gm_fr_deinit_bmj0um5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_v2ik7pl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dheabhi_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_ll5819n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_0sujqbp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_o6d0gj1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_u0vfg08 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ven7kt5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_from_i128_1n0s49q {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_from_int_ofjuoqh {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* i */
    gm_t5sshbe29di0m ret;
};
struct gm_fr_from_u128_gl5fk0t {
    gm_frame h;
    gm_tbil905j7kv47 ret;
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
struct gm_fr_is_integer_ab2ohk2 {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    uint8_t ret;
};
struct gm_fr_is_negative_k87pp3n {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    uint8_t ret;
};
struct gm_fr_is_negative_rb46l9j {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_0202sdh_2 {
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
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_pow_mhlb5fr {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* base */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_push_0pgacsj_2 {
    gm_frame h;
    gm_t6evimt84lndq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_7o6oubd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ddqa9t6_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hvk9f35 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rem_ib4l1vl {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_sign_ifheigi {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    int32_t ret;
};
struct gm_fr_sub_njblicf {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_b0_1 ret;
};
struct gm_fr_sub_pktm5cr {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_to_decimal_8bshn5b {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_to_f64_4avhrht {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    double ret;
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
struct gm_fr_unit_value_evae6mr {
    gm_frame h;
    gm_t6evimt84lndq ret;
};
struct gm_fr_unsupported_2seq49l {
    gm_frame h;
    gm_t39uai1ajk3qv ret;
};
struct gm_fr_wrap_bt8r149 {
    gm_frame h;
    unsigned __int128 ret;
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
GM_NOINLINE int gm_c_builtin_psq6ql3_1473(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_225(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_298(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_619(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_1473(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_225(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_298(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_619(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) void gm_f_abs_4us7vu2(void * a0);
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_add_420lj6o(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_add_420lj6o_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_append_sajo2rq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_append_sajo2rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_args_6f16vj1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_args_6f16vj1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) uint8_t gm_f_bit_9c3d4rf(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) uint64_t gm_f_bit_len_d9k8v6t(const void * a0);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0);
__attribute__((aligned(4))) void gm_f_bits_layout_u6kkccp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_bits_layout_u6kkccp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0);
__attribute__((aligned(4))) void gm_f_bits_of_hithcdi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_bits_of_hithcdi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_builtin_psq6ql3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_b16_8 a2, void * a3);
__attribute__((aligned(4))) void gm_f_builtin_psq6ql3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_b16_8 a2, void * a3);
inline __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1);
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_copy_nk4jid6(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_copy_nk4jid6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
__attribute__((aligned(4))) void gm_f_div_floor_u3mfihk(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_floor_u3mfihk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_rem_sc09dcc(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_rem_sc09dcc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) void gm_f_eval_2vbtp1v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_eval_2vbtp1v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_fit_8hvi4bv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_fit_8hvi4bv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_float_exact_1g17c6c(void *gm_out, void *env, gm_node *cx, gm_node *inst, double a0);
__attribute__((aligned(4))) void gm_f_float_exact_1g17c6c_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, double a0);
__attribute__((aligned(4))) void gm_f_float_to_int_sf4dap7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, double a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3);
__attribute__((aligned(4))) void gm_f_float_to_int_sf4dap7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, double a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sujqbp(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sujqbp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6hv2i2f(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6hv2i2f_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_hmhrs8a(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_hmhrs8a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o6d0gj1(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o6d0gj1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u0vfg08(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u0vfg08_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ven7kt5(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ven7kt5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
__attribute__((aligned(4))) void gm_f_from_i128_h0hht4t(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
__attribute__((aligned(4))) void gm_f_from_i128_h0hht4t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_value_j2e3sqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_hash_value_j2e3sqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_ttovhfee8mf28 gm_f_int_info_2r9qb5n(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_int_range_hue3vms(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_int_range_hue3vms_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __int128 gm_f_int_value_6hmh8tj(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_ab2ohk2(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_k87pp3n(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_rb46l9j(const void * a0);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_load_nf7o5kl(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_low128_j3ssqrq(void *gm_out, const void * a0);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_4n5ua3o(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_mask_gbhl4hp(uint32_t a0);
__attribute__((aligned(4))) void * gm_f_new_15vqrvd(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_15vqrvd_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_new_70le0lp(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_70le0lp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_lcff781(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_lcff781_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, const void * a1);
__attribute__((aligned(4))) void gm_f_no_address_pa23074(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_no_address_pa23074_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_offset_nkn711s(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_offset_nkn711s_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint64_t gm_f_pack_ieee_sssgvfm(void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint64_t gm_f_pack_ieee_sssgvfm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) void gm_f_place_9889dgp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_place_9889dgp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_pow_ae3hesl(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_pow_ae3hesl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) void gm_f_reinterpret_jmr6jts(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_reinterpret_jmr6jts_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_round_float_saju9fu(void *gm_out, void * a0, double a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
inline __attribute__((aligned(4))) int32_t gm_f_sign_ifheigi(const void * a0);
__attribute__((aligned(4))) void gm_f_store_kejn5q1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_store_kejn5q1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_string_of_plna4gu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_string_of_plna4gu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_to_u128_6mpj0l5(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da(const void * a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_r5ea3is(const void * a0);
__attribute__((aligned(4))) void gm_f_trap_jftbss6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_trap_jftbss6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_unit_value_evae6mr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_unit_value_evae6mr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_unsupported_2seq49l(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_value_of_bits_03s554h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_value_of_bits_03s554h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_variant_tag_4pbamin(void *gm_out, void * a0, gm_csguankko4lmhd a1, uint32_t a2);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_wrap_bt8r149(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) unsigned __int128 gm_f_wrap_u128_tai5qlf(const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern const gm_k0l4kdl3ghn_t gm_k0l4kdl3ghn[1] __attribute__((aligned(8)));
extern const gm_k4933b0isai_t gm_k4933b0isai[1] __attribute__((aligned(8)));
extern const gm_k9e77sirqdh_t gm_k9e77sirqdh[1] __attribute__((aligned(8)));
extern const gm_ka997j1pdm7_t gm_ka997j1pdm7[1] __attribute__((aligned(8)));
extern const gm_khp5ombcao0_t gm_khp5ombcao0[1] __attribute__((aligned(8)));
extern const gm_kkficfa4906_t gm_kkficfa4906[1] __attribute__((aligned(8)));
extern const gm_kljsjmkahn1_t gm_kljsjmkahn1[1] __attribute__((aligned(8)));
extern const gm_klppibq7t5f_t gm_klppibq7t5f[1] __attribute__((aligned(8)));
extern const gm_kpkad8jkh61_t gm_kpkad8jkh61[1] __attribute__((aligned(8)));
extern const uint8_t gm_s13hosdv3k3g6[21];
extern const uint8_t gm_s2kubr08sqj72[15];
extern const uint8_t gm_s3hk0qho201np[110];
extern const uint8_t gm_s9o2c36nosv54[41];
extern const uint8_t gm_sciu02cqahje3[52];
extern const uint8_t gm_sckeklr60tlq3[34];
extern const uint8_t gm_sd3b7a2bnmpef[25];
extern const uint8_t gm_sdpkj0pb6qtc0[33];
extern const uint8_t gm_seg4idqqmijmd[34];
extern const uint8_t gm_sjn4krvshoajd[26];
extern const uint8_t gm_sjrfhni982v07[32];
extern const uint8_t gm_smqhtg33814q9[23];
extern const uint8_t gm_smr3su985na96[16];
extern const uint8_t gm_spi8n2atkg603[17];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcicq0s9qknrke[];
extern const char gm_srcoov8ipalkii5[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srffcdgl461h6[15];
extern const uint8_t gm_su1oqg46rlg2d[10];
extern const uint8_t gm_sv7lsha1e0i8r[13];
extern const uint8_t gm_svpofgjtij7vj[4];
extern const gm_tmpl gm_tpl0j5bgvjcbn0u;
extern const gm_tmpl gm_tpl15v8rvh46nek;
extern const gm_tmpl gm_tpl4isjs1bg9fhg;
extern const gm_tmpl gm_tpl598lk1ciiqvp;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline __attribute__((aligned(4))) void gm_f_abs_4us7vu2(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_abs_4us7vu2 F;
    void * gm_l0; /* z */
    GM_STACK_CHECK_SHALLOW(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t2), ((uint8_t)0));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_abs_v7cf214 F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_f_abs_4us7vu2(t3);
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
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_abs_v7cf214 F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_f_abs_4us7vu2(t3);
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
inline __attribute__((aligned(4))) void gm_f_add_420lj6o(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_add_420lj6o F;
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
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_add_rukn8ev((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_add_420lj6o_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_add_420lj6o F;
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
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_add_rukn8ev_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_rukn8ev F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_add_signed_3mg04mr((void *)NULL, cx, NULL, t2, t3, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_rukn8ev F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_add_signed_3mg04mr_sso7d0d((void *)NULL, cx, NULL, t2, t3, t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_append_sajo2rq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_append_sajo2rq F;
    gm_b16_8 gm_l0; /* path */
    uint64_t gm_l1; /* i */
    GM_STACK_CHECK(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t2;
    void * t3 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t4 = gm_l0;
    gm_b0_1 t5 = gm_f_extend_ll5819n((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l2);
    uint64_t t7 = gm_l1;
    gm_b0_1 t8 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_append_sajo2rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_append_sajo2rq F;
    gm_b16_8 gm_l0; /* path */
    uint64_t gm_l1; /* i */
    GM_STACK_CHECK(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t2;
    void * t3 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t4 = gm_l0;
    gm_b0_1 t5 = gm_f_extend_ll5819n_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l2);
    uint64_t t7 = gm_l1;
    gm_b0_1 t8 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_big_float_jmiufgl F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5sshbe29di0m t2;
    gm_f_from_int_ofjuoqh((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3 = gm_f_to_f64_4avhrht((void *)NULL, cx, NULL, &t2);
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
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_big_float_jmiufgl F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5sshbe29di0m t2;
    gm_f_from_int_ofjuoqh_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3 = gm_f_to_f64_4avhrht_sso7d0d((void *)NULL, cx, NULL, &t2);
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
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_big_of_1cq0qao F;
    void * gm_l0; /* m */
    unsigned __int128 gm_l1; /* bits */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_ttovhfee8mf28 gm_l3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    gm_ttovhfee8mf28 t4 = gm_f_int_info_2r9qb5n(t2, GM_CONV(gm_csguankko4lmhd, t3));
    gm_l3 = t4;
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
    if (t5) {
        void * t6 = gm_l0;
        unsigned __int128 t7 = gm_l1;
        gm_t88rcucg1b7uk t8 = gm_l2;
        __int128 t9 = gm_f_int_value_6hmh8tj(t6, t7, GM_CONV(gm_csguankko4lmhd, t8));
        gm_f_from_i128_1n0s49q((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    unsigned __int128 t10 = gm_l1;
    gm_f_from_u128_gl5fk0t((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t10);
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
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_big_of_1cq0qao F;
    void * gm_l0; /* m */
    unsigned __int128 gm_l1; /* bits */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_ttovhfee8mf28 gm_l3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    gm_ttovhfee8mf28 t4 = gm_f_int_info_2r9qb5n(t2, GM_CONV(gm_csguankko4lmhd, t3));
    gm_l3 = t4;
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
    if (t5) {
        void * t6 = gm_l0;
        unsigned __int128 t7 = gm_l1;
        gm_t88rcucg1b7uk t8 = gm_l2;
        __int128 t9 = gm_f_int_value_6hmh8tj(t6, t7, GM_CONV(gm_csguankko4lmhd, t8));
        gm_f_from_i128_1n0s49q_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    unsigned __int128 t10 = gm_l1;
    gm_f_from_u128_gl5fk0t_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t10);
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
inline __attribute__((aligned(4))) uint8_t gm_f_bit_9c3d4rf(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_bit_9c3d4rf F;
    uint32_t gm_l0; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 75u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    unsigned __int128 t2 = GM_LD(unsigned __int128, ((uint8_t *)&((struct gm_fr_builtin_psq6ql3 *)((&F.h)->up))->l97));
    uint32_t t3 = gm_l0;
    unsigned __int128 t4 = (unsigned __int128)t3;
    unsigned __int128 n5 = (unsigned __int128)t4;
    if (n5 >= 128) gm_trap_shift((uint64_t)n5, "u128", gm_srcicq0s9qknrke, 259, 43);
    unsigned __int128 t6 = (unsigned __int128)(t2 >> (int)n5);
    unsigned __int128 t7 = (unsigned __int128)(t6 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
    uint8_t t8 = ((t7 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bits128_jigkui4 F;
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    unsigned __int128 t2 = gm_f_wrap_u128_tai5qlf(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    F.ret = t2;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dheabhi_2 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)16ULL));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_ll5819n F;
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
        gm_b0_1 t16 = gm_f_regrow_hvk9f35((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 8);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_ll5819n F;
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
        gm_b0_1 t16 = gm_f_regrow_hvk9f35_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 8);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sujqbp(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0sujqbp F;
    gm_tou0girmhri5g gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sckeklr60tlq3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_6hv2i2f((void *)NULL, cx, NULL, &(*(gm_tou0girmhri5g *)((uint8_t *)a0)), ((void *)&gm_tpl0j5bgvjcbn0u), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sujqbp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0sujqbp F;
    gm_tou0girmhri5g gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sckeklr60tlq3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_6hv2i2f_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tou0girmhri5g *)((uint8_t *)a0)), ((void *)&gm_tpl0j5bgvjcbn0u), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o6d0gj1(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0) {
    struct gm_fr_format_o6d0gj1 F;
    gm_t9qn66h8f0ski gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qn66h8f0ski t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdpkj0pb6qtc0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(32));
    gm_b16_8 t4 = gm_f_format_hmhrs8a((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl598lk1ciiqvp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o6d0gj1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0) {
    struct gm_fr_format_o6d0gj1 F;
    gm_t9qn66h8f0ski gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qn66h8f0ski t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdpkj0pb6qtc0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(32));
    gm_b16_8 t4 = gm_f_format_hmhrs8a_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl598lk1ciiqvp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u0vfg08(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_u0vfg08 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s13hosdv3k3g6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4isjs1bg9fhg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u0vfg08_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_u0vfg08 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s13hosdv3k3g6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4isjs1bg9fhg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ven7kt5(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_ven7kt5 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sciu02cqahje3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl15v8rvh46nek), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ven7kt5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_ven7kt5 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sciu02cqahje3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl15v8rvh46nek), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0) {
    struct gm_fr_from_i128_1n0s49q F;
    __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_i128_h0hht4t((void *)&t3, (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0) {
    struct gm_fr_from_i128_1n0s49q F;
    __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_i128_h0hht4t_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_int_ofjuoqh F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l0));
    gm_tbil905j7kv47 t3;
    gm_f_one_08qg1op((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 0), t2);
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 48), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_int_ofjuoqh F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l0));
    gm_tbil905j7kv47 t3;
    gm_f_one_08qg1op_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 0), t2);
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 48), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_gl5fk0t F;
    unsigned __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    unsigned __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u128_pgnduj3((void *)&t3, (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_gl5fk0t F;
    unsigned __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    unsigned __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u128_pgnduj3_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_ab2ohk2(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_integer_ab2ohk2 F;
    GM_STACK_CHECK_SHALLOW(&F, 11u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)(((uint8_t *)a0) + 48)));
    uint8_t t3 = ((t2 == ((uint64_t)1ULL)));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_k87pp3n(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_negative_k87pp3n F;
    GM_STACK_CHECK_SHALLOW(&F, 7u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t t2 = gm_f_sign_ifheigi(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    uint8_t t3 = (t2 < ((int32_t)0LL));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_rb46l9j(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_negative_rb46l9j F;
    GM_STACK_CHECK_SHALLOW(&F, 3u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = gm_f_is_negative_k87pp3n(&(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
    F.ret = t2;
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
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_2();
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
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_2();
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
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1) {
    struct gm_fr_pow_mhlb5fr F;
    uint32_t gm_l1; /* exp */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_pow_ae3hesl((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1) {
    struct gm_fr_pow_mhlb5fr F;
    uint32_t gm_l1; /* exp */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_pow_ae3hesl_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_7o6oubd F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hvk9f35((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint64_t t15 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_7o6oubd F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hvk9f35_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint64_t t15 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hvk9f35 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hvk9f35 F;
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
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_rem_ib4l1vl F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t5sshbe29di0m gm_l3;
    {
        gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a0));
        gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a1));
        gm_f_div_rem_sc09dcc((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 48), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_rem_ib4l1vl F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t5sshbe29di0m gm_l3;
    {
        gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a0));
        gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a1));
        gm_f_div_rem_sc09dcc_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 48), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) int32_t gm_f_sign_ifheigi(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sign_ifheigi F;
    GM_STACK_CHECK_SHALLOW(&F, 26u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t gm_l1;
    uint64_t t2 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        F.ret = ((int32_t)0LL);
        goto gm_fret;
    }
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t4) {
        gm_l1 = ((int32_t)-1LL);
    } else {
        gm_l1 = ((int32_t)1LL);
    }
    int32_t t5 = gm_l1;
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr((void *)NULL, cx, NULL, t2, t4, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr_sso7d0d((void *)NULL, cx, NULL, t2, t4, t6);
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
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_sub_pktm5cr F;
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
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_sub_njblicf((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_sub_pktm5cr F;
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
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_sub_njblicf_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_f64_4avhrht F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_pack_ieee_sssgvfm((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)a0)), ((uint32_t)53ULL), ((uint32_t)11ULL), ((int64_t)1023LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3;
    memset(&t3, 0, sizeof t3); memcpy(&t3, ((uint8_t *)&t2), sizeof t3 < 8 ? sizeof t3 : 8);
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
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_f64_4avhrht F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_pack_ieee_sssgvfm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)a0)), ((uint32_t)53ULL), ((uint32_t)11ULL), ((int64_t)1023LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3;
    memset(&t3, 0, sizeof t3); memcpy(&t3, ((uint8_t *)&t2), sizeof t3 < 8 ? sizeof t3 : 8);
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
inline __attribute__((aligned(4))) void gm_f_unit_value_evae6mr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_unit_value_evae6mr F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_2();
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    void * t4 = gm_f_new_lcff781((void *)NULL, cx, NULL, t3, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k4933b0isai)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t6evimt84lndq *)gm_out), 0, sizeof (*(gm_t6evimt84lndq *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6evimt84lndq *)gm_out) + 0), ((uint8_t)3ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_t6evimt84lndq *)gm_out) + 16), t4);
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
inline __attribute__((aligned(4))) void gm_f_unit_value_evae6mr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_unit_value_evae6mr F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_2();
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    void * t4 = gm_f_new_lcff781_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k4933b0isai)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t6evimt84lndq *)gm_out), 0, sizeof (*(gm_t6evimt84lndq *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6evimt84lndq *)gm_out) + 0), ((uint8_t)3ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_t6evimt84lndq *)gm_out) + 16), t4);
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
inline __attribute__((aligned(4))) void gm_f_unsupported_2seq49l(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_unsupported_2seq49l F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    gm_l2 = a2;
    gm_tl874t2atnlh3 t2 = gm_l1;
    gm_b16_8 t3 = gm_l2;
    gm_tbgd14esf0jvi t4;
    GM_ST(uint32_t, (uint8_t *)&t4 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t4 + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&t4 + 16), t3);
    memset(&(*(gm_t39uai1ajk3qv *)gm_out), 0, sizeof (*(gm_t39uai1ajk3qv *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t39uai1ajk3qv *)gm_out) + 0), ((uint8_t)5ULL));
    GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&(*(gm_t39uai1ajk3qv *)gm_out) + 16), t4);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) unsigned __int128 gm_f_wrap_bt8r149(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_wrap_bt8r149 F;
    void * gm_l0; /* m */
    unsigned __int128 gm_l1; /* bits */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 140u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    gm_ttovhfee8mf28 gm_l3;
    unsigned __int128 t2 = gm_l1;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_ttovhfee8mf28 t5 = gm_f_int_info_2r9qb5n(t3, GM_CONV(gm_csguankko4lmhd, t4));
    gm_l3 = t5;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
    unsigned __int128 t7 = gm_f_mask_gbhl4hp(t6);
    unsigned __int128 t8 = (unsigned __int128)(t2 & t7);
    F.ret = t8;
    goto gm_fret;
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
GM_NOINLINE int gm_c_builtin_psq6ql3_1473(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        uint8_t t1474 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t1475 = (uint8_t)(t1474 == ((uint8_t)66ULL));
        if (!t1475) {
            goto gm_lb216;
        }
        {
            {
                void * t1476 = GM_LD(void *, ((uint8_t *)&F.l9));
                uint64_t t1477 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1477)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1477, gm_srcicq0s9qknrke, 301, 26);
                uint8_t t1478 = GM_LD(uint8_t, ((((uint8_t *)t1476) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                uint8_t t1479 = (uint8_t)(t1478 == ((uint8_t)0ULL));
                if (!t1479) {
                    goto gm_lb218;
                }
                unsigned __int128 t1480 = GM_LD(unsigned __int128, ((((uint8_t *)t1476) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                F.l118 = t1480;
                unsigned __int128 t1481 = F.l118;
                uint64_t t1482 = (uint64_t)t1481;
                uint64_t t1483 = (uint64_t)(((uint64_t)14695981039346656037ULL) ^ t1482);
                F.l119 = t1483;
                {
                    void * t1484 = F.l0;
                    gm_t88rcucg1b7uk t1485 = F.l11;
                    void * t1486 = (void *)((uint8_t *)&F.l119);
                    gm_tl874t2atnlh3 t1487 = F.l5;
                    gm_t6evimt84lndq t1488 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                    gm_f_hash_value_j2e3sqh((void *)&F.l200, (void *)NULL, cx, NULL, t1484, &t1488, t1485, t1486, t1487);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                uint8_t t1489 = (uint8_t)!((((uint8_t *)&F.l200))[0] != 0);
                if (t1489) {
                } else {
                    gm_t39uai1ajk3qv t1490 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l200) + 16));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1490);
                    return 2;
                }
                {
                    uint64_t t1491 = F.l119;
                    unsigned __int128 t1492 = (unsigned __int128)t1491;
                    gm_t6evimt84lndq t1493;
                    GM_ST(uint8_t, (uint8_t *)&t1493 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t1493 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1493 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t1493 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t1493 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t1493 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t1493 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t1493 + 16), t1492);
                    memset(&F.l199, 0, sizeof F.l199);
                    ((uint8_t *)&F.l199)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l199 + 16), t1493);
                }
                goto gm_lb217;
            }
gm_lb218:;
            {
                void * t1494 = F.l0;
                gm_tl874t2atnlh3 t1495 = F.l5;
                gm_b16_8 t1496;
                GM_ST(void *, (uint8_t *)&t1496, (void *)(gm_srffcdgl461h6));
                GM_ST(uintptr_t, (uint8_t *)&t1496 + 8, (uintptr_t)(14));
                gm_t39uai1ajk3qv t1497;
                gm_f_unsupported_2seq49l((void *)&t1497, t1494, GM_CONV(gm_cseahvg8v7p0vs, t1495), t1496);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1497);
                return 2;
            }
            F.l199 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb217:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l199), 112);
        return 3;
    }
gm_lb216:;
    {
        {
            {
                uint8_t t1498 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t1499 = (uint8_t)(t1498 == ((uint8_t)76ULL));
                if (!t1499) {
                    goto gm_lb221;
                }
                uint8_t t1500 = GM_LD(uint8_t, ((((uint8_t *)&F.l1) + 4) + 0));
                uint8_t t1501 = (uint8_t)(t1500 == ((uint8_t)56ULL));
                if (!t1501) {
                    goto gm_lb221;
                }
                goto gm_lb220;
            }
gm_lb221:;
            {
                uint8_t t1502 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t1503 = (uint8_t)(t1502 == ((uint8_t)76ULL));
                if (!t1503) {
                    goto gm_lb222;
                }
                uint8_t t1504 = GM_LD(uint8_t, ((((uint8_t *)&F.l1) + 4) + 0));
                uint8_t t1505 = (uint8_t)(t1504 == ((uint8_t)57ULL));
                if (!t1505) {
                    goto gm_lb222;
                }
                goto gm_lb220;
            }
gm_lb222:;
            goto gm_lb219;
        }
gm_lb220:;
        {
            void * t1506 = F.l0;
            unsigned __int128 t1507;
            __int128 t1508 = ((__int128)(((unsigned __int128)18446744073709551615ULL << 64) | 18446744073709551615ULL));
            memset(&t1507, 0, sizeof t1507); memcpy(&t1507, ((uint8_t *)&t1508), sizeof t1507 < 16 ? sizeof t1507 : 16);
            void * t1509 = F.l3;
            gm_t88rcucg1b7uk t1510 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1509));
            unsigned __int128 t1511 = gm_f_wrap_bt8r149(t1506, t1507, GM_CONV(gm_csguankko4lmhd, t1510));
            gm_t6evimt84lndq t1512;
            GM_ST(uint8_t, (uint8_t *)&t1512 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t1512 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t1512 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t1512 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t1512 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&t1512 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&t1512 + 0), ((uint8_t)0ULL));
            GM_ST(unsigned __int128, ((uint8_t *)&t1512 + 16), t1511);
            memset(&F.l127, 0, sizeof F.l127);
            ((uint8_t *)&F.l127)[0] = 0;
            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l127 + 16), t1512);
        }
        return 3;
    }
gm_lb219:;
    {
        gm_t15hmfia7l7vj t1513 = F.l1;
        F.l120 = t1513;
        {
            void * t1514 = F.l0;
            gm_tl874t2atnlh3 t1515 = F.l5;
            gm_t15hmfia7l7vj t1516 = F.l120;
            gm_t9qn66h8f0ski t1517;
            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t1517 + 0), t1516);
            gm_b16_8 t1518 = gm_f_format_o6d0gj1((void *)NULL, cx, NULL, t1517);
            if (gm_unw.kind) {
                return 1;
            }
            gm_b16_8 t1519 = GM_LD(gm_b16_8, ((uint8_t *)&t1518));
            gm_t39uai1ajk3qv t1520;
            gm_f_unsupported_2seq49l((void *)&t1520, t1514, GM_CONV(gm_cseahvg8v7p0vs, t1515), t1519);
            GM_ST(uint8_t, (uint8_t *)&F.l127 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.l127 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.l127 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&F.l127 + 8, 0);
            ((uint8_t *)&F.l127)[0] = 1;
            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l127 + 16), t1520);
        }
        return 3;
    }
gm_lb223:;
    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 24, 5);
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_225(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    void * t226 = F.l0;
    void * t227 = GM_LD(void *, ((uint8_t *)t226));
    void * t228 = (void *)(((uint8_t *)t227) + 8);
    F.l4 = t228;
    void * t229 = F.l3;
    gm_tl874t2atnlh3 t230 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t229) + 72));
    F.l5 = t230;
    {
        {
            uint8_t t231 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t232 = (uint8_t)(t231 == ((uint8_t)67ULL));
            if (!t232) {
                goto gm_lb2;
            }
            {
                void * t233 = F.l0;
                gm_tl874t2atnlh3 t234 = F.l5;
                gm_b16_8 t235;
                GM_ST(void *, (uint8_t *)&t235, (void *)(gm_sd3b7a2bnmpef));
                GM_ST(uintptr_t, (uint8_t *)&t235 + 8, (uintptr_t)(24));
                gm_t39uai1ajk3qv t236;
                gm_f_trap_jftbss6((void *)&t236, (void *)NULL, cx, NULL, t233, t234, t235);
                if (gm_unw.kind) {
                    return 1;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t236);
                return 2;
            }
        }
gm_lb2:;
        {
            uint8_t t237 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t238 = (uint8_t)(t237 == ((uint8_t)65ULL));
            if (!t238) {
                goto gm_lb3;
            }
            {
                {
                    {
                        void * t239 = F.l0;
                        void * t240 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t241 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t241)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t241, gm_srcicq0s9qknrke, 13, 38);
                        void * t242 = (void *)(((uint8_t *)t240) + (uintptr_t)((uint64_t)0ULL) * 88);
                        gm_f_eval_2vbtp1v((void *)&F.l121, (void *)NULL, cx, NULL, t239, t242);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t243 = (uint8_t)!((((uint8_t *)&F.l121))[0] != 0);
                    if (t243) {
                    } else {
                        gm_t39uai1ajk3qv t244 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l121) + 16));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t244);
                        return 2;
                    }
                    {
                        memmove(((uint8_t *)&F.l122), (((uint8_t *)&F.l121) + 16), 48);
                    }
                    uint8_t t245 = GM_LD(uint8_t, (((uint8_t *)&F.l122) + 0));
                    uint8_t t246 = (uint8_t)(t245 == ((uint8_t)2ULL));
                    if (!t246) {
                        goto gm_lb5;
                    }
                    uint8_t t247 = GM_LD(uint8_t, (((uint8_t *)&F.l122) + 16));
                    F.l6 = t247;
                    {
                        void * t248 = F.l0;
                        void * t249 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t250)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t250, gm_srcicq0s9qknrke, 14, 32);
                        void * t251 = (void *)(((uint8_t *)t249) + (uintptr_t)((uint64_t)1ULL) * 88);
                        gm_f_eval_2vbtp1v((void *)&F.l123, (void *)NULL, cx, NULL, t248, t251);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t252 = (uint8_t)!((((uint8_t *)&F.l123))[0] != 0);
                    if (t252) {
                    } else {
                        gm_t39uai1ajk3qv t253 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l123) + 16));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t253);
                        return 2;
                    }
                    {
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)&F.l123) + 16), 48);
                    }
                    uint8_t t254 = F.l6;
                    if (t254) {
                        gm_t6evimt84lndq t255;
                        gm_f_unit_value_evae6mr((void *)&t255, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t255);
                        return 2;
                    }
                    {
                        void * t256 = F.l0;
                        gm_t6evimt84lndq t257 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l7));
                        gm_f_string_of_plna4gu((void *)&F.l124, (void *)NULL, cx, NULL, t256, &t257);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t258 = (uint8_t)((((uint8_t *)&F.l124))[16] != 0);
                    if (t258) {
                        gm_b16_8 t259 = GM_LD(gm_b16_8, ((uint8_t *)&F.l124));
                        F.l8 = t259;
                    } else {
                        void * t260 = F.l0;
                        gm_tl874t2atnlh3 t261 = F.l5;
                        gm_b16_8 t262;
                        GM_ST(void *, (uint8_t *)&t262, (void *)(gm_smqhtg33814q9));
                        GM_ST(uintptr_t, (uint8_t *)&t262 + 8, (uintptr_t)(22));
                        gm_t39uai1ajk3qv t263;
                        gm_f_unsupported_2seq49l((void *)&t263, t260, GM_CONV(gm_cseahvg8v7p0vs, t261), t262);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t263);
                        return 2;
                    }
                    {
                        void * t264 = F.l0;
                        gm_tl874t2atnlh3 t265 = F.l5;
                        gm_b16_8 t266 = F.l8;
                        gm_b16_8 t267 = GM_LD(gm_b16_8, ((uint8_t *)&t266));
                        gm_b16_8 t268;
                        GM_ST(void *, (uint8_t *)&t268, (void *)(gm_spi8n2atkg603));
                        GM_ST(uintptr_t, (uint8_t *)&t268 + 8, (uintptr_t)(16));
                        uint8_t t269 = (gm_eq0iqiubfm7e(((uint8_t *)&t267), ((uint8_t *)&t268)));
                        if (t269) {
                            gm_b16_8 t270 = F.l8;
                            gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
                            F.l125 = t271;
                        } else {
                            gm_b16_8 t272 = F.l8;
                            gm_tnpifv20irnph t273;
                            GM_ST(gm_b16_8, ((uint8_t *)&t273 + 0), t272);
                            gm_b16_8 t274 = gm_f_format_u0vfg08((void *)NULL, cx, NULL, t273);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_b16_8 t275 = GM_LD(gm_b16_8, ((uint8_t *)&t274));
                            F.l125 = t275;
                        }
                        gm_b16_8 t276 = F.l125;
                        gm_t39uai1ajk3qv t277;
                        gm_f_trap_jftbss6((void *)&t277, (void *)NULL, cx, NULL, t264, t265, t276);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t277);
                        return 2;
                    }
                }
gm_lb5:;
                {
                    void * t278 = F.l0;
                    gm_tl874t2atnlh3 t279 = F.l5;
                    gm_b16_8 t280;
                    GM_ST(void *, (uint8_t *)&t280, (void *)(gm_s2kubr08sqj72));
                    GM_ST(uintptr_t, (uint8_t *)&t280 + 8, (uintptr_t)(14));
                    gm_t39uai1ajk3qv t281;
                    gm_f_unsupported_2seq49l((void *)&t281, t278, GM_CONV(gm_cseahvg8v7p0vs, t279), t280);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t281);
                    return 2;
                }
            }
gm_lb4:;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 10, 5);
    }
gm_lb1:;
    void * t282 = F.l0;
    gm_b16_8 t283 = F.l2;
    gm_f_args_6f16vj1((void *)&F.l126, (void *)NULL, cx, NULL, t282, t283);
    if (gm_unw.kind) {
        return 1;
    }
    uint8_t t284 = (uint8_t)!((((uint8_t *)&F.l126))[0] != 0);
    if (t284) {
    } else {
        gm_t39uai1ajk3qv t285 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l126) + 16));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t285);
        return 2;
    }
    gm_b16_8 t286 = GM_LD(gm_b16_8, (((uint8_t *)&F.l126) + 16));
    F.l9 = t286;
    uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
    uint8_t t288 = (t287 > ((uint64_t)0ULL));
    if (t288) {
        void * t289 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        memmove(((uint8_t *)&F.l10), (((uint8_t *)t289) + (uintptr_t)((uint64_t)0ULL) * 48), 48);
    } else {
        memset(&F.l10, 0, sizeof F.l10);
        GM_ST(uint8_t, ((uint8_t *)&F.l10 + 0), ((uint8_t)6ULL));
    }
    uint64_t t291 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t292 = (t291 > ((uint64_t)0ULL));
    if (t292) {
        void * t293 = GM_LD(void *, ((uint8_t *)&F.l2));
        uint64_t t294 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        gm_t88rcucg1b7uk t295 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t293) + (uintptr_t)((uint64_t)0ULL) * 88));
        F.l11 = t295;
    } else {
        void * t296 = F.l3;
        gm_t88rcucg1b7uk t297 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t296));
        F.l11 = t297;
    }
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_298(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        uint8_t t299 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t300 = (uint8_t)(t299 == ((uint8_t)0ULL));
        if (!t300) {
            goto gm_lb8;
        }
        {
            {
                uint8_t t301 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t302 = (uint8_t)(t301 == ((uint8_t)0ULL));
                if (!t302) {
                    goto gm_lb10;
                }
                unsigned __int128 t303 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l12 = t303;
                {
                    void * t304 = F.l4;
                    void * t305 = F.l3;
                    gm_t88rcucg1b7uk t306 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t305));
                    gm_f_kind_jcnt4hm((void *)&F.l130, t304, GM_CONV(gm_csguankko4lmhd, t306));
                }
                {
                    {
                        uint8_t t307 = GM_LD(uint8_t, (((uint8_t *)&F.l130) + 0));
                        uint8_t t308 = (uint8_t)(t307 == ((uint8_t)3ULL));
                        if (!t308) {
                            goto gm_lb12;
                        }
                        {
                            void * t309 = F.l0;
                            void * t310 = F.l0;
                            void * t311 = F.l0;
                            unsigned __int128 t312 = F.l12;
                            gm_t88rcucg1b7uk t313 = F.l11;
                            gm_tbil905j7kv47 t314;
                            gm_f_big_of_1cq0qao((void *)&t314, (void *)NULL, cx, NULL, t311, t312, t313);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            double t315 = gm_f_big_float_jmiufgl((void *)NULL, cx, NULL, t310, &t314);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t316 = F.l3;
                            gm_t88rcucg1b7uk t317 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t316));
                            gm_f_round_float_saju9fu((void *)&F.l131, t309, t315, GM_CONV(gm_csguankko4lmhd, t317));
                        }
                        uint8_t t318 = (uint8_t)!((((uint8_t *)&F.l131))[0] != 0);
                        if (t318) {
                        } else {
                            gm_t39uai1ajk3qv t319 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l131) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t319);
                            return 2;
                        }
                        {
                            double t320 = GM_LD(double, (((uint8_t *)&F.l131) + 16));
                            gm_t6evimt84lndq t321;
                            memset(&t321, 0, sizeof t321);
                            GM_ST(uint8_t, ((uint8_t *)&t321 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t321 + 16), t320);
                            memset(&F.l129, 0, sizeof F.l129);
                            ((uint8_t *)&F.l129)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l129 + 16), t321);
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    {
                        {
                            {
                                uint8_t t322 = GM_LD(uint8_t, (((uint8_t *)&F.l130) + 0));
                                uint8_t t323 = (uint8_t)(t322 == ((uint8_t)0ULL));
                                if (!t323) {
                                    goto gm_lb15;
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                            {
                                uint8_t t324 = GM_LD(uint8_t, (((uint8_t *)&F.l130) + 0));
                                uint8_t t325 = (uint8_t)(t324 == ((uint8_t)1ULL));
                                if (!t325) {
                                    goto gm_lb16;
                                }
                                goto gm_lb14;
                            }
gm_lb16:;
                            {
                                uint8_t t326 = GM_LD(uint8_t, (((uint8_t *)&F.l130) + 0));
                                uint8_t t327 = (uint8_t)(t326 == ((uint8_t)2ULL));
                                if (!t327) {
                                    goto gm_lb17;
                                }
                                goto gm_lb14;
                            }
gm_lb17:;
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            void * t328 = F.l0;
                            void * t329 = F.l0;
                            unsigned __int128 t330 = F.l12;
                            gm_t88rcucg1b7uk t331 = F.l11;
                            __int128 t332 = gm_f_int_value_6hmh8tj(t329, t330, GM_CONV(gm_csguankko4lmhd, t331));
                            unsigned __int128 t333;
                            memset(&t333, 0, sizeof t333); memcpy(&t333, ((uint8_t *)&t332), sizeof t333 < 16 ? sizeof t333 : 16);
                            void * t334 = F.l3;
                            gm_t88rcucg1b7uk t335 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t334));
                            unsigned __int128 t336 = gm_f_wrap_bt8r149(t328, t333, GM_CONV(gm_csguankko4lmhd, t335));
                            gm_t6evimt84lndq t337;
                            GM_ST(uint8_t, (uint8_t *)&t337 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t337 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t337 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t337 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t337 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t337 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t337 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t337 + 16), t336);
                            memset(&F.l129, 0, sizeof F.l129);
                            ((uint8_t *)&F.l129)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l129 + 16), t337);
                        }
                        goto gm_lb11;
                    }
gm_lb13:;
                    {
                        {
                            void * t338 = F.l0;
                            void * t339 = GM_LD(void *, ((uint8_t *)t338));
                            void * t340 = F.l3;
                            gm_t88rcucg1b7uk t341 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t340));
                            gm_f_bits_layout_u6kkccp((void *)&F.l133, (void *)NULL, cx, NULL, t339, t341);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            {
                                uint8_t t342 = (uint8_t)((((uint8_t *)&F.l133))[24] != 0);
                                if (t342) {
                                    goto gm_lb20;
                                }
                                F.l132 = ((uint8_t)0);
                                goto gm_lb19;
                            }
gm_lb20:;
                            {
                                F.l132 = ((uint8_t)1);
                                goto gm_lb19;
                            }
gm_lb21:;
                            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 30, 24);
                        }
gm_lb19:;
                        uint8_t t343 = F.l132;
                        if (t343) {
                            {
                                {
                                    {
                                        void * t344 = F.l0;
                                        unsigned __int128 t345 = F.l12;
                                        void * t346 = F.l3;
                                        gm_t88rcucg1b7uk t347 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t346));
                                        gm_f_value_of_bits_03s554h((void *)&F.l134, (void *)NULL, cx, NULL, t344, t345, t347);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                    }
                                    uint8_t t348 = (uint8_t)((((uint8_t *)&F.l134))[48] != 0);
                                    if (!t348) {
                                        goto gm_lb23;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l13), ((uint8_t *)&F.l134), 48);
                                    }
                                    {
                                        gm_t6evimt84lndq t349 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l13));
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t349);
                                        return 2;
                                    }
                                }
gm_lb23:;
                            }
gm_lb22:;
                        }
                        {
                            void * t350 = F.l0;
                            gm_tl874t2atnlh3 t351 = F.l5;
                            gm_b16_8 t352;
                            GM_ST(void *, (uint8_t *)&t352, (void *)(gm_smr3su985na96));
                            GM_ST(uintptr_t, (uint8_t *)&t352 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t353;
                            gm_f_unsupported_2seq49l((void *)&t353, t350, GM_CONV(gm_cseahvg8v7p0vs, t351), t352);
                            GM_ST(uint8_t, (uint8_t *)&F.l129 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l129 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l129 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l129 + 8, 0);
                            ((uint8_t *)&F.l129)[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l129 + 16), t353);
                        }
                        goto gm_lb11;
                    }
gm_lb18:;
                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 26, 27);
                }
gm_lb11:;
                {
                    memmove(((uint8_t *)&F.l128), ((uint8_t *)&F.l129), 112);
                }
                goto gm_lb9;
            }
gm_lb10:;
            {
                uint8_t t354 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t355 = (uint8_t)(t354 == ((uint8_t)2ULL));
                if (!t355) {
                    goto gm_lb24;
                }
                uint8_t t356 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 16));
                F.l14 = t356;
                uint8_t t357 = F.l14;
                if (t357) {
                    F.l135 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                } else {
                    F.l135 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                }
                {
                    unsigned __int128 t358 = F.l135;
                    gm_t6evimt84lndq t359;
                    GM_ST(uint8_t, (uint8_t *)&t359 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t359 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t359 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t359 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t359 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t359 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t359 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t359 + 16), t358);
                    memset(&F.l128, 0, sizeof F.l128);
                    ((uint8_t *)&F.l128)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l128 + 16), t359);
                }
                goto gm_lb9;
            }
gm_lb24:;
            {
                uint8_t t360 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t361 = (uint8_t)(t360 == ((uint8_t)1ULL));
                if (!t361) {
                    goto gm_lb25;
                }
                double t362 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l15 = t362;
                {
                    void * t363 = F.l0;
                    double t364 = F.l15;
                    void * t365 = F.l3;
                    gm_t88rcucg1b7uk t366 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t365));
                    gm_f_round_float_saju9fu((void *)&F.l136, t363, t364, GM_CONV(gm_csguankko4lmhd, t366));
                }
                uint8_t t367 = (uint8_t)!((((uint8_t *)&F.l136))[0] != 0);
                if (t367) {
                } else {
                    gm_t39uai1ajk3qv t368 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l136) + 16));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t368);
                    return 2;
                }
                {
                    double t369 = GM_LD(double, (((uint8_t *)&F.l136) + 16));
                    gm_t6evimt84lndq t370;
                    memset(&t370, 0, sizeof t370);
                    GM_ST(uint8_t, ((uint8_t *)&t370 + 0), ((uint8_t)1ULL));
                    GM_ST(double, ((uint8_t *)&t370 + 16), t369);
                    memset(&F.l128, 0, sizeof F.l128);
                    ((uint8_t *)&F.l128)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l128 + 16), t370);
                }
                goto gm_lb9;
            }
gm_lb25:;
            {
                uint8_t t371 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t372 = (uint8_t)(t371 == ((uint8_t)10ULL));
                if (!t372) {
                    goto gm_lb26;
                }
                uint32_t t373 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 16));
                F.l16 = t373;
                {
                    void * t374 = F.l0;
                    gm_t88rcucg1b7uk t375 = F.l11;
                    uint32_t t376 = F.l16;
                    gm_f_variant_tag_4pbamin((void *)&F.l137, t374, GM_CONV(gm_csguankko4lmhd, t375), t376);
                }
                uint8_t t377 = (uint8_t)((((uint8_t *)&F.l137))[48] != 0);
                if (t377) {
                    memmove(((uint8_t *)&F.l17), ((uint8_t *)&F.l137), 48);
                } else {
                    void * t378 = F.l0;
                    gm_tl874t2atnlh3 t379 = F.l5;
                    gm_b16_8 t380;
                    GM_ST(void *, (uint8_t *)&t380, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t380 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t381;
                    gm_f_unsupported_2seq49l((void *)&t381, t378, GM_CONV(gm_cseahvg8v7p0vs, t379), t380);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t381);
                    return 2;
                }
                {
                    void * t382 = F.l0;
                    unsigned __int128 t383 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l17)));
                    void * t384 = F.l3;
                    gm_t88rcucg1b7uk t385 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t384));
                    unsigned __int128 t386 = gm_f_wrap_bt8r149(t382, t383, GM_CONV(gm_csguankko4lmhd, t385));
                    gm_t6evimt84lndq t387;
                    GM_ST(uint8_t, (uint8_t *)&t387 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t387 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t387 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t387 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t387 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t387 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t387 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t387 + 16), t386);
                    memset(&F.l128, 0, sizeof F.l128);
                    ((uint8_t *)&F.l128)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l128 + 16), t387);
                }
                goto gm_lb9;
            }
gm_lb26:;
            {
                uint8_t t388 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t389 = (uint8_t)(t388 == ((uint8_t)3ULL));
                if (!t389) {
                    goto gm_lb27;
                }
                {
                    void * t390 = F.l0;
                    void * t391 = GM_LD(void *, ((uint8_t *)t390));
                    gm_t88rcucg1b7uk t392 = F.l11;
                    gm_f_bits_layout_u6kkccp((void *)&F.l139, (void *)NULL, cx, NULL, t391, t392);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    {
                        uint8_t t393 = (uint8_t)((((uint8_t *)&F.l139))[24] != 0);
                        if (t393) {
                            goto gm_lb29;
                        }
                        F.l138 = ((uint8_t)0);
                        goto gm_lb28;
                    }
gm_lb29:;
                    {
                        F.l138 = ((uint8_t)1);
                        goto gm_lb28;
                    }
gm_lb30:;
                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 43, 20);
                }
gm_lb28:;
                uint8_t t394 = F.l138;
                if (t394) {
                    {
                        {
                            {
                                void * t395 = F.l0;
                                gm_t88rcucg1b7uk t396 = F.l11;
                                gm_t6evimt84lndq t397 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                gm_f_bits_of_hithcdi((void *)&F.l140, (void *)NULL, cx, NULL, t395, &t397, t396);
                                if (gm_unw.kind) {
                                    return 1;
                                }
                            }
                            uint8_t t398 = (uint8_t)((((uint8_t *)&F.l140))[16] != 0);
                            if (!t398) {
                                goto gm_lb32;
                            }
                            unsigned __int128 t399 = GM_LD(unsigned __int128, ((uint8_t *)&F.l140));
                            F.l18 = t399;
                            {
                                void * t400 = F.l0;
                                unsigned __int128 t401 = F.l18;
                                void * t402 = F.l3;
                                gm_t88rcucg1b7uk t403 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t402));
                                unsigned __int128 t404 = gm_f_wrap_bt8r149(t400, t401, GM_CONV(gm_csguankko4lmhd, t403));
                                gm_t6evimt84lndq t405;
                                GM_ST(uint8_t, (uint8_t *)&t405 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t405 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t405 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t405 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t405 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t405 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t405 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t405 + 16), t404);
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t405);
                                return 2;
                            }
                        }
gm_lb32:;
                    }
gm_lb31:;
                }
                {
                    void * t406 = F.l0;
                    gm_tl874t2atnlh3 t407 = F.l5;
                    gm_b16_8 t408;
                    GM_ST(void *, (uint8_t *)&t408, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t408 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t409;
                    gm_f_unsupported_2seq49l((void *)&t409, t406, GM_CONV(gm_cseahvg8v7p0vs, t407), t408);
                    GM_ST(uint8_t, (uint8_t *)&F.l128 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l128 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l128 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l128 + 8, 0);
                    ((uint8_t *)&F.l128)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l128 + 16), t409);
                }
                goto gm_lb9;
            }
gm_lb27:;
            {
                {
                    void * t410 = F.l0;
                    gm_tl874t2atnlh3 t411 = F.l5;
                    gm_b16_8 t412;
                    GM_ST(void *, (uint8_t *)&t412, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t412 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t413;
                    gm_f_unsupported_2seq49l((void *)&t413, t410, GM_CONV(gm_cseahvg8v7p0vs, t411), t412);
                    GM_ST(uint8_t, (uint8_t *)&F.l128 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l128 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l128 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l128 + 8, 0);
                    ((uint8_t *)&F.l128)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l128 + 16), t413);
                }
                goto gm_lb9;
            }
gm_lb33:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 25, 21);
        }
gm_lb9:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l128), 112);
        return 3;
    }
gm_lb8:;
    {
        {
            {
                uint8_t t414 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t415 = (uint8_t)(t414 == ((uint8_t)1ULL));
                if (!t415) {
                    goto gm_lb36;
                }
                goto gm_lb35;
            }
gm_lb36:;
            {
                uint8_t t416 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t417 = (uint8_t)(t416 == ((uint8_t)3ULL));
                if (!t417) {
                    goto gm_lb37;
                }
                goto gm_lb35;
            }
gm_lb37:;
            {
                uint8_t t418 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t419 = (uint8_t)(t418 == ((uint8_t)4ULL));
                if (!t419) {
                    goto gm_lb38;
                }
                goto gm_lb35;
            }
gm_lb38:;
            {
                uint8_t t420 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t421 = (uint8_t)(t420 == ((uint8_t)5ULL));
                if (!t421) {
                    goto gm_lb39;
                }
                goto gm_lb35;
            }
gm_lb39:;
            goto gm_lb34;
        }
gm_lb35:;
        {
            {
                uint8_t t422 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t423 = (uint8_t)(t422 == ((uint8_t)0ULL));
                if (!t423) {
                    goto gm_lb41;
                }
                unsigned __int128 t424 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l19 = t424;
                {
                    {
                        {
                            void * t425 = F.l4;
                            void * t426 = F.l3;
                            gm_t88rcucg1b7uk t427 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t426));
                            gm_f_kind_jcnt4hm((void *)&F.l142, t425, GM_CONV(gm_csguankko4lmhd, t427));
                        }
                        uint8_t t428 = GM_LD(uint8_t, (((uint8_t *)&F.l142) + 0));
                        uint8_t t429 = (uint8_t)(t428 == ((uint8_t)3ULL));
                        if (!t429) {
                            goto gm_lb43;
                        }
                        {
                            void * t430 = F.l0;
                            void * t431 = F.l0;
                            void * t432 = F.l0;
                            unsigned __int128 t433 = F.l19;
                            gm_t88rcucg1b7uk t434 = F.l11;
                            gm_tbil905j7kv47 t435;
                            gm_f_big_of_1cq0qao((void *)&t435, (void *)NULL, cx, NULL, t432, t433, t434);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            double t436 = gm_f_big_float_jmiufgl((void *)NULL, cx, NULL, t431, &t435);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t437 = F.l3;
                            gm_t88rcucg1b7uk t438 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t437));
                            gm_f_round_float_saju9fu((void *)&F.l143, t430, t436, GM_CONV(gm_csguankko4lmhd, t438));
                        }
                        uint8_t t439 = (uint8_t)!((((uint8_t *)&F.l143))[0] != 0);
                        if (t439) {
                        } else {
                            gm_t39uai1ajk3qv t440 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l143) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t440);
                            return 2;
                        }
                        {
                            double t441 = GM_LD(double, (((uint8_t *)&F.l143) + 16));
                            gm_t6evimt84lndq t442;
                            memset(&t442, 0, sizeof t442);
                            GM_ST(uint8_t, ((uint8_t *)&t442 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t442 + 16), t441);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t442);
                            return 2;
                        }
                    }
gm_lb43:;
                }
gm_lb42:;
                {
                    void * t443 = F.l0;
                    unsigned __int128 t444 = F.l19;
                    void * t445 = F.l3;
                    gm_t88rcucg1b7uk t446 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t445));
                    unsigned __int128 t447 = gm_f_wrap_bt8r149(t443, t444, GM_CONV(gm_csguankko4lmhd, t446));
                    gm_t6evimt84lndq t448;
                    GM_ST(uint8_t, (uint8_t *)&t448 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t448 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t448 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t448 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t448 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t448 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t448 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t448 + 16), t447);
                    memset(&F.l141, 0, sizeof F.l141);
                    ((uint8_t *)&F.l141)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l141 + 16), t448);
                }
                goto gm_lb40;
            }
gm_lb41:;
            {
                uint8_t t449 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t450 = (uint8_t)(t449 == ((uint8_t)1ULL));
                if (!t450) {
                    goto gm_lb44;
                }
                double t451 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l20 = t451;
                {
                    {
                        {
                            void * t452 = F.l4;
                            void * t453 = F.l3;
                            gm_t88rcucg1b7uk t454 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t453));
                            gm_f_kind_jcnt4hm((void *)&F.l144, t452, GM_CONV(gm_csguankko4lmhd, t454));
                        }
                        uint8_t t455 = GM_LD(uint8_t, (((uint8_t *)&F.l144) + 0));
                        uint8_t t456 = (uint8_t)(t455 == ((uint8_t)3ULL));
                        if (!t456) {
                            goto gm_lb46;
                        }
                        {
                            void * t457 = F.l0;
                            double t458 = F.l20;
                            void * t459 = F.l3;
                            gm_t88rcucg1b7uk t460 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t459));
                            gm_f_round_float_saju9fu((void *)&F.l145, t457, t458, GM_CONV(gm_csguankko4lmhd, t460));
                        }
                        uint8_t t461 = (uint8_t)!((((uint8_t *)&F.l145))[0] != 0);
                        if (t461) {
                        } else {
                            gm_t39uai1ajk3qv t462 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l145) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t462);
                            return 2;
                        }
                        {
                            double t463 = GM_LD(double, (((uint8_t *)&F.l145) + 16));
                            gm_t6evimt84lndq t464;
                            memset(&t464, 0, sizeof t464);
                            GM_ST(uint8_t, ((uint8_t *)&t464 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t464 + 16), t463);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t464);
                            return 2;
                        }
                    }
gm_lb46:;
                }
gm_lb45:;
                {
                    void * t465 = F.l0;
                    double t466 = F.l20;
                    void * t467 = F.l3;
                    gm_t88rcucg1b7uk t468 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t467));
                    gm_t15hmfia7l7vj t469 = F.l1;
                    gm_f_float_to_int_sf4dap7((void *)&F.l146, (void *)NULL, cx, NULL, t465, t466, t468, t469);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                uint8_t t470 = (uint8_t)((((uint8_t *)&F.l146))[48] != 0);
                if (t470) {
                    memmove(((uint8_t *)&F.l21), ((uint8_t *)&F.l146), 48);
                } else {
                    void * t471 = F.l0;
                    gm_tl874t2atnlh3 t472 = F.l5;
                    gm_b16_8 t473;
                    GM_ST(void *, (uint8_t *)&t473, (void *)(gm_s9o2c36nosv54));
                    GM_ST(uintptr_t, (uint8_t *)&t473 + 8, (uintptr_t)(40));
                    gm_t39uai1ajk3qv t474;
                    gm_f_trap_jftbss6((void *)&t474, (void *)NULL, cx, NULL, t471, t472, t473);
                    if (gm_unw.kind) {
                        return 1;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t474);
                    return 2;
                }
                {
                    void * t475 = F.l0;
                    unsigned __int128 t476 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)));
                    void * t477 = F.l3;
                    gm_t88rcucg1b7uk t478 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t477));
                    unsigned __int128 t479 = gm_f_wrap_bt8r149(t475, t476, GM_CONV(gm_csguankko4lmhd, t478));
                    gm_t6evimt84lndq t480;
                    GM_ST(uint8_t, (uint8_t *)&t480 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t480 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t480 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t480 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t480 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t480 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t480 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t480 + 16), t479);
                    memset(&F.l141, 0, sizeof F.l141);
                    ((uint8_t *)&F.l141)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l141 + 16), t480);
                }
                goto gm_lb40;
            }
gm_lb44:;
            {
                {
                    void * t481 = F.l0;
                    gm_tl874t2atnlh3 t482 = F.l5;
                    gm_b16_8 t483;
                    GM_ST(void *, (uint8_t *)&t483, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t483 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t484;
                    gm_f_unsupported_2seq49l((void *)&t484, t481, GM_CONV(gm_cseahvg8v7p0vs, t482), t483);
                    GM_ST(uint8_t, (uint8_t *)&F.l141 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l141 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l141 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l141 + 8, 0);
                    ((uint8_t *)&F.l141)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l141 + 16), t484);
                }
                goto gm_lb40;
            }
gm_lb47:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 50, 48);
        }
gm_lb40:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l141), 112);
        return 3;
    }
gm_lb34:;
    {
        uint8_t t485 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t486 = (uint8_t)(t485 == ((uint8_t)2ULL));
        if (!t486) {
            goto gm_lb48;
        }
        {
            {
                uint8_t t487 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t488 = (uint8_t)(t487 == ((uint8_t)0ULL));
                if (!t488) {
                    goto gm_lb50;
                }
                unsigned __int128 t489 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l22 = t489;
                {
                    void * t490 = F.l0;
                    unsigned __int128 t491 = F.l22;
                    gm_t88rcucg1b7uk t492 = F.l11;
                    gm_f_big_of_1cq0qao((void *)&F.l23, (void *)NULL, cx, NULL, t490, t491, t492);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    void * t493 = F.l0;
                    void * t494 = F.l3;
                    gm_t88rcucg1b7uk t495 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t494));
                    gm_f_int_range_hue3vms((void *)&F.l24, (void *)NULL, cx, NULL, t493, t495);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    int32_t t496 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l23)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l24)));
                    uint8_t t497 = (t496 < ((int32_t)0LL));
                    if (t497) {
                        F.l148 = ((uint8_t)1);
                    } else {
                        int32_t t498 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l23)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l24) + 48)));
                        uint8_t t499 = (t498 > ((int32_t)0LL));
                        F.l148 = t499;
                    }
                }
                uint8_t t500 = F.l148;
                if (t500) {
                    void * t501 = F.l0;
                    gm_tl874t2atnlh3 t502 = F.l5;
                    gm_b16_8 t503;
                    GM_ST(void *, (uint8_t *)&t503, (void *)(gm_sjrfhni982v07));
                    GM_ST(uintptr_t, (uint8_t *)&t503 + 8, (uintptr_t)(31));
                    gm_t39uai1ajk3qv t504;
                    gm_f_trap_jftbss6((void *)&t504, (void *)NULL, cx, NULL, t501, t502, t503);
                    if (gm_unw.kind) {
                        return 1;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t504);
                    return 2;
                }
                {
                    void * t505 = F.l0;
                    unsigned __int128 t506 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l23)));
                    void * t507 = F.l3;
                    gm_t88rcucg1b7uk t508 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t507));
                    unsigned __int128 t509 = gm_f_wrap_bt8r149(t505, t506, GM_CONV(gm_csguankko4lmhd, t508));
                    gm_t6evimt84lndq t510;
                    GM_ST(uint8_t, (uint8_t *)&t510 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t510 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t510 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t510 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t510 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t510 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t510 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t510 + 16), t509);
                    memset(&F.l147, 0, sizeof F.l147);
                    ((uint8_t *)&F.l147)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l147 + 16), t510);
                }
                goto gm_lb49;
            }
gm_lb50:;
            {
                {
                    void * t511 = F.l0;
                    gm_tl874t2atnlh3 t512 = F.l5;
                    gm_b16_8 t513;
                    GM_ST(void *, (uint8_t *)&t513, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t513 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t514;
                    gm_f_unsupported_2seq49l((void *)&t514, t511, GM_CONV(gm_cseahvg8v7p0vs, t512), t513);
                    GM_ST(uint8_t, (uint8_t *)&F.l147 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l147 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l147 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l147 + 8, 0);
                    ((uint8_t *)&F.l147)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l147 + 16), t514);
                }
                goto gm_lb49;
            }
gm_lb51:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 62, 20);
        }
gm_lb49:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l147), 112);
        return 3;
    }
gm_lb48:;
    {
        uint8_t t515 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t516 = (uint8_t)(t515 == ((uint8_t)6ULL));
        if (!t516) {
            goto gm_lb52;
        }
        {
            {
                {
                    void * t517 = F.l4;
                    void * t518 = F.l3;
                    gm_t88rcucg1b7uk t519 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t518));
                    gm_f_kind_jcnt4hm((void *)&F.l150, t517, GM_CONV(gm_csguankko4lmhd, t519));
                }
                uint8_t t520 = GM_LD(uint8_t, (((uint8_t *)&F.l150) + 0));
                uint8_t t521 = (uint8_t)(t520 == ((uint8_t)13ULL));
                if (!t521) {
                    goto gm_lb54;
                }
                gm_t88rcucg1b7uk t522 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l150) + 8));
                F.l25 = t522;
                {
                    {
                        uint8_t t523 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                        uint8_t t524 = (uint8_t)(t523 == ((uint8_t)0ULL));
                        if (!t524) {
                            goto gm_lb56;
                        }
                        unsigned __int128 t525 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                        F.l26 = t525;
                        {
                            void * t526 = F.l0;
                            unsigned __int128 t527 = F.l26;
                            gm_t88rcucg1b7uk t528 = F.l11;
                            gm_f_big_of_1cq0qao((void *)&F.l27, (void *)NULL, cx, NULL, t526, t527, t528);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            void * t529 = F.l0;
                            gm_t88rcucg1b7uk t530 = F.l25;
                            gm_f_int_range_hue3vms((void *)&F.l28, (void *)NULL, cx, NULL, t529, t530);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t531 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l27)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l28)));
                            uint8_t t532 = (t531 < ((int32_t)0LL));
                            if (t532) {
                                F.l152 = ((uint8_t)1);
                            } else {
                                int32_t t533 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l27)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l28) + 48)));
                                uint8_t t534 = (t533 > ((int32_t)0LL));
                                F.l152 = t534;
                            }
                        }
                        uint8_t t535 = F.l152;
                        if (t535) {
                            gm_t6evimt84lndq t536;
                            memset(&t536, 0, sizeof t536);
                            GM_ST(uint8_t, ((uint8_t *)&t536 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t536);
                            return 2;
                        }
                        {
                            void * t537 = F.l0;
                            unsigned __int128 t538 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l27)));
                            gm_t88rcucg1b7uk t539 = F.l25;
                            unsigned __int128 t540 = gm_f_wrap_bt8r149(t537, t538, GM_CONV(gm_csguankko4lmhd, t539));
                            gm_t6evimt84lndq t541;
                            GM_ST(uint8_t, (uint8_t *)&t541 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t541 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t541 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t541 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t541 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t541 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t541 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t541 + 16), t540);
                            void * t542 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t541, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k0l4kdl3ghn)));
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_t6evimt84lndq t543;
                            memset(&t543, 0, sizeof t543);
                            GM_ST(uint8_t, ((uint8_t *)&t543 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t543 + 16), t542);
                            memset(&F.l151, 0, sizeof F.l151);
                            ((uint8_t *)&F.l151)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l151 + 16), t543);
                        }
                        goto gm_lb55;
                    }
gm_lb56:;
                    {
                        uint8_t t544 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                        uint8_t t545 = (uint8_t)(t544 == ((uint8_t)1ULL));
                        if (!t545) {
                            goto gm_lb57;
                        }
                        double t546 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                        F.l29 = t546;
                        {
                            double t547 = F.l29;
                            gm_f_float_exact_1g17c6c((void *)&F.l153, (void *)NULL, cx, NULL, t547);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t548 = (uint8_t)((((uint8_t *)&F.l153))[96] != 0);
                        if (t548) {
                            memmove(((uint8_t *)&F.l30), ((uint8_t *)&F.l153), 96);
                        } else {
                            gm_t6evimt84lndq t549;
                            memset(&t549, 0, sizeof t549);
                            GM_ST(uint8_t, ((uint8_t *)&t549 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t549);
                            return 2;
                        }
                        {
                            uint8_t t550 = gm_f_is_integer_ab2ohk2(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l30)));
                            uint8_t t551 = (uint8_t)!t550;
                            if (t551) {
                                gm_t6evimt84lndq t552;
                                memset(&t552, 0, sizeof t552);
                                GM_ST(uint8_t, ((uint8_t *)&t552 + 0), ((uint8_t)6ULL));
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t552);
                                return 2;
                            }
                        }
                        {
                            void * t553 = F.l0;
                            gm_t88rcucg1b7uk t554 = F.l25;
                            gm_f_int_range_hue3vms((void *)&F.l31, (void *)NULL, cx, NULL, t553, t554);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t555 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l30)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l31)));
                            uint8_t t556 = (t555 < ((int32_t)0LL));
                            if (t556) {
                                F.l154 = ((uint8_t)1);
                            } else {
                                int32_t t557 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l30)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l31) + 48)));
                                uint8_t t558 = (t557 > ((int32_t)0LL));
                                F.l154 = t558;
                            }
                        }
                        uint8_t t559 = F.l154;
                        if (t559) {
                            gm_t6evimt84lndq t560;
                            memset(&t560, 0, sizeof t560);
                            GM_ST(uint8_t, ((uint8_t *)&t560 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t560);
                            return 2;
                        }
                        {
                            void * t561 = F.l0;
                            unsigned __int128 t562 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l30)));
                            gm_t88rcucg1b7uk t563 = F.l25;
                            unsigned __int128 t564 = gm_f_wrap_bt8r149(t561, t562, GM_CONV(gm_csguankko4lmhd, t563));
                            gm_t6evimt84lndq t565;
                            GM_ST(uint8_t, (uint8_t *)&t565 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t565 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t565 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t565 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t565 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t565 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t565 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t565 + 16), t564);
                            void * t566 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t565, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klppibq7t5f)));
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_t6evimt84lndq t567;
                            memset(&t567, 0, sizeof t567);
                            GM_ST(uint8_t, ((uint8_t *)&t567 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t567 + 16), t566);
                            memset(&F.l151, 0, sizeof F.l151);
                            ((uint8_t *)&F.l151)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l151 + 16), t567);
                        }
                        goto gm_lb55;
                    }
gm_lb57:;
                    {
                        {
                            void * t568 = F.l0;
                            gm_tl874t2atnlh3 t569 = F.l5;
                            gm_b16_8 t570;
                            GM_ST(void *, (uint8_t *)&t570, (void *)(gm_smr3su985na96));
                            GM_ST(uintptr_t, (uint8_t *)&t570 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t571;
                            gm_f_unsupported_2seq49l((void *)&t571, t568, GM_CONV(gm_cseahvg8v7p0vs, t569), t570);
                            GM_ST(uint8_t, (uint8_t *)&F.l151 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l151 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l151 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l151 + 8, 0);
                            ((uint8_t *)&F.l151)[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l151 + 16), t571);
                        }
                        goto gm_lb55;
                    }
gm_lb58:;
                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 73, 13);
                }
gm_lb55:;
                {
                    memmove(((uint8_t *)&F.l149), ((uint8_t *)&F.l151), 112);
                }
                goto gm_lb53;
            }
gm_lb54:;
            {
                void * t572 = F.l0;
                gm_tl874t2atnlh3 t573 = F.l5;
                gm_b16_8 t574;
                GM_ST(void *, (uint8_t *)&t574, (void *)(gm_smr3su985na96));
                GM_ST(uintptr_t, (uint8_t *)&t574 + 8, (uintptr_t)(15));
                gm_t39uai1ajk3qv t575;
                gm_f_unsupported_2seq49l((void *)&t575, t572, GM_CONV(gm_cseahvg8v7p0vs, t573), t574);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t575);
                return 2;
            }
            F.l149 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb53:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l149), 112);
        return 3;
    }
gm_lb52:;
    {
        uint8_t t576 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t577 = (uint8_t)(t576 == ((uint8_t)7ULL));
        if (!t577) {
            goto gm_lb59;
        }
        {
            void * t578 = F.l0;
            void * t579 = F.l3;
            gm_t88rcucg1b7uk t580 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t579));
            gm_f_int_range_hue3vms((void *)&F.l32, (void *)NULL, cx, NULL, t578, t580);
            if (gm_unw.kind) {
                return 1;
            }
        }
        {
            gm_f_zero_s25l990((void *)&F.l33, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                return 1;
            }
        }
        {
            {
                uint8_t t581 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t582 = (uint8_t)(t581 == ((uint8_t)0ULL));
                if (!t582) {
                    goto gm_lb61;
                }
                unsigned __int128 t583 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l34 = t583;
                void * t584 = F.l0;
                unsigned __int128 t585 = F.l34;
                gm_t88rcucg1b7uk t586 = F.l11;
                gm_f_big_of_1cq0qao((void *)&F.l33, (void *)NULL, cx, NULL, t584, t585, t586);
                if (gm_unw.kind) {
                    return 1;
                }
                goto gm_lb60;
            }
gm_lb61:;
            {
                uint8_t t587 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t588 = (uint8_t)(t587 == ((uint8_t)1ULL));
                if (!t588) {
                    goto gm_lb62;
                }
                double t589 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l35 = t589;
                double t590 = F.l35;
                double t591 = F.l35;
                uint8_t t592 = (!(t590 == t591));
                if (t592) {
                    gm_t6evimt84lndq t593;
                    GM_ST(uint8_t, (uint8_t *)&t593 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t593 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t593 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t593 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t593 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t593 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t593 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t593 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t593);
                    return 2;
                }
                {
                    {
                        {
                            double t594 = F.l35;
                            gm_f_float_exact_1g17c6c((void *)&F.l155, (void *)NULL, cx, NULL, t594);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t595 = (uint8_t)((((uint8_t *)&F.l155))[96] != 0);
                        if (!t595) {
                            goto gm_lb64;
                        }
                        {
                            memmove(((uint8_t *)&F.l36), ((uint8_t *)&F.l155), 96);
                        }
                        {
                            gm_tbil905j7kv47 t596 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l36));
                            gm_tbil905j7kv47 t597 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l36) + 48));
                            gm_f_div_floor_u3mfihk((void *)&F.l33, (void *)NULL, cx, NULL, &t596, &t597);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            {
                                {
                                    uint8_t t598 = gm_f_is_negative_rb46l9j(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l36)));
                                    if (!t598) {
                                        goto gm_lb66;
                                    }
                                }
                                {
                                    uint8_t t599 = gm_f_is_integer_ab2ohk2(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l36)));
                                    uint8_t t600 = (uint8_t)!t599;
                                    if (!t600) {
                                        goto gm_lb66;
                                    }
                                }
                                {
                                    gm_tbil905j7kv47 t601 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l33));
                                    gm_tbil905j7kv47 t602;
                                    gm_f_one_08qg1op((void *)&t602, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    gm_f_add_420lj6o((void *)&F.l33, (void *)NULL, cx, NULL, &t601, &t602);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                }
                                goto gm_lb65;
                            }
gm_lb66:;
                        }
gm_lb65:;
                        goto gm_lb63;
                    }
gm_lb64:;
                    double t603 = F.l35;
                    uint8_t t604 = (t603 < ((double)0e0));
                    if (t604) {
                        memmove(((uint8_t *)&F.l156), ((uint8_t *)&F.l32), 48);
                    } else {
                        memmove(((uint8_t *)&F.l156), (((uint8_t *)&F.l32) + 48), 48);
                    }
                    memmove(((uint8_t *)&F.l33), ((uint8_t *)&F.l156), 48);
                }
gm_lb63:;
                goto gm_lb60;
            }
gm_lb62:;
            {
                void * t605 = F.l0;
                gm_tl874t2atnlh3 t606 = F.l5;
                gm_b16_8 t607;
                GM_ST(void *, (uint8_t *)&t607, (void *)(gm_smr3su985na96));
                GM_ST(uintptr_t, (uint8_t *)&t607 + 8, (uintptr_t)(15));
                gm_t39uai1ajk3qv t608;
                gm_f_unsupported_2seq49l((void *)&t608, t605, GM_CONV(gm_cseahvg8v7p0vs, t606), t607);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t608);
                return 2;
            }
gm_lb67:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 93, 13);
        }
gm_lb60:;
        {
            int32_t t609 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l33)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l32)));
            uint8_t t610 = (t609 < ((int32_t)0LL));
            if (t610) {
                memmove(((uint8_t *)&F.l33), ((uint8_t *)&F.l32), 48);
            }
        }
        {
            int32_t t611 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l33)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l32) + 48)));
            uint8_t t612 = (t611 > ((int32_t)0LL));
            if (t612) {
                memmove(((uint8_t *)&F.l33), (((uint8_t *)&F.l32) + 48), 48);
            }
        }
        {
            void * t613 = F.l0;
            unsigned __int128 t614 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l33)));
            void * t615 = F.l3;
            gm_t88rcucg1b7uk t616 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t615));
            unsigned __int128 t617 = gm_f_wrap_bt8r149(t613, t614, GM_CONV(gm_csguankko4lmhd, t616));
            gm_t6evimt84lndq t618;
            GM_ST(uint8_t, (uint8_t *)&t618 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t618 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t618 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t618 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t618 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&t618 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&t618 + 0), ((uint8_t)0ULL));
            GM_ST(unsigned __int128, ((uint8_t *)&t618 + 16), t617);
            memset(&F.l127, 0, sizeof F.l127);
            ((uint8_t *)&F.l127)[0] = 0;
            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l127 + 16), t618);
        }
        return 3;
    }
gm_lb59:;
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_619(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        {
            {
                uint8_t t620 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t621 = (uint8_t)(t620 == ((uint8_t)17ULL));
                if (!t621) {
                    goto gm_lb70;
                }
                goto gm_lb69;
            }
gm_lb70:;
            {
                uint8_t t622 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t623 = (uint8_t)(t622 == ((uint8_t)18ULL));
                if (!t623) {
                    goto gm_lb71;
                }
                goto gm_lb69;
            }
gm_lb71:;
            goto gm_lb68;
        }
gm_lb69:;
        {
            void * t624 = GM_LD(void *, ((uint8_t *)&F.l9));
            uint64_t t625 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t625)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t625, gm_srcicq0s9qknrke, 111, 18);
            memmove(((uint8_t *)&F.l37), (((uint8_t *)t624) + (uintptr_t)((uint64_t)1ULL) * 48), 48);
        }
        {
            {
                uint8_t t626 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t627 = (uint8_t)(t626 == ((uint8_t)0ULL));
                if (!t627) {
                    goto gm_lb73;
                }
                unsigned __int128 t628 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l38 = t628;
                {
                    {
                        uint8_t t629 = GM_LD(uint8_t, (((uint8_t *)&F.l37) + 0));
                        uint8_t t630 = (uint8_t)(t629 == ((uint8_t)0ULL));
                        if (!t630) {
                            goto gm_lb75;
                        }
                        unsigned __int128 t631 = GM_LD(unsigned __int128, (((uint8_t *)&F.l37) + 16));
                        F.l39 = t631;
                        {
                            void * t632 = F.l0;
                            unsigned __int128 t633 = F.l38;
                            gm_t88rcucg1b7uk t634 = F.l11;
                            gm_tbil905j7kv47 t635;
                            gm_f_big_of_1cq0qao((void *)&t635, (void *)NULL, cx, NULL, t632, t633, t634);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t636 = F.l0;
                            unsigned __int128 t637 = F.l39;
                            void * t638 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t639 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t639)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t639, gm_srcicq0s9qknrke, 115, 58);
                            gm_t88rcucg1b7uk t640 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t638) + (uintptr_t)((uint64_t)1ULL) * 88));
                            gm_tbil905j7kv47 t641;
                            gm_f_big_of_1cq0qao((void *)&t641, (void *)NULL, cx, NULL, t636, t637, t640);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            int32_t t642 = gm_f_cmp_i1knrgu(&t635, &t641);
                            F.l40 = t642;
                        }
                        int32_t t643 = F.l40;
                        uint8_t t644 = (t643 <= ((int32_t)0LL));
                        gm_t15hmfia7l7vj t645 = F.l1;
                        uint8_t t646 = GM_LD(uint8_t, (((uint8_t *)&t645) + 0));
                        uint8_t t647 = (uint8_t)((t646 == ((uint8_t)17ULL)));
                        uint8_t t648 = ((t644 == t647));
                        gm_t15hmfia7l7vj t649;
                        GM_ST(uint8_t, (uint8_t *)&t649 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t649 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t649 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t649 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t649 + 0), ((uint8_t)17ULL));
                        if (t648) {
                            gm_t6evimt84lndq t650 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&F.l159, 0, sizeof F.l159);
                            ((uint8_t *)&F.l159)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l159 + 16), t650);
                        } else {
                            gm_t6evimt84lndq t651 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l37));
                            memset(&F.l159, 0, sizeof F.l159);
                            ((uint8_t *)&F.l159)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l159 + 16), t651);
                        }
                        {
                            memmove(((uint8_t *)&F.l158), ((uint8_t *)&F.l159), 112);
                        }
                        goto gm_lb74;
                    }
gm_lb75:;
                    {
                        void * t652 = F.l0;
                        gm_tl874t2atnlh3 t653 = F.l5;
                        gm_b16_8 t654;
                        GM_ST(void *, (uint8_t *)&t654, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t654 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t655;
                        gm_f_unsupported_2seq49l((void *)&t655, t652, GM_CONV(gm_cseahvg8v7p0vs, t653), t654);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t655);
                        return 2;
                    }
                    F.l158 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb74:;
                memmove(((uint8_t *)&F.l157), ((uint8_t *)&F.l158), 112);
                goto gm_lb72;
            }
gm_lb73:;
            {
                uint8_t t656 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t657 = (uint8_t)(t656 == ((uint8_t)1ULL));
                if (!t657) {
                    goto gm_lb76;
                }
                double t658 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l41 = t658;
                {
                    {
                        uint8_t t659 = GM_LD(uint8_t, (((uint8_t *)&F.l37) + 0));
                        uint8_t t660 = (uint8_t)(t659 == ((uint8_t)1ULL));
                        if (!t660) {
                            goto gm_lb78;
                        }
                        double t661 = GM_LD(double, (((uint8_t *)&F.l37) + 16));
                        F.l42 = t661;
                        double t662 = F.l41;
                        double t663 = F.l41;
                        uint8_t t664 = (!(t662 == t663));
                        if (t664) {
                            gm_t6evimt84lndq t665 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l37));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t665);
                            return 2;
                        }
                        double t666 = F.l42;
                        double t667 = F.l42;
                        uint8_t t668 = (!(t666 == t667));
                        if (t668) {
                            gm_t6evimt84lndq t669 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t669);
                            return 2;
                        }
                        {
                            {
                                double t670 = F.l41;
                                uint8_t t671 = ((t670 == ((double)0e0)));
                                if (!t671) {
                                    goto gm_lb80;
                                }
                                double t672 = F.l42;
                                uint8_t t673 = ((t672 == ((double)0e0)));
                                if (!t673) {
                                    goto gm_lb80;
                                }
                                gm_t15hmfia7l7vj t674 = F.l1;
                                uint8_t t675 = GM_LD(uint8_t, (((uint8_t *)&t674) + 0));
                                uint8_t t676 = (uint8_t)((t675 == ((uint8_t)17ULL)));
                                gm_t15hmfia7l7vj t677;
                                GM_ST(uint8_t, (uint8_t *)&t677 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t677 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t677 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t677 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t677 + 0), ((uint8_t)17ULL));
                                if (t676) {
                                    double t678 = F.l41;
                                    uint8_t t679 = (uint8_t)(__builtin_signbit(t678) != 0);
                                    if (t679) {
                                        gm_t6evimt84lndq t680 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                        memset(&F.l161, 0, sizeof F.l161);
                                        ((uint8_t *)&F.l161)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l161 + 16), t680);
                                    } else {
                                        gm_t6evimt84lndq t681 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l37));
                                        memset(&F.l161, 0, sizeof F.l161);
                                        ((uint8_t *)&F.l161)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l161 + 16), t681);
                                    }
                                    memmove(gm_out, ((uint8_t *)&F.l161), 112);
                                    return 2;
                                }
                                double t682 = F.l41;
                                uint8_t t683 = (uint8_t)(__builtin_signbit(t682) != 0);
                                if (t683) {
                                    gm_t6evimt84lndq t684 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l37));
                                    memset(&F.l162, 0, sizeof F.l162);
                                    ((uint8_t *)&F.l162)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l162 + 16), t684);
                                } else {
                                    gm_t6evimt84lndq t685 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                    memset(&F.l162, 0, sizeof F.l162);
                                    ((uint8_t *)&F.l162)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l162 + 16), t685);
                                }
                                memmove(gm_out, ((uint8_t *)&F.l162), 112);
                                return 2;
                            }
gm_lb80:;
                        }
gm_lb79:;
                        double t686 = F.l41;
                        double t687 = F.l42;
                        uint8_t t688 = (t686 < t687);
                        gm_t15hmfia7l7vj t689 = F.l1;
                        uint8_t t690 = GM_LD(uint8_t, (((uint8_t *)&t689) + 0));
                        uint8_t t691 = (uint8_t)((t690 == ((uint8_t)17ULL)));
                        uint8_t t692 = ((t688 == t691));
                        gm_t15hmfia7l7vj t693;
                        GM_ST(uint8_t, (uint8_t *)&t693 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t693 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t693 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t693 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t693 + 0), ((uint8_t)17ULL));
                        if (t692) {
                            gm_t6evimt84lndq t694 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&F.l163, 0, sizeof F.l163);
                            ((uint8_t *)&F.l163)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l163 + 16), t694);
                        } else {
                            gm_t6evimt84lndq t695 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l37));
                            memset(&F.l163, 0, sizeof F.l163);
                            ((uint8_t *)&F.l163)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l163 + 16), t695);
                        }
                        memmove(((uint8_t *)&F.l160), ((uint8_t *)&F.l163), 112);
                        goto gm_lb77;
                    }
gm_lb78:;
                    {
                        void * t696 = F.l0;
                        gm_tl874t2atnlh3 t697 = F.l5;
                        gm_b16_8 t698;
                        GM_ST(void *, (uint8_t *)&t698, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t698 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t699;
                        gm_f_unsupported_2seq49l((void *)&t699, t696, GM_CONV(gm_cseahvg8v7p0vs, t697), t698);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t699);
                        return 2;
                    }
                    F.l160 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb77:;
                memmove(((uint8_t *)&F.l157), ((uint8_t *)&F.l160), 112);
                goto gm_lb72;
            }
gm_lb76:;
            {
                {
                    void * t700 = F.l0;
                    gm_tl874t2atnlh3 t701 = F.l5;
                    gm_b16_8 t702;
                    GM_ST(void *, (uint8_t *)&t702, (void *)(gm_sv7lsha1e0i8r));
                    GM_ST(uintptr_t, (uint8_t *)&t702 + 8, (uintptr_t)(12));
                    gm_t39uai1ajk3qv t703;
                    gm_f_unsupported_2seq49l((void *)&t703, t700, GM_CONV(gm_cseahvg8v7p0vs, t701), t702);
                    GM_ST(uint8_t, (uint8_t *)&F.l157 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l157 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l157 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l157 + 8, 0);
                    ((uint8_t *)&F.l157)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l157 + 16), t703);
                }
                goto gm_lb72;
            }
gm_lb81:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 112, 13);
        }
gm_lb72:;
        {
            memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l157), 112);
        }
        return 3;
    }
gm_lb68:;
    {
        uint8_t t704 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t705 = (uint8_t)(t704 == ((uint8_t)19ULL));
        if (!t705) {
            goto gm_lb82;
        }
        {
            {
                uint8_t t706 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t707 = (uint8_t)(t706 == ((uint8_t)0ULL));
                if (!t707) {
                    goto gm_lb84;
                }
                unsigned __int128 t708 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l43 = t708;
                {
                    {
                        void * t709 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t710 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t710)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t710, gm_srcicq0s9qknrke, 133, 24);
                        uint8_t t711 = GM_LD(uint8_t, ((((uint8_t *)t709) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t712 = (uint8_t)(t711 == ((uint8_t)0ULL));
                        if (!t712) {
                            goto gm_lb86;
                        }
                        unsigned __int128 t713 = GM_LD(unsigned __int128, ((((uint8_t *)t709) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l44 = t713;
                        {
                            {
                                void * t714 = GM_LD(void *, ((uint8_t *)&F.l9));
                                uint64_t t715 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t715)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t715, gm_srcicq0s9qknrke, 134, 24);
                                uint8_t t716 = GM_LD(uint8_t, ((((uint8_t *)t714) + (uintptr_t)((uint64_t)2ULL) * 48) + 0));
                                uint8_t t717 = (uint8_t)(t716 == ((uint8_t)0ULL));
                                if (!t717) {
                                    goto gm_lb88;
                                }
                                unsigned __int128 t718 = GM_LD(unsigned __int128, ((((uint8_t *)t714) + (uintptr_t)((uint64_t)2ULL) * 48) + 16));
                                F.l45 = t718;
                                {
                                    void * t719 = F.l0;
                                    unsigned __int128 t720 = F.l43;
                                    gm_t88rcucg1b7uk t721 = F.l11;
                                    gm_f_big_of_1cq0qao((void *)&F.l46, (void *)NULL, cx, NULL, t719, t720, t721);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                }
                                {
                                    void * t722 = F.l0;
                                    unsigned __int128 t723 = F.l44;
                                    gm_t88rcucg1b7uk t724 = F.l11;
                                    gm_tbil905j7kv47 t725 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l46));
                                    gm_tbil905j7kv47 t726;
                                    gm_f_big_of_1cq0qao((void *)&t726, (void *)NULL, cx, NULL, t722, t723, t724);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    int32_t t727 = gm_f_cmp_i1knrgu(&t725, &t726);
                                    uint8_t t728 = (t727 < ((int32_t)0LL));
                                    if (t728) {
                                        void * t729 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t730 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t730)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t730, gm_srcicq0s9qknrke, 136, 53);
                                        gm_t6evimt84lndq t731 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t729) + (uintptr_t)((uint64_t)1ULL) * 48));
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t731);
                                        return 2;
                                    }
                                }
                                {
                                    void * t732 = F.l0;
                                    unsigned __int128 t733 = F.l45;
                                    gm_t88rcucg1b7uk t734 = F.l11;
                                    gm_tbil905j7kv47 t735 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l46));
                                    gm_tbil905j7kv47 t736;
                                    gm_f_big_of_1cq0qao((void *)&t736, (void *)NULL, cx, NULL, t732, t733, t734);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    int32_t t737 = gm_f_cmp_i1knrgu(&t735, &t736);
                                    uint8_t t738 = (t737 > ((int32_t)0LL));
                                    if (t738) {
                                        void * t739 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t740 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t740)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t740, gm_srcicq0s9qknrke, 137, 53);
                                        gm_t6evimt84lndq t741 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t739) + (uintptr_t)((uint64_t)2ULL) * 48));
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t741);
                                        return 2;
                                    }
                                }
                                {
                                    gm_t6evimt84lndq t742 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                    memset(&F.l166, 0, sizeof F.l166);
                                    ((uint8_t *)&F.l166)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l166 + 16), t742);
                                }
                                goto gm_lb87;
                            }
gm_lb88:;
                            {
                                void * t743 = F.l0;
                                gm_tl874t2atnlh3 t744 = F.l5;
                                gm_b16_8 t745;
                                GM_ST(void *, (uint8_t *)&t745, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t745 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t746;
                                gm_f_unsupported_2seq49l((void *)&t746, t743, GM_CONV(gm_cseahvg8v7p0vs, t744), t745);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t746);
                                return 2;
                            }
                            F.l166 = GM_ZERO(gm_ttk92ufj2f6eh);
                        }
gm_lb87:;
                        memmove(((uint8_t *)&F.l165), ((uint8_t *)&F.l166), 112);
                        goto gm_lb85;
                    }
gm_lb86:;
                    {
                        void * t747 = F.l0;
                        gm_tl874t2atnlh3 t748 = F.l5;
                        gm_b16_8 t749;
                        GM_ST(void *, (uint8_t *)&t749, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t749 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t750;
                        gm_f_unsupported_2seq49l((void *)&t750, t747, GM_CONV(gm_cseahvg8v7p0vs, t748), t749);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t750);
                        return 2;
                    }
                    F.l165 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb85:;
                memmove(((uint8_t *)&F.l164), ((uint8_t *)&F.l165), 112);
                goto gm_lb83;
            }
gm_lb84:;
            {
                void * t751 = F.l0;
                gm_tl874t2atnlh3 t752 = F.l5;
                gm_b16_8 t753;
                GM_ST(void *, (uint8_t *)&t753, (void *)(gm_seg4idqqmijmd));
                GM_ST(uintptr_t, (uint8_t *)&t753 + 8, (uintptr_t)(33));
                gm_t39uai1ajk3qv t754;
                gm_f_unsupported_2seq49l((void *)&t754, t751, GM_CONV(gm_cseahvg8v7p0vs, t752), t753);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t754);
                return 2;
            }
            F.l164 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb83:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l164), 112);
        return 3;
    }
gm_lb82:;
    {
        uint8_t t755 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t756 = (uint8_t)(t755 == ((uint8_t)20ULL));
        if (!t756) {
            goto gm_lb89;
        }
        {
            {
                uint8_t t757 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t758 = (uint8_t)(t757 == ((uint8_t)0ULL));
                if (!t758) {
                    goto gm_lb91;
                }
                unsigned __int128 t759 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l47 = t759;
                {
                    void * t760 = F.l0;
                    unsigned __int128 t761 = F.l47;
                    gm_t88rcucg1b7uk t762 = F.l11;
                    gm_f_big_of_1cq0qao((void *)&F.l48, (void *)NULL, cx, NULL, t760, t761, t762);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    void * t763 = F.l0;
                    void * t764 = F.l3;
                    gm_t88rcucg1b7uk t765 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t764));
                    gm_f_int_range_hue3vms((void *)&F.l49, (void *)NULL, cx, NULL, t763, t765);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    gm_tbil905j7kv47 t766 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l48));
                    gm_f_abs_v7cf214((void *)&F.l50, (void *)NULL, cx, NULL, &t766);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    int32_t t767 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l50)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l49) + 48)));
                    uint8_t t768 = (t767 > ((int32_t)0LL));
                    if (t768) {
                        void * t769 = F.l0;
                        gm_tl874t2atnlh3 t770 = F.l5;
                        gm_b16_8 t771;
                        GM_ST(void *, (uint8_t *)&t771, (void *)(gm_sjn4krvshoajd));
                        GM_ST(uintptr_t, (uint8_t *)&t771 + 8, (uintptr_t)(25));
                        gm_t39uai1ajk3qv t772;
                        gm_f_trap_jftbss6((void *)&t772, (void *)NULL, cx, NULL, t769, t770, t771);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t772);
                        return 2;
                    }
                }
                {
                    void * t773 = F.l0;
                    unsigned __int128 t774 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l50)));
                    void * t775 = F.l3;
                    gm_t88rcucg1b7uk t776 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t775));
                    unsigned __int128 t777 = gm_f_wrap_bt8r149(t773, t774, GM_CONV(gm_csguankko4lmhd, t776));
                    gm_t6evimt84lndq t778;
                    GM_ST(uint8_t, (uint8_t *)&t778 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t778 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t778 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t778 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t778 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t778 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t778 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t778 + 16), t777);
                    memset(&F.l167, 0, sizeof F.l167);
                    ((uint8_t *)&F.l167)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l167 + 16), t778);
                }
                goto gm_lb90;
            }
gm_lb91:;
            {
                uint8_t t779 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t780 = (uint8_t)(t779 == ((uint8_t)1ULL));
                if (!t780) {
                    goto gm_lb92;
                }
                double t781 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l51 = t781;
                double t782 = F.l51;
                uint8_t t783 = (t782 < ((double)0e0));
                if (t783) {
                    F.l169 = ((uint8_t)1);
                } else {
                    double t784 = F.l51;
                    uint8_t t785 = ((t784 == ((double)0e0)));
                    if (t785) {
                        double t786 = F.l51;
                        uint64_t t787;
                        memset(&t787, 0, sizeof t787); memcpy(&t787, ((uint8_t *)&t786), sizeof t787 < 8 ? sizeof t787 : 8);
                        unsigned __int128 n788 = (unsigned __int128)((uint64_t)63ULL);
                        if (n788 >= 64) gm_trap_shift((uint64_t)n788, "u64", gm_srcicq0s9qknrke, 148, 61);
                        uint64_t t789 = (uint64_t)(t787 >> (int)n788);
                        uint8_t t790 = ((t789 == ((uint64_t)1ULL)));
                        F.l170 = t790;
                    } else {
                        F.l170 = ((uint8_t)0);
                    }
                    uint8_t t791 = F.l170;
                    F.l169 = t791;
                }
                uint8_t t792 = F.l169;
                if (t792) {
                    double t793 = F.l51;
                    double t794 = -t793;
                    F.l168 = t794;
                } else {
                    double t795 = F.l51;
                    F.l168 = t795;
                }
                {
                    double t796 = F.l168;
                    gm_t6evimt84lndq t797;
                    memset(&t797, 0, sizeof t797);
                    GM_ST(uint8_t, ((uint8_t *)&t797 + 0), ((uint8_t)1ULL));
                    GM_ST(double, ((uint8_t *)&t797 + 16), t796);
                    memset(&F.l167, 0, sizeof F.l167);
                    ((uint8_t *)&F.l167)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l167 + 16), t797);
                }
                goto gm_lb90;
            }
gm_lb92:;
            {
                {
                    void * t798 = F.l0;
                    gm_tl874t2atnlh3 t799 = F.l5;
                    gm_b16_8 t800;
                    GM_ST(void *, (uint8_t *)&t800, (void *)(gm_sv7lsha1e0i8r));
                    GM_ST(uintptr_t, (uint8_t *)&t800 + 8, (uintptr_t)(12));
                    gm_t39uai1ajk3qv t801;
                    gm_f_unsupported_2seq49l((void *)&t801, t798, GM_CONV(gm_cseahvg8v7p0vs, t799), t800);
                    GM_ST(uint8_t, (uint8_t *)&F.l167 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l167 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l167 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l167 + 8, 0);
                    ((uint8_t *)&F.l167)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l167 + 16), t801);
                }
                goto gm_lb90;
            }
gm_lb93:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 140, 17);
        }
gm_lb90:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l167), 112);
        return 3;
    }
gm_lb89:;
    {
        uint8_t t802 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t803 = (uint8_t)(t802 == ((uint8_t)21ULL));
        if (!t803) {
            goto gm_lb94;
        }
        {
            {
                uint8_t t804 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t805 = (uint8_t)(t804 == ((uint8_t)0ULL));
                if (!t805) {
                    goto gm_lb96;
                }
                unsigned __int128 t806 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l52 = t806;
                {
                    {
                        void * t807 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t808 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t808)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t808, gm_srcicq0s9qknrke, 153, 23);
                        uint8_t t809 = GM_LD(uint8_t, ((((uint8_t *)t807) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t810 = (uint8_t)(t809 == ((uint8_t)0ULL));
                        if (!t810) {
                            goto gm_lb98;
                        }
                        unsigned __int128 t811 = GM_LD(unsigned __int128, ((((uint8_t *)t807) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l53 = t811;
                        {
                            void * t812 = F.l0;
                            unsigned __int128 t813 = F.l52;
                            gm_t88rcucg1b7uk t814 = F.l11;
                            gm_tbil905j7kv47 t815;
                            gm_f_big_of_1cq0qao((void *)&t815, (void *)NULL, cx, NULL, t812, t813, t814);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t816 = F.l0;
                            unsigned __int128 t817 = F.l53;
                            void * t818 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t819 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t819)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t819, gm_srcicq0s9qknrke, 154, 50);
                            gm_t88rcucg1b7uk t820 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t818) + (uintptr_t)((uint64_t)1ULL) * 88));
                            gm_tbil905j7kv47 t821;
                            gm_f_big_of_1cq0qao((void *)&t821, (void *)NULL, cx, NULL, t816, t817, t820);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_tbil905j7kv47 t822;
                            gm_f_sub_pktm5cr((void *)&t822, (void *)NULL, cx, NULL, &t815, &t821);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_f_abs_v7cf214((void *)&F.l54, (void *)NULL, cx, NULL, &t822);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            void * t823 = F.l0;
                            unsigned __int128 t824 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l54)));
                            void * t825 = F.l3;
                            gm_t88rcucg1b7uk t826 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t825));
                            unsigned __int128 t827 = gm_f_wrap_bt8r149(t823, t824, GM_CONV(gm_csguankko4lmhd, t826));
                            gm_t6evimt84lndq t828;
                            GM_ST(uint8_t, (uint8_t *)&t828 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t828 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t828 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t828 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t828 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t828 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t828 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t828 + 16), t827);
                            memset(&F.l172, 0, sizeof F.l172);
                            ((uint8_t *)&F.l172)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l172 + 16), t828);
                        }
                        goto gm_lb97;
                    }
gm_lb98:;
                    {
                        void * t829 = F.l0;
                        gm_tl874t2atnlh3 t830 = F.l5;
                        gm_b16_8 t831;
                        GM_ST(void *, (uint8_t *)&t831, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t831 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t832;
                        gm_f_unsupported_2seq49l((void *)&t832, t829, GM_CONV(gm_cseahvg8v7p0vs, t830), t831);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t832);
                        return 2;
                    }
                    F.l172 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb97:;
                memmove(((uint8_t *)&F.l171), ((uint8_t *)&F.l172), 112);
                goto gm_lb95;
            }
gm_lb96:;
            {
                void * t833 = F.l0;
                gm_tl874t2atnlh3 t834 = F.l5;
                gm_b16_8 t835;
                GM_ST(void *, (uint8_t *)&t835, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t835 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t836;
                gm_f_unsupported_2seq49l((void *)&t836, t833, GM_CONV(gm_cseahvg8v7p0vs, t834), t835);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t836);
                return 2;
            }
            F.l171 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb95:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l171), 112);
        return 3;
    }
gm_lb94:;
    {
        uint8_t t837 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t838 = (uint8_t)(t837 == ((uint8_t)22ULL));
        if (!t838) {
            goto gm_lb99;
        }
        gm_t9qkh0rsooc8d t839 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l1) + 4));
        F.l55 = t839;
        {
            {
                uint8_t t840 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t841 = (uint8_t)(t840 == ((uint8_t)0ULL));
                if (!t841) {
                    goto gm_lb101;
                }
                unsigned __int128 t842 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l56 = t842;
                {
                    {
                        void * t843 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t844 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t844)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t844, gm_srcicq0s9qknrke, 159, 23);
                        uint8_t t845 = GM_LD(uint8_t, ((((uint8_t *)t843) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t846 = (uint8_t)(t845 == ((uint8_t)0ULL));
                        if (!t846) {
                            goto gm_lb103;
                        }
                        unsigned __int128 t847 = GM_LD(unsigned __int128, ((((uint8_t *)t843) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l57 = t847;
                        {
                            void * t848 = F.l0;
                            unsigned __int128 t849 = F.l56;
                            gm_t88rcucg1b7uk t850 = F.l11;
                            gm_tbil905j7kv47 t851;
                            gm_f_big_of_1cq0qao((void *)&t851, (void *)NULL, cx, NULL, t848, t849, t850);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            unsigned __int128 t852 = F.l57;
                            uint32_t t853 = (uint32_t)t852;
                            gm_f_pow_mhlb5fr((void *)&F.l58, (void *)NULL, cx, NULL, &t851, t853);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        gm_t88rcucg1b7uk t854 = F.l11;
                        F.l59 = t854;
                        {
                            void * t855 = F.l0;
                            gm_t88rcucg1b7uk t856 = F.l59;
                            gm_f_int_range_hue3vms((void *)&F.l60, (void *)NULL, cx, NULL, t855, t856);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t857 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l58)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l60)));
                            uint8_t t858 = (t857 >= ((int32_t)0LL));
                            if (t858) {
                                int32_t t859 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l58)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l60) + 48)));
                                uint8_t t860 = (t859 <= ((int32_t)0LL));
                                F.l175 = t860;
                            } else {
                                F.l175 = ((uint8_t)0);
                            }
                        }
                        uint8_t t861 = F.l175;
                        F.l61 = t861;
                        {
                            {
                                uint8_t t862 = GM_LD(uint8_t, (((uint8_t *)&F.l55) + 0));
                                uint8_t t863 = (uint8_t)(t862 == ((uint8_t)3ULL));
                                if (!t863) {
                                    goto gm_lb105;
                                }
                                uint8_t t864 = F.l61;
                                if (t864) {
                                    void * t865 = F.l0;
                                    unsigned __int128 t866 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l58)));
                                    gm_t88rcucg1b7uk t867 = F.l59;
                                    unsigned __int128 t868 = gm_f_wrap_bt8r149(t865, t866, GM_CONV(gm_csguankko4lmhd, t867));
                                    gm_t6evimt84lndq t869;
                                    GM_ST(uint8_t, (uint8_t *)&t869 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t869 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t869 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t869 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t869 + 32, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t869 + 40, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t869 + 0), ((uint8_t)0ULL));
                                    GM_ST(unsigned __int128, ((uint8_t *)&t869 + 16), t868);
                                    void * t870 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t869, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_khp5ombcao0)));
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    gm_t6evimt84lndq t871;
                                    memset(&t871, 0, sizeof t871);
                                    GM_ST(uint8_t, ((uint8_t *)&t871 + 0), ((uint8_t)7ULL));
                                    GM_ST(void *, ((uint8_t *)&t871 + 16), t870);
                                    memset(&F.l176, 0, sizeof F.l176);
                                    ((uint8_t *)&F.l176)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l176 + 16), t871);
                                } else {
                                    gm_t6evimt84lndq t872;
                                    memset(&t872, 0, sizeof t872);
                                    GM_ST(uint8_t, ((uint8_t *)&t872 + 0), ((uint8_t)6ULL));
                                    memset(&F.l176, 0, sizeof F.l176);
                                    ((uint8_t *)&F.l176)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l176 + 16), t872);
                                }
                                memmove(gm_out, ((uint8_t *)&F.l176), 112);
                                return 2;
                            }
gm_lb105:;
                            {
                                uint8_t t873 = GM_LD(uint8_t, (((uint8_t *)&F.l55) + 0));
                                uint8_t t874 = (uint8_t)(t873 == ((uint8_t)0ULL));
                                if (!t874) {
                                    goto gm_lb106;
                                }
                                uint8_t t875 = F.l61;
                                uint8_t t876 = (uint8_t)!t875;
                                if (t876) {
                                    {
                                        void * t877 = F.l0;
                                        unsigned __int128 t878 = F.l56;
                                        gm_t88rcucg1b7uk t879 = F.l11;
                                        gm_tbil905j7kv47 t880;
                                        gm_f_big_of_1cq0qao((void *)&t880, (void *)NULL, cx, NULL, t877, t878, t879);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        gm_b16_8 t881 = gm_f_to_decimal_8bshn5b((void *)NULL, cx, NULL, &t880);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        F.l62 = t881;
                                    }
                                    {
                                        void * t882 = F.l0;
                                        gm_tl874t2atnlh3 t883 = F.l5;
                                        gm_b16_8 t884 = F.l62;
                                        unsigned __int128 t885 = F.l57;
                                        gm_tou0girmhri5g t886;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t886 + 0), t884);
                                        GM_ST(unsigned __int128, ((uint8_t *)&t886 + 16), t885);
                                        gm_b16_8 t887 = gm_f_format_0sujqbp((void *)NULL, cx, NULL, &t886);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        gm_b16_8 t888 = GM_LD(gm_b16_8, ((uint8_t *)&t887));
                                        gm_t39uai1ajk3qv t889;
                                        gm_f_trap_jftbss6((void *)&t889, (void *)NULL, cx, NULL, t882, t883, t888);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t889);
                                        return 2;
                                    }
                                }
                                goto gm_lb104;
                            }
gm_lb106:;
                            {
                                goto gm_lb104;
                            }
gm_lb107:;
                            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 164, 13);
                        }
gm_lb104:;
                        {
                            void * t890 = F.l0;
                            gm_t9qkh0rsooc8d t891 = F.l55;
                            gm_t88rcucg1b7uk t892 = F.l59;
                            gm_b16_8 t893;
                            GM_ST(void *, (uint8_t *)&t893, (void *)(gm_svpofgjtij7vj));
                            GM_ST(uintptr_t, (uint8_t *)&t893 + 8, (uintptr_t)(3));
                            gm_tl874t2atnlh3 t894 = F.l5;
                            gm_tbil905j7kv47 t895 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l58));
                            gm_f_fit_8hvi4bv((void *)&F.l177, (void *)NULL, cx, NULL, t890, &t895, t891, t892, t893, t894);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t896 = (uint8_t)!((((uint8_t *)&F.l177))[0] != 0);
                        if (t896) {
                        } else {
                            gm_t39uai1ajk3qv t897 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l177) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t897);
                            return 2;
                        }
                        {
                            unsigned __int128 t898 = GM_LD(unsigned __int128, (((uint8_t *)&F.l177) + 16));
                            gm_t6evimt84lndq t899;
                            GM_ST(uint8_t, (uint8_t *)&t899 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t899 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t899 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t899 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t899 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t899 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t899 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t899 + 16), t898);
                            memset(&F.l174, 0, sizeof F.l174);
                            ((uint8_t *)&F.l174)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l174 + 16), t899);
                        }
                        goto gm_lb102;
                    }
gm_lb103:;
                    {
                        void * t900 = F.l0;
                        gm_tl874t2atnlh3 t901 = F.l5;
                        gm_b16_8 t902;
                        GM_ST(void *, (uint8_t *)&t902, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t902 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t903;
                        gm_f_unsupported_2seq49l((void *)&t903, t900, GM_CONV(gm_cseahvg8v7p0vs, t901), t902);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t903);
                        return 2;
                    }
                    F.l174 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb102:;
                memmove(((uint8_t *)&F.l173), ((uint8_t *)&F.l174), 112);
                goto gm_lb100;
            }
gm_lb101:;
            {
                void * t904 = F.l0;
                gm_tl874t2atnlh3 t905 = F.l5;
                gm_b16_8 t906;
                GM_ST(void *, (uint8_t *)&t906, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t906 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t907;
                gm_f_unsupported_2seq49l((void *)&t907, t904, GM_CONV(gm_cseahvg8v7p0vs, t905), t906);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t907);
                return 2;
            }
            F.l173 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb100:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l173), 112);
        return 3;
    }
gm_lb99:;
    {
        uint8_t t908 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t909 = (uint8_t)(t908 == ((uint8_t)23ULL));
        if (!t909) {
            goto gm_lb108;
        }
        {
            {
                uint8_t t910 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t911 = (uint8_t)(t910 == ((uint8_t)1ULL));
                if (!t911) {
                    goto gm_lb110;
                }
                double t912 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l63 = t912;
                {
                    double t913 = F.l63;
                    double t914 = F.l63;
                    uint8_t t915 = (!(t913 == t914));
                    gm_t6evimt84lndq t916;
                    memset(&t916, 0, sizeof t916);
                    GM_ST(uint8_t, ((uint8_t *)&t916 + 0), ((uint8_t)2ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t916 + 16), t915);
                    memset(&F.l178, 0, sizeof F.l178);
                    ((uint8_t *)&F.l178)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l178 + 16), t916);
                }
                goto gm_lb109;
            }
gm_lb110:;
            {
                void * t917 = F.l0;
                gm_tl874t2atnlh3 t918 = F.l5;
                gm_b16_8 t919;
                GM_ST(void *, (uint8_t *)&t919, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t919 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t920;
                gm_f_unsupported_2seq49l((void *)&t920, t917, GM_CONV(gm_cseahvg8v7p0vs, t918), t919);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t920);
                return 2;
            }
            F.l178 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb109:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l178), 112);
        return 3;
    }
gm_lb108:;
    {
        uint8_t t921 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t922 = (uint8_t)(t921 == ((uint8_t)24ULL));
        if (!t922) {
            goto gm_lb111;
        }
        {
            {
                uint8_t t923 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t924 = (uint8_t)(t923 == ((uint8_t)1ULL));
                if (!t924) {
                    goto gm_lb113;
                }
                double t925 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l64 = t925;
                double t926 = F.l64;
                double t927 = F.l64;
                uint8_t t928 = ((t926 == t927));
                if (t928) {
                    double t929 = F.l64;
                    double t930 = F.l64;
                    double t931 = (t929 - t930);
                    uint8_t t932 = (!(t931 == ((double)0e0)));
                    F.l180 = t932;
                } else {
                    F.l180 = ((uint8_t)0);
                }
                {
                    uint8_t t933 = F.l180;
                    gm_t6evimt84lndq t934;
                    memset(&t934, 0, sizeof t934);
                    GM_ST(uint8_t, ((uint8_t *)&t934 + 0), ((uint8_t)2ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t934 + 16), t933);
                    memset(&F.l179, 0, sizeof F.l179);
                    ((uint8_t *)&F.l179)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l179 + 16), t934);
                }
                goto gm_lb112;
            }
gm_lb113:;
            {
                void * t935 = F.l0;
                gm_tl874t2atnlh3 t936 = F.l5;
                gm_b16_8 t937;
                GM_ST(void *, (uint8_t *)&t937, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t937 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t938;
                gm_f_unsupported_2seq49l((void *)&t938, t935, GM_CONV(gm_cseahvg8v7p0vs, t936), t937);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t938);
                return 2;
            }
            F.l179 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb112:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l179), 112);
        return 3;
    }
gm_lb111:;
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_1473(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        uint8_t t1474 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t1475 = (uint8_t)(t1474 == ((uint8_t)66ULL));
        if (!t1475) {
            goto gm_lb216;
        }
        {
            {
                void * t1476 = GM_LD(void *, ((uint8_t *)&F.l9));
                uint64_t t1477 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1477)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1477, gm_srcicq0s9qknrke, 301, 26);
                uint8_t t1478 = GM_LD(uint8_t, ((((uint8_t *)t1476) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                uint8_t t1479 = (uint8_t)(t1478 == ((uint8_t)0ULL));
                if (!t1479) {
                    goto gm_lb218;
                }
                unsigned __int128 t1480 = GM_LD(unsigned __int128, ((((uint8_t *)t1476) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                F.l118 = t1480;
                unsigned __int128 t1481 = F.l118;
                uint64_t t1482 = (uint64_t)t1481;
                uint64_t t1483 = (uint64_t)(((uint64_t)14695981039346656037ULL) ^ t1482);
                F.l119 = t1483;
                {
                    void * t1484 = F.l0;
                    gm_t88rcucg1b7uk t1485 = F.l11;
                    void * t1486 = (void *)((uint8_t *)&F.l119);
                    gm_tl874t2atnlh3 t1487 = F.l5;
                    gm_t6evimt84lndq t1488 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                    gm_f_hash_value_j2e3sqh_sso7d0d((void *)&F.l200, (void *)NULL, cx, NULL, t1484, &t1488, t1485, t1486, t1487);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                uint8_t t1489 = (uint8_t)!((((uint8_t *)&F.l200))[0] != 0);
                if (t1489) {
                } else {
                    gm_t39uai1ajk3qv t1490 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l200) + 16));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1490);
                    return 2;
                }
                {
                    uint64_t t1491 = F.l119;
                    unsigned __int128 t1492 = (unsigned __int128)t1491;
                    gm_t6evimt84lndq t1493;
                    GM_ST(uint8_t, (uint8_t *)&t1493 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t1493 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1493 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t1493 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t1493 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t1493 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t1493 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t1493 + 16), t1492);
                    memset(&F.l199, 0, sizeof F.l199);
                    ((uint8_t *)&F.l199)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l199 + 16), t1493);
                }
                goto gm_lb217;
            }
gm_lb218:;
            {
                void * t1494 = F.l0;
                gm_tl874t2atnlh3 t1495 = F.l5;
                gm_b16_8 t1496;
                GM_ST(void *, (uint8_t *)&t1496, (void *)(gm_srffcdgl461h6));
                GM_ST(uintptr_t, (uint8_t *)&t1496 + 8, (uintptr_t)(14));
                gm_t39uai1ajk3qv t1497;
                gm_f_unsupported_2seq49l((void *)&t1497, t1494, GM_CONV(gm_cseahvg8v7p0vs, t1495), t1496);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1497);
                return 2;
            }
            F.l199 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb217:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l199), 112);
        return 3;
    }
gm_lb216:;
    {
        {
            {
                uint8_t t1498 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t1499 = (uint8_t)(t1498 == ((uint8_t)76ULL));
                if (!t1499) {
                    goto gm_lb221;
                }
                uint8_t t1500 = GM_LD(uint8_t, ((((uint8_t *)&F.l1) + 4) + 0));
                uint8_t t1501 = (uint8_t)(t1500 == ((uint8_t)56ULL));
                if (!t1501) {
                    goto gm_lb221;
                }
                goto gm_lb220;
            }
gm_lb221:;
            {
                uint8_t t1502 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t1503 = (uint8_t)(t1502 == ((uint8_t)76ULL));
                if (!t1503) {
                    goto gm_lb222;
                }
                uint8_t t1504 = GM_LD(uint8_t, ((((uint8_t *)&F.l1) + 4) + 0));
                uint8_t t1505 = (uint8_t)(t1504 == ((uint8_t)57ULL));
                if (!t1505) {
                    goto gm_lb222;
                }
                goto gm_lb220;
            }
gm_lb222:;
            goto gm_lb219;
        }
gm_lb220:;
        {
            void * t1506 = F.l0;
            unsigned __int128 t1507;
            __int128 t1508 = ((__int128)(((unsigned __int128)18446744073709551615ULL << 64) | 18446744073709551615ULL));
            memset(&t1507, 0, sizeof t1507); memcpy(&t1507, ((uint8_t *)&t1508), sizeof t1507 < 16 ? sizeof t1507 : 16);
            void * t1509 = F.l3;
            gm_t88rcucg1b7uk t1510 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1509));
            unsigned __int128 t1511 = gm_f_wrap_bt8r149(t1506, t1507, GM_CONV(gm_csguankko4lmhd, t1510));
            gm_t6evimt84lndq t1512;
            GM_ST(uint8_t, (uint8_t *)&t1512 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t1512 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t1512 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t1512 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t1512 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&t1512 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&t1512 + 0), ((uint8_t)0ULL));
            GM_ST(unsigned __int128, ((uint8_t *)&t1512 + 16), t1511);
            memset(&F.l127, 0, sizeof F.l127);
            ((uint8_t *)&F.l127)[0] = 0;
            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l127 + 16), t1512);
        }
        return 3;
    }
gm_lb219:;
    {
        gm_t15hmfia7l7vj t1513 = F.l1;
        F.l120 = t1513;
        {
            void * t1514 = F.l0;
            gm_tl874t2atnlh3 t1515 = F.l5;
            gm_t15hmfia7l7vj t1516 = F.l120;
            gm_t9qn66h8f0ski t1517;
            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t1517 + 0), t1516);
            gm_b16_8 t1518 = gm_f_format_o6d0gj1_sso7d0d((void *)NULL, cx, NULL, t1517);
            if (gm_unw.kind) {
                return 1;
            }
            gm_b16_8 t1519 = GM_LD(gm_b16_8, ((uint8_t *)&t1518));
            gm_t39uai1ajk3qv t1520;
            gm_f_unsupported_2seq49l((void *)&t1520, t1514, GM_CONV(gm_cseahvg8v7p0vs, t1515), t1519);
            GM_ST(uint8_t, (uint8_t *)&F.l127 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.l127 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.l127 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&F.l127 + 8, 0);
            ((uint8_t *)&F.l127)[0] = 1;
            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l127 + 16), t1520);
        }
        return 3;
    }
gm_lb223:;
    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 24, 5);
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_225(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    void * t226 = F.l0;
    void * t227 = GM_LD(void *, ((uint8_t *)t226));
    void * t228 = (void *)(((uint8_t *)t227) + 8);
    F.l4 = t228;
    void * t229 = F.l3;
    gm_tl874t2atnlh3 t230 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t229) + 72));
    F.l5 = t230;
    {
        {
            uint8_t t231 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t232 = (uint8_t)(t231 == ((uint8_t)67ULL));
            if (!t232) {
                goto gm_lb2;
            }
            {
                void * t233 = F.l0;
                gm_tl874t2atnlh3 t234 = F.l5;
                gm_b16_8 t235;
                GM_ST(void *, (uint8_t *)&t235, (void *)(gm_sd3b7a2bnmpef));
                GM_ST(uintptr_t, (uint8_t *)&t235 + 8, (uintptr_t)(24));
                gm_t39uai1ajk3qv t236;
                gm_f_trap_jftbss6_sso7d0d((void *)&t236, (void *)NULL, cx, NULL, t233, t234, t235);
                if (gm_unw.kind) {
                    return 1;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t236);
                return 2;
            }
        }
gm_lb2:;
        {
            uint8_t t237 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t238 = (uint8_t)(t237 == ((uint8_t)65ULL));
            if (!t238) {
                goto gm_lb3;
            }
            {
                {
                    {
                        void * t239 = F.l0;
                        void * t240 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t241 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t241)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t241, gm_srcicq0s9qknrke, 13, 38);
                        void * t242 = (void *)(((uint8_t *)t240) + (uintptr_t)((uint64_t)0ULL) * 88);
                        gm_f_eval_2vbtp1v_sso7d0d((void *)&F.l121, (void *)NULL, cx, NULL, t239, t242);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t243 = (uint8_t)!((((uint8_t *)&F.l121))[0] != 0);
                    if (t243) {
                    } else {
                        gm_t39uai1ajk3qv t244 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l121) + 16));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t244);
                        return 2;
                    }
                    {
                        memmove(((uint8_t *)&F.l122), (((uint8_t *)&F.l121) + 16), 48);
                    }
                    uint8_t t245 = GM_LD(uint8_t, (((uint8_t *)&F.l122) + 0));
                    uint8_t t246 = (uint8_t)(t245 == ((uint8_t)2ULL));
                    if (!t246) {
                        goto gm_lb5;
                    }
                    uint8_t t247 = GM_LD(uint8_t, (((uint8_t *)&F.l122) + 16));
                    F.l6 = t247;
                    {
                        void * t248 = F.l0;
                        void * t249 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t250)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t250, gm_srcicq0s9qknrke, 14, 32);
                        void * t251 = (void *)(((uint8_t *)t249) + (uintptr_t)((uint64_t)1ULL) * 88);
                        gm_f_eval_2vbtp1v_sso7d0d((void *)&F.l123, (void *)NULL, cx, NULL, t248, t251);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t252 = (uint8_t)!((((uint8_t *)&F.l123))[0] != 0);
                    if (t252) {
                    } else {
                        gm_t39uai1ajk3qv t253 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l123) + 16));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t253);
                        return 2;
                    }
                    {
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)&F.l123) + 16), 48);
                    }
                    uint8_t t254 = F.l6;
                    if (t254) {
                        gm_t6evimt84lndq t255;
                        gm_f_unit_value_evae6mr_sso7d0d((void *)&t255, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t255);
                        return 2;
                    }
                    {
                        void * t256 = F.l0;
                        gm_t6evimt84lndq t257 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l7));
                        gm_f_string_of_plna4gu_sso7d0d((void *)&F.l124, (void *)NULL, cx, NULL, t256, &t257);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t258 = (uint8_t)((((uint8_t *)&F.l124))[16] != 0);
                    if (t258) {
                        gm_b16_8 t259 = GM_LD(gm_b16_8, ((uint8_t *)&F.l124));
                        F.l8 = t259;
                    } else {
                        void * t260 = F.l0;
                        gm_tl874t2atnlh3 t261 = F.l5;
                        gm_b16_8 t262;
                        GM_ST(void *, (uint8_t *)&t262, (void *)(gm_smqhtg33814q9));
                        GM_ST(uintptr_t, (uint8_t *)&t262 + 8, (uintptr_t)(22));
                        gm_t39uai1ajk3qv t263;
                        gm_f_unsupported_2seq49l((void *)&t263, t260, GM_CONV(gm_cseahvg8v7p0vs, t261), t262);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t263);
                        return 2;
                    }
                    {
                        void * t264 = F.l0;
                        gm_tl874t2atnlh3 t265 = F.l5;
                        gm_b16_8 t266 = F.l8;
                        gm_b16_8 t267 = GM_LD(gm_b16_8, ((uint8_t *)&t266));
                        gm_b16_8 t268;
                        GM_ST(void *, (uint8_t *)&t268, (void *)(gm_spi8n2atkg603));
                        GM_ST(uintptr_t, (uint8_t *)&t268 + 8, (uintptr_t)(16));
                        uint8_t t269 = (gm_eq0iqiubfm7e(((uint8_t *)&t267), ((uint8_t *)&t268)));
                        if (t269) {
                            gm_b16_8 t270 = F.l8;
                            gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
                            F.l125 = t271;
                        } else {
                            gm_b16_8 t272 = F.l8;
                            gm_tnpifv20irnph t273;
                            GM_ST(gm_b16_8, ((uint8_t *)&t273 + 0), t272);
                            gm_b16_8 t274 = gm_f_format_u0vfg08_sso7d0d((void *)NULL, cx, NULL, t273);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_b16_8 t275 = GM_LD(gm_b16_8, ((uint8_t *)&t274));
                            F.l125 = t275;
                        }
                        gm_b16_8 t276 = F.l125;
                        gm_t39uai1ajk3qv t277;
                        gm_f_trap_jftbss6_sso7d0d((void *)&t277, (void *)NULL, cx, NULL, t264, t265, t276);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t277);
                        return 2;
                    }
                }
gm_lb5:;
                {
                    void * t278 = F.l0;
                    gm_tl874t2atnlh3 t279 = F.l5;
                    gm_b16_8 t280;
                    GM_ST(void *, (uint8_t *)&t280, (void *)(gm_s2kubr08sqj72));
                    GM_ST(uintptr_t, (uint8_t *)&t280 + 8, (uintptr_t)(14));
                    gm_t39uai1ajk3qv t281;
                    gm_f_unsupported_2seq49l((void *)&t281, t278, GM_CONV(gm_cseahvg8v7p0vs, t279), t280);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t281);
                    return 2;
                }
            }
gm_lb4:;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 10, 5);
    }
gm_lb1:;
    void * t282 = F.l0;
    gm_b16_8 t283 = F.l2;
    gm_f_args_6f16vj1_sso7d0d((void *)&F.l126, (void *)NULL, cx, NULL, t282, t283);
    if (gm_unw.kind) {
        return 1;
    }
    uint8_t t284 = (uint8_t)!((((uint8_t *)&F.l126))[0] != 0);
    if (t284) {
    } else {
        gm_t39uai1ajk3qv t285 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l126) + 16));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t285);
        return 2;
    }
    gm_b16_8 t286 = GM_LD(gm_b16_8, (((uint8_t *)&F.l126) + 16));
    F.l9 = t286;
    uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
    uint8_t t288 = (t287 > ((uint64_t)0ULL));
    if (t288) {
        void * t289 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        memmove(((uint8_t *)&F.l10), (((uint8_t *)t289) + (uintptr_t)((uint64_t)0ULL) * 48), 48);
    } else {
        memset(&F.l10, 0, sizeof F.l10);
        GM_ST(uint8_t, ((uint8_t *)&F.l10 + 0), ((uint8_t)6ULL));
    }
    uint64_t t291 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t292 = (t291 > ((uint64_t)0ULL));
    if (t292) {
        void * t293 = GM_LD(void *, ((uint8_t *)&F.l2));
        uint64_t t294 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        gm_t88rcucg1b7uk t295 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t293) + (uintptr_t)((uint64_t)0ULL) * 88));
        F.l11 = t295;
    } else {
        void * t296 = F.l3;
        gm_t88rcucg1b7uk t297 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t296));
        F.l11 = t297;
    }
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_298(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        uint8_t t299 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t300 = (uint8_t)(t299 == ((uint8_t)0ULL));
        if (!t300) {
            goto gm_lb8;
        }
        {
            {
                uint8_t t301 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t302 = (uint8_t)(t301 == ((uint8_t)0ULL));
                if (!t302) {
                    goto gm_lb10;
                }
                unsigned __int128 t303 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l12 = t303;
                {
                    void * t304 = F.l4;
                    void * t305 = F.l3;
                    gm_t88rcucg1b7uk t306 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t305));
                    gm_f_kind_jcnt4hm((void *)&F.l130, t304, GM_CONV(gm_csguankko4lmhd, t306));
                }
                {
                    {
                        uint8_t t307 = GM_LD(uint8_t, (((uint8_t *)&F.l130) + 0));
                        uint8_t t308 = (uint8_t)(t307 == ((uint8_t)3ULL));
                        if (!t308) {
                            goto gm_lb12;
                        }
                        {
                            void * t309 = F.l0;
                            void * t310 = F.l0;
                            void * t311 = F.l0;
                            unsigned __int128 t312 = F.l12;
                            gm_t88rcucg1b7uk t313 = F.l11;
                            gm_tbil905j7kv47 t314;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t314, (void *)NULL, cx, NULL, t311, t312, t313);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            double t315 = gm_f_big_float_jmiufgl_sso7d0d((void *)NULL, cx, NULL, t310, &t314);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t316 = F.l3;
                            gm_t88rcucg1b7uk t317 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t316));
                            gm_f_round_float_saju9fu((void *)&F.l131, t309, t315, GM_CONV(gm_csguankko4lmhd, t317));
                        }
                        uint8_t t318 = (uint8_t)!((((uint8_t *)&F.l131))[0] != 0);
                        if (t318) {
                        } else {
                            gm_t39uai1ajk3qv t319 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l131) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t319);
                            return 2;
                        }
                        {
                            double t320 = GM_LD(double, (((uint8_t *)&F.l131) + 16));
                            gm_t6evimt84lndq t321;
                            memset(&t321, 0, sizeof t321);
                            GM_ST(uint8_t, ((uint8_t *)&t321 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t321 + 16), t320);
                            memset(&F.l129, 0, sizeof F.l129);
                            ((uint8_t *)&F.l129)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l129 + 16), t321);
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    {
                        {
                            {
                                uint8_t t322 = GM_LD(uint8_t, (((uint8_t *)&F.l130) + 0));
                                uint8_t t323 = (uint8_t)(t322 == ((uint8_t)0ULL));
                                if (!t323) {
                                    goto gm_lb15;
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                            {
                                uint8_t t324 = GM_LD(uint8_t, (((uint8_t *)&F.l130) + 0));
                                uint8_t t325 = (uint8_t)(t324 == ((uint8_t)1ULL));
                                if (!t325) {
                                    goto gm_lb16;
                                }
                                goto gm_lb14;
                            }
gm_lb16:;
                            {
                                uint8_t t326 = GM_LD(uint8_t, (((uint8_t *)&F.l130) + 0));
                                uint8_t t327 = (uint8_t)(t326 == ((uint8_t)2ULL));
                                if (!t327) {
                                    goto gm_lb17;
                                }
                                goto gm_lb14;
                            }
gm_lb17:;
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            void * t328 = F.l0;
                            void * t329 = F.l0;
                            unsigned __int128 t330 = F.l12;
                            gm_t88rcucg1b7uk t331 = F.l11;
                            __int128 t332 = gm_f_int_value_6hmh8tj(t329, t330, GM_CONV(gm_csguankko4lmhd, t331));
                            unsigned __int128 t333;
                            memset(&t333, 0, sizeof t333); memcpy(&t333, ((uint8_t *)&t332), sizeof t333 < 16 ? sizeof t333 : 16);
                            void * t334 = F.l3;
                            gm_t88rcucg1b7uk t335 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t334));
                            unsigned __int128 t336 = gm_f_wrap_bt8r149(t328, t333, GM_CONV(gm_csguankko4lmhd, t335));
                            gm_t6evimt84lndq t337;
                            GM_ST(uint8_t, (uint8_t *)&t337 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t337 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t337 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t337 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t337 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t337 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t337 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t337 + 16), t336);
                            memset(&F.l129, 0, sizeof F.l129);
                            ((uint8_t *)&F.l129)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l129 + 16), t337);
                        }
                        goto gm_lb11;
                    }
gm_lb13:;
                    {
                        {
                            void * t338 = F.l0;
                            void * t339 = GM_LD(void *, ((uint8_t *)t338));
                            void * t340 = F.l3;
                            gm_t88rcucg1b7uk t341 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t340));
                            gm_f_bits_layout_u6kkccp_sso7d0d((void *)&F.l133, (void *)NULL, cx, NULL, t339, t341);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            {
                                uint8_t t342 = (uint8_t)((((uint8_t *)&F.l133))[24] != 0);
                                if (t342) {
                                    goto gm_lb20;
                                }
                                F.l132 = ((uint8_t)0);
                                goto gm_lb19;
                            }
gm_lb20:;
                            {
                                F.l132 = ((uint8_t)1);
                                goto gm_lb19;
                            }
gm_lb21:;
                            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 30, 24);
                        }
gm_lb19:;
                        uint8_t t343 = F.l132;
                        if (t343) {
                            {
                                {
                                    {
                                        void * t344 = F.l0;
                                        unsigned __int128 t345 = F.l12;
                                        void * t346 = F.l3;
                                        gm_t88rcucg1b7uk t347 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t346));
                                        gm_f_value_of_bits_03s554h_sso7d0d((void *)&F.l134, (void *)NULL, cx, NULL, t344, t345, t347);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                    }
                                    uint8_t t348 = (uint8_t)((((uint8_t *)&F.l134))[48] != 0);
                                    if (!t348) {
                                        goto gm_lb23;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l13), ((uint8_t *)&F.l134), 48);
                                    }
                                    {
                                        gm_t6evimt84lndq t349 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l13));
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t349);
                                        return 2;
                                    }
                                }
gm_lb23:;
                            }
gm_lb22:;
                        }
                        {
                            void * t350 = F.l0;
                            gm_tl874t2atnlh3 t351 = F.l5;
                            gm_b16_8 t352;
                            GM_ST(void *, (uint8_t *)&t352, (void *)(gm_smr3su985na96));
                            GM_ST(uintptr_t, (uint8_t *)&t352 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t353;
                            gm_f_unsupported_2seq49l((void *)&t353, t350, GM_CONV(gm_cseahvg8v7p0vs, t351), t352);
                            GM_ST(uint8_t, (uint8_t *)&F.l129 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l129 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l129 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l129 + 8, 0);
                            ((uint8_t *)&F.l129)[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l129 + 16), t353);
                        }
                        goto gm_lb11;
                    }
gm_lb18:;
                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 26, 27);
                }
gm_lb11:;
                {
                    memmove(((uint8_t *)&F.l128), ((uint8_t *)&F.l129), 112);
                }
                goto gm_lb9;
            }
gm_lb10:;
            {
                uint8_t t354 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t355 = (uint8_t)(t354 == ((uint8_t)2ULL));
                if (!t355) {
                    goto gm_lb24;
                }
                uint8_t t356 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 16));
                F.l14 = t356;
                uint8_t t357 = F.l14;
                if (t357) {
                    F.l135 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                } else {
                    F.l135 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                }
                {
                    unsigned __int128 t358 = F.l135;
                    gm_t6evimt84lndq t359;
                    GM_ST(uint8_t, (uint8_t *)&t359 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t359 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t359 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t359 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t359 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t359 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t359 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t359 + 16), t358);
                    memset(&F.l128, 0, sizeof F.l128);
                    ((uint8_t *)&F.l128)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l128 + 16), t359);
                }
                goto gm_lb9;
            }
gm_lb24:;
            {
                uint8_t t360 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t361 = (uint8_t)(t360 == ((uint8_t)1ULL));
                if (!t361) {
                    goto gm_lb25;
                }
                double t362 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l15 = t362;
                {
                    void * t363 = F.l0;
                    double t364 = F.l15;
                    void * t365 = F.l3;
                    gm_t88rcucg1b7uk t366 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t365));
                    gm_f_round_float_saju9fu((void *)&F.l136, t363, t364, GM_CONV(gm_csguankko4lmhd, t366));
                }
                uint8_t t367 = (uint8_t)!((((uint8_t *)&F.l136))[0] != 0);
                if (t367) {
                } else {
                    gm_t39uai1ajk3qv t368 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l136) + 16));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t368);
                    return 2;
                }
                {
                    double t369 = GM_LD(double, (((uint8_t *)&F.l136) + 16));
                    gm_t6evimt84lndq t370;
                    memset(&t370, 0, sizeof t370);
                    GM_ST(uint8_t, ((uint8_t *)&t370 + 0), ((uint8_t)1ULL));
                    GM_ST(double, ((uint8_t *)&t370 + 16), t369);
                    memset(&F.l128, 0, sizeof F.l128);
                    ((uint8_t *)&F.l128)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l128 + 16), t370);
                }
                goto gm_lb9;
            }
gm_lb25:;
            {
                uint8_t t371 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t372 = (uint8_t)(t371 == ((uint8_t)10ULL));
                if (!t372) {
                    goto gm_lb26;
                }
                uint32_t t373 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 16));
                F.l16 = t373;
                {
                    void * t374 = F.l0;
                    gm_t88rcucg1b7uk t375 = F.l11;
                    uint32_t t376 = F.l16;
                    gm_f_variant_tag_4pbamin((void *)&F.l137, t374, GM_CONV(gm_csguankko4lmhd, t375), t376);
                }
                uint8_t t377 = (uint8_t)((((uint8_t *)&F.l137))[48] != 0);
                if (t377) {
                    memmove(((uint8_t *)&F.l17), ((uint8_t *)&F.l137), 48);
                } else {
                    void * t378 = F.l0;
                    gm_tl874t2atnlh3 t379 = F.l5;
                    gm_b16_8 t380;
                    GM_ST(void *, (uint8_t *)&t380, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t380 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t381;
                    gm_f_unsupported_2seq49l((void *)&t381, t378, GM_CONV(gm_cseahvg8v7p0vs, t379), t380);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t381);
                    return 2;
                }
                {
                    void * t382 = F.l0;
                    unsigned __int128 t383 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l17)));
                    void * t384 = F.l3;
                    gm_t88rcucg1b7uk t385 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t384));
                    unsigned __int128 t386 = gm_f_wrap_bt8r149(t382, t383, GM_CONV(gm_csguankko4lmhd, t385));
                    gm_t6evimt84lndq t387;
                    GM_ST(uint8_t, (uint8_t *)&t387 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t387 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t387 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t387 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t387 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t387 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t387 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t387 + 16), t386);
                    memset(&F.l128, 0, sizeof F.l128);
                    ((uint8_t *)&F.l128)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l128 + 16), t387);
                }
                goto gm_lb9;
            }
gm_lb26:;
            {
                uint8_t t388 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t389 = (uint8_t)(t388 == ((uint8_t)3ULL));
                if (!t389) {
                    goto gm_lb27;
                }
                {
                    void * t390 = F.l0;
                    void * t391 = GM_LD(void *, ((uint8_t *)t390));
                    gm_t88rcucg1b7uk t392 = F.l11;
                    gm_f_bits_layout_u6kkccp_sso7d0d((void *)&F.l139, (void *)NULL, cx, NULL, t391, t392);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    {
                        uint8_t t393 = (uint8_t)((((uint8_t *)&F.l139))[24] != 0);
                        if (t393) {
                            goto gm_lb29;
                        }
                        F.l138 = ((uint8_t)0);
                        goto gm_lb28;
                    }
gm_lb29:;
                    {
                        F.l138 = ((uint8_t)1);
                        goto gm_lb28;
                    }
gm_lb30:;
                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 43, 20);
                }
gm_lb28:;
                uint8_t t394 = F.l138;
                if (t394) {
                    {
                        {
                            {
                                void * t395 = F.l0;
                                gm_t88rcucg1b7uk t396 = F.l11;
                                gm_t6evimt84lndq t397 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                gm_f_bits_of_hithcdi_sso7d0d((void *)&F.l140, (void *)NULL, cx, NULL, t395, &t397, t396);
                                if (gm_unw.kind) {
                                    return 1;
                                }
                            }
                            uint8_t t398 = (uint8_t)((((uint8_t *)&F.l140))[16] != 0);
                            if (!t398) {
                                goto gm_lb32;
                            }
                            unsigned __int128 t399 = GM_LD(unsigned __int128, ((uint8_t *)&F.l140));
                            F.l18 = t399;
                            {
                                void * t400 = F.l0;
                                unsigned __int128 t401 = F.l18;
                                void * t402 = F.l3;
                                gm_t88rcucg1b7uk t403 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t402));
                                unsigned __int128 t404 = gm_f_wrap_bt8r149(t400, t401, GM_CONV(gm_csguankko4lmhd, t403));
                                gm_t6evimt84lndq t405;
                                GM_ST(uint8_t, (uint8_t *)&t405 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t405 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t405 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t405 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t405 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t405 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t405 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t405 + 16), t404);
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t405);
                                return 2;
                            }
                        }
gm_lb32:;
                    }
gm_lb31:;
                }
                {
                    void * t406 = F.l0;
                    gm_tl874t2atnlh3 t407 = F.l5;
                    gm_b16_8 t408;
                    GM_ST(void *, (uint8_t *)&t408, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t408 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t409;
                    gm_f_unsupported_2seq49l((void *)&t409, t406, GM_CONV(gm_cseahvg8v7p0vs, t407), t408);
                    GM_ST(uint8_t, (uint8_t *)&F.l128 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l128 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l128 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l128 + 8, 0);
                    ((uint8_t *)&F.l128)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l128 + 16), t409);
                }
                goto gm_lb9;
            }
gm_lb27:;
            {
                {
                    void * t410 = F.l0;
                    gm_tl874t2atnlh3 t411 = F.l5;
                    gm_b16_8 t412;
                    GM_ST(void *, (uint8_t *)&t412, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t412 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t413;
                    gm_f_unsupported_2seq49l((void *)&t413, t410, GM_CONV(gm_cseahvg8v7p0vs, t411), t412);
                    GM_ST(uint8_t, (uint8_t *)&F.l128 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l128 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l128 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l128 + 8, 0);
                    ((uint8_t *)&F.l128)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l128 + 16), t413);
                }
                goto gm_lb9;
            }
gm_lb33:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 25, 21);
        }
gm_lb9:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l128), 112);
        return 3;
    }
gm_lb8:;
    {
        {
            {
                uint8_t t414 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t415 = (uint8_t)(t414 == ((uint8_t)1ULL));
                if (!t415) {
                    goto gm_lb36;
                }
                goto gm_lb35;
            }
gm_lb36:;
            {
                uint8_t t416 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t417 = (uint8_t)(t416 == ((uint8_t)3ULL));
                if (!t417) {
                    goto gm_lb37;
                }
                goto gm_lb35;
            }
gm_lb37:;
            {
                uint8_t t418 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t419 = (uint8_t)(t418 == ((uint8_t)4ULL));
                if (!t419) {
                    goto gm_lb38;
                }
                goto gm_lb35;
            }
gm_lb38:;
            {
                uint8_t t420 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t421 = (uint8_t)(t420 == ((uint8_t)5ULL));
                if (!t421) {
                    goto gm_lb39;
                }
                goto gm_lb35;
            }
gm_lb39:;
            goto gm_lb34;
        }
gm_lb35:;
        {
            {
                uint8_t t422 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t423 = (uint8_t)(t422 == ((uint8_t)0ULL));
                if (!t423) {
                    goto gm_lb41;
                }
                unsigned __int128 t424 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l19 = t424;
                {
                    {
                        {
                            void * t425 = F.l4;
                            void * t426 = F.l3;
                            gm_t88rcucg1b7uk t427 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t426));
                            gm_f_kind_jcnt4hm((void *)&F.l142, t425, GM_CONV(gm_csguankko4lmhd, t427));
                        }
                        uint8_t t428 = GM_LD(uint8_t, (((uint8_t *)&F.l142) + 0));
                        uint8_t t429 = (uint8_t)(t428 == ((uint8_t)3ULL));
                        if (!t429) {
                            goto gm_lb43;
                        }
                        {
                            void * t430 = F.l0;
                            void * t431 = F.l0;
                            void * t432 = F.l0;
                            unsigned __int128 t433 = F.l19;
                            gm_t88rcucg1b7uk t434 = F.l11;
                            gm_tbil905j7kv47 t435;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t435, (void *)NULL, cx, NULL, t432, t433, t434);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            double t436 = gm_f_big_float_jmiufgl_sso7d0d((void *)NULL, cx, NULL, t431, &t435);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t437 = F.l3;
                            gm_t88rcucg1b7uk t438 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t437));
                            gm_f_round_float_saju9fu((void *)&F.l143, t430, t436, GM_CONV(gm_csguankko4lmhd, t438));
                        }
                        uint8_t t439 = (uint8_t)!((((uint8_t *)&F.l143))[0] != 0);
                        if (t439) {
                        } else {
                            gm_t39uai1ajk3qv t440 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l143) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t440);
                            return 2;
                        }
                        {
                            double t441 = GM_LD(double, (((uint8_t *)&F.l143) + 16));
                            gm_t6evimt84lndq t442;
                            memset(&t442, 0, sizeof t442);
                            GM_ST(uint8_t, ((uint8_t *)&t442 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t442 + 16), t441);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t442);
                            return 2;
                        }
                    }
gm_lb43:;
                }
gm_lb42:;
                {
                    void * t443 = F.l0;
                    unsigned __int128 t444 = F.l19;
                    void * t445 = F.l3;
                    gm_t88rcucg1b7uk t446 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t445));
                    unsigned __int128 t447 = gm_f_wrap_bt8r149(t443, t444, GM_CONV(gm_csguankko4lmhd, t446));
                    gm_t6evimt84lndq t448;
                    GM_ST(uint8_t, (uint8_t *)&t448 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t448 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t448 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t448 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t448 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t448 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t448 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t448 + 16), t447);
                    memset(&F.l141, 0, sizeof F.l141);
                    ((uint8_t *)&F.l141)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l141 + 16), t448);
                }
                goto gm_lb40;
            }
gm_lb41:;
            {
                uint8_t t449 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t450 = (uint8_t)(t449 == ((uint8_t)1ULL));
                if (!t450) {
                    goto gm_lb44;
                }
                double t451 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l20 = t451;
                {
                    {
                        {
                            void * t452 = F.l4;
                            void * t453 = F.l3;
                            gm_t88rcucg1b7uk t454 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t453));
                            gm_f_kind_jcnt4hm((void *)&F.l144, t452, GM_CONV(gm_csguankko4lmhd, t454));
                        }
                        uint8_t t455 = GM_LD(uint8_t, (((uint8_t *)&F.l144) + 0));
                        uint8_t t456 = (uint8_t)(t455 == ((uint8_t)3ULL));
                        if (!t456) {
                            goto gm_lb46;
                        }
                        {
                            void * t457 = F.l0;
                            double t458 = F.l20;
                            void * t459 = F.l3;
                            gm_t88rcucg1b7uk t460 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t459));
                            gm_f_round_float_saju9fu((void *)&F.l145, t457, t458, GM_CONV(gm_csguankko4lmhd, t460));
                        }
                        uint8_t t461 = (uint8_t)!((((uint8_t *)&F.l145))[0] != 0);
                        if (t461) {
                        } else {
                            gm_t39uai1ajk3qv t462 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l145) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t462);
                            return 2;
                        }
                        {
                            double t463 = GM_LD(double, (((uint8_t *)&F.l145) + 16));
                            gm_t6evimt84lndq t464;
                            memset(&t464, 0, sizeof t464);
                            GM_ST(uint8_t, ((uint8_t *)&t464 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t464 + 16), t463);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t464);
                            return 2;
                        }
                    }
gm_lb46:;
                }
gm_lb45:;
                {
                    void * t465 = F.l0;
                    double t466 = F.l20;
                    void * t467 = F.l3;
                    gm_t88rcucg1b7uk t468 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t467));
                    gm_t15hmfia7l7vj t469 = F.l1;
                    gm_f_float_to_int_sf4dap7_sso7d0d((void *)&F.l146, (void *)NULL, cx, NULL, t465, t466, t468, t469);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                uint8_t t470 = (uint8_t)((((uint8_t *)&F.l146))[48] != 0);
                if (t470) {
                    memmove(((uint8_t *)&F.l21), ((uint8_t *)&F.l146), 48);
                } else {
                    void * t471 = F.l0;
                    gm_tl874t2atnlh3 t472 = F.l5;
                    gm_b16_8 t473;
                    GM_ST(void *, (uint8_t *)&t473, (void *)(gm_s9o2c36nosv54));
                    GM_ST(uintptr_t, (uint8_t *)&t473 + 8, (uintptr_t)(40));
                    gm_t39uai1ajk3qv t474;
                    gm_f_trap_jftbss6_sso7d0d((void *)&t474, (void *)NULL, cx, NULL, t471, t472, t473);
                    if (gm_unw.kind) {
                        return 1;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t474);
                    return 2;
                }
                {
                    void * t475 = F.l0;
                    unsigned __int128 t476 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)));
                    void * t477 = F.l3;
                    gm_t88rcucg1b7uk t478 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t477));
                    unsigned __int128 t479 = gm_f_wrap_bt8r149(t475, t476, GM_CONV(gm_csguankko4lmhd, t478));
                    gm_t6evimt84lndq t480;
                    GM_ST(uint8_t, (uint8_t *)&t480 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t480 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t480 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t480 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t480 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t480 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t480 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t480 + 16), t479);
                    memset(&F.l141, 0, sizeof F.l141);
                    ((uint8_t *)&F.l141)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l141 + 16), t480);
                }
                goto gm_lb40;
            }
gm_lb44:;
            {
                {
                    void * t481 = F.l0;
                    gm_tl874t2atnlh3 t482 = F.l5;
                    gm_b16_8 t483;
                    GM_ST(void *, (uint8_t *)&t483, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t483 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t484;
                    gm_f_unsupported_2seq49l((void *)&t484, t481, GM_CONV(gm_cseahvg8v7p0vs, t482), t483);
                    GM_ST(uint8_t, (uint8_t *)&F.l141 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l141 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l141 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l141 + 8, 0);
                    ((uint8_t *)&F.l141)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l141 + 16), t484);
                }
                goto gm_lb40;
            }
gm_lb47:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 50, 48);
        }
gm_lb40:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l141), 112);
        return 3;
    }
gm_lb34:;
    {
        uint8_t t485 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t486 = (uint8_t)(t485 == ((uint8_t)2ULL));
        if (!t486) {
            goto gm_lb48;
        }
        {
            {
                uint8_t t487 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t488 = (uint8_t)(t487 == ((uint8_t)0ULL));
                if (!t488) {
                    goto gm_lb50;
                }
                unsigned __int128 t489 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l22 = t489;
                {
                    void * t490 = F.l0;
                    unsigned __int128 t491 = F.l22;
                    gm_t88rcucg1b7uk t492 = F.l11;
                    gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l23, (void *)NULL, cx, NULL, t490, t491, t492);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    void * t493 = F.l0;
                    void * t494 = F.l3;
                    gm_t88rcucg1b7uk t495 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t494));
                    gm_f_int_range_hue3vms_sso7d0d((void *)&F.l24, (void *)NULL, cx, NULL, t493, t495);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    int32_t t496 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l23)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l24)));
                    uint8_t t497 = (t496 < ((int32_t)0LL));
                    if (t497) {
                        F.l148 = ((uint8_t)1);
                    } else {
                        int32_t t498 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l23)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l24) + 48)));
                        uint8_t t499 = (t498 > ((int32_t)0LL));
                        F.l148 = t499;
                    }
                }
                uint8_t t500 = F.l148;
                if (t500) {
                    void * t501 = F.l0;
                    gm_tl874t2atnlh3 t502 = F.l5;
                    gm_b16_8 t503;
                    GM_ST(void *, (uint8_t *)&t503, (void *)(gm_sjrfhni982v07));
                    GM_ST(uintptr_t, (uint8_t *)&t503 + 8, (uintptr_t)(31));
                    gm_t39uai1ajk3qv t504;
                    gm_f_trap_jftbss6_sso7d0d((void *)&t504, (void *)NULL, cx, NULL, t501, t502, t503);
                    if (gm_unw.kind) {
                        return 1;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t504);
                    return 2;
                }
                {
                    void * t505 = F.l0;
                    unsigned __int128 t506 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l23)));
                    void * t507 = F.l3;
                    gm_t88rcucg1b7uk t508 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t507));
                    unsigned __int128 t509 = gm_f_wrap_bt8r149(t505, t506, GM_CONV(gm_csguankko4lmhd, t508));
                    gm_t6evimt84lndq t510;
                    GM_ST(uint8_t, (uint8_t *)&t510 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t510 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t510 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t510 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t510 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t510 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t510 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t510 + 16), t509);
                    memset(&F.l147, 0, sizeof F.l147);
                    ((uint8_t *)&F.l147)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l147 + 16), t510);
                }
                goto gm_lb49;
            }
gm_lb50:;
            {
                {
                    void * t511 = F.l0;
                    gm_tl874t2atnlh3 t512 = F.l5;
                    gm_b16_8 t513;
                    GM_ST(void *, (uint8_t *)&t513, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t513 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t514;
                    gm_f_unsupported_2seq49l((void *)&t514, t511, GM_CONV(gm_cseahvg8v7p0vs, t512), t513);
                    GM_ST(uint8_t, (uint8_t *)&F.l147 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l147 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l147 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l147 + 8, 0);
                    ((uint8_t *)&F.l147)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l147 + 16), t514);
                }
                goto gm_lb49;
            }
gm_lb51:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 62, 20);
        }
gm_lb49:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l147), 112);
        return 3;
    }
gm_lb48:;
    {
        uint8_t t515 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t516 = (uint8_t)(t515 == ((uint8_t)6ULL));
        if (!t516) {
            goto gm_lb52;
        }
        {
            {
                {
                    void * t517 = F.l4;
                    void * t518 = F.l3;
                    gm_t88rcucg1b7uk t519 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t518));
                    gm_f_kind_jcnt4hm((void *)&F.l150, t517, GM_CONV(gm_csguankko4lmhd, t519));
                }
                uint8_t t520 = GM_LD(uint8_t, (((uint8_t *)&F.l150) + 0));
                uint8_t t521 = (uint8_t)(t520 == ((uint8_t)13ULL));
                if (!t521) {
                    goto gm_lb54;
                }
                gm_t88rcucg1b7uk t522 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l150) + 8));
                F.l25 = t522;
                {
                    {
                        uint8_t t523 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                        uint8_t t524 = (uint8_t)(t523 == ((uint8_t)0ULL));
                        if (!t524) {
                            goto gm_lb56;
                        }
                        unsigned __int128 t525 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                        F.l26 = t525;
                        {
                            void * t526 = F.l0;
                            unsigned __int128 t527 = F.l26;
                            gm_t88rcucg1b7uk t528 = F.l11;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l27, (void *)NULL, cx, NULL, t526, t527, t528);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            void * t529 = F.l0;
                            gm_t88rcucg1b7uk t530 = F.l25;
                            gm_f_int_range_hue3vms_sso7d0d((void *)&F.l28, (void *)NULL, cx, NULL, t529, t530);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t531 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l27)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l28)));
                            uint8_t t532 = (t531 < ((int32_t)0LL));
                            if (t532) {
                                F.l152 = ((uint8_t)1);
                            } else {
                                int32_t t533 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l27)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l28) + 48)));
                                uint8_t t534 = (t533 > ((int32_t)0LL));
                                F.l152 = t534;
                            }
                        }
                        uint8_t t535 = F.l152;
                        if (t535) {
                            gm_t6evimt84lndq t536;
                            memset(&t536, 0, sizeof t536);
                            GM_ST(uint8_t, ((uint8_t *)&t536 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t536);
                            return 2;
                        }
                        {
                            void * t537 = F.l0;
                            unsigned __int128 t538 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l27)));
                            gm_t88rcucg1b7uk t539 = F.l25;
                            unsigned __int128 t540 = gm_f_wrap_bt8r149(t537, t538, GM_CONV(gm_csguankko4lmhd, t539));
                            gm_t6evimt84lndq t541;
                            GM_ST(uint8_t, (uint8_t *)&t541 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t541 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t541 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t541 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t541 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t541 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t541 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t541 + 16), t540);
                            void * t542 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t541, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k0l4kdl3ghn)));
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_t6evimt84lndq t543;
                            memset(&t543, 0, sizeof t543);
                            GM_ST(uint8_t, ((uint8_t *)&t543 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t543 + 16), t542);
                            memset(&F.l151, 0, sizeof F.l151);
                            ((uint8_t *)&F.l151)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l151 + 16), t543);
                        }
                        goto gm_lb55;
                    }
gm_lb56:;
                    {
                        uint8_t t544 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                        uint8_t t545 = (uint8_t)(t544 == ((uint8_t)1ULL));
                        if (!t545) {
                            goto gm_lb57;
                        }
                        double t546 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                        F.l29 = t546;
                        {
                            double t547 = F.l29;
                            gm_f_float_exact_1g17c6c_sso7d0d((void *)&F.l153, (void *)NULL, cx, NULL, t547);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t548 = (uint8_t)((((uint8_t *)&F.l153))[96] != 0);
                        if (t548) {
                            memmove(((uint8_t *)&F.l30), ((uint8_t *)&F.l153), 96);
                        } else {
                            gm_t6evimt84lndq t549;
                            memset(&t549, 0, sizeof t549);
                            GM_ST(uint8_t, ((uint8_t *)&t549 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t549);
                            return 2;
                        }
                        {
                            uint8_t t550 = gm_f_is_integer_ab2ohk2(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l30)));
                            uint8_t t551 = (uint8_t)!t550;
                            if (t551) {
                                gm_t6evimt84lndq t552;
                                memset(&t552, 0, sizeof t552);
                                GM_ST(uint8_t, ((uint8_t *)&t552 + 0), ((uint8_t)6ULL));
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t552);
                                return 2;
                            }
                        }
                        {
                            void * t553 = F.l0;
                            gm_t88rcucg1b7uk t554 = F.l25;
                            gm_f_int_range_hue3vms_sso7d0d((void *)&F.l31, (void *)NULL, cx, NULL, t553, t554);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t555 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l30)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l31)));
                            uint8_t t556 = (t555 < ((int32_t)0LL));
                            if (t556) {
                                F.l154 = ((uint8_t)1);
                            } else {
                                int32_t t557 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l30)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l31) + 48)));
                                uint8_t t558 = (t557 > ((int32_t)0LL));
                                F.l154 = t558;
                            }
                        }
                        uint8_t t559 = F.l154;
                        if (t559) {
                            gm_t6evimt84lndq t560;
                            memset(&t560, 0, sizeof t560);
                            GM_ST(uint8_t, ((uint8_t *)&t560 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t560);
                            return 2;
                        }
                        {
                            void * t561 = F.l0;
                            unsigned __int128 t562 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l30)));
                            gm_t88rcucg1b7uk t563 = F.l25;
                            unsigned __int128 t564 = gm_f_wrap_bt8r149(t561, t562, GM_CONV(gm_csguankko4lmhd, t563));
                            gm_t6evimt84lndq t565;
                            GM_ST(uint8_t, (uint8_t *)&t565 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t565 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t565 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t565 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t565 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t565 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t565 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t565 + 16), t564);
                            void * t566 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t565, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klppibq7t5f)));
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_t6evimt84lndq t567;
                            memset(&t567, 0, sizeof t567);
                            GM_ST(uint8_t, ((uint8_t *)&t567 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t567 + 16), t566);
                            memset(&F.l151, 0, sizeof F.l151);
                            ((uint8_t *)&F.l151)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l151 + 16), t567);
                        }
                        goto gm_lb55;
                    }
gm_lb57:;
                    {
                        {
                            void * t568 = F.l0;
                            gm_tl874t2atnlh3 t569 = F.l5;
                            gm_b16_8 t570;
                            GM_ST(void *, (uint8_t *)&t570, (void *)(gm_smr3su985na96));
                            GM_ST(uintptr_t, (uint8_t *)&t570 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t571;
                            gm_f_unsupported_2seq49l((void *)&t571, t568, GM_CONV(gm_cseahvg8v7p0vs, t569), t570);
                            GM_ST(uint8_t, (uint8_t *)&F.l151 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l151 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l151 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l151 + 8, 0);
                            ((uint8_t *)&F.l151)[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l151 + 16), t571);
                        }
                        goto gm_lb55;
                    }
gm_lb58:;
                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 73, 13);
                }
gm_lb55:;
                {
                    memmove(((uint8_t *)&F.l149), ((uint8_t *)&F.l151), 112);
                }
                goto gm_lb53;
            }
gm_lb54:;
            {
                void * t572 = F.l0;
                gm_tl874t2atnlh3 t573 = F.l5;
                gm_b16_8 t574;
                GM_ST(void *, (uint8_t *)&t574, (void *)(gm_smr3su985na96));
                GM_ST(uintptr_t, (uint8_t *)&t574 + 8, (uintptr_t)(15));
                gm_t39uai1ajk3qv t575;
                gm_f_unsupported_2seq49l((void *)&t575, t572, GM_CONV(gm_cseahvg8v7p0vs, t573), t574);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t575);
                return 2;
            }
            F.l149 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb53:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l149), 112);
        return 3;
    }
gm_lb52:;
    {
        uint8_t t576 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t577 = (uint8_t)(t576 == ((uint8_t)7ULL));
        if (!t577) {
            goto gm_lb59;
        }
        {
            void * t578 = F.l0;
            void * t579 = F.l3;
            gm_t88rcucg1b7uk t580 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t579));
            gm_f_int_range_hue3vms_sso7d0d((void *)&F.l32, (void *)NULL, cx, NULL, t578, t580);
            if (gm_unw.kind) {
                return 1;
            }
        }
        {
            gm_f_zero_s25l990_sso7d0d((void *)&F.l33, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                return 1;
            }
        }
        {
            {
                uint8_t t581 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t582 = (uint8_t)(t581 == ((uint8_t)0ULL));
                if (!t582) {
                    goto gm_lb61;
                }
                unsigned __int128 t583 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l34 = t583;
                void * t584 = F.l0;
                unsigned __int128 t585 = F.l34;
                gm_t88rcucg1b7uk t586 = F.l11;
                gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l33, (void *)NULL, cx, NULL, t584, t585, t586);
                if (gm_unw.kind) {
                    return 1;
                }
                goto gm_lb60;
            }
gm_lb61:;
            {
                uint8_t t587 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t588 = (uint8_t)(t587 == ((uint8_t)1ULL));
                if (!t588) {
                    goto gm_lb62;
                }
                double t589 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l35 = t589;
                double t590 = F.l35;
                double t591 = F.l35;
                uint8_t t592 = (!(t590 == t591));
                if (t592) {
                    gm_t6evimt84lndq t593;
                    GM_ST(uint8_t, (uint8_t *)&t593 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t593 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t593 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t593 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t593 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t593 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t593 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t593 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t593);
                    return 2;
                }
                {
                    {
                        {
                            double t594 = F.l35;
                            gm_f_float_exact_1g17c6c_sso7d0d((void *)&F.l155, (void *)NULL, cx, NULL, t594);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t595 = (uint8_t)((((uint8_t *)&F.l155))[96] != 0);
                        if (!t595) {
                            goto gm_lb64;
                        }
                        {
                            memmove(((uint8_t *)&F.l36), ((uint8_t *)&F.l155), 96);
                        }
                        {
                            gm_tbil905j7kv47 t596 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l36));
                            gm_tbil905j7kv47 t597 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l36) + 48));
                            gm_f_div_floor_u3mfihk_sso7d0d((void *)&F.l33, (void *)NULL, cx, NULL, &t596, &t597);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            {
                                {
                                    uint8_t t598 = gm_f_is_negative_rb46l9j(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l36)));
                                    if (!t598) {
                                        goto gm_lb66;
                                    }
                                }
                                {
                                    uint8_t t599 = gm_f_is_integer_ab2ohk2(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l36)));
                                    uint8_t t600 = (uint8_t)!t599;
                                    if (!t600) {
                                        goto gm_lb66;
                                    }
                                }
                                {
                                    gm_tbil905j7kv47 t601 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l33));
                                    gm_tbil905j7kv47 t602;
                                    gm_f_one_08qg1op_sso7d0d((void *)&t602, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    gm_f_add_420lj6o_sso7d0d((void *)&F.l33, (void *)NULL, cx, NULL, &t601, &t602);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                }
                                goto gm_lb65;
                            }
gm_lb66:;
                        }
gm_lb65:;
                        goto gm_lb63;
                    }
gm_lb64:;
                    double t603 = F.l35;
                    uint8_t t604 = (t603 < ((double)0e0));
                    if (t604) {
                        memmove(((uint8_t *)&F.l156), ((uint8_t *)&F.l32), 48);
                    } else {
                        memmove(((uint8_t *)&F.l156), (((uint8_t *)&F.l32) + 48), 48);
                    }
                    memmove(((uint8_t *)&F.l33), ((uint8_t *)&F.l156), 48);
                }
gm_lb63:;
                goto gm_lb60;
            }
gm_lb62:;
            {
                void * t605 = F.l0;
                gm_tl874t2atnlh3 t606 = F.l5;
                gm_b16_8 t607;
                GM_ST(void *, (uint8_t *)&t607, (void *)(gm_smr3su985na96));
                GM_ST(uintptr_t, (uint8_t *)&t607 + 8, (uintptr_t)(15));
                gm_t39uai1ajk3qv t608;
                gm_f_unsupported_2seq49l((void *)&t608, t605, GM_CONV(gm_cseahvg8v7p0vs, t606), t607);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t608);
                return 2;
            }
gm_lb67:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 93, 13);
        }
gm_lb60:;
        {
            int32_t t609 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l33)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l32)));
            uint8_t t610 = (t609 < ((int32_t)0LL));
            if (t610) {
                memmove(((uint8_t *)&F.l33), ((uint8_t *)&F.l32), 48);
            }
        }
        {
            int32_t t611 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l33)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l32) + 48)));
            uint8_t t612 = (t611 > ((int32_t)0LL));
            if (t612) {
                memmove(((uint8_t *)&F.l33), (((uint8_t *)&F.l32) + 48), 48);
            }
        }
        {
            void * t613 = F.l0;
            unsigned __int128 t614 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l33)));
            void * t615 = F.l3;
            gm_t88rcucg1b7uk t616 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t615));
            unsigned __int128 t617 = gm_f_wrap_bt8r149(t613, t614, GM_CONV(gm_csguankko4lmhd, t616));
            gm_t6evimt84lndq t618;
            GM_ST(uint8_t, (uint8_t *)&t618 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t618 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t618 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t618 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t618 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&t618 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&t618 + 0), ((uint8_t)0ULL));
            GM_ST(unsigned __int128, ((uint8_t *)&t618 + 16), t617);
            memset(&F.l127, 0, sizeof F.l127);
            ((uint8_t *)&F.l127)[0] = 0;
            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l127 + 16), t618);
        }
        return 3;
    }
gm_lb59:;
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_619(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        {
            {
                uint8_t t620 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t621 = (uint8_t)(t620 == ((uint8_t)17ULL));
                if (!t621) {
                    goto gm_lb70;
                }
                goto gm_lb69;
            }
gm_lb70:;
            {
                uint8_t t622 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t623 = (uint8_t)(t622 == ((uint8_t)18ULL));
                if (!t623) {
                    goto gm_lb71;
                }
                goto gm_lb69;
            }
gm_lb71:;
            goto gm_lb68;
        }
gm_lb69:;
        {
            void * t624 = GM_LD(void *, ((uint8_t *)&F.l9));
            uint64_t t625 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t625)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t625, gm_srcicq0s9qknrke, 111, 18);
            memmove(((uint8_t *)&F.l37), (((uint8_t *)t624) + (uintptr_t)((uint64_t)1ULL) * 48), 48);
        }
        {
            {
                uint8_t t626 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t627 = (uint8_t)(t626 == ((uint8_t)0ULL));
                if (!t627) {
                    goto gm_lb73;
                }
                unsigned __int128 t628 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l38 = t628;
                {
                    {
                        uint8_t t629 = GM_LD(uint8_t, (((uint8_t *)&F.l37) + 0));
                        uint8_t t630 = (uint8_t)(t629 == ((uint8_t)0ULL));
                        if (!t630) {
                            goto gm_lb75;
                        }
                        unsigned __int128 t631 = GM_LD(unsigned __int128, (((uint8_t *)&F.l37) + 16));
                        F.l39 = t631;
                        {
                            void * t632 = F.l0;
                            unsigned __int128 t633 = F.l38;
                            gm_t88rcucg1b7uk t634 = F.l11;
                            gm_tbil905j7kv47 t635;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t635, (void *)NULL, cx, NULL, t632, t633, t634);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t636 = F.l0;
                            unsigned __int128 t637 = F.l39;
                            void * t638 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t639 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t639)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t639, gm_srcicq0s9qknrke, 115, 58);
                            gm_t88rcucg1b7uk t640 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t638) + (uintptr_t)((uint64_t)1ULL) * 88));
                            gm_tbil905j7kv47 t641;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t641, (void *)NULL, cx, NULL, t636, t637, t640);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            int32_t t642 = gm_f_cmp_i1knrgu(&t635, &t641);
                            F.l40 = t642;
                        }
                        int32_t t643 = F.l40;
                        uint8_t t644 = (t643 <= ((int32_t)0LL));
                        gm_t15hmfia7l7vj t645 = F.l1;
                        uint8_t t646 = GM_LD(uint8_t, (((uint8_t *)&t645) + 0));
                        uint8_t t647 = (uint8_t)((t646 == ((uint8_t)17ULL)));
                        uint8_t t648 = ((t644 == t647));
                        gm_t15hmfia7l7vj t649;
                        GM_ST(uint8_t, (uint8_t *)&t649 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t649 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t649 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t649 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t649 + 0), ((uint8_t)17ULL));
                        if (t648) {
                            gm_t6evimt84lndq t650 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&F.l159, 0, sizeof F.l159);
                            ((uint8_t *)&F.l159)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l159 + 16), t650);
                        } else {
                            gm_t6evimt84lndq t651 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l37));
                            memset(&F.l159, 0, sizeof F.l159);
                            ((uint8_t *)&F.l159)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l159 + 16), t651);
                        }
                        {
                            memmove(((uint8_t *)&F.l158), ((uint8_t *)&F.l159), 112);
                        }
                        goto gm_lb74;
                    }
gm_lb75:;
                    {
                        void * t652 = F.l0;
                        gm_tl874t2atnlh3 t653 = F.l5;
                        gm_b16_8 t654;
                        GM_ST(void *, (uint8_t *)&t654, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t654 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t655;
                        gm_f_unsupported_2seq49l((void *)&t655, t652, GM_CONV(gm_cseahvg8v7p0vs, t653), t654);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t655);
                        return 2;
                    }
                    F.l158 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb74:;
                memmove(((uint8_t *)&F.l157), ((uint8_t *)&F.l158), 112);
                goto gm_lb72;
            }
gm_lb73:;
            {
                uint8_t t656 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t657 = (uint8_t)(t656 == ((uint8_t)1ULL));
                if (!t657) {
                    goto gm_lb76;
                }
                double t658 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l41 = t658;
                {
                    {
                        uint8_t t659 = GM_LD(uint8_t, (((uint8_t *)&F.l37) + 0));
                        uint8_t t660 = (uint8_t)(t659 == ((uint8_t)1ULL));
                        if (!t660) {
                            goto gm_lb78;
                        }
                        double t661 = GM_LD(double, (((uint8_t *)&F.l37) + 16));
                        F.l42 = t661;
                        double t662 = F.l41;
                        double t663 = F.l41;
                        uint8_t t664 = (!(t662 == t663));
                        if (t664) {
                            gm_t6evimt84lndq t665 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l37));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t665);
                            return 2;
                        }
                        double t666 = F.l42;
                        double t667 = F.l42;
                        uint8_t t668 = (!(t666 == t667));
                        if (t668) {
                            gm_t6evimt84lndq t669 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t669);
                            return 2;
                        }
                        {
                            {
                                double t670 = F.l41;
                                uint8_t t671 = ((t670 == ((double)0e0)));
                                if (!t671) {
                                    goto gm_lb80;
                                }
                                double t672 = F.l42;
                                uint8_t t673 = ((t672 == ((double)0e0)));
                                if (!t673) {
                                    goto gm_lb80;
                                }
                                gm_t15hmfia7l7vj t674 = F.l1;
                                uint8_t t675 = GM_LD(uint8_t, (((uint8_t *)&t674) + 0));
                                uint8_t t676 = (uint8_t)((t675 == ((uint8_t)17ULL)));
                                gm_t15hmfia7l7vj t677;
                                GM_ST(uint8_t, (uint8_t *)&t677 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t677 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t677 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t677 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t677 + 0), ((uint8_t)17ULL));
                                if (t676) {
                                    double t678 = F.l41;
                                    uint8_t t679 = (uint8_t)(__builtin_signbit(t678) != 0);
                                    if (t679) {
                                        gm_t6evimt84lndq t680 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                        memset(&F.l161, 0, sizeof F.l161);
                                        ((uint8_t *)&F.l161)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l161 + 16), t680);
                                    } else {
                                        gm_t6evimt84lndq t681 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l37));
                                        memset(&F.l161, 0, sizeof F.l161);
                                        ((uint8_t *)&F.l161)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l161 + 16), t681);
                                    }
                                    memmove(gm_out, ((uint8_t *)&F.l161), 112);
                                    return 2;
                                }
                                double t682 = F.l41;
                                uint8_t t683 = (uint8_t)(__builtin_signbit(t682) != 0);
                                if (t683) {
                                    gm_t6evimt84lndq t684 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l37));
                                    memset(&F.l162, 0, sizeof F.l162);
                                    ((uint8_t *)&F.l162)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l162 + 16), t684);
                                } else {
                                    gm_t6evimt84lndq t685 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                    memset(&F.l162, 0, sizeof F.l162);
                                    ((uint8_t *)&F.l162)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l162 + 16), t685);
                                }
                                memmove(gm_out, ((uint8_t *)&F.l162), 112);
                                return 2;
                            }
gm_lb80:;
                        }
gm_lb79:;
                        double t686 = F.l41;
                        double t687 = F.l42;
                        uint8_t t688 = (t686 < t687);
                        gm_t15hmfia7l7vj t689 = F.l1;
                        uint8_t t690 = GM_LD(uint8_t, (((uint8_t *)&t689) + 0));
                        uint8_t t691 = (uint8_t)((t690 == ((uint8_t)17ULL)));
                        uint8_t t692 = ((t688 == t691));
                        gm_t15hmfia7l7vj t693;
                        GM_ST(uint8_t, (uint8_t *)&t693 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t693 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t693 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t693 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t693 + 0), ((uint8_t)17ULL));
                        if (t692) {
                            gm_t6evimt84lndq t694 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&F.l163, 0, sizeof F.l163);
                            ((uint8_t *)&F.l163)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l163 + 16), t694);
                        } else {
                            gm_t6evimt84lndq t695 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l37));
                            memset(&F.l163, 0, sizeof F.l163);
                            ((uint8_t *)&F.l163)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l163 + 16), t695);
                        }
                        memmove(((uint8_t *)&F.l160), ((uint8_t *)&F.l163), 112);
                        goto gm_lb77;
                    }
gm_lb78:;
                    {
                        void * t696 = F.l0;
                        gm_tl874t2atnlh3 t697 = F.l5;
                        gm_b16_8 t698;
                        GM_ST(void *, (uint8_t *)&t698, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t698 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t699;
                        gm_f_unsupported_2seq49l((void *)&t699, t696, GM_CONV(gm_cseahvg8v7p0vs, t697), t698);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t699);
                        return 2;
                    }
                    F.l160 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb77:;
                memmove(((uint8_t *)&F.l157), ((uint8_t *)&F.l160), 112);
                goto gm_lb72;
            }
gm_lb76:;
            {
                {
                    void * t700 = F.l0;
                    gm_tl874t2atnlh3 t701 = F.l5;
                    gm_b16_8 t702;
                    GM_ST(void *, (uint8_t *)&t702, (void *)(gm_sv7lsha1e0i8r));
                    GM_ST(uintptr_t, (uint8_t *)&t702 + 8, (uintptr_t)(12));
                    gm_t39uai1ajk3qv t703;
                    gm_f_unsupported_2seq49l((void *)&t703, t700, GM_CONV(gm_cseahvg8v7p0vs, t701), t702);
                    GM_ST(uint8_t, (uint8_t *)&F.l157 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l157 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l157 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l157 + 8, 0);
                    ((uint8_t *)&F.l157)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l157 + 16), t703);
                }
                goto gm_lb72;
            }
gm_lb81:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 112, 13);
        }
gm_lb72:;
        {
            memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l157), 112);
        }
        return 3;
    }
gm_lb68:;
    {
        uint8_t t704 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t705 = (uint8_t)(t704 == ((uint8_t)19ULL));
        if (!t705) {
            goto gm_lb82;
        }
        {
            {
                uint8_t t706 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t707 = (uint8_t)(t706 == ((uint8_t)0ULL));
                if (!t707) {
                    goto gm_lb84;
                }
                unsigned __int128 t708 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l43 = t708;
                {
                    {
                        void * t709 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t710 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t710)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t710, gm_srcicq0s9qknrke, 133, 24);
                        uint8_t t711 = GM_LD(uint8_t, ((((uint8_t *)t709) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t712 = (uint8_t)(t711 == ((uint8_t)0ULL));
                        if (!t712) {
                            goto gm_lb86;
                        }
                        unsigned __int128 t713 = GM_LD(unsigned __int128, ((((uint8_t *)t709) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l44 = t713;
                        {
                            {
                                void * t714 = GM_LD(void *, ((uint8_t *)&F.l9));
                                uint64_t t715 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t715)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t715, gm_srcicq0s9qknrke, 134, 24);
                                uint8_t t716 = GM_LD(uint8_t, ((((uint8_t *)t714) + (uintptr_t)((uint64_t)2ULL) * 48) + 0));
                                uint8_t t717 = (uint8_t)(t716 == ((uint8_t)0ULL));
                                if (!t717) {
                                    goto gm_lb88;
                                }
                                unsigned __int128 t718 = GM_LD(unsigned __int128, ((((uint8_t *)t714) + (uintptr_t)((uint64_t)2ULL) * 48) + 16));
                                F.l45 = t718;
                                {
                                    void * t719 = F.l0;
                                    unsigned __int128 t720 = F.l43;
                                    gm_t88rcucg1b7uk t721 = F.l11;
                                    gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l46, (void *)NULL, cx, NULL, t719, t720, t721);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                }
                                {
                                    void * t722 = F.l0;
                                    unsigned __int128 t723 = F.l44;
                                    gm_t88rcucg1b7uk t724 = F.l11;
                                    gm_tbil905j7kv47 t725 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l46));
                                    gm_tbil905j7kv47 t726;
                                    gm_f_big_of_1cq0qao_sso7d0d((void *)&t726, (void *)NULL, cx, NULL, t722, t723, t724);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    int32_t t727 = gm_f_cmp_i1knrgu(&t725, &t726);
                                    uint8_t t728 = (t727 < ((int32_t)0LL));
                                    if (t728) {
                                        void * t729 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t730 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t730)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t730, gm_srcicq0s9qknrke, 136, 53);
                                        gm_t6evimt84lndq t731 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t729) + (uintptr_t)((uint64_t)1ULL) * 48));
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t731);
                                        return 2;
                                    }
                                }
                                {
                                    void * t732 = F.l0;
                                    unsigned __int128 t733 = F.l45;
                                    gm_t88rcucg1b7uk t734 = F.l11;
                                    gm_tbil905j7kv47 t735 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l46));
                                    gm_tbil905j7kv47 t736;
                                    gm_f_big_of_1cq0qao_sso7d0d((void *)&t736, (void *)NULL, cx, NULL, t732, t733, t734);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    int32_t t737 = gm_f_cmp_i1knrgu(&t735, &t736);
                                    uint8_t t738 = (t737 > ((int32_t)0LL));
                                    if (t738) {
                                        void * t739 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t740 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t740)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t740, gm_srcicq0s9qknrke, 137, 53);
                                        gm_t6evimt84lndq t741 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t739) + (uintptr_t)((uint64_t)2ULL) * 48));
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t741);
                                        return 2;
                                    }
                                }
                                {
                                    gm_t6evimt84lndq t742 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                    memset(&F.l166, 0, sizeof F.l166);
                                    ((uint8_t *)&F.l166)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l166 + 16), t742);
                                }
                                goto gm_lb87;
                            }
gm_lb88:;
                            {
                                void * t743 = F.l0;
                                gm_tl874t2atnlh3 t744 = F.l5;
                                gm_b16_8 t745;
                                GM_ST(void *, (uint8_t *)&t745, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t745 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t746;
                                gm_f_unsupported_2seq49l((void *)&t746, t743, GM_CONV(gm_cseahvg8v7p0vs, t744), t745);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t746);
                                return 2;
                            }
                            F.l166 = GM_ZERO(gm_ttk92ufj2f6eh);
                        }
gm_lb87:;
                        memmove(((uint8_t *)&F.l165), ((uint8_t *)&F.l166), 112);
                        goto gm_lb85;
                    }
gm_lb86:;
                    {
                        void * t747 = F.l0;
                        gm_tl874t2atnlh3 t748 = F.l5;
                        gm_b16_8 t749;
                        GM_ST(void *, (uint8_t *)&t749, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t749 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t750;
                        gm_f_unsupported_2seq49l((void *)&t750, t747, GM_CONV(gm_cseahvg8v7p0vs, t748), t749);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t750);
                        return 2;
                    }
                    F.l165 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb85:;
                memmove(((uint8_t *)&F.l164), ((uint8_t *)&F.l165), 112);
                goto gm_lb83;
            }
gm_lb84:;
            {
                void * t751 = F.l0;
                gm_tl874t2atnlh3 t752 = F.l5;
                gm_b16_8 t753;
                GM_ST(void *, (uint8_t *)&t753, (void *)(gm_seg4idqqmijmd));
                GM_ST(uintptr_t, (uint8_t *)&t753 + 8, (uintptr_t)(33));
                gm_t39uai1ajk3qv t754;
                gm_f_unsupported_2seq49l((void *)&t754, t751, GM_CONV(gm_cseahvg8v7p0vs, t752), t753);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t754);
                return 2;
            }
            F.l164 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb83:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l164), 112);
        return 3;
    }
gm_lb82:;
    {
        uint8_t t755 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t756 = (uint8_t)(t755 == ((uint8_t)20ULL));
        if (!t756) {
            goto gm_lb89;
        }
        {
            {
                uint8_t t757 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t758 = (uint8_t)(t757 == ((uint8_t)0ULL));
                if (!t758) {
                    goto gm_lb91;
                }
                unsigned __int128 t759 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l47 = t759;
                {
                    void * t760 = F.l0;
                    unsigned __int128 t761 = F.l47;
                    gm_t88rcucg1b7uk t762 = F.l11;
                    gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l48, (void *)NULL, cx, NULL, t760, t761, t762);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    void * t763 = F.l0;
                    void * t764 = F.l3;
                    gm_t88rcucg1b7uk t765 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t764));
                    gm_f_int_range_hue3vms_sso7d0d((void *)&F.l49, (void *)NULL, cx, NULL, t763, t765);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    gm_tbil905j7kv47 t766 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l48));
                    gm_f_abs_v7cf214_sso7d0d((void *)&F.l50, (void *)NULL, cx, NULL, &t766);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    int32_t t767 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l50)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l49) + 48)));
                    uint8_t t768 = (t767 > ((int32_t)0LL));
                    if (t768) {
                        void * t769 = F.l0;
                        gm_tl874t2atnlh3 t770 = F.l5;
                        gm_b16_8 t771;
                        GM_ST(void *, (uint8_t *)&t771, (void *)(gm_sjn4krvshoajd));
                        GM_ST(uintptr_t, (uint8_t *)&t771 + 8, (uintptr_t)(25));
                        gm_t39uai1ajk3qv t772;
                        gm_f_trap_jftbss6_sso7d0d((void *)&t772, (void *)NULL, cx, NULL, t769, t770, t771);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t772);
                        return 2;
                    }
                }
                {
                    void * t773 = F.l0;
                    unsigned __int128 t774 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l50)));
                    void * t775 = F.l3;
                    gm_t88rcucg1b7uk t776 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t775));
                    unsigned __int128 t777 = gm_f_wrap_bt8r149(t773, t774, GM_CONV(gm_csguankko4lmhd, t776));
                    gm_t6evimt84lndq t778;
                    GM_ST(uint8_t, (uint8_t *)&t778 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t778 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t778 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t778 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t778 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t778 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t778 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t778 + 16), t777);
                    memset(&F.l167, 0, sizeof F.l167);
                    ((uint8_t *)&F.l167)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l167 + 16), t778);
                }
                goto gm_lb90;
            }
gm_lb91:;
            {
                uint8_t t779 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t780 = (uint8_t)(t779 == ((uint8_t)1ULL));
                if (!t780) {
                    goto gm_lb92;
                }
                double t781 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l51 = t781;
                double t782 = F.l51;
                uint8_t t783 = (t782 < ((double)0e0));
                if (t783) {
                    F.l169 = ((uint8_t)1);
                } else {
                    double t784 = F.l51;
                    uint8_t t785 = ((t784 == ((double)0e0)));
                    if (t785) {
                        double t786 = F.l51;
                        uint64_t t787;
                        memset(&t787, 0, sizeof t787); memcpy(&t787, ((uint8_t *)&t786), sizeof t787 < 8 ? sizeof t787 : 8);
                        unsigned __int128 n788 = (unsigned __int128)((uint64_t)63ULL);
                        if (n788 >= 64) gm_trap_shift((uint64_t)n788, "u64", gm_srcicq0s9qknrke, 148, 61);
                        uint64_t t789 = (uint64_t)(t787 >> (int)n788);
                        uint8_t t790 = ((t789 == ((uint64_t)1ULL)));
                        F.l170 = t790;
                    } else {
                        F.l170 = ((uint8_t)0);
                    }
                    uint8_t t791 = F.l170;
                    F.l169 = t791;
                }
                uint8_t t792 = F.l169;
                if (t792) {
                    double t793 = F.l51;
                    double t794 = -t793;
                    F.l168 = t794;
                } else {
                    double t795 = F.l51;
                    F.l168 = t795;
                }
                {
                    double t796 = F.l168;
                    gm_t6evimt84lndq t797;
                    memset(&t797, 0, sizeof t797);
                    GM_ST(uint8_t, ((uint8_t *)&t797 + 0), ((uint8_t)1ULL));
                    GM_ST(double, ((uint8_t *)&t797 + 16), t796);
                    memset(&F.l167, 0, sizeof F.l167);
                    ((uint8_t *)&F.l167)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l167 + 16), t797);
                }
                goto gm_lb90;
            }
gm_lb92:;
            {
                {
                    void * t798 = F.l0;
                    gm_tl874t2atnlh3 t799 = F.l5;
                    gm_b16_8 t800;
                    GM_ST(void *, (uint8_t *)&t800, (void *)(gm_sv7lsha1e0i8r));
                    GM_ST(uintptr_t, (uint8_t *)&t800 + 8, (uintptr_t)(12));
                    gm_t39uai1ajk3qv t801;
                    gm_f_unsupported_2seq49l((void *)&t801, t798, GM_CONV(gm_cseahvg8v7p0vs, t799), t800);
                    GM_ST(uint8_t, (uint8_t *)&F.l167 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l167 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l167 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l167 + 8, 0);
                    ((uint8_t *)&F.l167)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l167 + 16), t801);
                }
                goto gm_lb90;
            }
gm_lb93:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 140, 17);
        }
gm_lb90:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l167), 112);
        return 3;
    }
gm_lb89:;
    {
        uint8_t t802 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t803 = (uint8_t)(t802 == ((uint8_t)21ULL));
        if (!t803) {
            goto gm_lb94;
        }
        {
            {
                uint8_t t804 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t805 = (uint8_t)(t804 == ((uint8_t)0ULL));
                if (!t805) {
                    goto gm_lb96;
                }
                unsigned __int128 t806 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l52 = t806;
                {
                    {
                        void * t807 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t808 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t808)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t808, gm_srcicq0s9qknrke, 153, 23);
                        uint8_t t809 = GM_LD(uint8_t, ((((uint8_t *)t807) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t810 = (uint8_t)(t809 == ((uint8_t)0ULL));
                        if (!t810) {
                            goto gm_lb98;
                        }
                        unsigned __int128 t811 = GM_LD(unsigned __int128, ((((uint8_t *)t807) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l53 = t811;
                        {
                            void * t812 = F.l0;
                            unsigned __int128 t813 = F.l52;
                            gm_t88rcucg1b7uk t814 = F.l11;
                            gm_tbil905j7kv47 t815;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t815, (void *)NULL, cx, NULL, t812, t813, t814);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t816 = F.l0;
                            unsigned __int128 t817 = F.l53;
                            void * t818 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t819 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t819)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t819, gm_srcicq0s9qknrke, 154, 50);
                            gm_t88rcucg1b7uk t820 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t818) + (uintptr_t)((uint64_t)1ULL) * 88));
                            gm_tbil905j7kv47 t821;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t821, (void *)NULL, cx, NULL, t816, t817, t820);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_tbil905j7kv47 t822;
                            gm_f_sub_pktm5cr_sso7d0d((void *)&t822, (void *)NULL, cx, NULL, &t815, &t821);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_f_abs_v7cf214_sso7d0d((void *)&F.l54, (void *)NULL, cx, NULL, &t822);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            void * t823 = F.l0;
                            unsigned __int128 t824 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l54)));
                            void * t825 = F.l3;
                            gm_t88rcucg1b7uk t826 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t825));
                            unsigned __int128 t827 = gm_f_wrap_bt8r149(t823, t824, GM_CONV(gm_csguankko4lmhd, t826));
                            gm_t6evimt84lndq t828;
                            GM_ST(uint8_t, (uint8_t *)&t828 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t828 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t828 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t828 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t828 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t828 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t828 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t828 + 16), t827);
                            memset(&F.l172, 0, sizeof F.l172);
                            ((uint8_t *)&F.l172)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l172 + 16), t828);
                        }
                        goto gm_lb97;
                    }
gm_lb98:;
                    {
                        void * t829 = F.l0;
                        gm_tl874t2atnlh3 t830 = F.l5;
                        gm_b16_8 t831;
                        GM_ST(void *, (uint8_t *)&t831, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t831 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t832;
                        gm_f_unsupported_2seq49l((void *)&t832, t829, GM_CONV(gm_cseahvg8v7p0vs, t830), t831);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t832);
                        return 2;
                    }
                    F.l172 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb97:;
                memmove(((uint8_t *)&F.l171), ((uint8_t *)&F.l172), 112);
                goto gm_lb95;
            }
gm_lb96:;
            {
                void * t833 = F.l0;
                gm_tl874t2atnlh3 t834 = F.l5;
                gm_b16_8 t835;
                GM_ST(void *, (uint8_t *)&t835, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t835 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t836;
                gm_f_unsupported_2seq49l((void *)&t836, t833, GM_CONV(gm_cseahvg8v7p0vs, t834), t835);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t836);
                return 2;
            }
            F.l171 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb95:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l171), 112);
        return 3;
    }
gm_lb94:;
    {
        uint8_t t837 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t838 = (uint8_t)(t837 == ((uint8_t)22ULL));
        if (!t838) {
            goto gm_lb99;
        }
        gm_t9qkh0rsooc8d t839 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l1) + 4));
        F.l55 = t839;
        {
            {
                uint8_t t840 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t841 = (uint8_t)(t840 == ((uint8_t)0ULL));
                if (!t841) {
                    goto gm_lb101;
                }
                unsigned __int128 t842 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l56 = t842;
                {
                    {
                        void * t843 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t844 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t844)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t844, gm_srcicq0s9qknrke, 159, 23);
                        uint8_t t845 = GM_LD(uint8_t, ((((uint8_t *)t843) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t846 = (uint8_t)(t845 == ((uint8_t)0ULL));
                        if (!t846) {
                            goto gm_lb103;
                        }
                        unsigned __int128 t847 = GM_LD(unsigned __int128, ((((uint8_t *)t843) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l57 = t847;
                        {
                            void * t848 = F.l0;
                            unsigned __int128 t849 = F.l56;
                            gm_t88rcucg1b7uk t850 = F.l11;
                            gm_tbil905j7kv47 t851;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t851, (void *)NULL, cx, NULL, t848, t849, t850);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            unsigned __int128 t852 = F.l57;
                            uint32_t t853 = (uint32_t)t852;
                            gm_f_pow_mhlb5fr_sso7d0d((void *)&F.l58, (void *)NULL, cx, NULL, &t851, t853);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        gm_t88rcucg1b7uk t854 = F.l11;
                        F.l59 = t854;
                        {
                            void * t855 = F.l0;
                            gm_t88rcucg1b7uk t856 = F.l59;
                            gm_f_int_range_hue3vms_sso7d0d((void *)&F.l60, (void *)NULL, cx, NULL, t855, t856);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t857 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l58)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l60)));
                            uint8_t t858 = (t857 >= ((int32_t)0LL));
                            if (t858) {
                                int32_t t859 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l58)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l60) + 48)));
                                uint8_t t860 = (t859 <= ((int32_t)0LL));
                                F.l175 = t860;
                            } else {
                                F.l175 = ((uint8_t)0);
                            }
                        }
                        uint8_t t861 = F.l175;
                        F.l61 = t861;
                        {
                            {
                                uint8_t t862 = GM_LD(uint8_t, (((uint8_t *)&F.l55) + 0));
                                uint8_t t863 = (uint8_t)(t862 == ((uint8_t)3ULL));
                                if (!t863) {
                                    goto gm_lb105;
                                }
                                uint8_t t864 = F.l61;
                                if (t864) {
                                    void * t865 = F.l0;
                                    unsigned __int128 t866 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l58)));
                                    gm_t88rcucg1b7uk t867 = F.l59;
                                    unsigned __int128 t868 = gm_f_wrap_bt8r149(t865, t866, GM_CONV(gm_csguankko4lmhd, t867));
                                    gm_t6evimt84lndq t869;
                                    GM_ST(uint8_t, (uint8_t *)&t869 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t869 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t869 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t869 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t869 + 32, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t869 + 40, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t869 + 0), ((uint8_t)0ULL));
                                    GM_ST(unsigned __int128, ((uint8_t *)&t869 + 16), t868);
                                    void * t870 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t869, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_khp5ombcao0)));
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    gm_t6evimt84lndq t871;
                                    memset(&t871, 0, sizeof t871);
                                    GM_ST(uint8_t, ((uint8_t *)&t871 + 0), ((uint8_t)7ULL));
                                    GM_ST(void *, ((uint8_t *)&t871 + 16), t870);
                                    memset(&F.l176, 0, sizeof F.l176);
                                    ((uint8_t *)&F.l176)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l176 + 16), t871);
                                } else {
                                    gm_t6evimt84lndq t872;
                                    memset(&t872, 0, sizeof t872);
                                    GM_ST(uint8_t, ((uint8_t *)&t872 + 0), ((uint8_t)6ULL));
                                    memset(&F.l176, 0, sizeof F.l176);
                                    ((uint8_t *)&F.l176)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l176 + 16), t872);
                                }
                                memmove(gm_out, ((uint8_t *)&F.l176), 112);
                                return 2;
                            }
gm_lb105:;
                            {
                                uint8_t t873 = GM_LD(uint8_t, (((uint8_t *)&F.l55) + 0));
                                uint8_t t874 = (uint8_t)(t873 == ((uint8_t)0ULL));
                                if (!t874) {
                                    goto gm_lb106;
                                }
                                uint8_t t875 = F.l61;
                                uint8_t t876 = (uint8_t)!t875;
                                if (t876) {
                                    {
                                        void * t877 = F.l0;
                                        unsigned __int128 t878 = F.l56;
                                        gm_t88rcucg1b7uk t879 = F.l11;
                                        gm_tbil905j7kv47 t880;
                                        gm_f_big_of_1cq0qao_sso7d0d((void *)&t880, (void *)NULL, cx, NULL, t877, t878, t879);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        gm_b16_8 t881 = gm_f_to_decimal_8bshn5b_sso7d0d((void *)NULL, cx, NULL, &t880);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        F.l62 = t881;
                                    }
                                    {
                                        void * t882 = F.l0;
                                        gm_tl874t2atnlh3 t883 = F.l5;
                                        gm_b16_8 t884 = F.l62;
                                        unsigned __int128 t885 = F.l57;
                                        gm_tou0girmhri5g t886;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t886 + 0), t884);
                                        GM_ST(unsigned __int128, ((uint8_t *)&t886 + 16), t885);
                                        gm_b16_8 t887 = gm_f_format_0sujqbp_sso7d0d((void *)NULL, cx, NULL, &t886);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        gm_b16_8 t888 = GM_LD(gm_b16_8, ((uint8_t *)&t887));
                                        gm_t39uai1ajk3qv t889;
                                        gm_f_trap_jftbss6_sso7d0d((void *)&t889, (void *)NULL, cx, NULL, t882, t883, t888);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t889);
                                        return 2;
                                    }
                                }
                                goto gm_lb104;
                            }
gm_lb106:;
                            {
                                goto gm_lb104;
                            }
gm_lb107:;
                            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 164, 13);
                        }
gm_lb104:;
                        {
                            void * t890 = F.l0;
                            gm_t9qkh0rsooc8d t891 = F.l55;
                            gm_t88rcucg1b7uk t892 = F.l59;
                            gm_b16_8 t893;
                            GM_ST(void *, (uint8_t *)&t893, (void *)(gm_svpofgjtij7vj));
                            GM_ST(uintptr_t, (uint8_t *)&t893 + 8, (uintptr_t)(3));
                            gm_tl874t2atnlh3 t894 = F.l5;
                            gm_tbil905j7kv47 t895 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l58));
                            gm_f_fit_8hvi4bv_sso7d0d((void *)&F.l177, (void *)NULL, cx, NULL, t890, &t895, t891, t892, t893, t894);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t896 = (uint8_t)!((((uint8_t *)&F.l177))[0] != 0);
                        if (t896) {
                        } else {
                            gm_t39uai1ajk3qv t897 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l177) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t897);
                            return 2;
                        }
                        {
                            unsigned __int128 t898 = GM_LD(unsigned __int128, (((uint8_t *)&F.l177) + 16));
                            gm_t6evimt84lndq t899;
                            GM_ST(uint8_t, (uint8_t *)&t899 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t899 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t899 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t899 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t899 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t899 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t899 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t899 + 16), t898);
                            memset(&F.l174, 0, sizeof F.l174);
                            ((uint8_t *)&F.l174)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l174 + 16), t899);
                        }
                        goto gm_lb102;
                    }
gm_lb103:;
                    {
                        void * t900 = F.l0;
                        gm_tl874t2atnlh3 t901 = F.l5;
                        gm_b16_8 t902;
                        GM_ST(void *, (uint8_t *)&t902, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t902 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t903;
                        gm_f_unsupported_2seq49l((void *)&t903, t900, GM_CONV(gm_cseahvg8v7p0vs, t901), t902);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t903);
                        return 2;
                    }
                    F.l174 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb102:;
                memmove(((uint8_t *)&F.l173), ((uint8_t *)&F.l174), 112);
                goto gm_lb100;
            }
gm_lb101:;
            {
                void * t904 = F.l0;
                gm_tl874t2atnlh3 t905 = F.l5;
                gm_b16_8 t906;
                GM_ST(void *, (uint8_t *)&t906, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t906 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t907;
                gm_f_unsupported_2seq49l((void *)&t907, t904, GM_CONV(gm_cseahvg8v7p0vs, t905), t906);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t907);
                return 2;
            }
            F.l173 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb100:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l173), 112);
        return 3;
    }
gm_lb99:;
    {
        uint8_t t908 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t909 = (uint8_t)(t908 == ((uint8_t)23ULL));
        if (!t909) {
            goto gm_lb108;
        }
        {
            {
                uint8_t t910 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t911 = (uint8_t)(t910 == ((uint8_t)1ULL));
                if (!t911) {
                    goto gm_lb110;
                }
                double t912 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l63 = t912;
                {
                    double t913 = F.l63;
                    double t914 = F.l63;
                    uint8_t t915 = (!(t913 == t914));
                    gm_t6evimt84lndq t916;
                    memset(&t916, 0, sizeof t916);
                    GM_ST(uint8_t, ((uint8_t *)&t916 + 0), ((uint8_t)2ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t916 + 16), t915);
                    memset(&F.l178, 0, sizeof F.l178);
                    ((uint8_t *)&F.l178)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l178 + 16), t916);
                }
                goto gm_lb109;
            }
gm_lb110:;
            {
                void * t917 = F.l0;
                gm_tl874t2atnlh3 t918 = F.l5;
                gm_b16_8 t919;
                GM_ST(void *, (uint8_t *)&t919, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t919 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t920;
                gm_f_unsupported_2seq49l((void *)&t920, t917, GM_CONV(gm_cseahvg8v7p0vs, t918), t919);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t920);
                return 2;
            }
            F.l178 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb109:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l178), 112);
        return 3;
    }
gm_lb108:;
    {
        uint8_t t921 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t922 = (uint8_t)(t921 == ((uint8_t)24ULL));
        if (!t922) {
            goto gm_lb111;
        }
        {
            {
                uint8_t t923 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t924 = (uint8_t)(t923 == ((uint8_t)1ULL));
                if (!t924) {
                    goto gm_lb113;
                }
                double t925 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l64 = t925;
                double t926 = F.l64;
                double t927 = F.l64;
                uint8_t t928 = ((t926 == t927));
                if (t928) {
                    double t929 = F.l64;
                    double t930 = F.l64;
                    double t931 = (t929 - t930);
                    uint8_t t932 = (!(t931 == ((double)0e0)));
                    F.l180 = t932;
                } else {
                    F.l180 = ((uint8_t)0);
                }
                {
                    uint8_t t933 = F.l180;
                    gm_t6evimt84lndq t934;
                    memset(&t934, 0, sizeof t934);
                    GM_ST(uint8_t, ((uint8_t *)&t934 + 0), ((uint8_t)2ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t934 + 16), t933);
                    memset(&F.l179, 0, sizeof F.l179);
                    ((uint8_t *)&F.l179)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l179 + 16), t934);
                }
                goto gm_lb112;
            }
gm_lb113:;
            {
                void * t935 = F.l0;
                gm_tl874t2atnlh3 t936 = F.l5;
                gm_b16_8 t937;
                GM_ST(void *, (uint8_t *)&t937, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t937 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t938;
                gm_f_unsupported_2seq49l((void *)&t938, t935, GM_CONV(gm_cseahvg8v7p0vs, t936), t937);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t938);
                return 2;
            }
            F.l179 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb112:;
        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l179), 112);
        return 3;
    }
gm_lb111:;
    return 0;
#undef F
}
extern __attribute__((aligned(4))) uint8_t gm_f_bit_9c3d4rf(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) void gm_f_builtin_psq6ql3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_b16_8 a2, void * a3) {
    struct gm_fr_builtin_psq6ql3 F;
    GM_STACK_CHECK(&F, 18216u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    F.l3 = a3;
    switch (gm_c_builtin_psq6ql3_225(&F, env, cx, inst, gm_out)) {
    case 1:
        goto gm_lad;
    case 2:
        goto gm_fdone;
    }
    {
        {
            switch (gm_c_builtin_psq6ql3_298(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
            switch (gm_c_builtin_psq6ql3_619(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
            {
                {
                    uint8_t t939 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t940 = (uint8_t)(t939 == ((uint8_t)25ULL));
                    if (!t940) {
                        goto gm_lb114;
                    }
                    {
                        {
                            uint8_t t941 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t942 = (uint8_t)(t941 == ((uint8_t)1ULL));
                            if (!t942) {
                                goto gm_lb116;
                            }
                            double t943 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l65 = t943;
                            {
                                double t944 = F.l65;
                                double t945 = F.l65;
                                double t946 = (t944 - t945);
                                uint8_t t947 = ((t946 == ((double)0e0)));
                                gm_t6evimt84lndq t948;
                                memset(&t948, 0, sizeof t948);
                                GM_ST(uint8_t, ((uint8_t *)&t948 + 0), ((uint8_t)2ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t948 + 16), t947);
                                memset(&F.l181, 0, sizeof F.l181);
                                ((uint8_t *)&F.l181)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l181 + 16), t948);
                            }
                            goto gm_lb115;
                        }
gm_lb116:;
                        {
                            void * t949 = F.l0;
                            gm_tl874t2atnlh3 t950 = F.l5;
                            gm_b16_8 t951;
                            GM_ST(void *, (uint8_t *)&t951, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t951 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t952;
                            gm_f_unsupported_2seq49l((void *)&t952, t949, GM_CONV(gm_cseahvg8v7p0vs, t950), t951);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t952);
                            goto gm_fdone;
                        }
                        F.l181 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb115:;
                    memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l181), 112);
                    goto gm_lb7;
                }
gm_lb114:;
                {
                    uint8_t t953 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t954 = (uint8_t)(t953 == ((uint8_t)26ULL));
                    if (!t954) {
                        goto gm_lb117;
                    }
                    {
                        {
                            uint8_t t955 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t956 = (uint8_t)(t955 == ((uint8_t)1ULL));
                            if (!t956) {
                                goto gm_lb119;
                            }
                            double t957 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l66 = t957;
                            {
                                double t958 = F.l66;
                                uint64_t t959;
                                memset(&t959, 0, sizeof t959); memcpy(&t959, ((uint8_t *)&t958), sizeof t959 < 8 ? sizeof t959 : 8);
                                unsigned __int128 n960 = (unsigned __int128)((uint64_t)63ULL);
                                if (n960 >= 64) gm_trap_shift((uint64_t)n960, "u64", gm_srcicq0s9qknrke, 188, 19);
                                uint64_t t961 = (uint64_t)(t959 >> (int)n960);
                                uint8_t t962 = ((t961 == ((uint64_t)1ULL)));
                                gm_t6evimt84lndq t963;
                                memset(&t963, 0, sizeof t963);
                                GM_ST(uint8_t, ((uint8_t *)&t963 + 0), ((uint8_t)2ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t963 + 16), t962);
                                memset(&F.l182, 0, sizeof F.l182);
                                ((uint8_t *)&F.l182)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l182 + 16), t963);
                            }
                            goto gm_lb118;
                        }
gm_lb119:;
                        {
                            void * t964 = F.l0;
                            gm_tl874t2atnlh3 t965 = F.l5;
                            gm_b16_8 t966;
                            GM_ST(void *, (uint8_t *)&t966, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t966 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t967;
                            gm_f_unsupported_2seq49l((void *)&t967, t964, GM_CONV(gm_cseahvg8v7p0vs, t965), t966);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t967);
                            goto gm_fdone;
                        }
                        F.l182 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb118:;
                    memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l182), 112);
                    goto gm_lb7;
                }
gm_lb117:;
                {
                    uint8_t t968 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t969 = (uint8_t)(t968 == ((uint8_t)15ULL));
                    if (!t969) {
                        goto gm_lb120;
                    }
                    {
                        {
                            uint8_t t970 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t971 = (uint8_t)(t970 == ((uint8_t)10ULL));
                            if (!t971) {
                                goto gm_lb122;
                            }
                            uint32_t t972 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 16));
                            F.l67 = t972;
                            {
                                void * t973 = F.l0;
                                gm_t88rcucg1b7uk t974 = F.l11;
                                uint32_t t975 = F.l67;
                                gm_f_variant_tag_4pbamin((void *)&F.l184, t973, GM_CONV(gm_csguankko4lmhd, t974), t975);
                            }
                            uint8_t t976 = (uint8_t)((((uint8_t *)&F.l184))[48] != 0);
                            if (t976) {
                                memmove(((uint8_t *)&F.l68), ((uint8_t *)&F.l184), 48);
                            } else {
                                void * t977 = F.l0;
                                gm_tl874t2atnlh3 t978 = F.l5;
                                gm_b16_8 t979;
                                GM_ST(void *, (uint8_t *)&t979, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t979 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t980;
                                gm_f_unsupported_2seq49l((void *)&t980, t977, GM_CONV(gm_cseahvg8v7p0vs, t978), t979);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t980);
                                goto gm_fdone;
                            }
                            {
                                void * t981 = F.l0;
                                unsigned __int128 t982 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l68)));
                                void * t983 = F.l3;
                                gm_t88rcucg1b7uk t984 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t983));
                                unsigned __int128 t985 = gm_f_wrap_bt8r149(t981, t982, GM_CONV(gm_csguankko4lmhd, t984));
                                gm_t6evimt84lndq t986;
                                GM_ST(uint8_t, (uint8_t *)&t986 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t986 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t986 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t986 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t986 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t986 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t986 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t986 + 16), t985);
                                memset(&F.l183, 0, sizeof F.l183);
                                ((uint8_t *)&F.l183)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l183 + 16), t986);
                            }
                            goto gm_lb121;
                        }
gm_lb122:;
                        {
                            void * t987 = F.l0;
                            gm_tl874t2atnlh3 t988 = F.l5;
                            gm_b16_8 t989;
                            GM_ST(void *, (uint8_t *)&t989, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t989 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t990;
                            gm_f_unsupported_2seq49l((void *)&t990, t987, GM_CONV(gm_cseahvg8v7p0vs, t988), t989);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t990);
                            goto gm_fdone;
                        }
                        F.l183 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb121:;
                    memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l183), 112);
                    goto gm_lb7;
                }
gm_lb120:;
                {
                    {
                        {
                            uint8_t t991 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t992 = (uint8_t)(t991 == ((uint8_t)37ULL));
                            if (!t992) {
                                goto gm_lb125;
                            }
                            goto gm_lb124;
                        }
gm_lb125:;
                        {
                            uint8_t t993 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t994 = (uint8_t)(t993 == ((uint8_t)38ULL));
                            if (!t994) {
                                goto gm_lb126;
                            }
                            goto gm_lb124;
                        }
gm_lb126:;
                        {
                            uint8_t t995 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t996 = (uint8_t)(t995 == ((uint8_t)39ULL));
                            if (!t996) {
                                goto gm_lb127;
                            }
                            goto gm_lb124;
                        }
gm_lb127:;
                        {
                            uint8_t t997 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t998 = (uint8_t)(t997 == ((uint8_t)40ULL));
                            if (!t998) {
                                goto gm_lb128;
                            }
                            goto gm_lb124;
                        }
gm_lb128:;
                        goto gm_lb123;
                    }
gm_lb124:;
                    F.l69 = ((uint64_t)0ULL);
                    {
                        memset(&F.l70, 0, sizeof F.l70);
                    }
                    {
                        {
                            uint8_t t999 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1000 = (uint8_t)(t999 == ((uint8_t)3ULL));
                            if (!t1000) {
                                goto gm_lb130;
                            }
                            void * t1001 = GM_LD(void *, (((uint8_t *)&F.l10) + 16));
                            F.l71 = t1001;
                            void * t1002 = F.l71;
                            uint64_t t1003 = GM_LD(uint64_t, (((uint8_t *)t1002) + 8));
                            uint64_t t1004 = (uint64_t)t1003;
                            F.l69 = t1004;
                            goto gm_lb129;
                        }
gm_lb130:;
                        {
                            uint8_t t1005 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1006 = (uint8_t)(t1005 == ((uint8_t)5ULL));
                            if (!t1006) {
                                goto gm_lb131;
                            }
                            {
                                memmove(((uint8_t *)&F.l72), (((uint8_t *)&F.l10) + 16), 32);
                            }
                            uint64_t t1007 = GM_LD(uint64_t, (((uint8_t *)&F.l72) + 24));
                            F.l69 = t1007;
                            {
                                gm_tkaapcii86udk t1008 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&F.l72));
                                GM_ST(uint8_t, (uint8_t *)&F.l70 + 25, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l70 + 26, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l70 + 28, 0);
                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&F.l70), t1008);
                                ((uint8_t *)&F.l70)[24] = 1;
                            }
                            goto gm_lb129;
                        }
gm_lb131:;
                        {
                            void * t1009 = F.l0;
                            gm_tl874t2atnlh3 t1010 = F.l5;
                            gm_b16_8 t1011;
                            GM_ST(void *, (uint8_t *)&t1011, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t1011 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t1012;
                            gm_f_unsupported_2seq49l((void *)&t1012, t1009, GM_CONV(gm_cseahvg8v7p0vs, t1010), t1011);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1012);
                            goto gm_fdone;
                        }
gm_lb132:;
                        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 198, 13);
                    }
gm_lb129:;
                    {
                        {
                            uint8_t t1013 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t1014 = (uint8_t)(t1013 == ((uint8_t)39ULL));
                            if (!t1014) {
                                goto gm_lb134;
                            }
                            F.l74 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            goto gm_lb133;
                        }
gm_lb134:;
                        {
                            uint8_t t1015 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t1016 = (uint8_t)(t1015 == ((uint8_t)40ULL));
                            if (!t1016) {
                                goto gm_lb135;
                            }
                            uint64_t t1017 = F.l69;
                            __int128 t1018 = (__int128)t1017;
                            __int128 r1019; bool o1020 = __builtin_sub_overflow(t1018, ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)), &r1019);
                            if (o1020) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 208, 26);
                            __int128 t1021 = r1019;
                            F.l74 = t1021;
                            goto gm_lb133;
                        }
gm_lb135:;
                        {
                            {
                                {
                                    void * t1022 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t1023 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1023)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1023, gm_srcicq0s9qknrke, 210, 34);
                                    uint8_t t1024 = GM_LD(uint8_t, ((((uint8_t *)t1022) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                    uint8_t t1025 = (uint8_t)(t1024 == ((uint8_t)0ULL));
                                    if (!t1025) {
                                        goto gm_lb138;
                                    }
                                    unsigned __int128 t1026 = GM_LD(unsigned __int128, ((((uint8_t *)t1022) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                                    F.l73 = t1026;
                                    void * t1027 = F.l0;
                                    unsigned __int128 t1028 = F.l73;
                                    void * t1029 = GM_LD(void *, ((uint8_t *)&F.l2));
                                    uint64_t t1030 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1030)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1030, gm_srcicq0s9qknrke, 211, 39);
                                    gm_t88rcucg1b7uk t1031 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1029) + (uintptr_t)((uint64_t)1ULL) * 88));
                                    __int128 t1032 = gm_f_int_value_6hmh8tj(t1027, t1028, GM_CONV(gm_csguankko4lmhd, t1031));
                                    F.l185 = t1032;
                                    goto gm_lb137;
                                }
gm_lb138:;
                                {
                                    void * t1033 = F.l0;
                                    gm_tl874t2atnlh3 t1034 = F.l5;
                                    gm_b16_8 t1035;
                                    GM_ST(void *, (uint8_t *)&t1035, (void *)(gm_sv7lsha1e0i8r));
                                    GM_ST(uintptr_t, (uint8_t *)&t1035 + 8, (uintptr_t)(12));
                                    gm_t39uai1ajk3qv t1036;
                                    gm_f_unsupported_2seq49l((void *)&t1036, t1033, GM_CONV(gm_cseahvg8v7p0vs, t1034), t1035);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1036);
                                    goto gm_fdone;
                                }
                                F.l185 = ((__int128)0);
                            }
gm_lb137:;
                            __int128 t1037 = F.l185;
                            F.l74 = t1037;
                            goto gm_lb133;
                        }
gm_lb136:;
                        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 206, 23);
                    }
gm_lb133:;
                    __int128 t1038 = F.l74;
                    uint8_t t1039 = (t1038 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                    if (t1039) {
                        F.l186 = ((uint8_t)1);
                    } else {
                        __int128 t1040 = F.l74;
                        uint64_t t1041 = F.l69;
                        __int128 t1042 = (__int128)t1041;
                        uint8_t t1043 = (t1040 >= t1042);
                        F.l186 = t1043;
                    }
                    uint8_t t1044 = F.l186;
                    if (t1044) {
                        gm_t6evimt84lndq t1045;
                        memset(&t1045, 0, sizeof t1045);
                        GM_ST(uint8_t, ((uint8_t *)&t1045 + 0), ((uint8_t)6ULL));
                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1045);
                        goto gm_fdone;
                    }
                    __int128 t1046 = F.l74;
                    uint64_t t1047 = (uint64_t)t1046;
                    F.l75 = t1047;
                    gm_t15hmfia7l7vj t1048 = F.l1;
                    uint8_t t1049 = GM_LD(uint8_t, (((uint8_t *)&t1048) + 0));
                    uint8_t t1050 = (uint8_t)((t1049 == ((uint8_t)38ULL)));
                    gm_t15hmfia7l7vj t1051;
                    GM_ST(uint8_t, (uint8_t *)&t1051 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t1051 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1051 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1051 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t1051 + 0), ((uint8_t)38ULL));
                    if (t1050) {
                        {
                            {
                                uint8_t t1052 = (uint8_t)((((uint8_t *)&F.l70))[24] != 0);
                                if (!t1052) {
                                    goto gm_lb140;
                                }
                                {
                                    memmove(((uint8_t *)&F.l76), ((uint8_t *)&F.l70), 24);
                                }
                                {
                                    uint64_t t1053 = F.l75;
                                    gm_tkaapcii86udk t1054;
                                    gm_f_offset_nkn711s((void *)&t1054, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l76)), t1053);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6evimt84lndq t1055;
                                    GM_ST(uint8_t, (uint8_t *)&t1055 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t1055 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t1055 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t1055 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t1055 + 40, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t1055 + 0), ((uint8_t)4ULL));
                                    GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1055 + 16), t1054);
                                    void * t1056 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t1055, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ka997j1pdm7)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6evimt84lndq t1057;
                                    memset(&t1057, 0, sizeof t1057);
                                    GM_ST(uint8_t, ((uint8_t *)&t1057 + 0), ((uint8_t)7ULL));
                                    GM_ST(void *, ((uint8_t *)&t1057 + 16), t1056);
                                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1057);
                                    goto gm_fdone;
                                }
                            }
gm_lb140:;
                        }
gm_lb139:;
                        {
                            void * t1058 = F.l0;
                            void * t1059 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t1060 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t1060)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t1060, gm_srcicq0s9qknrke, 218, 36);
                            void * t1061 = (void *)(((uint8_t *)t1059) + (uintptr_t)((uint64_t)0ULL) * 88);
                            gm_f_place_9889dgp((void *)&F.l187, (void *)NULL, cx, NULL, t1058, t1061);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t1062 = (uint8_t)!((((uint8_t *)&F.l187))[0] != 0);
                        if (t1062) {
                        } else {
                            gm_t39uai1ajk3qv t1063 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l187) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1063);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l77), (((uint8_t *)&F.l187) + 16), 24);
                        }
                        {
                            void * t1064 = GM_LD(void *, ((uint8_t *)&F.l77));
                            gm_b16_8 t1065 = GM_LD(gm_b16_8, (((uint8_t *)&F.l77) + 8));
                            uint64_t t1066 = F.l75;
                            gm_b16_8 t1067 = gm_f_append_sajo2rq((void *)NULL, cx, NULL, t1065, t1066);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tkaapcii86udk t1068;
                            GM_ST(void *, ((uint8_t *)&t1068 + 0), t1064);
                            GM_ST(gm_b16_8, ((uint8_t *)&t1068 + 8), t1067);
                            gm_t6evimt84lndq t1069;
                            GM_ST(uint8_t, (uint8_t *)&t1069 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1069 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t1069 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1069 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1069 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1069 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1069 + 16), t1068);
                            void * t1070 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t1069, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kkficfa4906)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6evimt84lndq t1071;
                            memset(&t1071, 0, sizeof t1071);
                            GM_ST(uint8_t, ((uint8_t *)&t1071 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t1071 + 16), t1070);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1071);
                            goto gm_fdone;
                        }
                    }
                    {
                        {
                            uint8_t t1072 = (uint8_t)((((uint8_t *)&F.l70))[24] != 0);
                            if (!t1072) {
                                goto gm_lb142;
                            }
                            {
                                memmove(((uint8_t *)&F.l78), ((uint8_t *)&F.l70), 24);
                            }
                            {
                                void * t1073 = F.l0;
                                uint64_t t1074 = F.l75;
                                gm_tkaapcii86udk t1075;
                                gm_f_offset_nkn711s((void *)&t1075, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l78)), t1074);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_load_nf7o5kl((void *)&F.l80, t1073, &t1075);
                            }
                            goto gm_lb141;
                        }
gm_lb142:;
                        {
                            {
                                uint8_t t1076 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                uint8_t t1077 = (uint8_t)(t1076 == ((uint8_t)3ULL));
                                if (!t1077) {
                                    goto gm_lb144;
                                }
                                void * t1078 = GM_LD(void *, (((uint8_t *)&F.l10) + 16));
                                F.l79 = t1078;
                                void * t1079 = F.l79;
                                void * t1080 = GM_LD(void *, ((uint8_t *)t1079));
                                uint64_t t1081 = GM_LD(uint64_t, (((uint8_t *)t1079) + 8));
                                uint64_t t1082 = F.l75;
                                uint64_t t1083 = (uint64_t)t1082;
                                if ((uintptr_t)t1083 >= (uintptr_t)(t1081)) gm_trap_index((uintptr_t)t1083, t1081, gm_srcicq0s9qknrke, 223, 17);
                                memmove(((uint8_t *)&F.l188), (((uint8_t *)t1080) + (uintptr_t)t1083 * 48), 48);
                                goto gm_lb143;
                            }
gm_lb144:;
                            {
                                void * t1084 = F.l0;
                                gm_tl874t2atnlh3 t1085 = F.l5;
                                gm_b16_8 t1086;
                                GM_ST(void *, (uint8_t *)&t1086, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t1086 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t1087;
                                gm_f_unsupported_2seq49l((void *)&t1087, t1084, GM_CONV(gm_cseahvg8v7p0vs, t1085), t1086);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1087);
                                goto gm_fdone;
                            }
                            F.l188 = GM_ZERO(gm_t6evimt84lndq);
                        }
gm_lb143:;
                        memmove(((uint8_t *)&F.l80), ((uint8_t *)&F.l188), 48);
                    }
gm_lb141:;
                    {
                        gm_t6evimt84lndq t1088;
                        gm_f_copy_nk4jid6((void *)&t1088, (void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)&F.l80)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t1089 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t1088, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kljsjmkahn1)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6evimt84lndq t1090;
                        memset(&t1090, 0, sizeof t1090);
                        GM_ST(uint8_t, ((uint8_t *)&t1090 + 0), ((uint8_t)7ULL));
                        GM_ST(void *, ((uint8_t *)&t1090 + 16), t1089);
                        memset(&F.l127, 0, sizeof F.l127);
                        ((uint8_t *)&F.l127)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l127 + 16), t1090);
                    }
                    goto gm_lb7;
                }
gm_lb123:;
                {
                    uint8_t t1091 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1092 = (uint8_t)(t1091 == ((uint8_t)36ULL));
                    if (!t1092) {
                        goto gm_lb145;
                    }
                    {
                        gm_t6evimt84lndq t1093 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        memset(&F.l127, 0, sizeof F.l127);
                        ((uint8_t *)&F.l127)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l127 + 16), t1093);
                    }
                    goto gm_lb7;
                }
gm_lb145:;
                {
                    uint8_t t1094 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1095 = (uint8_t)(t1094 == ((uint8_t)86ULL));
                    if (!t1095) {
                        goto gm_lb146;
                    }
                    {
                        {
                            uint8_t t1096 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1097 = (uint8_t)(t1096 == ((uint8_t)5ULL));
                            if (!t1097) {
                                goto gm_lb148;
                            }
                            {
                                memmove(((uint8_t *)&F.l81), (((uint8_t *)&F.l10) + 16), 32);
                            }
                            {
                                {
                                    {
                                        void * t1098 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t1099 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1099)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1099, gm_srcicq0s9qknrke, 230, 25);
                                        uint8_t t1100 = GM_LD(uint8_t, ((((uint8_t *)t1098) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                        uint8_t t1101 = (uint8_t)(t1100 == ((uint8_t)5ULL));
                                        if (!t1101) {
                                            goto gm_lb150;
                                        }
                                        memmove(((uint8_t *)&F.l82), ((((uint8_t *)t1098) + (uintptr_t)((uint64_t)1ULL) * 48) + 16), 32);
                                    }
                                    {
                                        gm_trqfvmjtt4sij t1102;
                                        gm_f_list_0202sdh_2((void *)&t1102, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l83 = t1102;
                                    }
                                    F.l85 = ((uint64_t)0ULL);
                                    uint64_t t1103 = GM_LD(uint64_t, (((uint8_t *)&F.l82) + 24));
                                    F.l84 = t1103;
                                    {
                                        for (;;) {
                                            uint64_t t1105 = F.l85;
                                            uint64_t t1106 = F.l84;
                                            uint8_t t1107 = (t1105 < t1106);
                                            if (!t1107) {
                                                goto gm_lb151;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t1108 = F.l85;
                                                        F.l86 = t1108;
                                                        {
                                                            void * t1109 = (void *)((uint8_t *)&F.l83);
                                                            void * t1110 = F.l0;
                                                            uint64_t t1111 = F.l86;
                                                            gm_tkaapcii86udk t1112;
                                                            gm_f_offset_nkn711s((void *)&t1112, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l82)), t1111);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1104;
                                                            }
                                                            gm_t6evimt84lndq t1113;
                                                            gm_f_load_nf7o5kl((void *)&t1113, t1110, &t1112);
                                                            gm_t6evimt84lndq t1114;
                                                            gm_f_copy_nk4jid6((void *)&t1114, (void *)NULL, cx, NULL, &t1113);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1104;
                                                            }
                                                            gm_b0_1 t1115 = gm_f_push_0pgacsj_2((void *)NULL, cx, NULL, t1109, &t1114);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1104;
                                                            }
                                                        }
                                                        goto gm_lb154;
                                                    }
gm_lb155:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 233, 13);
                                                }
gm_lb154:;
                                            }
gm_lb153:;
                                            uint64_t t1116 = F.l85;
                                            uint64_t t1117 = (uint64_t)((uint64_t)t1116 + (uint64_t)((uint64_t)1ULL));
                                            F.l85 = t1117;
                                        }
                                    }
                                    goto gm_ls1118;
gm_ll1104:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb151; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb153; }
                                    }
                                    goto gm_lad;
gm_ls1118:;
gm_lb151:;
                                    gm_b16_8 t1119 = GM_LD(gm_b16_8, ((uint8_t *)&F.l83));
                                    gm_b16_8 t1120 = GM_LD(gm_b16_8, ((uint8_t *)&t1119));
                                    F.l87 = t1120;
                                    F.l88 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t1122 = F.l88;
                                            uint64_t t1123 = GM_LD(uint64_t, (((uint8_t *)&F.l87) + 8));
                                            uint8_t t1124 = (t1122 < t1123);
                                            if (!t1124) {
                                                goto gm_lb156;
                                            }
                                            {
                                                {
                                                    uint64_t t1125 = F.l88;
                                                    void * t1126 = GM_LD(void *, ((uint8_t *)&F.l87));
                                                    uint64_t t1127 = GM_LD(uint64_t, (((uint8_t *)&F.l87) + 8));
                                                    uint64_t t1128 = F.l88;
                                                    gm_t6evimt84lndq t1129 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t1126) + (uintptr_t)t1128 * 48));
                                                    GM_ST(uint64_t, (uint8_t *)&F.l191 + 8, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&F.l191 + 0), t1125);
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l191 + 16), t1129);
                                                }
                                                {
                                                    {
                                                        uint64_t t1130 = GM_LD(uint64_t, ((uint8_t *)&F.l191));
                                                        F.l89 = t1130;
                                                        {
                                                            memmove(((uint8_t *)&F.l90), (((uint8_t *)&F.l191) + 16), 48);
                                                        }
                                                        {
                                                            void * t1131 = F.l0;
                                                            uint64_t t1132 = F.l89;
                                                            gm_tkaapcii86udk t1133 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&F.l81));
                                                            uint64_t t1134 = (uint64_t)t1132;
                                                            gm_tkaapcii86udk t1135;
                                                            gm_f_offset_nkn711s((void *)&t1135, (void *)NULL, cx, NULL, &t1133, t1134);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1121;
                                                            }
                                                            gm_tl874t2atnlh3 t1136 = F.l5;
                                                            gm_t6evimt84lndq t1137 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l90));
                                                            gm_f_store_kejn5q1((void *)&F.l192, (void *)NULL, cx, NULL, t1131, &t1135, &t1137, t1136);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1121;
                                                            }
                                                        }
                                                        uint8_t t1138 = (uint8_t)!((((uint8_t *)&F.l192))[0] != 0);
                                                        if (t1138) {
                                                        } else {
                                                            gm_t39uai1ajk3qv t1139 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l192) + 16));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1139);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb159;
                                                    }
gm_lb160:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 234, 13);
                                                }
gm_lb159:;
                                            }
gm_lb158:;
                                            uint64_t t1140 = F.l88;
                                            uint64_t t1141 = (uint64_t)((uint64_t)t1140 + (uint64_t)((uint64_t)1ULL));
                                            F.l88 = t1141;
                                        }
                                    }
                                    goto gm_ls1142;
gm_ll1121:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb156; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb158; }
                                    }
                                    goto gm_lad;
gm_ls1142:;
gm_lb156:;
                                    {
                                        gm_t6evimt84lndq t1143;
                                        gm_f_unit_value_evae6mr((void *)&t1143, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        memset(&F.l190, 0, sizeof F.l190);
                                        ((uint8_t *)&F.l190)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l190 + 16), t1143);
                                    }
                                    goto gm_lb149;
                                }
gm_lb150:;
                                {
                                    void * t1144 = F.l0;
                                    gm_tl874t2atnlh3 t1145 = F.l5;
                                    gm_b16_8 t1146;
                                    GM_ST(void *, (uint8_t *)&t1146, (void *)(gm_su1oqg46rlg2d));
                                    GM_ST(uintptr_t, (uint8_t *)&t1146 + 8, (uintptr_t)(9));
                                    gm_t39uai1ajk3qv t1147;
                                    gm_f_unsupported_2seq49l((void *)&t1147, t1144, GM_CONV(gm_cseahvg8v7p0vs, t1145), t1146);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1147);
                                    goto gm_fdone;
                                }
                                F.l190 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
gm_lb149:;
                            {
                                memmove(((uint8_t *)&F.l189), ((uint8_t *)&F.l190), 112);
                            }
                            goto gm_lb147;
                        }
gm_lb148:;
                        {
                            void * t1148 = F.l0;
                            gm_tl874t2atnlh3 t1149 = F.l5;
                            gm_b16_8 t1150;
                            GM_ST(void *, (uint8_t *)&t1150, (void *)(gm_su1oqg46rlg2d));
                            GM_ST(uintptr_t, (uint8_t *)&t1150 + 8, (uintptr_t)(9));
                            gm_t39uai1ajk3qv t1151;
                            gm_f_unsupported_2seq49l((void *)&t1151, t1148, GM_CONV(gm_cseahvg8v7p0vs, t1149), t1150);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1151);
                            goto gm_fdone;
                        }
                        F.l189 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb147:;
                    memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l189), 112);
                    goto gm_lb7;
                }
gm_lb146:;
                {
                    uint8_t t1152 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1153 = (uint8_t)(t1152 == ((uint8_t)9ULL));
                    if (!t1153) {
                        goto gm_lb161;
                    }
                    {
                        gm_t6evimt84lndq t1154 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        memset(&F.l127, 0, sizeof F.l127);
                        ((uint8_t *)&F.l127)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l127 + 16), t1154);
                    }
                    goto gm_lb7;
                }
gm_lb161:;
                {
                    uint8_t t1155 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1156 = (uint8_t)(t1155 == ((uint8_t)10ULL));
                    if (!t1156) {
                        goto gm_lb162;
                    }
                    {
                        void * t1157 = F.l0;
                        gm_tl874t2atnlh3 t1158 = F.l5;
                        gm_b16_8 t1159;
                        GM_ST(void *, (uint8_t *)&t1159, (void *)(gm_s3hk0qho201np));
                        GM_ST(uintptr_t, (uint8_t *)&t1159 + 8, (uintptr_t)(109));
                        gm_t39uai1ajk3qv t1160;
                        gm_f_no_address_pa23074((void *)&t1160, (void *)NULL, cx, NULL, t1157, t1158, t1159);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&F.l127 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l127 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l127 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l127 + 8, 0);
                        ((uint8_t *)&F.l127)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l127 + 16), t1160);
                    }
                    goto gm_lb7;
                }
gm_lb162:;
                {
                    uint8_t t1161 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1162 = (uint8_t)(t1161 == ((uint8_t)14ULL));
                    if (!t1162) {
                        goto gm_lb163;
                    }
                    {
                        {
                            uint8_t t1163 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1164 = (uint8_t)(t1163 == ((uint8_t)0ULL));
                            if (!t1164) {
                                goto gm_lb165;
                            }
                            unsigned __int128 t1165 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                            F.l91 = t1165;
                            unsigned __int128 t1166 = F.l91;
                            uint8_t t1167 = ((t1166 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                            if (t1167) {
                                gm_t6evimt84lndq t1168;
                                memset(&t1168, 0, sizeof t1168);
                                GM_ST(uint8_t, ((uint8_t *)&t1168 + 0), ((uint8_t)6ULL));
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1168);
                                goto gm_fdone;
                            }
                            {
                                gm_trqfvmjtt4sij t1169;
                                gm_f_list_kl0t9m0((void *)&t1169, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l92 = t1169;
                            }
                            void * t1170 = (void *)((uint8_t *)&F.l92);
                            gm_b0_1 t1171 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t1170, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                gm_t6evimt84lndq t1172;
                                gm_f_unit_value_evae6mr((void *)&t1172, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tjoi8o798ne9k t1173;
                                GM_ST(uint8_t, (uint8_t *)&t1173 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1173 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1173 + 52, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1173 + 56, 0);
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&t1173 + 0), t1172);
                                GM_ST(uint8_t, ((uint8_t *)&t1173 + 48), ((uint8_t)1));
                                void * t1174 = gm_f_new_15vqrvd((void *)NULL, cx, NULL, &t1173, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k9e77sirqdh)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t1175 = GM_LD(gm_b16_8, ((uint8_t *)&F.l92));
                                gm_b16_8 t1176 = GM_LD(gm_b16_8, ((uint8_t *)&t1175));
                                gm_tkaapcii86udk t1177;
                                GM_ST(void *, ((uint8_t *)&t1177 + 0), t1174);
                                GM_ST(gm_b16_8, ((uint8_t *)&t1177 + 8), t1176);
                                gm_t6evimt84lndq t1178;
                                GM_ST(uint8_t, (uint8_t *)&t1178 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1178 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1178 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1178 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1178 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1178 + 0), ((uint8_t)4ULL));
                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1178 + 16), t1177);
                                void * t1179 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t1178, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kpkad8jkh61)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6evimt84lndq t1180;
                                memset(&t1180, 0, sizeof t1180);
                                GM_ST(uint8_t, ((uint8_t *)&t1180 + 0), ((uint8_t)7ULL));
                                GM_ST(void *, ((uint8_t *)&t1180 + 16), t1179);
                                memset(&F.l193, 0, sizeof F.l193);
                                ((uint8_t *)&F.l193)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l193 + 16), t1180);
                            }
                            goto gm_lb164;
                        }
gm_lb165:;
                        {
                            void * t1181 = F.l0;
                            gm_tl874t2atnlh3 t1182 = F.l5;
                            gm_b16_8 t1183;
                            GM_ST(void *, (uint8_t *)&t1183, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t1183 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t1184;
                            gm_f_unsupported_2seq49l((void *)&t1184, t1181, GM_CONV(gm_cseahvg8v7p0vs, t1182), t1183);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1184);
                            goto gm_fdone;
                        }
                        F.l193 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb164:;
                    memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l193), 112);
                    goto gm_lb7;
                }
gm_lb163:;
                {
                    uint8_t t1185 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1186 = (uint8_t)(t1185 == ((uint8_t)8ULL));
                    if (!t1186) {
                        goto gm_lb166;
                    }
                    {
                        void * t1187 = F.l0;
                        gm_t88rcucg1b7uk t1188 = F.l11;
                        void * t1189 = F.l3;
                        gm_t88rcucg1b7uk t1190 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1189));
                        gm_tl874t2atnlh3 t1191 = F.l5;
                        gm_t6evimt84lndq t1192 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        gm_f_reinterpret_jmr6jts((void *)&F.l127, (void *)NULL, cx, NULL, t1187, &t1192, t1188, t1190, t1191);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb7;
                }
gm_lb166:;
                {
                    uint8_t t1193 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1194 = (uint8_t)(t1193 == ((uint8_t)27ULL));
                    if (!t1194) {
                        goto gm_lb167;
                    }
                    {
                        {
                            uint8_t t1195 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1196 = (uint8_t)(t1195 == ((uint8_t)1ULL));
                            if (!t1196) {
                                goto gm_lb169;
                            }
                            double t1197 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l93 = t1197;
                            {
                                void * t1198 = F.l0;
                                double t1199 = F.l93;
                                double t1200 = (double)(__builtin_sqrt(t1199));
                                void * t1201 = F.l3;
                                gm_t88rcucg1b7uk t1202 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1201));
                                gm_f_round_float_saju9fu((void *)&F.l195, t1198, t1200, GM_CONV(gm_csguankko4lmhd, t1202));
                            }
                            uint8_t t1203 = (uint8_t)!((((uint8_t *)&F.l195))[0] != 0);
                            if (t1203) {
                            } else {
                                gm_t39uai1ajk3qv t1204 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l195) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1204);
                                goto gm_fdone;
                            }
                            {
                                double t1205 = GM_LD(double, (((uint8_t *)&F.l195) + 16));
                                gm_t6evimt84lndq t1206;
                                memset(&t1206, 0, sizeof t1206);
                                GM_ST(uint8_t, ((uint8_t *)&t1206 + 0), ((uint8_t)1ULL));
                                GM_ST(double, ((uint8_t *)&t1206 + 16), t1205);
                                memset(&F.l194, 0, sizeof F.l194);
                                ((uint8_t *)&F.l194)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l194 + 16), t1206);
                            }
                            goto gm_lb168;
                        }
gm_lb169:;
                        {
                            void * t1207 = F.l0;
                            gm_tl874t2atnlh3 t1208 = F.l5;
                            gm_b16_8 t1209;
                            GM_ST(void *, (uint8_t *)&t1209, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t1209 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t1210;
                            gm_f_unsupported_2seq49l((void *)&t1210, t1207, GM_CONV(gm_cseahvg8v7p0vs, t1208), t1209);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1210);
                            goto gm_fdone;
                        }
                        F.l194 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb168:;
                    memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l194), 112);
                    goto gm_lb7;
                }
gm_lb167:;
                {
                    {
                        {
                            {
                                uint8_t t1211 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1212 = (uint8_t)(t1211 == ((uint8_t)29ULL));
                                if (!t1212) {
                                    goto gm_lb172;
                                }
                                goto gm_lb171;
                            }
gm_lb172:;
                            {
                                uint8_t t1213 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1214 = (uint8_t)(t1213 == ((uint8_t)30ULL));
                                if (!t1214) {
                                    goto gm_lb173;
                                }
                                goto gm_lb171;
                            }
gm_lb173:;
                            {
                                uint8_t t1215 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1216 = (uint8_t)(t1215 == ((uint8_t)31ULL));
                                if (!t1216) {
                                    goto gm_lb174;
                                }
                                goto gm_lb171;
                            }
gm_lb174:;
                            {
                                uint8_t t1217 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1218 = (uint8_t)(t1217 == ((uint8_t)32ULL));
                                if (!t1218) {
                                    goto gm_lb175;
                                }
                                goto gm_lb171;
                            }
gm_lb175:;
                            {
                                uint8_t t1219 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1220 = (uint8_t)(t1219 == ((uint8_t)35ULL));
                                if (!t1220) {
                                    goto gm_lb176;
                                }
                                goto gm_lb171;
                            }
gm_lb176:;
                            {
                                uint8_t t1221 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1222 = (uint8_t)(t1221 == ((uint8_t)33ULL));
                                if (!t1222) {
                                    goto gm_lb177;
                                }
                                goto gm_lb171;
                            }
gm_lb177:;
                            {
                                uint8_t t1223 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1224 = (uint8_t)(t1223 == ((uint8_t)34ULL));
                                if (!t1224) {
                                    goto gm_lb178;
                                }
                                goto gm_lb171;
                            }
gm_lb178:;
                            goto gm_lb170;
                        }
gm_lb171:;
                        {
                            {
                                {
                                    {
                                        uint8_t t1225 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                        uint8_t t1226 = (uint8_t)(t1225 == ((uint8_t)0ULL));
                                        if (!t1226) {
                                            goto gm_lb180;
                                        }
                                        unsigned __int128 t1227 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                                        F.l94 = t1227;
                                        void * t1228 = F.l0;
                                        gm_t88rcucg1b7uk t1229 = F.l11;
                                        gm_ttovhfee8mf28 t1230 = gm_f_int_info_2r9qb5n(t1228, GM_CONV(gm_csguankko4lmhd, t1229));
                                        F.l95 = t1230;
                                        uint32_t t1231 = GM_LD(uint32_t, (((uint8_t *)&F.l95) + 4));
                                        F.l96 = t1231;
                                        unsigned __int128 t1232 = F.l94;
                                        uint32_t t1233 = F.l96;
                                        unsigned __int128 t1234 = gm_f_mask_gbhl4hp(t1233);
                                        unsigned __int128 t1235 = (unsigned __int128)(t1232 & t1234);
                                        F.l97 = t1235;
                                        gm_closure t1236 = ((gm_closure){(void *)gm_f_bit_9c3d4rf, (void *)&F.h, cx});
                                        F.l98 = t1236;
                                        F.l99 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                        {
                                            {
                                                {
                                                    uint8_t t1237 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1238 = (uint8_t)(t1237 == ((uint8_t)29ULL));
                                                    if (!t1238) {
                                                        goto gm_lb182;
                                                    }
                                                    F.l100 = ((uint32_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint32_t t1240 = F.l100;
                                                            uint32_t t1241 = F.l96;
                                                            uint8_t t1242 = (t1240 < t1241);
                                                            if (!t1242) {
                                                                goto gm_lb183;
                                                            }
                                                            gm_closure t1243 = F.l98;
                                                            uint32_t t1244 = F.l96;
                                                            uint32_t x1247 = t1244;
                                                            uint32_t r1245 = (uint32_t)(x1247 - ((uint32_t)1ULL)); bool o1246 = r1245 > x1247;
                                                            if (o1246) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 264, 45);
                                                            uint32_t t1248 = r1245;
                                                            uint32_t t1249 = F.l100;
                                                            uint32_t x1252 = t1248;
                                                            uint32_t r1250 = (uint32_t)(x1252 - t1249); bool o1251 = r1250 > x1252;
                                                            if (o1251) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 264, 45);
                                                            uint32_t t1253 = r1250;
                                                            gm_closure t1254 = t1243;
                                                            gm_node *ccx1255 = t1254.cx;
                                                            void * t1256 = t1254.code;
                                                            uint8_t t1257;
                                                            if (GM_PTR_TAGGED(t1256)) {
                                                                t1257 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1256))(t1253);
                                                            } else {
                                                                t1257 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1256)(t1254.env, ccx1255, NULL, t1253);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1239;
                                                            }
                                                            uint8_t t1258 = (uint8_t)!t1257;
                                                            if (!t1258) {
                                                                goto gm_lb183;
                                                            }
                                                            {
                                                                uint32_t t1259 = F.l100;
                                                                uint32_t r1260; bool o1261 = __builtin_add_overflow(t1259, ((uint32_t)1ULL), &r1260);
                                                                if (o1261) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 264, 58);
                                                                uint32_t t1262 = r1260;
                                                                F.l100 = t1262;
                                                            }
gm_lb185:;
                                                        }
                                                    }
                                                    goto gm_ls1263;
gm_ll1239:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb183; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb185; }
                                                    }
                                                    goto gm_lad;
gm_ls1263:;
gm_lb183:;
                                                    {
                                                        uint32_t t1264 = F.l100;
                                                        unsigned __int128 t1265 = (unsigned __int128)t1264;
                                                        gm_t6evimt84lndq t1266;
                                                        GM_ST(uint8_t, (uint8_t *)&t1266 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1266 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1266 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1266 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1266 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1266 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1266 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1266 + 16), t1265);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1266);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb182:;
                                                {
                                                    uint8_t t1267 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1268 = (uint8_t)(t1267 == ((uint8_t)30ULL));
                                                    if (!t1268) {
                                                        goto gm_lb186;
                                                    }
                                                    F.l101 = ((uint32_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint32_t t1270 = F.l101;
                                                            uint32_t t1271 = F.l96;
                                                            uint8_t t1272 = (t1270 < t1271);
                                                            if (!t1272) {
                                                                goto gm_lb187;
                                                            }
                                                            gm_closure t1273 = F.l98;
                                                            uint32_t t1274 = F.l101;
                                                            gm_closure t1275 = t1273;
                                                            gm_node *ccx1276 = t1275.cx;
                                                            void * t1277 = t1275.code;
                                                            uint8_t t1278;
                                                            if (GM_PTR_TAGGED(t1277)) {
                                                                t1278 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1277))(t1274);
                                                            } else {
                                                                t1278 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1277)(t1275.env, ccx1276, NULL, t1274);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1269;
                                                            }
                                                            uint8_t t1279 = (uint8_t)!t1278;
                                                            if (!t1279) {
                                                                goto gm_lb187;
                                                            }
                                                            {
                                                                uint32_t t1280 = F.l101;
                                                                uint32_t r1281; bool o1282 = __builtin_add_overflow(t1280, ((uint32_t)1ULL), &r1281);
                                                                if (o1282) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 269, 50);
                                                                uint32_t t1283 = r1281;
                                                                F.l101 = t1283;
                                                            }
gm_lb189:;
                                                        }
                                                    }
                                                    goto gm_ls1284;
gm_ll1269:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb187; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb189; }
                                                    }
                                                    goto gm_lad;
gm_ls1284:;
gm_lb187:;
                                                    {
                                                        uint32_t t1285 = F.l101;
                                                        unsigned __int128 t1286 = (unsigned __int128)t1285;
                                                        gm_t6evimt84lndq t1287;
                                                        GM_ST(uint8_t, (uint8_t *)&t1287 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1287 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1287 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1287 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1287 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1287 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1287 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1287 + 16), t1286);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1287);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb186:;
                                                {
                                                    uint8_t t1288 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1289 = (uint8_t)(t1288 == ((uint8_t)31ULL));
                                                    if (!t1289) {
                                                        goto gm_lb190;
                                                    }
                                                    F.l102 = ((uint32_t)0ULL);
                                                    F.l104 = ((uint32_t)0ULL);
                                                    uint32_t t1290 = F.l96;
                                                    F.l103 = t1290;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1292 = F.l104;
                                                            uint32_t t1293 = F.l103;
                                                            uint8_t t1294 = (t1292 < t1293);
                                                            if (!t1294) {
                                                                goto gm_lb191;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1295 = F.l104;
                                                                        F.l105 = t1295;
                                                                        gm_closure t1296 = F.l98;
                                                                        uint32_t t1297 = F.l105;
                                                                        gm_closure t1298 = t1296;
                                                                        gm_node *ccx1299 = t1298.cx;
                                                                        void * t1300 = t1298.code;
                                                                        uint8_t t1301;
                                                                        if (GM_PTR_TAGGED(t1300)) {
                                                                            t1301 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1300))(t1297);
                                                                        } else {
                                                                            t1301 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1300)(t1298.env, ccx1299, NULL, t1297);
                                                                        }
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll1291;
                                                                        }
                                                                        if (t1301) {
                                                                            uint32_t t1302 = F.l102;
                                                                            uint32_t r1303; bool o1304 = __builtin_add_overflow(t1302, ((uint32_t)1ULL), &r1303);
                                                                            if (o1304) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 275, 37);
                                                                            uint32_t t1305 = r1303;
                                                                            F.l102 = t1305;
                                                                        }
                                                                        goto gm_lb194;
                                                                    }
gm_lb195:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 274, 21);
                                                                }
gm_lb194:;
                                                            }
gm_lb193:;
                                                            uint32_t t1306 = F.l104;
                                                            uint32_t t1307 = (uint32_t)((uint32_t)t1306 + (uint32_t)((uint32_t)1ULL));
                                                            F.l104 = t1307;
                                                        }
                                                    }
                                                    goto gm_ls1308;
gm_ll1291:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb191; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb193; }
                                                    }
                                                    goto gm_lad;
gm_ls1308:;
gm_lb191:;
                                                    {
                                                        uint32_t t1309 = F.l102;
                                                        unsigned __int128 t1310 = (unsigned __int128)t1309;
                                                        gm_t6evimt84lndq t1311;
                                                        GM_ST(uint8_t, (uint8_t *)&t1311 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1311 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1311 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1311 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1311 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1311 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1311 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1311 + 16), t1310);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1311);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb190:;
                                                {
                                                    uint8_t t1312 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1313 = (uint8_t)(t1312 == ((uint8_t)32ULL));
                                                    if (!t1313) {
                                                        goto gm_lb196;
                                                    }
                                                    uint32_t t1314 = F.l96;
                                                    if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 280, 24);
                                                    uint32_t t1315 = (uint32_t)(t1314 % ((uint32_t)8ULL));
                                                    uint8_t t1316 = (!(t1315 == ((uint32_t)0ULL)));
                                                    if (t1316) {
                                                        void * t1317 = F.l0;
                                                        gm_tl874t2atnlh3 t1318 = F.l5;
                                                        uint32_t t1319 = F.l96;
                                                        gm_t88rcucg1b7uk t1320;
                                                        GM_ST(uint32_t, ((uint8_t *)&t1320 + 0), t1319);
                                                        gm_b16_8 t1321 = gm_f_format_ven7kt5((void *)NULL, cx, NULL, t1320);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t1322 = GM_LD(gm_b16_8, ((uint8_t *)&t1321));
                                                        gm_t39uai1ajk3qv t1323;
                                                        gm_f_trap_jftbss6((void *)&t1323, (void *)NULL, cx, NULL, t1317, t1318, t1322);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1323);
                                                        goto gm_fdone;
                                                    }
                                                    F.l107 = ((uint32_t)0ULL);
                                                    uint32_t t1324 = F.l96;
                                                    if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 281, 33);
                                                    uint32_t t1325 = (uint32_t)(t1324 / ((uint32_t)8ULL));
                                                    F.l106 = t1325;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1327 = F.l107;
                                                            uint32_t t1328 = F.l106;
                                                            uint8_t t1329 = (t1327 < t1328);
                                                            if (!t1329) {
                                                                goto gm_lb197;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1330 = F.l107;
                                                                        F.l108 = t1330;
                                                                        unsigned __int128 t1331 = F.l99;
                                                                        unsigned __int128 t1332 = F.l97;
                                                                        uint32_t t1333 = F.l108;
                                                                        uint32_t r1334; bool o1335 = __builtin_mul_overflow(t1333, ((uint32_t)8ULL), &r1334);
                                                                        if (o1335) gm_trap("integer overflow in `*`", gm_srcicq0s9qknrke, 281, 58);
                                                                        uint32_t t1336 = r1334;
                                                                        unsigned __int128 t1337 = (unsigned __int128)t1336;
                                                                        unsigned __int128 n1338 = (unsigned __int128)t1337;
                                                                        if (n1338 >= 128) gm_trap_shift((uint64_t)n1338, "u128", gm_srcicq0s9qknrke, 281, 48);
                                                                        unsigned __int128 t1339 = (unsigned __int128)(t1332 >> (int)n1338);
                                                                        unsigned __int128 t1340 = (unsigned __int128)(t1339 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 255ULL)));
                                                                        uint32_t t1341 = F.l96;
                                                                        if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 281, 83);
                                                                        uint32_t t1342 = (uint32_t)(t1341 / ((uint32_t)8ULL));
                                                                        uint32_t x1345 = t1342;
                                                                        uint32_t r1343 = (uint32_t)(x1345 - ((uint32_t)1ULL)); bool o1344 = r1343 > x1345;
                                                                        if (o1344) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 281, 83);
                                                                        uint32_t t1346 = r1343;
                                                                        uint32_t t1347 = F.l108;
                                                                        uint32_t x1350 = t1346;
                                                                        uint32_t r1348 = (uint32_t)(x1350 - t1347); bool o1349 = r1348 > x1350;
                                                                        if (o1349) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 281, 83);
                                                                        uint32_t t1351 = r1348;
                                                                        uint32_t r1352; bool o1353 = __builtin_mul_overflow(t1351, ((uint32_t)8ULL), &r1352);
                                                                        if (o1353) gm_trap("integer overflow in `*`", gm_srcicq0s9qknrke, 281, 82);
                                                                        uint32_t t1354 = r1352;
                                                                        unsigned __int128 t1355 = (unsigned __int128)t1354;
                                                                        unsigned __int128 n1356 = (unsigned __int128)t1355;
                                                                        if (n1356 >= 128) gm_trap_shift((uint64_t)n1356, "u128", gm_srcicq0s9qknrke, 281, 46);
                                                                        unsigned __int128 r1357 = (unsigned __int128)((unsigned __int128)t1340 << (int)n1356);
                                                                        bool o1358 = (unsigned __int128)(r1357 >> (int)n1356) != t1340;
                                                                        if (o1358) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 281, 46);
                                                                        unsigned __int128 t1359 = r1357;
                                                                        unsigned __int128 t1360 = (unsigned __int128)(t1331 | t1359);
                                                                        F.l99 = t1360;
                                                                        goto gm_lb200;
                                                                    }
gm_lb201:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 281, 21);
                                                                }
gm_lb200:;
                                                            }
gm_lb199:;
                                                            uint32_t t1361 = F.l107;
                                                            uint32_t t1362 = (uint32_t)((uint32_t)t1361 + (uint32_t)((uint32_t)1ULL));
                                                            F.l107 = t1362;
                                                        }
                                                    }
gm_lb197:;
                                                    goto gm_lb181;
                                                }
gm_lb196:;
                                                {
                                                    uint8_t t1363 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1364 = (uint8_t)(t1363 == ((uint8_t)35ULL));
                                                    if (!t1364) {
                                                        goto gm_lb202;
                                                    }
                                                    F.l110 = ((uint32_t)0ULL);
                                                    uint32_t t1365 = F.l96;
                                                    F.l109 = t1365;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1367 = F.l110;
                                                            uint32_t t1368 = F.l109;
                                                            uint8_t t1369 = (t1367 < t1368);
                                                            if (!t1369) {
                                                                goto gm_lb203;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1370 = F.l110;
                                                                        F.l111 = t1370;
                                                                        gm_closure t1371 = F.l98;
                                                                        uint32_t t1372 = F.l111;
                                                                        gm_closure t1373 = t1371;
                                                                        gm_node *ccx1374 = t1373.cx;
                                                                        void * t1375 = t1373.code;
                                                                        uint8_t t1376;
                                                                        if (GM_PTR_TAGGED(t1375)) {
                                                                            t1376 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1375))(t1372);
                                                                        } else {
                                                                            t1376 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1375)(t1373.env, ccx1374, NULL, t1372);
                                                                        }
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll1366;
                                                                        }
                                                                        if (t1376) {
                                                                            unsigned __int128 t1377 = F.l99;
                                                                            uint32_t t1378 = F.l96;
                                                                            uint32_t x1381 = t1378;
                                                                            uint32_t r1379 = (uint32_t)(x1381 - ((uint32_t)1ULL)); bool o1380 = r1379 > x1381;
                                                                            if (o1380) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 284, 54);
                                                                            uint32_t t1382 = r1379;
                                                                            uint32_t t1383 = F.l111;
                                                                            uint32_t x1386 = t1382;
                                                                            uint32_t r1384 = (uint32_t)(x1386 - t1383); bool o1385 = r1384 > x1386;
                                                                            if (o1385) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 284, 54);
                                                                            uint32_t t1387 = r1384;
                                                                            unsigned __int128 t1388 = (unsigned __int128)t1387;
                                                                            unsigned __int128 n1389 = (unsigned __int128)t1388;
                                                                            if (n1389 >= 128) gm_trap_shift((uint64_t)n1389, "u128", gm_srcicq0s9qknrke, 284, 38);
                                                                            unsigned __int128 r1390 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n1389);
                                                                            bool o1391 = (unsigned __int128)(r1390 >> (int)n1389) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                                            if (o1391) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 284, 38);
                                                                            unsigned __int128 t1392 = r1390;
                                                                            unsigned __int128 t1393 = (unsigned __int128)(t1377 | t1392);
                                                                            F.l99 = t1393;
                                                                        }
                                                                        goto gm_lb206;
                                                                    }
gm_lb207:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 283, 32);
                                                                }
gm_lb206:;
                                                            }
gm_lb205:;
                                                            uint32_t t1394 = F.l110;
                                                            uint32_t t1395 = (uint32_t)((uint32_t)t1394 + (uint32_t)((uint32_t)1ULL));
                                                            F.l110 = t1395;
                                                        }
                                                    }
                                                    goto gm_ls1396;
gm_ll1366:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb203; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb205; }
                                                    }
                                                    goto gm_lad;
gm_ls1396:;
gm_lb203:;
                                                    goto gm_lb181;
                                                }
gm_lb202:;
                                                {
                                                    {
                                                        {
                                                            void * t1397 = GM_LD(void *, ((uint8_t *)&F.l9));
                                                            uint64_t t1398 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1398)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1398, gm_srcicq0s9qknrke, 287, 41);
                                                            uint8_t t1399 = GM_LD(uint8_t, ((((uint8_t *)t1397) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                                            uint8_t t1400 = (uint8_t)(t1399 == ((uint8_t)0ULL));
                                                            if (!t1400) {
                                                                goto gm_lb210;
                                                            }
                                                            unsigned __int128 t1401 = GM_LD(unsigned __int128, ((((uint8_t *)t1397) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                                                            F.l112 = t1401;
                                                            {
                                                                void * t1402 = F.l0;
                                                                unsigned __int128 t1403 = F.l112;
                                                                void * t1404 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                uint64_t t1405 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1405)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1405, gm_srcicq0s9qknrke, 288, 53);
                                                                gm_t88rcucg1b7uk t1406 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1404) + (uintptr_t)((uint64_t)1ULL) * 88));
                                                                gm_f_big_of_1cq0qao((void *)&F.l113, (void *)NULL, cx, NULL, t1402, t1403, t1406);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            F.l114 = ((uint32_t)0ULL);
                                                            {
                                                                uint8_t t1407 = gm_f_is_negative_k87pp3n(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l113)));
                                                                uint8_t t1408 = (uint8_t)!t1407;
                                                                if (t1408) {
                                                                    {
                                                                        uint32_t t1409 = F.l96;
                                                                        uint64_t t1410 = (uint64_t)t1409;
                                                                        gm_tbil905j7kv47 t1411 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l113));
                                                                        gm_tbil905j7kv47 t1412;
                                                                        gm_f_from_u64_ud13q5v((void *)&t1412, (void *)NULL, cx, NULL, t1410);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tbil905j7kv47 t1413;
                                                                        gm_f_rem_ib4l1vl((void *)&t1413, (void *)NULL, cx, NULL, &t1411, &t1412);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tf5srh4mp4b3i t1414 = gm_f_to_u64_m01t1da(&t1413);
                                                                        F.l198 = t1414;
                                                                    }
                                                                    uint8_t t1415 = (uint8_t)((((uint8_t *)&F.l198))[8] != 0);
                                                                    if (t1415) {
                                                                        uint64_t t1416 = GM_LD(uint64_t, ((uint8_t *)&F.l198));
                                                                        F.l197 = t1416;
                                                                    } else {
                                                                        F.l197 = ((uint64_t)0ULL);
                                                                    }
                                                                    uint64_t t1417 = F.l197;
                                                                    uint32_t t1418 = (uint32_t)t1417;
                                                                    F.l114 = t1418;
                                                                }
                                                            }
                                                            gm_t15hmfia7l7vj t1419 = F.l1;
                                                            uint8_t t1420 = GM_LD(uint8_t, (((uint8_t *)&t1419) + 0));
                                                            uint8_t t1421 = (uint8_t)((t1420 == ((uint8_t)34ULL)));
                                                            gm_t15hmfia7l7vj t1422;
                                                            GM_ST(uint8_t, (uint8_t *)&t1422 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t1422 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t1422 + 4, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t1422 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t1422 + 0), ((uint8_t)34ULL));
                                                            if (t1421) {
                                                                uint32_t t1423 = F.l96;
                                                                uint32_t t1424 = F.l114;
                                                                uint32_t x1427 = t1423;
                                                                uint32_t r1425 = (uint32_t)(x1427 - t1424); bool o1426 = r1425 > x1427;
                                                                if (o1426) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 291, 43);
                                                                uint32_t t1428 = r1425;
                                                                uint32_t t1429 = F.l96;
                                                                if (t1429 == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 291, 42);
                                                                uint32_t t1430 = (uint32_t)(t1428 % t1429);
                                                                F.l114 = t1430;
                                                            }
                                                            F.l116 = ((uint32_t)0ULL);
                                                            uint32_t t1431 = F.l96;
                                                            F.l115 = t1431;
                                                            {
                                                                for (;;) {
                                                                    uint32_t t1433 = F.l116;
                                                                    uint32_t t1434 = F.l115;
                                                                    uint8_t t1435 = (t1433 < t1434);
                                                                    if (!t1435) {
                                                                        goto gm_lb211;
                                                                    }
                                                                    {
                                                                        {
                                                                            {
                                                                                uint32_t t1436 = F.l116;
                                                                                F.l117 = t1436;
                                                                                gm_closure t1437 = F.l98;
                                                                                uint32_t t1438 = F.l117;
                                                                                gm_closure t1439 = t1437;
                                                                                gm_node *ccx1440 = t1439.cx;
                                                                                void * t1441 = t1439.code;
                                                                                uint8_t t1442;
                                                                                if (GM_PTR_TAGGED(t1441)) {
                                                                                    t1442 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1441))(t1438);
                                                                                } else {
                                                                                    t1442 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1441)(t1439.env, ccx1440, NULL, t1438);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll1432;
                                                                                }
                                                                                if (t1442) {
                                                                                    unsigned __int128 t1443 = F.l99;
                                                                                    uint32_t t1444 = F.l117;
                                                                                    uint32_t t1445 = F.l114;
                                                                                    uint32_t r1446; bool o1447 = __builtin_add_overflow(t1444, t1445, &r1446);
                                                                                    if (o1447) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 294, 59);
                                                                                    uint32_t t1448 = r1446;
                                                                                    uint32_t t1449 = F.l96;
                                                                                    if (t1449 == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 294, 58);
                                                                                    uint32_t t1450 = (uint32_t)(t1448 % t1449);
                                                                                    unsigned __int128 t1451 = (unsigned __int128)t1450;
                                                                                    unsigned __int128 n1452 = (unsigned __int128)t1451;
                                                                                    if (n1452 >= 128) gm_trap_shift((uint64_t)n1452, "u128", gm_srcicq0s9qknrke, 294, 42);
                                                                                    unsigned __int128 r1453 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n1452);
                                                                                    bool o1454 = (unsigned __int128)(r1453 >> (int)n1452) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                                                    if (o1454) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 294, 42);
                                                                                    unsigned __int128 t1455 = r1453;
                                                                                    unsigned __int128 t1456 = (unsigned __int128)(t1443 | t1455);
                                                                                    F.l99 = t1456;
                                                                                }
                                                                                goto gm_lb214;
                                                                            }
gm_lb215:;
                                                                            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 293, 21);
                                                                        }
gm_lb214:;
                                                                    }
gm_lb213:;
                                                                    uint32_t t1457 = F.l116;
                                                                    uint32_t t1458 = (uint32_t)((uint32_t)t1457 + (uint32_t)((uint32_t)1ULL));
                                                                    F.l116 = t1458;
                                                                }
                                                            }
                                                            goto gm_ls1459;
gm_ll1432:;
                                                            if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                                            if (gm_unw.kind == GM_BREAK) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb211; }
                                                            if (gm_unw.kind == GM_CONTINUE) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb213; }
                                                            }
                                                            goto gm_lad;
gm_ls1459:;
gm_lb211:;
                                                            goto gm_lb209;
                                                        }
gm_lb210:;
                                                        {
                                                            void * t1460 = F.l0;
                                                            gm_tl874t2atnlh3 t1461 = F.l5;
                                                            gm_b16_8 t1462;
                                                            GM_ST(void *, (uint8_t *)&t1462, (void *)(gm_sv7lsha1e0i8r));
                                                            GM_ST(uintptr_t, (uint8_t *)&t1462 + 8, (uintptr_t)(12));
                                                            gm_t39uai1ajk3qv t1463;
                                                            gm_f_unsupported_2seq49l((void *)&t1463, t1460, GM_CONV(gm_cseahvg8v7p0vs, t1461), t1462);
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1463);
                                                            goto gm_fdone;
                                                        }
                                                    }
gm_lb209:;
                                                    goto gm_lb181;
                                                }
gm_lb208:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 261, 13);
                                            }
                                        }
gm_lb181:;
                                        void * t1464 = F.l0;
                                        unsigned __int128 t1465 = F.l99;
                                        gm_t88rcucg1b7uk t1466 = F.l11;
                                        unsigned __int128 t1467 = gm_f_wrap_bt8r149(t1464, t1465, GM_CONV(gm_csguankko4lmhd, t1466));
                                        gm_t6evimt84lndq t1468;
                                        GM_ST(uint8_t, (uint8_t *)&t1468 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t1468 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t1468 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1468 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1468 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1468 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t1468 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t1468 + 16), t1467);
                                        memset(&F.l196, 0, sizeof F.l196);
                                        ((uint8_t *)&F.l196)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l196 + 16), t1468);
                                        goto gm_lb179;
                                    }
                                }
gm_lb180:;
                                void * t1469 = F.l0;
                                gm_tl874t2atnlh3 t1470 = F.l5;
                                gm_b16_8 t1471;
                                GM_ST(void *, (uint8_t *)&t1471, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t1471 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t1472;
                                gm_f_unsupported_2seq49l((void *)&t1472, t1469, GM_CONV(gm_cseahvg8v7p0vs, t1470), t1471);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1472);
                                goto gm_fdone;
                                F.l196 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
                        }
gm_lb179:;
                        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l196), 112);
                        goto gm_lb7;
                    }
                }
gm_lb170:;
            }
            switch (gm_c_builtin_psq6ql3_1473(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
        }
gm_lb7:;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l127), 112);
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
__attribute__((aligned(4))) void gm_f_builtin_psq6ql3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_b16_8 a2, void * a3) {
    struct gm_fr_builtin_psq6ql3 F;
    GM_STACK_CHECK(&F, 18216u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    F.l3 = a3;
    switch (gm_c_builtin_psq6ql3_sso7d0d_225(&F, env, cx, inst, gm_out)) {
    case 1:
        goto gm_lad;
    case 2:
        goto gm_fdone;
    }
    {
        {
            switch (gm_c_builtin_psq6ql3_sso7d0d_298(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
            switch (gm_c_builtin_psq6ql3_sso7d0d_619(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
            {
                {
                    uint8_t t939 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t940 = (uint8_t)(t939 == ((uint8_t)25ULL));
                    if (!t940) {
                        goto gm_lb114;
                    }
                    {
                        {
                            uint8_t t941 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t942 = (uint8_t)(t941 == ((uint8_t)1ULL));
                            if (!t942) {
                                goto gm_lb116;
                            }
                            double t943 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l65 = t943;
                            {
                                double t944 = F.l65;
                                double t945 = F.l65;
                                double t946 = (t944 - t945);
                                uint8_t t947 = ((t946 == ((double)0e0)));
                                gm_t6evimt84lndq t948;
                                memset(&t948, 0, sizeof t948);
                                GM_ST(uint8_t, ((uint8_t *)&t948 + 0), ((uint8_t)2ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t948 + 16), t947);
                                memset(&F.l181, 0, sizeof F.l181);
                                ((uint8_t *)&F.l181)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l181 + 16), t948);
                            }
                            goto gm_lb115;
                        }
gm_lb116:;
                        {
                            void * t949 = F.l0;
                            gm_tl874t2atnlh3 t950 = F.l5;
                            gm_b16_8 t951;
                            GM_ST(void *, (uint8_t *)&t951, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t951 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t952;
                            gm_f_unsupported_2seq49l((void *)&t952, t949, GM_CONV(gm_cseahvg8v7p0vs, t950), t951);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t952);
                            goto gm_fdone;
                        }
                        F.l181 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb115:;
                    memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l181), 112);
                    goto gm_lb7;
                }
gm_lb114:;
                {
                    uint8_t t953 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t954 = (uint8_t)(t953 == ((uint8_t)26ULL));
                    if (!t954) {
                        goto gm_lb117;
                    }
                    {
                        {
                            uint8_t t955 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t956 = (uint8_t)(t955 == ((uint8_t)1ULL));
                            if (!t956) {
                                goto gm_lb119;
                            }
                            double t957 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l66 = t957;
                            {
                                double t958 = F.l66;
                                uint64_t t959;
                                memset(&t959, 0, sizeof t959); memcpy(&t959, ((uint8_t *)&t958), sizeof t959 < 8 ? sizeof t959 : 8);
                                unsigned __int128 n960 = (unsigned __int128)((uint64_t)63ULL);
                                if (n960 >= 64) gm_trap_shift((uint64_t)n960, "u64", gm_srcicq0s9qknrke, 188, 19);
                                uint64_t t961 = (uint64_t)(t959 >> (int)n960);
                                uint8_t t962 = ((t961 == ((uint64_t)1ULL)));
                                gm_t6evimt84lndq t963;
                                memset(&t963, 0, sizeof t963);
                                GM_ST(uint8_t, ((uint8_t *)&t963 + 0), ((uint8_t)2ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t963 + 16), t962);
                                memset(&F.l182, 0, sizeof F.l182);
                                ((uint8_t *)&F.l182)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l182 + 16), t963);
                            }
                            goto gm_lb118;
                        }
gm_lb119:;
                        {
                            void * t964 = F.l0;
                            gm_tl874t2atnlh3 t965 = F.l5;
                            gm_b16_8 t966;
                            GM_ST(void *, (uint8_t *)&t966, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t966 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t967;
                            gm_f_unsupported_2seq49l((void *)&t967, t964, GM_CONV(gm_cseahvg8v7p0vs, t965), t966);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t967);
                            goto gm_fdone;
                        }
                        F.l182 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb118:;
                    memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l182), 112);
                    goto gm_lb7;
                }
gm_lb117:;
                {
                    uint8_t t968 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t969 = (uint8_t)(t968 == ((uint8_t)15ULL));
                    if (!t969) {
                        goto gm_lb120;
                    }
                    {
                        {
                            uint8_t t970 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t971 = (uint8_t)(t970 == ((uint8_t)10ULL));
                            if (!t971) {
                                goto gm_lb122;
                            }
                            uint32_t t972 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 16));
                            F.l67 = t972;
                            {
                                void * t973 = F.l0;
                                gm_t88rcucg1b7uk t974 = F.l11;
                                uint32_t t975 = F.l67;
                                gm_f_variant_tag_4pbamin((void *)&F.l184, t973, GM_CONV(gm_csguankko4lmhd, t974), t975);
                            }
                            uint8_t t976 = (uint8_t)((((uint8_t *)&F.l184))[48] != 0);
                            if (t976) {
                                memmove(((uint8_t *)&F.l68), ((uint8_t *)&F.l184), 48);
                            } else {
                                void * t977 = F.l0;
                                gm_tl874t2atnlh3 t978 = F.l5;
                                gm_b16_8 t979;
                                GM_ST(void *, (uint8_t *)&t979, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t979 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t980;
                                gm_f_unsupported_2seq49l((void *)&t980, t977, GM_CONV(gm_cseahvg8v7p0vs, t978), t979);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t980);
                                goto gm_fdone;
                            }
                            {
                                void * t981 = F.l0;
                                unsigned __int128 t982 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l68)));
                                void * t983 = F.l3;
                                gm_t88rcucg1b7uk t984 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t983));
                                unsigned __int128 t985 = gm_f_wrap_bt8r149(t981, t982, GM_CONV(gm_csguankko4lmhd, t984));
                                gm_t6evimt84lndq t986;
                                GM_ST(uint8_t, (uint8_t *)&t986 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t986 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t986 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t986 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t986 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t986 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t986 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t986 + 16), t985);
                                memset(&F.l183, 0, sizeof F.l183);
                                ((uint8_t *)&F.l183)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l183 + 16), t986);
                            }
                            goto gm_lb121;
                        }
gm_lb122:;
                        {
                            void * t987 = F.l0;
                            gm_tl874t2atnlh3 t988 = F.l5;
                            gm_b16_8 t989;
                            GM_ST(void *, (uint8_t *)&t989, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t989 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t990;
                            gm_f_unsupported_2seq49l((void *)&t990, t987, GM_CONV(gm_cseahvg8v7p0vs, t988), t989);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t990);
                            goto gm_fdone;
                        }
                        F.l183 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb121:;
                    memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l183), 112);
                    goto gm_lb7;
                }
gm_lb120:;
                {
                    {
                        {
                            uint8_t t991 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t992 = (uint8_t)(t991 == ((uint8_t)37ULL));
                            if (!t992) {
                                goto gm_lb125;
                            }
                            goto gm_lb124;
                        }
gm_lb125:;
                        {
                            uint8_t t993 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t994 = (uint8_t)(t993 == ((uint8_t)38ULL));
                            if (!t994) {
                                goto gm_lb126;
                            }
                            goto gm_lb124;
                        }
gm_lb126:;
                        {
                            uint8_t t995 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t996 = (uint8_t)(t995 == ((uint8_t)39ULL));
                            if (!t996) {
                                goto gm_lb127;
                            }
                            goto gm_lb124;
                        }
gm_lb127:;
                        {
                            uint8_t t997 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t998 = (uint8_t)(t997 == ((uint8_t)40ULL));
                            if (!t998) {
                                goto gm_lb128;
                            }
                            goto gm_lb124;
                        }
gm_lb128:;
                        goto gm_lb123;
                    }
gm_lb124:;
                    F.l69 = ((uint64_t)0ULL);
                    {
                        memset(&F.l70, 0, sizeof F.l70);
                    }
                    {
                        {
                            uint8_t t999 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1000 = (uint8_t)(t999 == ((uint8_t)3ULL));
                            if (!t1000) {
                                goto gm_lb130;
                            }
                            void * t1001 = GM_LD(void *, (((uint8_t *)&F.l10) + 16));
                            F.l71 = t1001;
                            void * t1002 = F.l71;
                            uint64_t t1003 = GM_LD(uint64_t, (((uint8_t *)t1002) + 8));
                            uint64_t t1004 = (uint64_t)t1003;
                            F.l69 = t1004;
                            goto gm_lb129;
                        }
gm_lb130:;
                        {
                            uint8_t t1005 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1006 = (uint8_t)(t1005 == ((uint8_t)5ULL));
                            if (!t1006) {
                                goto gm_lb131;
                            }
                            {
                                memmove(((uint8_t *)&F.l72), (((uint8_t *)&F.l10) + 16), 32);
                            }
                            uint64_t t1007 = GM_LD(uint64_t, (((uint8_t *)&F.l72) + 24));
                            F.l69 = t1007;
                            {
                                gm_tkaapcii86udk t1008 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&F.l72));
                                GM_ST(uint8_t, (uint8_t *)&F.l70 + 25, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l70 + 26, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l70 + 28, 0);
                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&F.l70), t1008);
                                ((uint8_t *)&F.l70)[24] = 1;
                            }
                            goto gm_lb129;
                        }
gm_lb131:;
                        {
                            void * t1009 = F.l0;
                            gm_tl874t2atnlh3 t1010 = F.l5;
                            gm_b16_8 t1011;
                            GM_ST(void *, (uint8_t *)&t1011, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t1011 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t1012;
                            gm_f_unsupported_2seq49l((void *)&t1012, t1009, GM_CONV(gm_cseahvg8v7p0vs, t1010), t1011);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1012);
                            goto gm_fdone;
                        }
gm_lb132:;
                        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 198, 13);
                    }
gm_lb129:;
                    {
                        {
                            uint8_t t1013 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t1014 = (uint8_t)(t1013 == ((uint8_t)39ULL));
                            if (!t1014) {
                                goto gm_lb134;
                            }
                            F.l74 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            goto gm_lb133;
                        }
gm_lb134:;
                        {
                            uint8_t t1015 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t1016 = (uint8_t)(t1015 == ((uint8_t)40ULL));
                            if (!t1016) {
                                goto gm_lb135;
                            }
                            uint64_t t1017 = F.l69;
                            __int128 t1018 = (__int128)t1017;
                            __int128 r1019; bool o1020 = __builtin_sub_overflow(t1018, ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)), &r1019);
                            if (o1020) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 208, 26);
                            __int128 t1021 = r1019;
                            F.l74 = t1021;
                            goto gm_lb133;
                        }
gm_lb135:;
                        {
                            {
                                {
                                    void * t1022 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t1023 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1023)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1023, gm_srcicq0s9qknrke, 210, 34);
                                    uint8_t t1024 = GM_LD(uint8_t, ((((uint8_t *)t1022) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                    uint8_t t1025 = (uint8_t)(t1024 == ((uint8_t)0ULL));
                                    if (!t1025) {
                                        goto gm_lb138;
                                    }
                                    unsigned __int128 t1026 = GM_LD(unsigned __int128, ((((uint8_t *)t1022) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                                    F.l73 = t1026;
                                    void * t1027 = F.l0;
                                    unsigned __int128 t1028 = F.l73;
                                    void * t1029 = GM_LD(void *, ((uint8_t *)&F.l2));
                                    uint64_t t1030 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1030)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1030, gm_srcicq0s9qknrke, 211, 39);
                                    gm_t88rcucg1b7uk t1031 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1029) + (uintptr_t)((uint64_t)1ULL) * 88));
                                    __int128 t1032 = gm_f_int_value_6hmh8tj(t1027, t1028, GM_CONV(gm_csguankko4lmhd, t1031));
                                    F.l185 = t1032;
                                    goto gm_lb137;
                                }
gm_lb138:;
                                {
                                    void * t1033 = F.l0;
                                    gm_tl874t2atnlh3 t1034 = F.l5;
                                    gm_b16_8 t1035;
                                    GM_ST(void *, (uint8_t *)&t1035, (void *)(gm_sv7lsha1e0i8r));
                                    GM_ST(uintptr_t, (uint8_t *)&t1035 + 8, (uintptr_t)(12));
                                    gm_t39uai1ajk3qv t1036;
                                    gm_f_unsupported_2seq49l((void *)&t1036, t1033, GM_CONV(gm_cseahvg8v7p0vs, t1034), t1035);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1036);
                                    goto gm_fdone;
                                }
                                F.l185 = ((__int128)0);
                            }
gm_lb137:;
                            __int128 t1037 = F.l185;
                            F.l74 = t1037;
                            goto gm_lb133;
                        }
gm_lb136:;
                        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 206, 23);
                    }
gm_lb133:;
                    __int128 t1038 = F.l74;
                    uint8_t t1039 = (t1038 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                    if (t1039) {
                        F.l186 = ((uint8_t)1);
                    } else {
                        __int128 t1040 = F.l74;
                        uint64_t t1041 = F.l69;
                        __int128 t1042 = (__int128)t1041;
                        uint8_t t1043 = (t1040 >= t1042);
                        F.l186 = t1043;
                    }
                    uint8_t t1044 = F.l186;
                    if (t1044) {
                        gm_t6evimt84lndq t1045;
                        memset(&t1045, 0, sizeof t1045);
                        GM_ST(uint8_t, ((uint8_t *)&t1045 + 0), ((uint8_t)6ULL));
                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1045);
                        goto gm_fdone;
                    }
                    __int128 t1046 = F.l74;
                    uint64_t t1047 = (uint64_t)t1046;
                    F.l75 = t1047;
                    gm_t15hmfia7l7vj t1048 = F.l1;
                    uint8_t t1049 = GM_LD(uint8_t, (((uint8_t *)&t1048) + 0));
                    uint8_t t1050 = (uint8_t)((t1049 == ((uint8_t)38ULL)));
                    gm_t15hmfia7l7vj t1051;
                    GM_ST(uint8_t, (uint8_t *)&t1051 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t1051 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1051 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1051 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t1051 + 0), ((uint8_t)38ULL));
                    if (t1050) {
                        {
                            {
                                uint8_t t1052 = (uint8_t)((((uint8_t *)&F.l70))[24] != 0);
                                if (!t1052) {
                                    goto gm_lb140;
                                }
                                {
                                    memmove(((uint8_t *)&F.l76), ((uint8_t *)&F.l70), 24);
                                }
                                {
                                    uint64_t t1053 = F.l75;
                                    gm_tkaapcii86udk t1054;
                                    gm_f_offset_nkn711s_sso7d0d((void *)&t1054, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l76)), t1053);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6evimt84lndq t1055;
                                    GM_ST(uint8_t, (uint8_t *)&t1055 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t1055 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t1055 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t1055 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t1055 + 40, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t1055 + 0), ((uint8_t)4ULL));
                                    GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1055 + 16), t1054);
                                    void * t1056 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t1055, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ka997j1pdm7)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6evimt84lndq t1057;
                                    memset(&t1057, 0, sizeof t1057);
                                    GM_ST(uint8_t, ((uint8_t *)&t1057 + 0), ((uint8_t)7ULL));
                                    GM_ST(void *, ((uint8_t *)&t1057 + 16), t1056);
                                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1057);
                                    goto gm_fdone;
                                }
                            }
gm_lb140:;
                        }
gm_lb139:;
                        {
                            void * t1058 = F.l0;
                            void * t1059 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t1060 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t1060)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t1060, gm_srcicq0s9qknrke, 218, 36);
                            void * t1061 = (void *)(((uint8_t *)t1059) + (uintptr_t)((uint64_t)0ULL) * 88);
                            gm_f_place_9889dgp_sso7d0d((void *)&F.l187, (void *)NULL, cx, NULL, t1058, t1061);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t1062 = (uint8_t)!((((uint8_t *)&F.l187))[0] != 0);
                        if (t1062) {
                        } else {
                            gm_t39uai1ajk3qv t1063 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l187) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1063);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l77), (((uint8_t *)&F.l187) + 16), 24);
                        }
                        {
                            void * t1064 = GM_LD(void *, ((uint8_t *)&F.l77));
                            gm_b16_8 t1065 = GM_LD(gm_b16_8, (((uint8_t *)&F.l77) + 8));
                            uint64_t t1066 = F.l75;
                            gm_b16_8 t1067 = gm_f_append_sajo2rq_sso7d0d((void *)NULL, cx, NULL, t1065, t1066);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tkaapcii86udk t1068;
                            GM_ST(void *, ((uint8_t *)&t1068 + 0), t1064);
                            GM_ST(gm_b16_8, ((uint8_t *)&t1068 + 8), t1067);
                            gm_t6evimt84lndq t1069;
                            GM_ST(uint8_t, (uint8_t *)&t1069 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1069 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t1069 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1069 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1069 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1069 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1069 + 16), t1068);
                            void * t1070 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t1069, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kkficfa4906)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6evimt84lndq t1071;
                            memset(&t1071, 0, sizeof t1071);
                            GM_ST(uint8_t, ((uint8_t *)&t1071 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t1071 + 16), t1070);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1071);
                            goto gm_fdone;
                        }
                    }
                    {
                        {
                            uint8_t t1072 = (uint8_t)((((uint8_t *)&F.l70))[24] != 0);
                            if (!t1072) {
                                goto gm_lb142;
                            }
                            {
                                memmove(((uint8_t *)&F.l78), ((uint8_t *)&F.l70), 24);
                            }
                            {
                                void * t1073 = F.l0;
                                uint64_t t1074 = F.l75;
                                gm_tkaapcii86udk t1075;
                                gm_f_offset_nkn711s_sso7d0d((void *)&t1075, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l78)), t1074);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_load_nf7o5kl((void *)&F.l80, t1073, &t1075);
                            }
                            goto gm_lb141;
                        }
gm_lb142:;
                        {
                            {
                                uint8_t t1076 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                uint8_t t1077 = (uint8_t)(t1076 == ((uint8_t)3ULL));
                                if (!t1077) {
                                    goto gm_lb144;
                                }
                                void * t1078 = GM_LD(void *, (((uint8_t *)&F.l10) + 16));
                                F.l79 = t1078;
                                void * t1079 = F.l79;
                                void * t1080 = GM_LD(void *, ((uint8_t *)t1079));
                                uint64_t t1081 = GM_LD(uint64_t, (((uint8_t *)t1079) + 8));
                                uint64_t t1082 = F.l75;
                                uint64_t t1083 = (uint64_t)t1082;
                                if ((uintptr_t)t1083 >= (uintptr_t)(t1081)) gm_trap_index((uintptr_t)t1083, t1081, gm_srcicq0s9qknrke, 223, 17);
                                memmove(((uint8_t *)&F.l188), (((uint8_t *)t1080) + (uintptr_t)t1083 * 48), 48);
                                goto gm_lb143;
                            }
gm_lb144:;
                            {
                                void * t1084 = F.l0;
                                gm_tl874t2atnlh3 t1085 = F.l5;
                                gm_b16_8 t1086;
                                GM_ST(void *, (uint8_t *)&t1086, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t1086 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t1087;
                                gm_f_unsupported_2seq49l((void *)&t1087, t1084, GM_CONV(gm_cseahvg8v7p0vs, t1085), t1086);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1087);
                                goto gm_fdone;
                            }
                            F.l188 = GM_ZERO(gm_t6evimt84lndq);
                        }
gm_lb143:;
                        memmove(((uint8_t *)&F.l80), ((uint8_t *)&F.l188), 48);
                    }
gm_lb141:;
                    {
                        gm_t6evimt84lndq t1088;
                        gm_f_copy_nk4jid6_sso7d0d((void *)&t1088, (void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)&F.l80)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t1089 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t1088, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kljsjmkahn1)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6evimt84lndq t1090;
                        memset(&t1090, 0, sizeof t1090);
                        GM_ST(uint8_t, ((uint8_t *)&t1090 + 0), ((uint8_t)7ULL));
                        GM_ST(void *, ((uint8_t *)&t1090 + 16), t1089);
                        memset(&F.l127, 0, sizeof F.l127);
                        ((uint8_t *)&F.l127)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l127 + 16), t1090);
                    }
                    goto gm_lb7;
                }
gm_lb123:;
                {
                    uint8_t t1091 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1092 = (uint8_t)(t1091 == ((uint8_t)36ULL));
                    if (!t1092) {
                        goto gm_lb145;
                    }
                    {
                        gm_t6evimt84lndq t1093 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        memset(&F.l127, 0, sizeof F.l127);
                        ((uint8_t *)&F.l127)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l127 + 16), t1093);
                    }
                    goto gm_lb7;
                }
gm_lb145:;
                {
                    uint8_t t1094 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1095 = (uint8_t)(t1094 == ((uint8_t)86ULL));
                    if (!t1095) {
                        goto gm_lb146;
                    }
                    {
                        {
                            uint8_t t1096 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1097 = (uint8_t)(t1096 == ((uint8_t)5ULL));
                            if (!t1097) {
                                goto gm_lb148;
                            }
                            {
                                memmove(((uint8_t *)&F.l81), (((uint8_t *)&F.l10) + 16), 32);
                            }
                            {
                                {
                                    {
                                        void * t1098 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t1099 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1099)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1099, gm_srcicq0s9qknrke, 230, 25);
                                        uint8_t t1100 = GM_LD(uint8_t, ((((uint8_t *)t1098) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                        uint8_t t1101 = (uint8_t)(t1100 == ((uint8_t)5ULL));
                                        if (!t1101) {
                                            goto gm_lb150;
                                        }
                                        memmove(((uint8_t *)&F.l82), ((((uint8_t *)t1098) + (uintptr_t)((uint64_t)1ULL) * 48) + 16), 32);
                                    }
                                    {
                                        gm_trqfvmjtt4sij t1102;
                                        gm_f_list_0202sdh_2_sso7d0d((void *)&t1102, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l83 = t1102;
                                    }
                                    F.l85 = ((uint64_t)0ULL);
                                    uint64_t t1103 = GM_LD(uint64_t, (((uint8_t *)&F.l82) + 24));
                                    F.l84 = t1103;
                                    {
                                        for (;;) {
                                            uint64_t t1105 = F.l85;
                                            uint64_t t1106 = F.l84;
                                            uint8_t t1107 = (t1105 < t1106);
                                            if (!t1107) {
                                                goto gm_lb151;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t1108 = F.l85;
                                                        F.l86 = t1108;
                                                        {
                                                            void * t1109 = (void *)((uint8_t *)&F.l83);
                                                            void * t1110 = F.l0;
                                                            uint64_t t1111 = F.l86;
                                                            gm_tkaapcii86udk t1112;
                                                            gm_f_offset_nkn711s_sso7d0d((void *)&t1112, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l82)), t1111);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1104;
                                                            }
                                                            gm_t6evimt84lndq t1113;
                                                            gm_f_load_nf7o5kl((void *)&t1113, t1110, &t1112);
                                                            gm_t6evimt84lndq t1114;
                                                            gm_f_copy_nk4jid6_sso7d0d((void *)&t1114, (void *)NULL, cx, NULL, &t1113);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1104;
                                                            }
                                                            gm_b0_1 t1115 = gm_f_push_0pgacsj_2_sso7d0d((void *)NULL, cx, NULL, t1109, &t1114);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1104;
                                                            }
                                                        }
                                                        goto gm_lb154;
                                                    }
gm_lb155:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 233, 13);
                                                }
gm_lb154:;
                                            }
gm_lb153:;
                                            uint64_t t1116 = F.l85;
                                            uint64_t t1117 = (uint64_t)((uint64_t)t1116 + (uint64_t)((uint64_t)1ULL));
                                            F.l85 = t1117;
                                        }
                                    }
                                    goto gm_ls1118;
gm_ll1104:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb151; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb153; }
                                    }
                                    goto gm_lad;
gm_ls1118:;
gm_lb151:;
                                    gm_b16_8 t1119 = GM_LD(gm_b16_8, ((uint8_t *)&F.l83));
                                    gm_b16_8 t1120 = GM_LD(gm_b16_8, ((uint8_t *)&t1119));
                                    F.l87 = t1120;
                                    F.l88 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t1122 = F.l88;
                                            uint64_t t1123 = GM_LD(uint64_t, (((uint8_t *)&F.l87) + 8));
                                            uint8_t t1124 = (t1122 < t1123);
                                            if (!t1124) {
                                                goto gm_lb156;
                                            }
                                            {
                                                {
                                                    uint64_t t1125 = F.l88;
                                                    void * t1126 = GM_LD(void *, ((uint8_t *)&F.l87));
                                                    uint64_t t1127 = GM_LD(uint64_t, (((uint8_t *)&F.l87) + 8));
                                                    uint64_t t1128 = F.l88;
                                                    gm_t6evimt84lndq t1129 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t1126) + (uintptr_t)t1128 * 48));
                                                    GM_ST(uint64_t, (uint8_t *)&F.l191 + 8, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&F.l191 + 0), t1125);
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l191 + 16), t1129);
                                                }
                                                {
                                                    {
                                                        uint64_t t1130 = GM_LD(uint64_t, ((uint8_t *)&F.l191));
                                                        F.l89 = t1130;
                                                        {
                                                            memmove(((uint8_t *)&F.l90), (((uint8_t *)&F.l191) + 16), 48);
                                                        }
                                                        {
                                                            void * t1131 = F.l0;
                                                            uint64_t t1132 = F.l89;
                                                            gm_tkaapcii86udk t1133 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&F.l81));
                                                            uint64_t t1134 = (uint64_t)t1132;
                                                            gm_tkaapcii86udk t1135;
                                                            gm_f_offset_nkn711s_sso7d0d((void *)&t1135, (void *)NULL, cx, NULL, &t1133, t1134);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1121;
                                                            }
                                                            gm_tl874t2atnlh3 t1136 = F.l5;
                                                            gm_t6evimt84lndq t1137 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l90));
                                                            gm_f_store_kejn5q1_sso7d0d((void *)&F.l192, (void *)NULL, cx, NULL, t1131, &t1135, &t1137, t1136);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1121;
                                                            }
                                                        }
                                                        uint8_t t1138 = (uint8_t)!((((uint8_t *)&F.l192))[0] != 0);
                                                        if (t1138) {
                                                        } else {
                                                            gm_t39uai1ajk3qv t1139 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l192) + 16));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1139);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb159;
                                                    }
gm_lb160:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 234, 13);
                                                }
gm_lb159:;
                                            }
gm_lb158:;
                                            uint64_t t1140 = F.l88;
                                            uint64_t t1141 = (uint64_t)((uint64_t)t1140 + (uint64_t)((uint64_t)1ULL));
                                            F.l88 = t1141;
                                        }
                                    }
                                    goto gm_ls1142;
gm_ll1121:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb156; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb158; }
                                    }
                                    goto gm_lad;
gm_ls1142:;
gm_lb156:;
                                    {
                                        gm_t6evimt84lndq t1143;
                                        gm_f_unit_value_evae6mr_sso7d0d((void *)&t1143, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        memset(&F.l190, 0, sizeof F.l190);
                                        ((uint8_t *)&F.l190)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l190 + 16), t1143);
                                    }
                                    goto gm_lb149;
                                }
gm_lb150:;
                                {
                                    void * t1144 = F.l0;
                                    gm_tl874t2atnlh3 t1145 = F.l5;
                                    gm_b16_8 t1146;
                                    GM_ST(void *, (uint8_t *)&t1146, (void *)(gm_su1oqg46rlg2d));
                                    GM_ST(uintptr_t, (uint8_t *)&t1146 + 8, (uintptr_t)(9));
                                    gm_t39uai1ajk3qv t1147;
                                    gm_f_unsupported_2seq49l((void *)&t1147, t1144, GM_CONV(gm_cseahvg8v7p0vs, t1145), t1146);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1147);
                                    goto gm_fdone;
                                }
                                F.l190 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
gm_lb149:;
                            {
                                memmove(((uint8_t *)&F.l189), ((uint8_t *)&F.l190), 112);
                            }
                            goto gm_lb147;
                        }
gm_lb148:;
                        {
                            void * t1148 = F.l0;
                            gm_tl874t2atnlh3 t1149 = F.l5;
                            gm_b16_8 t1150;
                            GM_ST(void *, (uint8_t *)&t1150, (void *)(gm_su1oqg46rlg2d));
                            GM_ST(uintptr_t, (uint8_t *)&t1150 + 8, (uintptr_t)(9));
                            gm_t39uai1ajk3qv t1151;
                            gm_f_unsupported_2seq49l((void *)&t1151, t1148, GM_CONV(gm_cseahvg8v7p0vs, t1149), t1150);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1151);
                            goto gm_fdone;
                        }
                        F.l189 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb147:;
                    memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l189), 112);
                    goto gm_lb7;
                }
gm_lb146:;
                {
                    uint8_t t1152 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1153 = (uint8_t)(t1152 == ((uint8_t)9ULL));
                    if (!t1153) {
                        goto gm_lb161;
                    }
                    {
                        gm_t6evimt84lndq t1154 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        memset(&F.l127, 0, sizeof F.l127);
                        ((uint8_t *)&F.l127)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l127 + 16), t1154);
                    }
                    goto gm_lb7;
                }
gm_lb161:;
                {
                    uint8_t t1155 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1156 = (uint8_t)(t1155 == ((uint8_t)10ULL));
                    if (!t1156) {
                        goto gm_lb162;
                    }
                    {
                        void * t1157 = F.l0;
                        gm_tl874t2atnlh3 t1158 = F.l5;
                        gm_b16_8 t1159;
                        GM_ST(void *, (uint8_t *)&t1159, (void *)(gm_s3hk0qho201np));
                        GM_ST(uintptr_t, (uint8_t *)&t1159 + 8, (uintptr_t)(109));
                        gm_t39uai1ajk3qv t1160;
                        gm_f_no_address_pa23074_sso7d0d((void *)&t1160, (void *)NULL, cx, NULL, t1157, t1158, t1159);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&F.l127 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l127 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l127 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l127 + 8, 0);
                        ((uint8_t *)&F.l127)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l127 + 16), t1160);
                    }
                    goto gm_lb7;
                }
gm_lb162:;
                {
                    uint8_t t1161 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1162 = (uint8_t)(t1161 == ((uint8_t)14ULL));
                    if (!t1162) {
                        goto gm_lb163;
                    }
                    {
                        {
                            uint8_t t1163 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1164 = (uint8_t)(t1163 == ((uint8_t)0ULL));
                            if (!t1164) {
                                goto gm_lb165;
                            }
                            unsigned __int128 t1165 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                            F.l91 = t1165;
                            unsigned __int128 t1166 = F.l91;
                            uint8_t t1167 = ((t1166 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                            if (t1167) {
                                gm_t6evimt84lndq t1168;
                                memset(&t1168, 0, sizeof t1168);
                                GM_ST(uint8_t, ((uint8_t *)&t1168 + 0), ((uint8_t)6ULL));
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1168);
                                goto gm_fdone;
                            }
                            {
                                gm_trqfvmjtt4sij t1169;
                                gm_f_list_kl0t9m0_sso7d0d((void *)&t1169, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l92 = t1169;
                            }
                            void * t1170 = (void *)((uint8_t *)&F.l92);
                            gm_b0_1 t1171 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t1170, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                gm_t6evimt84lndq t1172;
                                gm_f_unit_value_evae6mr_sso7d0d((void *)&t1172, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tjoi8o798ne9k t1173;
                                GM_ST(uint8_t, (uint8_t *)&t1173 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1173 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1173 + 52, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1173 + 56, 0);
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&t1173 + 0), t1172);
                                GM_ST(uint8_t, ((uint8_t *)&t1173 + 48), ((uint8_t)1));
                                void * t1174 = gm_f_new_15vqrvd_sso7d0d((void *)NULL, cx, NULL, &t1173, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k9e77sirqdh)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t1175 = GM_LD(gm_b16_8, ((uint8_t *)&F.l92));
                                gm_b16_8 t1176 = GM_LD(gm_b16_8, ((uint8_t *)&t1175));
                                gm_tkaapcii86udk t1177;
                                GM_ST(void *, ((uint8_t *)&t1177 + 0), t1174);
                                GM_ST(gm_b16_8, ((uint8_t *)&t1177 + 8), t1176);
                                gm_t6evimt84lndq t1178;
                                GM_ST(uint8_t, (uint8_t *)&t1178 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1178 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1178 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1178 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1178 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1178 + 0), ((uint8_t)4ULL));
                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1178 + 16), t1177);
                                void * t1179 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t1178, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kpkad8jkh61)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6evimt84lndq t1180;
                                memset(&t1180, 0, sizeof t1180);
                                GM_ST(uint8_t, ((uint8_t *)&t1180 + 0), ((uint8_t)7ULL));
                                GM_ST(void *, ((uint8_t *)&t1180 + 16), t1179);
                                memset(&F.l193, 0, sizeof F.l193);
                                ((uint8_t *)&F.l193)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l193 + 16), t1180);
                            }
                            goto gm_lb164;
                        }
gm_lb165:;
                        {
                            void * t1181 = F.l0;
                            gm_tl874t2atnlh3 t1182 = F.l5;
                            gm_b16_8 t1183;
                            GM_ST(void *, (uint8_t *)&t1183, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t1183 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t1184;
                            gm_f_unsupported_2seq49l((void *)&t1184, t1181, GM_CONV(gm_cseahvg8v7p0vs, t1182), t1183);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1184);
                            goto gm_fdone;
                        }
                        F.l193 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb164:;
                    memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l193), 112);
                    goto gm_lb7;
                }
gm_lb163:;
                {
                    uint8_t t1185 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1186 = (uint8_t)(t1185 == ((uint8_t)8ULL));
                    if (!t1186) {
                        goto gm_lb166;
                    }
                    {
                        void * t1187 = F.l0;
                        gm_t88rcucg1b7uk t1188 = F.l11;
                        void * t1189 = F.l3;
                        gm_t88rcucg1b7uk t1190 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1189));
                        gm_tl874t2atnlh3 t1191 = F.l5;
                        gm_t6evimt84lndq t1192 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        gm_f_reinterpret_jmr6jts_sso7d0d((void *)&F.l127, (void *)NULL, cx, NULL, t1187, &t1192, t1188, t1190, t1191);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb7;
                }
gm_lb166:;
                {
                    uint8_t t1193 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1194 = (uint8_t)(t1193 == ((uint8_t)27ULL));
                    if (!t1194) {
                        goto gm_lb167;
                    }
                    {
                        {
                            uint8_t t1195 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1196 = (uint8_t)(t1195 == ((uint8_t)1ULL));
                            if (!t1196) {
                                goto gm_lb169;
                            }
                            double t1197 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l93 = t1197;
                            {
                                void * t1198 = F.l0;
                                double t1199 = F.l93;
                                double t1200 = (double)(__builtin_sqrt(t1199));
                                void * t1201 = F.l3;
                                gm_t88rcucg1b7uk t1202 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1201));
                                gm_f_round_float_saju9fu((void *)&F.l195, t1198, t1200, GM_CONV(gm_csguankko4lmhd, t1202));
                            }
                            uint8_t t1203 = (uint8_t)!((((uint8_t *)&F.l195))[0] != 0);
                            if (t1203) {
                            } else {
                                gm_t39uai1ajk3qv t1204 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l195) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1204);
                                goto gm_fdone;
                            }
                            {
                                double t1205 = GM_LD(double, (((uint8_t *)&F.l195) + 16));
                                gm_t6evimt84lndq t1206;
                                memset(&t1206, 0, sizeof t1206);
                                GM_ST(uint8_t, ((uint8_t *)&t1206 + 0), ((uint8_t)1ULL));
                                GM_ST(double, ((uint8_t *)&t1206 + 16), t1205);
                                memset(&F.l194, 0, sizeof F.l194);
                                ((uint8_t *)&F.l194)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l194 + 16), t1206);
                            }
                            goto gm_lb168;
                        }
gm_lb169:;
                        {
                            void * t1207 = F.l0;
                            gm_tl874t2atnlh3 t1208 = F.l5;
                            gm_b16_8 t1209;
                            GM_ST(void *, (uint8_t *)&t1209, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t1209 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t1210;
                            gm_f_unsupported_2seq49l((void *)&t1210, t1207, GM_CONV(gm_cseahvg8v7p0vs, t1208), t1209);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1210);
                            goto gm_fdone;
                        }
                        F.l194 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb168:;
                    memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l194), 112);
                    goto gm_lb7;
                }
gm_lb167:;
                {
                    {
                        {
                            {
                                uint8_t t1211 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1212 = (uint8_t)(t1211 == ((uint8_t)29ULL));
                                if (!t1212) {
                                    goto gm_lb172;
                                }
                                goto gm_lb171;
                            }
gm_lb172:;
                            {
                                uint8_t t1213 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1214 = (uint8_t)(t1213 == ((uint8_t)30ULL));
                                if (!t1214) {
                                    goto gm_lb173;
                                }
                                goto gm_lb171;
                            }
gm_lb173:;
                            {
                                uint8_t t1215 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1216 = (uint8_t)(t1215 == ((uint8_t)31ULL));
                                if (!t1216) {
                                    goto gm_lb174;
                                }
                                goto gm_lb171;
                            }
gm_lb174:;
                            {
                                uint8_t t1217 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1218 = (uint8_t)(t1217 == ((uint8_t)32ULL));
                                if (!t1218) {
                                    goto gm_lb175;
                                }
                                goto gm_lb171;
                            }
gm_lb175:;
                            {
                                uint8_t t1219 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1220 = (uint8_t)(t1219 == ((uint8_t)35ULL));
                                if (!t1220) {
                                    goto gm_lb176;
                                }
                                goto gm_lb171;
                            }
gm_lb176:;
                            {
                                uint8_t t1221 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1222 = (uint8_t)(t1221 == ((uint8_t)33ULL));
                                if (!t1222) {
                                    goto gm_lb177;
                                }
                                goto gm_lb171;
                            }
gm_lb177:;
                            {
                                uint8_t t1223 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1224 = (uint8_t)(t1223 == ((uint8_t)34ULL));
                                if (!t1224) {
                                    goto gm_lb178;
                                }
                                goto gm_lb171;
                            }
gm_lb178:;
                            goto gm_lb170;
                        }
gm_lb171:;
                        {
                            {
                                {
                                    {
                                        uint8_t t1225 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                        uint8_t t1226 = (uint8_t)(t1225 == ((uint8_t)0ULL));
                                        if (!t1226) {
                                            goto gm_lb180;
                                        }
                                        unsigned __int128 t1227 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                                        F.l94 = t1227;
                                        void * t1228 = F.l0;
                                        gm_t88rcucg1b7uk t1229 = F.l11;
                                        gm_ttovhfee8mf28 t1230 = gm_f_int_info_2r9qb5n(t1228, GM_CONV(gm_csguankko4lmhd, t1229));
                                        F.l95 = t1230;
                                        uint32_t t1231 = GM_LD(uint32_t, (((uint8_t *)&F.l95) + 4));
                                        F.l96 = t1231;
                                        unsigned __int128 t1232 = F.l94;
                                        uint32_t t1233 = F.l96;
                                        unsigned __int128 t1234 = gm_f_mask_gbhl4hp(t1233);
                                        unsigned __int128 t1235 = (unsigned __int128)(t1232 & t1234);
                                        F.l97 = t1235;
                                        gm_closure t1236 = ((gm_closure){(void *)gm_f_bit_9c3d4rf, (void *)&F.h, cx});
                                        F.l98 = t1236;
                                        F.l99 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                        {
                                            {
                                                {
                                                    uint8_t t1237 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1238 = (uint8_t)(t1237 == ((uint8_t)29ULL));
                                                    if (!t1238) {
                                                        goto gm_lb182;
                                                    }
                                                    F.l100 = ((uint32_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint32_t t1240 = F.l100;
                                                            uint32_t t1241 = F.l96;
                                                            uint8_t t1242 = (t1240 < t1241);
                                                            if (!t1242) {
                                                                goto gm_lb183;
                                                            }
                                                            gm_closure t1243 = F.l98;
                                                            uint32_t t1244 = F.l96;
                                                            uint32_t x1247 = t1244;
                                                            uint32_t r1245 = (uint32_t)(x1247 - ((uint32_t)1ULL)); bool o1246 = r1245 > x1247;
                                                            if (o1246) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 264, 45);
                                                            uint32_t t1248 = r1245;
                                                            uint32_t t1249 = F.l100;
                                                            uint32_t x1252 = t1248;
                                                            uint32_t r1250 = (uint32_t)(x1252 - t1249); bool o1251 = r1250 > x1252;
                                                            if (o1251) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 264, 45);
                                                            uint32_t t1253 = r1250;
                                                            gm_closure t1254 = t1243;
                                                            gm_node *ccx1255 = t1254.cx;
                                                            void * t1256 = t1254.code;
                                                            uint8_t t1257;
                                                            if (GM_PTR_TAGGED(t1256)) {
                                                                t1257 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1256))(t1253);
                                                            } else {
                                                                t1257 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1256)(t1254.env, ccx1255, NULL, t1253);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1239;
                                                            }
                                                            uint8_t t1258 = (uint8_t)!t1257;
                                                            if (!t1258) {
                                                                goto gm_lb183;
                                                            }
                                                            {
                                                                uint32_t t1259 = F.l100;
                                                                uint32_t r1260; bool o1261 = __builtin_add_overflow(t1259, ((uint32_t)1ULL), &r1260);
                                                                if (o1261) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 264, 58);
                                                                uint32_t t1262 = r1260;
                                                                F.l100 = t1262;
                                                            }
gm_lb185:;
                                                        }
                                                    }
                                                    goto gm_ls1263;
gm_ll1239:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb183; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb185; }
                                                    }
                                                    goto gm_lad;
gm_ls1263:;
gm_lb183:;
                                                    {
                                                        uint32_t t1264 = F.l100;
                                                        unsigned __int128 t1265 = (unsigned __int128)t1264;
                                                        gm_t6evimt84lndq t1266;
                                                        GM_ST(uint8_t, (uint8_t *)&t1266 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1266 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1266 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1266 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1266 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1266 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1266 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1266 + 16), t1265);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1266);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb182:;
                                                {
                                                    uint8_t t1267 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1268 = (uint8_t)(t1267 == ((uint8_t)30ULL));
                                                    if (!t1268) {
                                                        goto gm_lb186;
                                                    }
                                                    F.l101 = ((uint32_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint32_t t1270 = F.l101;
                                                            uint32_t t1271 = F.l96;
                                                            uint8_t t1272 = (t1270 < t1271);
                                                            if (!t1272) {
                                                                goto gm_lb187;
                                                            }
                                                            gm_closure t1273 = F.l98;
                                                            uint32_t t1274 = F.l101;
                                                            gm_closure t1275 = t1273;
                                                            gm_node *ccx1276 = t1275.cx;
                                                            void * t1277 = t1275.code;
                                                            uint8_t t1278;
                                                            if (GM_PTR_TAGGED(t1277)) {
                                                                t1278 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1277))(t1274);
                                                            } else {
                                                                t1278 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1277)(t1275.env, ccx1276, NULL, t1274);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1269;
                                                            }
                                                            uint8_t t1279 = (uint8_t)!t1278;
                                                            if (!t1279) {
                                                                goto gm_lb187;
                                                            }
                                                            {
                                                                uint32_t t1280 = F.l101;
                                                                uint32_t r1281; bool o1282 = __builtin_add_overflow(t1280, ((uint32_t)1ULL), &r1281);
                                                                if (o1282) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 269, 50);
                                                                uint32_t t1283 = r1281;
                                                                F.l101 = t1283;
                                                            }
gm_lb189:;
                                                        }
                                                    }
                                                    goto gm_ls1284;
gm_ll1269:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb187; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb189; }
                                                    }
                                                    goto gm_lad;
gm_ls1284:;
gm_lb187:;
                                                    {
                                                        uint32_t t1285 = F.l101;
                                                        unsigned __int128 t1286 = (unsigned __int128)t1285;
                                                        gm_t6evimt84lndq t1287;
                                                        GM_ST(uint8_t, (uint8_t *)&t1287 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1287 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1287 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1287 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1287 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1287 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1287 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1287 + 16), t1286);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1287);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb186:;
                                                {
                                                    uint8_t t1288 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1289 = (uint8_t)(t1288 == ((uint8_t)31ULL));
                                                    if (!t1289) {
                                                        goto gm_lb190;
                                                    }
                                                    F.l102 = ((uint32_t)0ULL);
                                                    F.l104 = ((uint32_t)0ULL);
                                                    uint32_t t1290 = F.l96;
                                                    F.l103 = t1290;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1292 = F.l104;
                                                            uint32_t t1293 = F.l103;
                                                            uint8_t t1294 = (t1292 < t1293);
                                                            if (!t1294) {
                                                                goto gm_lb191;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1295 = F.l104;
                                                                        F.l105 = t1295;
                                                                        gm_closure t1296 = F.l98;
                                                                        uint32_t t1297 = F.l105;
                                                                        gm_closure t1298 = t1296;
                                                                        gm_node *ccx1299 = t1298.cx;
                                                                        void * t1300 = t1298.code;
                                                                        uint8_t t1301;
                                                                        if (GM_PTR_TAGGED(t1300)) {
                                                                            t1301 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1300))(t1297);
                                                                        } else {
                                                                            t1301 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1300)(t1298.env, ccx1299, NULL, t1297);
                                                                        }
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll1291;
                                                                        }
                                                                        if (t1301) {
                                                                            uint32_t t1302 = F.l102;
                                                                            uint32_t r1303; bool o1304 = __builtin_add_overflow(t1302, ((uint32_t)1ULL), &r1303);
                                                                            if (o1304) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 275, 37);
                                                                            uint32_t t1305 = r1303;
                                                                            F.l102 = t1305;
                                                                        }
                                                                        goto gm_lb194;
                                                                    }
gm_lb195:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 274, 21);
                                                                }
gm_lb194:;
                                                            }
gm_lb193:;
                                                            uint32_t t1306 = F.l104;
                                                            uint32_t t1307 = (uint32_t)((uint32_t)t1306 + (uint32_t)((uint32_t)1ULL));
                                                            F.l104 = t1307;
                                                        }
                                                    }
                                                    goto gm_ls1308;
gm_ll1291:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb191; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb193; }
                                                    }
                                                    goto gm_lad;
gm_ls1308:;
gm_lb191:;
                                                    {
                                                        uint32_t t1309 = F.l102;
                                                        unsigned __int128 t1310 = (unsigned __int128)t1309;
                                                        gm_t6evimt84lndq t1311;
                                                        GM_ST(uint8_t, (uint8_t *)&t1311 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1311 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1311 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1311 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1311 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1311 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1311 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1311 + 16), t1310);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1311);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb190:;
                                                {
                                                    uint8_t t1312 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1313 = (uint8_t)(t1312 == ((uint8_t)32ULL));
                                                    if (!t1313) {
                                                        goto gm_lb196;
                                                    }
                                                    uint32_t t1314 = F.l96;
                                                    if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 280, 24);
                                                    uint32_t t1315 = (uint32_t)(t1314 % ((uint32_t)8ULL));
                                                    uint8_t t1316 = (!(t1315 == ((uint32_t)0ULL)));
                                                    if (t1316) {
                                                        void * t1317 = F.l0;
                                                        gm_tl874t2atnlh3 t1318 = F.l5;
                                                        uint32_t t1319 = F.l96;
                                                        gm_t88rcucg1b7uk t1320;
                                                        GM_ST(uint32_t, ((uint8_t *)&t1320 + 0), t1319);
                                                        gm_b16_8 t1321 = gm_f_format_ven7kt5_sso7d0d((void *)NULL, cx, NULL, t1320);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t1322 = GM_LD(gm_b16_8, ((uint8_t *)&t1321));
                                                        gm_t39uai1ajk3qv t1323;
                                                        gm_f_trap_jftbss6_sso7d0d((void *)&t1323, (void *)NULL, cx, NULL, t1317, t1318, t1322);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1323);
                                                        goto gm_fdone;
                                                    }
                                                    F.l107 = ((uint32_t)0ULL);
                                                    uint32_t t1324 = F.l96;
                                                    if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 281, 33);
                                                    uint32_t t1325 = (uint32_t)(t1324 / ((uint32_t)8ULL));
                                                    F.l106 = t1325;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1327 = F.l107;
                                                            uint32_t t1328 = F.l106;
                                                            uint8_t t1329 = (t1327 < t1328);
                                                            if (!t1329) {
                                                                goto gm_lb197;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1330 = F.l107;
                                                                        F.l108 = t1330;
                                                                        unsigned __int128 t1331 = F.l99;
                                                                        unsigned __int128 t1332 = F.l97;
                                                                        uint32_t t1333 = F.l108;
                                                                        uint32_t r1334; bool o1335 = __builtin_mul_overflow(t1333, ((uint32_t)8ULL), &r1334);
                                                                        if (o1335) gm_trap("integer overflow in `*`", gm_srcicq0s9qknrke, 281, 58);
                                                                        uint32_t t1336 = r1334;
                                                                        unsigned __int128 t1337 = (unsigned __int128)t1336;
                                                                        unsigned __int128 n1338 = (unsigned __int128)t1337;
                                                                        if (n1338 >= 128) gm_trap_shift((uint64_t)n1338, "u128", gm_srcicq0s9qknrke, 281, 48);
                                                                        unsigned __int128 t1339 = (unsigned __int128)(t1332 >> (int)n1338);
                                                                        unsigned __int128 t1340 = (unsigned __int128)(t1339 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 255ULL)));
                                                                        uint32_t t1341 = F.l96;
                                                                        if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 281, 83);
                                                                        uint32_t t1342 = (uint32_t)(t1341 / ((uint32_t)8ULL));
                                                                        uint32_t x1345 = t1342;
                                                                        uint32_t r1343 = (uint32_t)(x1345 - ((uint32_t)1ULL)); bool o1344 = r1343 > x1345;
                                                                        if (o1344) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 281, 83);
                                                                        uint32_t t1346 = r1343;
                                                                        uint32_t t1347 = F.l108;
                                                                        uint32_t x1350 = t1346;
                                                                        uint32_t r1348 = (uint32_t)(x1350 - t1347); bool o1349 = r1348 > x1350;
                                                                        if (o1349) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 281, 83);
                                                                        uint32_t t1351 = r1348;
                                                                        uint32_t r1352; bool o1353 = __builtin_mul_overflow(t1351, ((uint32_t)8ULL), &r1352);
                                                                        if (o1353) gm_trap("integer overflow in `*`", gm_srcicq0s9qknrke, 281, 82);
                                                                        uint32_t t1354 = r1352;
                                                                        unsigned __int128 t1355 = (unsigned __int128)t1354;
                                                                        unsigned __int128 n1356 = (unsigned __int128)t1355;
                                                                        if (n1356 >= 128) gm_trap_shift((uint64_t)n1356, "u128", gm_srcicq0s9qknrke, 281, 46);
                                                                        unsigned __int128 r1357 = (unsigned __int128)((unsigned __int128)t1340 << (int)n1356);
                                                                        bool o1358 = (unsigned __int128)(r1357 >> (int)n1356) != t1340;
                                                                        if (o1358) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 281, 46);
                                                                        unsigned __int128 t1359 = r1357;
                                                                        unsigned __int128 t1360 = (unsigned __int128)(t1331 | t1359);
                                                                        F.l99 = t1360;
                                                                        goto gm_lb200;
                                                                    }
gm_lb201:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 281, 21);
                                                                }
gm_lb200:;
                                                            }
gm_lb199:;
                                                            uint32_t t1361 = F.l107;
                                                            uint32_t t1362 = (uint32_t)((uint32_t)t1361 + (uint32_t)((uint32_t)1ULL));
                                                            F.l107 = t1362;
                                                        }
                                                    }
gm_lb197:;
                                                    goto gm_lb181;
                                                }
gm_lb196:;
                                                {
                                                    uint8_t t1363 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1364 = (uint8_t)(t1363 == ((uint8_t)35ULL));
                                                    if (!t1364) {
                                                        goto gm_lb202;
                                                    }
                                                    F.l110 = ((uint32_t)0ULL);
                                                    uint32_t t1365 = F.l96;
                                                    F.l109 = t1365;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1367 = F.l110;
                                                            uint32_t t1368 = F.l109;
                                                            uint8_t t1369 = (t1367 < t1368);
                                                            if (!t1369) {
                                                                goto gm_lb203;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1370 = F.l110;
                                                                        F.l111 = t1370;
                                                                        gm_closure t1371 = F.l98;
                                                                        uint32_t t1372 = F.l111;
                                                                        gm_closure t1373 = t1371;
                                                                        gm_node *ccx1374 = t1373.cx;
                                                                        void * t1375 = t1373.code;
                                                                        uint8_t t1376;
                                                                        if (GM_PTR_TAGGED(t1375)) {
                                                                            t1376 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1375))(t1372);
                                                                        } else {
                                                                            t1376 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1375)(t1373.env, ccx1374, NULL, t1372);
                                                                        }
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll1366;
                                                                        }
                                                                        if (t1376) {
                                                                            unsigned __int128 t1377 = F.l99;
                                                                            uint32_t t1378 = F.l96;
                                                                            uint32_t x1381 = t1378;
                                                                            uint32_t r1379 = (uint32_t)(x1381 - ((uint32_t)1ULL)); bool o1380 = r1379 > x1381;
                                                                            if (o1380) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 284, 54);
                                                                            uint32_t t1382 = r1379;
                                                                            uint32_t t1383 = F.l111;
                                                                            uint32_t x1386 = t1382;
                                                                            uint32_t r1384 = (uint32_t)(x1386 - t1383); bool o1385 = r1384 > x1386;
                                                                            if (o1385) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 284, 54);
                                                                            uint32_t t1387 = r1384;
                                                                            unsigned __int128 t1388 = (unsigned __int128)t1387;
                                                                            unsigned __int128 n1389 = (unsigned __int128)t1388;
                                                                            if (n1389 >= 128) gm_trap_shift((uint64_t)n1389, "u128", gm_srcicq0s9qknrke, 284, 38);
                                                                            unsigned __int128 r1390 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n1389);
                                                                            bool o1391 = (unsigned __int128)(r1390 >> (int)n1389) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                                            if (o1391) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 284, 38);
                                                                            unsigned __int128 t1392 = r1390;
                                                                            unsigned __int128 t1393 = (unsigned __int128)(t1377 | t1392);
                                                                            F.l99 = t1393;
                                                                        }
                                                                        goto gm_lb206;
                                                                    }
gm_lb207:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 283, 32);
                                                                }
gm_lb206:;
                                                            }
gm_lb205:;
                                                            uint32_t t1394 = F.l110;
                                                            uint32_t t1395 = (uint32_t)((uint32_t)t1394 + (uint32_t)((uint32_t)1ULL));
                                                            F.l110 = t1395;
                                                        }
                                                    }
                                                    goto gm_ls1396;
gm_ll1366:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb203; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb205; }
                                                    }
                                                    goto gm_lad;
gm_ls1396:;
gm_lb203:;
                                                    goto gm_lb181;
                                                }
gm_lb202:;
                                                {
                                                    {
                                                        {
                                                            void * t1397 = GM_LD(void *, ((uint8_t *)&F.l9));
                                                            uint64_t t1398 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1398)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1398, gm_srcicq0s9qknrke, 287, 41);
                                                            uint8_t t1399 = GM_LD(uint8_t, ((((uint8_t *)t1397) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                                            uint8_t t1400 = (uint8_t)(t1399 == ((uint8_t)0ULL));
                                                            if (!t1400) {
                                                                goto gm_lb210;
                                                            }
                                                            unsigned __int128 t1401 = GM_LD(unsigned __int128, ((((uint8_t *)t1397) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                                                            F.l112 = t1401;
                                                            {
                                                                void * t1402 = F.l0;
                                                                unsigned __int128 t1403 = F.l112;
                                                                void * t1404 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                uint64_t t1405 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1405)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1405, gm_srcicq0s9qknrke, 288, 53);
                                                                gm_t88rcucg1b7uk t1406 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1404) + (uintptr_t)((uint64_t)1ULL) * 88));
                                                                gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l113, (void *)NULL, cx, NULL, t1402, t1403, t1406);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            F.l114 = ((uint32_t)0ULL);
                                                            {
                                                                uint8_t t1407 = gm_f_is_negative_k87pp3n(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l113)));
                                                                uint8_t t1408 = (uint8_t)!t1407;
                                                                if (t1408) {
                                                                    {
                                                                        uint32_t t1409 = F.l96;
                                                                        uint64_t t1410 = (uint64_t)t1409;
                                                                        gm_tbil905j7kv47 t1411 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l113));
                                                                        gm_tbil905j7kv47 t1412;
                                                                        gm_f_from_u64_ud13q5v_sso7d0d((void *)&t1412, (void *)NULL, cx, NULL, t1410);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tbil905j7kv47 t1413;
                                                                        gm_f_rem_ib4l1vl_sso7d0d((void *)&t1413, (void *)NULL, cx, NULL, &t1411, &t1412);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tf5srh4mp4b3i t1414 = gm_f_to_u64_m01t1da(&t1413);
                                                                        F.l198 = t1414;
                                                                    }
                                                                    uint8_t t1415 = (uint8_t)((((uint8_t *)&F.l198))[8] != 0);
                                                                    if (t1415) {
                                                                        uint64_t t1416 = GM_LD(uint64_t, ((uint8_t *)&F.l198));
                                                                        F.l197 = t1416;
                                                                    } else {
                                                                        F.l197 = ((uint64_t)0ULL);
                                                                    }
                                                                    uint64_t t1417 = F.l197;
                                                                    uint32_t t1418 = (uint32_t)t1417;
                                                                    F.l114 = t1418;
                                                                }
                                                            }
                                                            gm_t15hmfia7l7vj t1419 = F.l1;
                                                            uint8_t t1420 = GM_LD(uint8_t, (((uint8_t *)&t1419) + 0));
                                                            uint8_t t1421 = (uint8_t)((t1420 == ((uint8_t)34ULL)));
                                                            gm_t15hmfia7l7vj t1422;
                                                            GM_ST(uint8_t, (uint8_t *)&t1422 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t1422 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t1422 + 4, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t1422 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t1422 + 0), ((uint8_t)34ULL));
                                                            if (t1421) {
                                                                uint32_t t1423 = F.l96;
                                                                uint32_t t1424 = F.l114;
                                                                uint32_t x1427 = t1423;
                                                                uint32_t r1425 = (uint32_t)(x1427 - t1424); bool o1426 = r1425 > x1427;
                                                                if (o1426) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 291, 43);
                                                                uint32_t t1428 = r1425;
                                                                uint32_t t1429 = F.l96;
                                                                if (t1429 == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 291, 42);
                                                                uint32_t t1430 = (uint32_t)(t1428 % t1429);
                                                                F.l114 = t1430;
                                                            }
                                                            F.l116 = ((uint32_t)0ULL);
                                                            uint32_t t1431 = F.l96;
                                                            F.l115 = t1431;
                                                            {
                                                                for (;;) {
                                                                    uint32_t t1433 = F.l116;
                                                                    uint32_t t1434 = F.l115;
                                                                    uint8_t t1435 = (t1433 < t1434);
                                                                    if (!t1435) {
                                                                        goto gm_lb211;
                                                                    }
                                                                    {
                                                                        {
                                                                            {
                                                                                uint32_t t1436 = F.l116;
                                                                                F.l117 = t1436;
                                                                                gm_closure t1437 = F.l98;
                                                                                uint32_t t1438 = F.l117;
                                                                                gm_closure t1439 = t1437;
                                                                                gm_node *ccx1440 = t1439.cx;
                                                                                void * t1441 = t1439.code;
                                                                                uint8_t t1442;
                                                                                if (GM_PTR_TAGGED(t1441)) {
                                                                                    t1442 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1441))(t1438);
                                                                                } else {
                                                                                    t1442 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1441)(t1439.env, ccx1440, NULL, t1438);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll1432;
                                                                                }
                                                                                if (t1442) {
                                                                                    unsigned __int128 t1443 = F.l99;
                                                                                    uint32_t t1444 = F.l117;
                                                                                    uint32_t t1445 = F.l114;
                                                                                    uint32_t r1446; bool o1447 = __builtin_add_overflow(t1444, t1445, &r1446);
                                                                                    if (o1447) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 294, 59);
                                                                                    uint32_t t1448 = r1446;
                                                                                    uint32_t t1449 = F.l96;
                                                                                    if (t1449 == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 294, 58);
                                                                                    uint32_t t1450 = (uint32_t)(t1448 % t1449);
                                                                                    unsigned __int128 t1451 = (unsigned __int128)t1450;
                                                                                    unsigned __int128 n1452 = (unsigned __int128)t1451;
                                                                                    if (n1452 >= 128) gm_trap_shift((uint64_t)n1452, "u128", gm_srcicq0s9qknrke, 294, 42);
                                                                                    unsigned __int128 r1453 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n1452);
                                                                                    bool o1454 = (unsigned __int128)(r1453 >> (int)n1452) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                                                    if (o1454) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 294, 42);
                                                                                    unsigned __int128 t1455 = r1453;
                                                                                    unsigned __int128 t1456 = (unsigned __int128)(t1443 | t1455);
                                                                                    F.l99 = t1456;
                                                                                }
                                                                                goto gm_lb214;
                                                                            }
gm_lb215:;
                                                                            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 293, 21);
                                                                        }
gm_lb214:;
                                                                    }
gm_lb213:;
                                                                    uint32_t t1457 = F.l116;
                                                                    uint32_t t1458 = (uint32_t)((uint32_t)t1457 + (uint32_t)((uint32_t)1ULL));
                                                                    F.l116 = t1458;
                                                                }
                                                            }
                                                            goto gm_ls1459;
gm_ll1432:;
                                                            if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                                            if (gm_unw.kind == GM_BREAK) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb211; }
                                                            if (gm_unw.kind == GM_CONTINUE) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb213; }
                                                            }
                                                            goto gm_lad;
gm_ls1459:;
gm_lb211:;
                                                            goto gm_lb209;
                                                        }
gm_lb210:;
                                                        {
                                                            void * t1460 = F.l0;
                                                            gm_tl874t2atnlh3 t1461 = F.l5;
                                                            gm_b16_8 t1462;
                                                            GM_ST(void *, (uint8_t *)&t1462, (void *)(gm_sv7lsha1e0i8r));
                                                            GM_ST(uintptr_t, (uint8_t *)&t1462 + 8, (uintptr_t)(12));
                                                            gm_t39uai1ajk3qv t1463;
                                                            gm_f_unsupported_2seq49l((void *)&t1463, t1460, GM_CONV(gm_cseahvg8v7p0vs, t1461), t1462);
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1463);
                                                            goto gm_fdone;
                                                        }
                                                    }
gm_lb209:;
                                                    goto gm_lb181;
                                                }
gm_lb208:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 261, 13);
                                            }
                                        }
gm_lb181:;
                                        void * t1464 = F.l0;
                                        unsigned __int128 t1465 = F.l99;
                                        gm_t88rcucg1b7uk t1466 = F.l11;
                                        unsigned __int128 t1467 = gm_f_wrap_bt8r149(t1464, t1465, GM_CONV(gm_csguankko4lmhd, t1466));
                                        gm_t6evimt84lndq t1468;
                                        GM_ST(uint8_t, (uint8_t *)&t1468 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t1468 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t1468 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1468 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1468 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1468 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t1468 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t1468 + 16), t1467);
                                        memset(&F.l196, 0, sizeof F.l196);
                                        ((uint8_t *)&F.l196)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l196 + 16), t1468);
                                        goto gm_lb179;
                                    }
                                }
gm_lb180:;
                                void * t1469 = F.l0;
                                gm_tl874t2atnlh3 t1470 = F.l5;
                                gm_b16_8 t1471;
                                GM_ST(void *, (uint8_t *)&t1471, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t1471 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t1472;
                                gm_f_unsupported_2seq49l((void *)&t1472, t1469, GM_CONV(gm_cseahvg8v7p0vs, t1470), t1471);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1472);
                                goto gm_fdone;
                                F.l196 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
                        }
gm_lb179:;
                        memmove(((uint8_t *)&F.l127), ((uint8_t *)&F.l196), 112);
                        goto gm_lb7;
                    }
                }
gm_lb170:;
            }
            switch (gm_c_builtin_psq6ql3_sso7d0d_1473(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
        }
gm_lb7:;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l127), 112);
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
