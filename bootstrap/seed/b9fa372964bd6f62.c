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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k6plhjms6le_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k8jj7v26652_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kas587l5b24_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kh2k139ai52_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klb4tqk5e4s_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_koi7tji8th6_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; } gm_thpdbp3q7rdrc;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; } gm_t0am46iohlpol;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_thpdbp3q7rdrc) == 16 && _Alignof(gm_thpdbp3q7rdrc) == 4 && offsetof(gm_thpdbp3q7rdrc, f0) == 0 && offsetof(gm_thpdbp3q7rdrc, f1) == 4 && offsetof(gm_thpdbp3q7rdrc, f2) == 8 && offsetof(gm_thpdbp3q7rdrc, f3) == 12, "layout of `(u32, u32, u32, u32)`");
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; } gm_tk22flr9mh3ql;
typedef struct { uint64_t f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tkb8hpcqf70t1;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; uint8_t f4; uint8_t p5[3]; uint32_t f5; uint32_t f6; uint32_t f7; uint32_t f8; uint32_t f9; uint8_t p10[4]; int64_t f10; } gm_tv02ib90236ti;
_Static_assert(sizeof(gm_t0am46iohlpol) == 2 && _Alignof(gm_t0am46iohlpol) == 1 && offsetof(gm_t0am46iohlpol, f0) == 0 && offsetof(gm_t0am46iohlpol, f1) == 1, "layout of `(Command, Command)`");
typedef struct { void * f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; uint32_t f5; gm_t9qkh0rsooc8d f6; uint8_t p7[3]; gm_trqfvmjtt4sij f7; } gm_t6elvmpssnitp;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_tk22flr9mh3ql) == 3 && _Alignof(gm_tk22flr9mh3ql) == 1 && offsetof(gm_tk22flr9mh3ql, f0) == 0 && offsetof(gm_tk22flr9mh3ql, f1) == 1 && offsetof(gm_tk22flr9mh3ql, f2) == 2, "layout of `(Punct, Punct, Punct)`");
_Static_assert(sizeof(gm_tkb8hpcqf70t1) == 24 && _Alignof(gm_tkb8hpcqf70t1) == 8 && offsetof(gm_tkb8hpcqf70t1, f0) == 0 && offsetof(gm_tkb8hpcqf70t1, f1) == 8, "layout of `(usize, Mark)`");
typedef struct { void * f0; gm_trqfvmjtt4sij f1; uint32_t f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; } gm_tovs8dbk32vt9;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tv02ib90236ti) == 40 && _Alignof(gm_tv02ib90236ti) == 8 && offsetof(gm_tv02ib90236ti, f0) == 0 && offsetof(gm_tv02ib90236ti, f1) == 1 && offsetof(gm_tv02ib90236ti, f2) == 2 && offsetof(gm_tv02ib90236ti, f3) == 3 && offsetof(gm_tv02ib90236ti, f4) == 4 && offsetof(gm_tv02ib90236ti, f5) == 8 && offsetof(gm_tv02ib90236ti, f6) == 12 && offsetof(gm_tv02ib90236ti, f7) == 16 && offsetof(gm_tv02ib90236ti, f8) == 20 && offsetof(gm_tv02ib90236ti, f9) == 24 && offsetof(gm_tv02ib90236ti, f10) == 32, "layout of `Ins`");
_Static_assert(sizeof(gm_t6elvmpssnitp) == 120 && _Alignof(gm_t6elvmpssnitp) == 8 && offsetof(gm_t6elvmpssnitp, f0) == 0 && offsetof(gm_t6elvmpssnitp, f1) == 8 && offsetof(gm_t6elvmpssnitp, f2) == 24 && offsetof(gm_t6elvmpssnitp, f3) == 40 && offsetof(gm_t6elvmpssnitp, f4) == 56 && offsetof(gm_t6elvmpssnitp, f5) == 72 && offsetof(gm_t6elvmpssnitp, f6) == 76 && offsetof(gm_t6elvmpssnitp, f7) == 80, "layout of `Joiner`");
_Static_assert(sizeof(gm_tovs8dbk32vt9) == 96 && _Alignof(gm_tovs8dbk32vt9) == 8 && offsetof(gm_tovs8dbk32vt9, f0) == 0 && offsetof(gm_tovs8dbk32vt9, f1) == 8 && offsetof(gm_tovs8dbk32vt9, f2) == 48 && offsetof(gm_tovs8dbk32vt9, f3) == 56, "layout of `Cloner`");
struct gm_fr_clone_region_867ft3u {
    gm_frame h;
    uint32_t l2; /* head */
    void * l4; /* f */
    gm_ti1pf1a08scv7 l9; /* blocks */
    gm_ti1pf1a08scv7 l10; /* values */
    gm_trqfvmjtt4sij l11; /* out */
    gm_closure l20; /* value */
    gm_trqfvmjtt4sij l28; /* kept */
    gm_tv02ib90236ti l39; /* i */
    uint32_t l57; /* b */
    uint32_t l58; /* n */
    gm_tv02ib90236ti l59; /* t */
    gm_trqfvmjtt4sij l69; /* order */
    gm_b16_8 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_drop_pred_hmprk48 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_5nn852g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_73v4ttb {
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
struct gm_fr_empty_slice_j41rrvu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_q5bjns8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_sc53cu2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_e31atda {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_extend_7hs67uj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_hashed_k5ap8tj {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_iegifbl {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_31aq2j6 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_b1hf3tu_27 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_g9qd1in {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_gtihbom {
    gm_frame h;
    gm_tv02ib90236ti l9; /* i */
    gm_b0_1 ret;
};
struct gm_fr_fn_su0pj4s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_get_q3uemcr {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_7ncmhk5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_has_args_f3uehb5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_hash_map_8lre197 {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_insist_vokri9m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_is_float_mt_r8s24bo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_touched_0lrfoic {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_join_copies_h5qldds {
    gm_frame h;
    void * l0; /* c */
    gm_b16_8 l3; /* first */
    gm_b16_8 l4; /* home */
    gm_trqfvmjtt4sij l9; /* reads */
    uint32_t l12; /* b */
    uint32_t l15; /* v */
    gm_closure l17; /* note */
    gm_t6elvmpssnitp l24; /* j */
    gm_b0_1 ret;
};
struct gm_fr_key_eq_td9pjmr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_nkn0rq8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_list_5dhgg4i {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_crb3gbl {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_glg30gi {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_new_cloner_kbjqogq {
    gm_frame h;
    gm_tovs8dbk32vt9 l1; /* c */
    gm_tovs8dbk32vt9 ret;
};
struct gm_fr_new_ins_0iqo16j {
    gm_frame h;
    gm_tv02ib90236ti l1; /* i */
    uint32_t ret;
};
struct gm_fr_note_d8t9vko {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_phi_type_vjj049l {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_push_7g6eqp6 {
    gm_frame h;
    gm_tv02ib90236ti l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_f9bu01m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_kcsrotf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_ucgmlo2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_33kejrs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_80s6ctu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ko1se61 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_pv624jj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reserve_8hbo1q9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sort_by_qadf6qg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sort_by_rs1hlo7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_target_aqeip7p {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_value_after_imta5m0 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_value_before_a0ti60b {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_value_otblfd7 {
    gm_frame h;
    uint32_t ret;
};
inline bool gm_eqo89coao8kc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqskds3peaki(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b16_8 gm_f_clone_region_867ft3u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_clone_region_867ft3u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_clone_region_867ft3u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) void gm_f_drop_pred_hmprk48(void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn852g(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_q5bjns8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_sc53cu2(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_k5ap8tj(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_iegifbl(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_31aq2j6(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_27(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_g9qd1in(void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_gtihbom(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_su0pj4s(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_each_operand_9ckpchc(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_each_operand_9ckpchc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_each_operand_9ckpchc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_each_target_sfeq8sn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_each_target_sfeq8sn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_each_target_sfeq8sn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_closure a2);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_q3uemcr(void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
inline __attribute__((aligned(4))) uint8_t gm_f_has_args_f3uehb5(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) uint8_t gm_f_has_value_179vhtj(void * a0);
__attribute__((aligned(4))) void gm_f_hash_map_8lre197(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_8lre197_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_8lre197_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_41b084m(gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_insert_d2f3mei(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_insert_d2f3mei_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_insert_d2f3mei_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_insist_vokri9m(uint8_t a0);
__attribute__((aligned(4))) void gm_f_introsort_deq0tqc(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_introsort_kf2st4m(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_mt_r8s24bo(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) uint8_t gm_f_is_float_val_hdprjk5(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_touched_0lrfoic(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_join_copies_h5qldds(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_join_copies_h5qldds_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_join_copies_h5qldds_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_crb3gbl(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_crb3gbl_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_crb3gbl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_glg30gi(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_glg30gi_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_glg30gi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_new_cloner_kbjqogq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_new_cloner_kbjqogq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_new_cloner_kbjqogq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_d8t9vko(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_phi_type_vjj049l(void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f9bu01m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f9bu01m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f9bu01m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kcsrotf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kcsrotf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kcsrotf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ko1se61(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ko1se61_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ko1se61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_pv624jj(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_pv624jj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_pv624jj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) uint32_t gm_f_remove_10muhi8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_sort_by_qadf6qg(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) void gm_f_sort_by_rs1hlo7(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
inline __attribute__((aligned(4))) uint32_t gm_f_target_aqeip7p(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) void * gm_f_terminator_vfgmu2g(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_update_preds_3o2akde(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_update_preds_3o2akde_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_update_preds_3o2akde_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_value_after_imta5m0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_value_after_imta5m0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_value_after_imta5m0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_value_before_a0ti60b(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_value_before_a0ti60b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_value_before_a0ti60b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_value_otblfd7(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h);
extern const uint8_t gm_cdeitfka372[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_2[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_3[1] __attribute__((aligned(1)));
extern const gm_k6plhjms6le_t gm_k6plhjms6le[1] __attribute__((aligned(8)));
extern const gm_k8jj7v26652_t gm_k8jj7v26652[1] __attribute__((aligned(8)));
extern const gm_kas587l5b24_t gm_kas587l5b24[1] __attribute__((aligned(8)));
extern const gm_kh2k139ai52_t gm_kh2k139ai52[1] __attribute__((aligned(8)));
extern const gm_klb4tqk5e4s_t gm_klb4tqk5e4s[1] __attribute__((aligned(8)));
extern const gm_koi7tji8th6_t gm_koi7tji8th6[1] __attribute__((aligned(8)));
extern const uint8_t gm_scse5dtccd9vf[51];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srckdgk7g9hikg0[];
extern const char gm_srco6vk2t1k7lkg[];
extern const char gm_srcrgc9bkquf6nr[];
inline bool gm_eqo89coao8kc(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqskds3peaki(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn852g(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_5nn852g F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_73v4ttb F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_j41rrvu F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_q5bjns8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_q5bjns8 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 12)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_sc53cu2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_sc53cu2 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_entry_e31atda F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 517u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_k5ap8tj(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 8);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 8) + 4);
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
        gm_b0_1 t29 = gm_f_grow_7ncmhk5((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 8);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint32_t t63 = gm_l1;
    uint32_t t64 = gm_l2;
    gm_tcc1rq4n1avb2 t65;
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 4), t64);
    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)t62), t65);
    void * t66 = gm_l6;
    void * t67 = (void *)((uint8_t *)t66);
    void * t68 = gm_l6;
    void * t69 = (void *)(((uint8_t *)t68) + 4);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_entry_e31atda F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 517u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_k5ap8tj(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 8);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 8) + 4);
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
        gm_b0_1 t29 = gm_f_grow_7ncmhk5_s8bq5vr((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 8);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint32_t t63 = gm_l1;
    uint32_t t64 = gm_l2;
    gm_tcc1rq4n1avb2 t65;
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 4), t64);
    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)t62), t65);
    void * t66 = gm_l6;
    void * t67 = (void *)((uint8_t *)t66);
    void * t68 = gm_l6;
    void * t69 = (void *)(((uint8_t *)t68) + 4);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_entry_e31atda F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 517u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_k5ap8tj(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 8);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 8) + 4);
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
        gm_b0_1 t29 = gm_f_grow_7ncmhk5_sso7d0d((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 8);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint32_t t63 = gm_l1;
    uint32_t t64 = gm_l2;
    gm_tcc1rq4n1avb2 t65;
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 4), t64);
    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)t62), t65);
    void * t66 = gm_l6;
    void * t67 = (void *)((uint8_t *)t66);
    void * t68 = gm_l6;
    void * t69 = (void *)(((uint8_t *)t68) + 4);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_7hs67uj F;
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
        gm_b0_1 t16 = gm_f_regrow_2onqfca((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_7hs67uj F;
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
        gm_b0_1 t16 = gm_f_regrow_2onqfca_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_7hs67uj F;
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
        gm_b0_1 t16 = gm_f_regrow_2onqfca_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_k5ap8tj(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_k5ap8tj F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 8);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_td9pjmr(t60, t61);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_iegifbl(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_iegifbl F;
    void * gm_l0; /* m */
    void * gm_l1; /* k */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 24));
    uint8_t t4 = ((t3 == ((uint64_t)0ULL)));
    if (t4) {
        gm_tf5srh4mp4b3i t5;
        memset(&t5, 0, sizeof t5);
        F.ret = t5;
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = gm_l1;
    void * t8 = gm_l1;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 40));
    uint64_t t11 = gm_f_key_hash_nkn0rq8(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_k5ap8tj(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fn_31aq2j6(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_31aq2j6 F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 43u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)t2));
    void * t4 = gm_l1;
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)t4));
    uint8_t t6 = (t3 < t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_27(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_27 F;
    void * gm_l0; /* slot */
    uint64_t gm_l1; /* seed */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    if ((uintptr_t)t2 % 4 != 0) gm_trap_misaligned((uintptr_t)t2, 4, gm_srcbsc23is03ttm, 129, 142);
    void * t3 = t2;
    void * t4 = (void *)((uint8_t *)t3);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fn_g9qd1in(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_g9qd1in F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)t2));
    void * t4 = gm_l1;
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)t4));
    uint8_t t6 = (t3 < t5);
    if (t6) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t7 = gm_l0;
        uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)t7));
        void * t9 = gm_l1;
        uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)t9));
        uint8_t t11 = ((t8 == t10));
        if (t11) {
            void * t12 = gm_l0;
            uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)t12) + 4));
            void * t14 = gm_l1;
            uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t14) + 4));
            uint8_t t16 = (t13 < t15);
            gm_l3 = t16;
        } else {
            gm_l3 = ((uint8_t)0);
        }
        uint8_t t17 = gm_l3;
        gm_l2 = t17;
    }
    uint8_t t18 = gm_l2;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_su0pj4s(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_su0pj4s F;
    uint32_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_closure t2 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_join_copies_h5qldds *)((&F.h)->up))->l17));
    uint32_t t3 = gm_l0;
    gm_closure t4 = t2;
    gm_node *ccx5 = t4.cx;
    gm_node cn6; { gm_node *f = gm_find(cx, 587034433); if (f) { cn6 = *f; cn6.next = ccx5; ccx5 = &cn6; } }
    void * t7 = t4.code;
    gm_b0_1 t8;
    if (GM_PTR_TAGGED(t7)) {
        ((void (*)(uint32_t))GM_PTR_UNTAG(t7))(t3);
    } else {
        t8 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t7)(t4.env, ccx5, NULL, t3);
    }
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_q3uemcr(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_q3uemcr F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_iegifbl(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_t9805qtonbsag t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 8) + 4));
    gm_t9805qtonbsag t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[4] = 1;
    F.ret = t13;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_7ncmhk5 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_27));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_7ncmhk5 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_s8bq5vr((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_27));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_7ncmhk5 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_27));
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_args_f3uehb5(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_args_f3uehb5 F;
    gm_t9qkh0rsooc8d gm_l0; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 10u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)7ULL));
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)65ULL));
    gm_t0am46iohlpol t5;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t5 + 0), t3);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t5 + 1), t4);
    uint8_t t6 = 0;
    if (gm_eqskds3peaki(((uint8_t *)&t5) + 0, ((uint8_t *)&t2))) t6 = 1;
    if (gm_eqskds3peaki(((uint8_t *)&t5) + 1, ((uint8_t *)&t2))) t6 = 1;
    uint8_t t7 = (uint8_t)(t6);
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_hash_map_8lre197_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_8lre197 F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_sc53cu2();
    gm_b16_8 t3 = gm_f_empty_slice_ijtp9lo();
    gm_l1 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    void * t5 = t4;
    uint64_t t6 = gm_l0;
    gm_t3mf58gv9kf3n t7 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 0), t2);
    GM_ST(void *, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 16), t5);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 32), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 40), t6);
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 48), t7);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_hash_map_8lre197_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_8lre197 F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_sc53cu2();
    gm_b16_8 t3 = gm_f_empty_slice_ijtp9lo();
    gm_l1 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    void * t5 = t4;
    uint64_t t6 = gm_l0;
    gm_t3mf58gv9kf3n t7 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 0), t2);
    GM_ST(void *, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 16), t5);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 32), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 40), t6);
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 48), t7);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_insist_vokri9m(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_insist_vokri9m F;
    uint8_t gm_l0; /* ok */
    GM_STACK_CHECK_SHALLOW(&F, 19u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (uint8_t)!t2;
    if (t3) {
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_scse5dtccd9vf));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(50));
        gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t4)), GM_LD(uintptr_t, ((uint8_t *)&t4) + 8), gm_srco6vk2t1k7lkg, 22, 17);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_mt_r8s24bo(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_float_mt_r8s24bo F;
    gm_t9qkh0rsooc8d gm_l0; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 12u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)8ULL));
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)9ULL));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)10ULL));
    gm_tk22flr9mh3ql t6;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t6 + 0), t3);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t6 + 1), t4);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t6 + 2), t5);
    uint8_t t7 = 0;
    if (gm_eqo89coao8kc(((uint8_t *)&t6) + 0, ((uint8_t *)&t2))) t7 = 1;
    if (gm_eqo89coao8kc(((uint8_t *)&t6) + 1, ((uint8_t *)&t2))) t7 = 1;
    if (gm_eqo89coao8kc(((uint8_t *)&t6) + 2, ((uint8_t *)&t2))) t7 = 1;
    uint8_t t8 = (uint8_t)(t7);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_td9pjmr F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 101u);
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
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)t11));
    void * t13 = gm_l1;
    uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)t13));
    uint8_t t15 = ((t12 == t14));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_nkn0rq8 F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 125u);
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
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash467d5cm1d5(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5dhgg4i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_73v4ttb();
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
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5dhgg4i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_73v4ttb();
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
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5dhgg4i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_73v4ttb();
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
inline __attribute__((aligned(4))) void gm_f_list_crb3gbl(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_crb3gbl F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_5nn852g();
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
inline __attribute__((aligned(4))) void gm_f_list_crb3gbl_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_crb3gbl F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_5nn852g();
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
inline __attribute__((aligned(4))) void gm_f_list_crb3gbl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_crb3gbl F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_5nn852g();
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
inline __attribute__((aligned(4))) void gm_f_list_glg30gi(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_glg30gi F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_q5bjns8();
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
inline __attribute__((aligned(4))) void gm_f_list_glg30gi_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_glg30gi F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_q5bjns8();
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
inline __attribute__((aligned(4))) void gm_f_list_glg30gi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_glg30gi F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_q5bjns8();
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_new_ins_0iqo16j F;
    void * gm_l0; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_7g6eqp6((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 346, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 346, 5);
    uint32_t t11 = (uint32_t)t10;
    F.ret = t11;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_new_ins_0iqo16j F;
    void * gm_l0; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_7g6eqp6_s8bq5vr((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 346, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 346, 5);
    uint32_t t11 = (uint32_t)t10;
    F.ret = t11;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_new_ins_0iqo16j F;
    void * gm_l0; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_7g6eqp6_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 346, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 346, 5);
    uint32_t t11 = (uint32_t)t10;
    F.ret = t11;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)a1), 40);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)a1), 40);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)a1), 40);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f9bu01m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_f9bu01m F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_q5bjns8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ko1se61((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f9bu01m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_f9bu01m F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_q5bjns8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ko1se61_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f9bu01m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_f9bu01m F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_q5bjns8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ko1se61_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kcsrotf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1) {
    struct gm_fr_push_kcsrotf F;
    void * gm_l0; /* l */
    gm_thpdbp3q7rdrc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_5nn852g();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_pv624jj((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_thpdbp3q7rdrc t15 = gm_l1;
    GM_ST(gm_thpdbp3q7rdrc, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kcsrotf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1) {
    struct gm_fr_push_kcsrotf F;
    void * gm_l0; /* l */
    gm_thpdbp3q7rdrc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_5nn852g();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_pv624jj_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_thpdbp3q7rdrc t15 = gm_l1;
    GM_ST(gm_thpdbp3q7rdrc, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kcsrotf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1) {
    struct gm_fr_push_kcsrotf F;
    void * gm_l0; /* l */
    gm_thpdbp3q7rdrc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_5nn852g();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_pv624jj_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_thpdbp3q7rdrc t15 = gm_l1;
    GM_ST(gm_thpdbp3q7rdrc, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_put_33kejrs F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_e31atda((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint32_t t7 = gm_l2;
        GM_ST(uint32_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_put_33kejrs F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_e31atda_s8bq5vr((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint32_t t7 = gm_l2;
        GM_ST(uint32_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_put_33kejrs F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_e31atda_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint32_t t7 = gm_l2;
        GM_ST(uint32_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ko1se61(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ko1se61 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ko1se61_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ko1se61 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ko1se61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ko1se61 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_pv624jj(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_pv624jj F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_pv624jj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_pv624jj F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_pv624jj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_pv624jj F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_8hbo1q9 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2onqfca((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_8hbo1q9 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2onqfca_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_8hbo1q9 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2onqfca_sso7d0d((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) void gm_f_sort_by_qadf6qg(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_qadf6qg F;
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
    gm_f_introsort_deq0tqc(t2, t3);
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
inline __attribute__((aligned(4))) void gm_f_sort_by_rs1hlo7(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_rs1hlo7 F;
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
    gm_f_introsort_kf2st4m(t2, t3);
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
inline __attribute__((aligned(4))) uint32_t gm_f_target_aqeip7p(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_target_aqeip7p F;
    uint32_t gm_l0; /* t */
    GM_STACK_CHECK(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t gm_l1;
    uint32_t gm_l2;
    gm_t9805qtonbsag gm_l3;
    uint32_t t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l2));
    uint8_t t4 = ((t2 == t3));
    if (t4) {
        uint32_t t5 = gm_l0;
        gm_l1 = t5;
    } else {
        void * t6 = (void *)((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l9);
        uint32_t t7 = gm_l0;
        gm_t9805qtonbsag t8 = gm_f_get_q3uemcr(t6, t7);
        gm_l3 = t8;
        uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
        if (t9) {
            uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
            gm_l2 = t10;
        } else {
            uint32_t t11 = gm_l0;
            gm_l2 = t11;
        }
        uint32_t t12 = gm_l2;
        gm_l1 = t12;
    }
    uint32_t t13 = gm_l1;
    F.ret = t13;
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
inline __attribute__((aligned(4))) uint32_t gm_f_value_otblfd7(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_value_otblfd7 F;
    uint32_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 98u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t gm_l1;
    uint32_t gm_l2;
    gm_t9805qtonbsag gm_l3;
    uint32_t t2 = gm_l0;
    uint8_t t3 = ((t2 == ((uint32_t)4294967295ULL)));
    if (t3) {
        gm_l1 = ((uint32_t)4294967295ULL);
    } else {
        void * t4 = (void *)((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l10);
        uint32_t t5 = gm_l0;
        uint32_t t6 = (uint32_t)~((uint32_t)3758096384ULL);
        uint32_t t7 = (uint32_t)(t5 & t6);
        gm_t9805qtonbsag t8 = gm_f_get_q3uemcr(t4, t7);
        gm_l3 = t8;
        uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
        if (t9) {
            uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
            gm_l2 = t10;
        } else {
            uint32_t t11 = gm_l0;
            uint32_t t12 = (uint32_t)~((uint32_t)3758096384ULL);
            uint32_t t13 = (uint32_t)(t11 & t12);
            gm_l2 = t13;
        }
        uint32_t t14 = gm_l2;
        uint32_t t15 = gm_l0;
        uint32_t t16 = (uint32_t)(t15 & ((uint32_t)3758096384ULL));
        uint32_t t17 = (uint32_t)(t14 | t16);
        gm_l1 = t17;
    }
    uint32_t t18 = gm_l1;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint32_t, v));
}
__attribute__((aligned(4))) gm_b16_8 gm_f_clone_region_867ft3u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2, gm_b16_8 a3) {
    struct gm_fr_clone_region_867ft3u F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* region */
    gm_b16_8 gm_l3; /* moved */
    uint8_t gm_l5; /* again */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* b */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint32_t gm_l14; /* b */
    uint32_t gm_l15; /* n */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint32_t gm_l18; /* v */
    uint32_t gm_l19; /* w */
    gm_closure gm_l21; /* target */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* k */
    uint32_t gm_l25; /* b */
    uint32_t gm_l26; /* n */
    gm_b16_8 gm_l27; /* preds */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* j */
    uint32_t gm_l32; /* p */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* j */
    gm_b16_8 gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint32_t gm_l38; /* w */
    uint32_t gm_l40; /* x */
    uint32_t gm_l41; /* at */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint64_t gm_l44; /* j */
    uint32_t gm_l45; /* x */
    void * gm_l46; /* j */
    uint32_t gm_l47; /* at */
    uint32_t gm_l48; /* <tmp> */
    uint32_t gm_l49; /* <tmp> */
    uint32_t gm_l50; /* t */
    uint32_t gm_l51; /* at */
    uint32_t gm_l52; /* <tmp> */
    uint32_t gm_l53; /* <tmp> */
    uint32_t gm_l54; /* t */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    uint32_t gm_l60; /* entry */
    gm_b16_8 gm_l61; /* <tmp> */
    uint64_t gm_l62; /* <tmp> */
    uint32_t gm_l63; /* p */
    void * gm_l64; /* t */
    uint32_t gm_l65; /* <tmp> */
    uint32_t gm_l66; /* <tmp> */
    uint32_t gm_l67; /* j */
    uint64_t gm_l68; /* at */
    GM_STACK_CHECK(&F, 4824u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    gm_tn68el8d14vku gm_l70;
    gm_tn68el8d14vku gm_l71;
    uint8_t gm_l72;
    uint8_t gm_l73;
    gm_tf5srh4mp4b3i gm_l74;
    uint32_t gm_l75;
    uint32_t gm_l76;
    gm_t9805qtonbsag gm_l77;
    gm_tv02ib90236ti gm_l78;
    gm_t9qkh0rsooc8d gm_l79;
    uint32_t gm_l80;
    uint32_t gm_l81;
    gm_t9805qtonbsag gm_l82;
    gm_t9805qtonbsag gm_l83;
    {
        void * t84 = gm_l0;
        void * t85 = GM_LD(void *, ((uint8_t *)t84));
        F.l4 = t85;
        void * t86 = gm_l0;
        void * t87 = GM_LD(void *, (((uint8_t *)t86) + 8));
        uint64_t t88 = GM_LD(uint64_t, ((((uint8_t *)t86) + 8) + 8));
        uint32_t t89 = F.l2;
        if ((uintptr_t)t89 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t89, t88, gm_srckdgk7g9hikg0, 40, 14);
        uint32_t t90 = GM_LD(uint32_t, (((uint8_t *)t87) + (uintptr_t)t89 * 4));
        uint8_t t91 = (!(t90 == ((uint32_t)0ULL)));
        gm_l5 = t91;
        uint8_t t92 = gm_l5;
        uint8_t t93 = (uint8_t)!t92;
        if (t93) {
            void * t94 = gm_l0;
            void * t95 = gm_l0;
            uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)t95) + 48));
            uint32_t r97; bool o98 = __builtin_add_overflow(t96, ((uint32_t)1ULL), &r97);
            if (o98) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 42, 9);
            uint32_t t99 = r97;
            GM_ST(uint32_t, (((uint8_t *)t94) + 48), t99);
            gm_b16_8 t100 = gm_l1;
            gm_l6 = t100;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t102 = gm_l7;
                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t104 = (t102 < t103);
                    if (!t104) {
                        goto gm_lb1;
                    }
                    {
                        void * t105 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t107 = gm_l7;
                        {
                            {
                                uint32_t t108 = GM_LD(uint32_t, (((uint8_t *)t105) + (uintptr_t)t107 * 4));
                                gm_l8 = t108;
                                void * t109 = gm_l0;
                                void * t110 = GM_LD(void *, (((uint8_t *)t109) + 8));
                                uint64_t t111 = GM_LD(uint64_t, ((((uint8_t *)t109) + 8) + 8));
                                uint32_t t112 = gm_l8;
                                if ((uintptr_t)t112 >= (uintptr_t)(t111)) gm_trap_index((uintptr_t)t112, t111, gm_srckdgk7g9hikg0, 43, 27);
                                void * t113 = gm_l0;
                                uint32_t t114 = GM_LD(uint32_t, (((uint8_t *)t113) + 48));
                                GM_ST(uint32_t, (((uint8_t *)t110) + (uintptr_t)t112 * 4), t114);
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 43, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint64_t t115 = gm_l7;
                    uint64_t t116 = (uint64_t)((uint64_t)t115 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t116;
                }
            }
gm_lb1:;
        }
        gm_ti1pf1a08scv7 t117;
        gm_f_hash_map_8lre197((void *)&t117, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t117;
        gm_ti1pf1a08scv7 t118;
        gm_f_hash_map_8lre197((void *)&t118, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t118;
        gm_trqfvmjtt4sij t119;
        gm_f_list_go2qg0b((void *)&t119, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t119;
        gm_b16_8 t120 = gm_l1;
        gm_l12 = t120;
        gm_l13 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t122 = gm_l13;
                uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint8_t t124 = (t122 < t123);
                if (!t124) {
                    goto gm_lb6;
                }
                {
                    void * t125 = GM_LD(void *, ((uint8_t *)&gm_l12));
                    uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint64_t t127 = gm_l13;
                    {
                        {
                            uint32_t t128 = GM_LD(uint32_t, (((uint8_t *)t125) + (uintptr_t)t127 * 4));
                            gm_l14 = t128;
                            void * t129 = F.l4;
                            uint32_t t130 = gm_f_new_block_9e7d5je((void *)NULL, cx, NULL, t129);
                            if (gm_unw.kind) {
                                goto gm_ll121;
                            }
                            gm_l15 = t130;
                            void * t131 = gm_l0;
                            void * t132 = (void *)(((uint8_t *)t131) + 8);
                            gm_b0_1 t133 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t132, ((uint32_t)4294967295ULL));
                            if (gm_unw.kind) {
                                goto gm_ll121;
                            }
                            void * t134 = F.l4;
                            void * t135 = GM_LD(void *, (((uint8_t *)t134) + 88));
                            uint64_t t136 = GM_LD(uint64_t, ((((uint8_t *)t134) + 88) + 8));
                            uint32_t t137 = gm_l15;
                            if ((uintptr_t)t137 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t137, t136, gm_srckdgk7g9hikg0, 51, 9);
                            void * t138 = F.l4;
                            void * t139 = GM_LD(void *, (((uint8_t *)t138) + 88));
                            uint64_t t140 = GM_LD(uint64_t, ((((uint8_t *)t138) + 88) + 8));
                            uint32_t t141 = gm_l14;
                            if ((uintptr_t)t141 >= (uintptr_t)(t140)) gm_trap_index((uintptr_t)t141, t140, gm_srckdgk7g9hikg0, 51, 28);
                            uint8_t t142 = GM_LD(uint8_t, ((((uint8_t *)t139) + (uintptr_t)t141 * 88) + 80));
                            GM_ST(uint8_t, ((((uint8_t *)t135) + (uintptr_t)t137 * 88) + 80), t142);
                            void * t143 = F.l4;
                            void * t144 = GM_LD(void *, (((uint8_t *)t143) + 88));
                            uint64_t t145 = GM_LD(uint64_t, ((((uint8_t *)t143) + 88) + 8));
                            uint32_t t146 = gm_l15;
                            if ((uintptr_t)t146 >= (uintptr_t)(t145)) gm_trap_index((uintptr_t)t146, t145, gm_srckdgk7g9hikg0, 52, 9);
                            void * t147 = F.l4;
                            void * t148 = GM_LD(void *, (((uint8_t *)t147) + 88));
                            uint64_t t149 = GM_LD(uint64_t, ((((uint8_t *)t147) + 88) + 8));
                            uint32_t t150 = gm_l14;
                            if ((uintptr_t)t150 >= (uintptr_t)(t149)) gm_trap_index((uintptr_t)t150, t149, gm_srckdgk7g9hikg0, 52, 28);
                            uint8_t t151 = GM_LD(uint8_t, ((((uint8_t *)t148) + (uintptr_t)t150 * 88) + 81));
                            GM_ST(uint8_t, ((((uint8_t *)t144) + (uintptr_t)t146 * 88) + 81), t151);
                            void * t152 = (void *)((uint8_t *)&F.l9);
                            uint32_t t153 = gm_l14;
                            uint32_t t154 = gm_l15;
                            gm_b0_1 t155 = gm_f_put_33kejrs((void *)NULL, cx, NULL, t152, t153, t154);
                            if (gm_unw.kind) {
                                goto gm_ll121;
                            }
                            void * t156 = (void *)((uint8_t *)&F.l11);
                            uint32_t t157 = gm_l15;
                            gm_b0_1 t158 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t156, t157);
                            if (gm_unw.kind) {
                                goto gm_ll121;
                            }
                            void * t159 = F.l4;
                            void * t160 = GM_LD(void *, (((uint8_t *)t159) + 88));
                            uint64_t t161 = GM_LD(uint64_t, ((((uint8_t *)t159) + 88) + 8));
                            uint32_t t162 = gm_l14;
                            if ((uintptr_t)t162 >= (uintptr_t)(t161)) gm_trap_index((uintptr_t)t162, t161, gm_srckdgk7g9hikg0, 55, 18);
                            gm_b16_8 t163 = GM_LD(gm_b16_8, (((uint8_t *)t160) + (uintptr_t)t162 * 88));
                            gm_l16 = t163;
                            gm_l17 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t165 = gm_l17;
                                    uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint8_t t167 = (t165 < t166);
                                    if (!t167) {
                                        goto gm_lb11;
                                    }
                                    {
                                        void * t168 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                        uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                        uint64_t t170 = gm_l17;
                                        {
                                            {
                                                uint32_t t171 = GM_LD(uint32_t, (((uint8_t *)t168) + (uintptr_t)t170 * 4));
                                                gm_l18 = t171;
                                                void * t172 = F.l4;
                                                void * t173 = F.l4;
                                                void * t174 = GM_LD(void *, (((uint8_t *)t173) + 8));
                                                uint64_t t175 = GM_LD(uint64_t, ((((uint8_t *)t173) + 8) + 8));
                                                uint32_t t176 = gm_l18;
                                                if ((uintptr_t)t176 >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)t176, t175, gm_srckdgk7g9hikg0, 56, 28);
                                                uint32_t t177 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t172, &(*(gm_tv02ib90236ti *)(((uint8_t *)t174) + (uintptr_t)t176 * 40)));
                                                if (gm_unw.kind) {
                                                    goto gm_ll164;
                                                }
                                                gm_l19 = t177;
                                                void * t178 = F.l4;
                                                void * t179 = GM_LD(void *, (((uint8_t *)t178) + 88));
                                                uint64_t t180 = GM_LD(uint64_t, ((((uint8_t *)t178) + 88) + 8));
                                                uint32_t t181 = gm_l15;
                                                if ((uintptr_t)t181 >= (uintptr_t)(t180)) gm_trap_index((uintptr_t)t181, t180, gm_srckdgk7g9hikg0, 57, 13);
                                                void * t182 = (void *)(((uint8_t *)t179) + (uintptr_t)t181 * 88);
                                                uint32_t t183 = gm_l19;
                                                gm_b0_1 t184 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t182, t183);
                                                if (gm_unw.kind) {
                                                    goto gm_ll164;
                                                }
                                                void * t185 = (void *)((uint8_t *)&F.l10);
                                                uint32_t t186 = gm_l18;
                                                uint32_t t187 = gm_l19;
                                                gm_b0_1 t188 = gm_f_put_33kejrs((void *)NULL, cx, NULL, t185, t186, t187);
                                                if (gm_unw.kind) {
                                                    goto gm_ll164;
                                                }
                                                void * t189 = F.l4;
                                                void * t190 = GM_LD(void *, (((uint8_t *)t189) + 8));
                                                uint64_t t191 = GM_LD(uint64_t, ((((uint8_t *)t189) + 8) + 8));
                                                uint32_t t192 = gm_l18;
                                                if ((uintptr_t)t192 >= (uintptr_t)(t191)) gm_trap_index((uintptr_t)t192, t191, gm_srckdgk7g9hikg0, 59, 27);
                                                void * t193 = (void *)(((uint8_t *)t190) + (uintptr_t)t192 * 40);
                                                uint8_t t194 = gm_f_has_value_179vhtj(t193);
                                                if (t194) {
                                                    uint8_t t195 = gm_l5;
                                                    uint8_t t196 = (uint8_t)!t195;
                                                    if (t196) {
                                                        void * t197 = gm_l0;
                                                        void * t198 = (void *)(((uint8_t *)t197) + 56);
                                                        uint32_t t199 = gm_l18;
                                                        uint32_t t200 = gm_l14;
                                                        uint32_t t201 = gm_l18;
                                                        gm_tl874t2atnlh3 t202;
                                                        GM_ST(uint32_t, ((uint8_t *)&t202 + 0), t199);
                                                        GM_ST(uint32_t, ((uint8_t *)&t202 + 4), t200);
                                                        GM_ST(uint32_t, ((uint8_t *)&t202 + 8), t201);
                                                        gm_b0_1 t203 = gm_f_push_f9bu01m((void *)NULL, cx, NULL, t198, t202);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll164;
                                                        }
                                                    }
                                                    void * t204 = gm_l0;
                                                    void * t205 = (void *)(((uint8_t *)t204) + 56);
                                                    uint32_t t206 = gm_l18;
                                                    uint32_t t207 = gm_l15;
                                                    uint32_t t208 = gm_l19;
                                                    gm_tl874t2atnlh3 t209;
                                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 0), t206);
                                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 4), t207);
                                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 8), t208);
                                                    gm_b0_1 t210 = gm_f_push_f9bu01m((void *)NULL, cx, NULL, t205, t209);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll164;
                                                    }
                                                }
                                                goto gm_lb14;
                                            }
gm_lb15:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 55, 9);
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    uint64_t t211 = gm_l17;
                                    uint64_t t212 = (uint64_t)((uint64_t)t211 + (uint64_t)((uint64_t)1ULL));
                                    gm_l17 = t212;
                                }
                            }
                            goto gm_ls213;
gm_ll164:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb11; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb13; }
                            }
                            goto gm_ll121;
gm_ls213:;
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 48, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t214 = gm_l13;
                uint64_t t215 = (uint64_t)((uint64_t)t214 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t215;
            }
        }
        goto gm_ls216;
gm_ll121:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls216:;
gm_lb6:;
    }
    {
        gm_closure t217 = ((gm_closure){(void *)gm_f_value_otblfd7, (void *)&F.h, cx});
        F.l20 = t217;
        gm_closure t218 = ((gm_closure){(void *)gm_f_target_aqeip7p, (void *)&F.h, cx});
        gm_l21 = t218;
        gm_b16_8 t219 = gm_l1;
        gm_l22 = t219;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t221 = gm_l23;
                    uint64_t t222 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint8_t t223 = (t221 < t222);
                    if (!t223) {
                        goto gm_lb16;
                    }
                    {
                        {
                            uint64_t t224 = gm_l23;
                            void * t225 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint64_t t227 = gm_l23;
                            uint32_t t228 = GM_LD(uint32_t, (((uint8_t *)t225) + (uintptr_t)t227 * 4));
                            gm_tn68el8d14vku t229;
                            GM_ST(uint32_t, (uint8_t *)&t229 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t229 + 0), t224);
                            GM_ST(uint32_t, ((uint8_t *)&t229 + 8), t228);
                            gm_l70 = t229;
                            {
                                {
                                    {
                                        {
                                            uint64_t t230 = GM_LD(uint64_t, ((uint8_t *)&gm_l70));
                                            gm_l24 = t230;
                                            uint32_t t231 = GM_LD(uint32_t, (((uint8_t *)&gm_l70) + 8));
                                            gm_l25 = t231;
                                            void * t232 = GM_LD(void *, ((uint8_t *)&F.l11));
                                            uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                            uint64_t t234 = gm_l24;
                                            if ((uintptr_t)t234 >= (uintptr_t)(t233)) gm_trap_index((uintptr_t)t234, t233, gm_srckdgk7g9hikg0, 69, 14);
                                            uint32_t t235 = GM_LD(uint32_t, (((uint8_t *)t232) + (uintptr_t)t234 * 4));
                                            gm_l26 = t235;
                                            void * t236 = F.l4;
                                            void * t237 = GM_LD(void *, (((uint8_t *)t236) + 88));
                                            uint64_t t238 = GM_LD(uint64_t, ((((uint8_t *)t236) + 88) + 8));
                                            uint32_t t239 = gm_l25;
                                            if ((uintptr_t)t239 >= (uintptr_t)(t238)) gm_trap_index((uintptr_t)t239, t238, gm_srckdgk7g9hikg0, 70, 18);
                                            gm_b16_8 t240 = GM_LD(gm_b16_8, ((((uint8_t *)t237) + (uintptr_t)t239 * 88) + 40));
                                            gm_l27 = t240;
                                            gm_trqfvmjtt4sij t241;
                                            gm_f_list_5dhgg4i((void *)&t241, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll220;
                                            }
                                            F.l28 = t241;
                                            gm_b16_8 t242 = gm_l27;
                                            gm_b16_8 t243 = GM_LD(gm_b16_8, ((uint8_t *)&t242));
                                            gm_l29 = t243;
                                            gm_l30 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t245 = gm_l30;
                                                    uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                    uint8_t t247 = (t245 < t246);
                                                    if (!t247) {
                                                        goto gm_lb21;
                                                    }
                                                    {
                                                        uint64_t t248 = gm_l30;
                                                        void * t249 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                                        uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                        uint64_t t251 = gm_l30;
                                                        uint32_t t252 = GM_LD(uint32_t, (((uint8_t *)t249) + (uintptr_t)t251 * 4));
                                                        gm_tn68el8d14vku t253;
                                                        GM_ST(uint32_t, (uint8_t *)&t253 + 12, 0);
                                                        GM_ST(uint64_t, ((uint8_t *)&t253 + 0), t248);
                                                        GM_ST(uint32_t, ((uint8_t *)&t253 + 8), t252);
                                                        gm_l71 = t253;
                                                        {
                                                            {
                                                                uint64_t t254 = GM_LD(uint64_t, ((uint8_t *)&gm_l71));
                                                                gm_l31 = t254;
                                                                uint32_t t255 = GM_LD(uint32_t, (((uint8_t *)&gm_l71) + 8));
                                                                gm_l32 = t255;
                                                                uint32_t t256 = gm_l25;
                                                                uint32_t t257 = F.l2;
                                                                uint8_t t258 = (!(t256 == t257));
                                                                if (t258) {
                                                                    gm_l72 = ((uint8_t)1);
                                                                } else {
                                                                    gm_b16_8 t259 = gm_l3;
                                                                    uint32_t t260 = gm_l32;
                                                                    gm_tf5srh4mp4b3i t261 = gm_f_index_of_41b084m(t259, t260);
                                                                    gm_l74 = t261;
                                                                    {
                                                                        {
                                                                            uint8_t t262 = (uint8_t)((((uint8_t *)&gm_l74))[8] != 0);
                                                                            if (t262) {
                                                                                goto gm_lb27;
                                                                            }
                                                                            gm_l73 = ((uint8_t)0);
                                                                            goto gm_lb26;
                                                                        }
gm_lb27:;
                                                                        {
                                                                            gm_l73 = ((uint8_t)1);
                                                                            goto gm_lb26;
                                                                        }
gm_lb28:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 74, 33);
                                                                    }
gm_lb26:;
                                                                    uint8_t t263 = gm_l73;
                                                                    gm_l72 = t263;
                                                                }
                                                                uint8_t t264 = gm_l72;
                                                                if (t264) {
                                                                    void * t265 = (void *)((uint8_t *)&F.l28);
                                                                    uint64_t t266 = gm_l31;
                                                                    gm_b0_1 t267 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t265, t266);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll244;
                                                                    }
                                                                }
                                                                goto gm_lb24;
                                                            }
gm_lb25:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 73, 9);
                                                        }
gm_lb24:;
                                                    }
gm_lb23:;
                                                    uint64_t t268 = gm_l30;
                                                    uint64_t t269 = (uint64_t)((uint64_t)t268 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l30 = t269;
                                                }
                                            }
                                            goto gm_ls270;
gm_ll244:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb21; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                                            }
                                            goto gm_ll220;
gm_ls270:;
gm_lb21:;
                                        }
                                        {
                                            gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
                                            gm_l33 = t271;
                                            gm_l34 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t273 = gm_l34;
                                                    uint64_t t274 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                    uint8_t t275 = (t273 < t274);
                                                    if (!t275) {
                                                        goto gm_lb29;
                                                    }
                                                    {
                                                        void * t276 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                        uint64_t t277 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                        uint64_t t278 = gm_l34;
                                                        {
                                                            {
                                                                uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)t276) + (uintptr_t)t278 * 8));
                                                                gm_l35 = t279;
                                                                void * t280 = F.l4;
                                                                void * t281 = GM_LD(void *, (((uint8_t *)t280) + 88));
                                                                uint64_t t282 = GM_LD(uint64_t, ((((uint8_t *)t280) + 88) + 8));
                                                                uint32_t t283 = gm_l26;
                                                                if ((uintptr_t)t283 >= (uintptr_t)(t282)) gm_trap_index((uintptr_t)t283, t282, gm_srckdgk7g9hikg0, 76, 25);
                                                                void * t284 = (void *)((((uint8_t *)t281) + (uintptr_t)t283 * 88) + 40);
                                                                uint32_t t285 = gm_l25;
                                                                uint32_t t286 = F.l2;
                                                                uint8_t t287 = ((t285 == t286));
                                                                if (t287) {
                                                                    void * t288 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                                    uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                                    uint64_t t290 = gm_l35;
                                                                    if ((uintptr_t)t290 >= (uintptr_t)(t289)) gm_trap_index((uintptr_t)t290, t289, gm_srckdgk7g9hikg0, 76, 64);
                                                                    uint32_t t291 = GM_LD(uint32_t, (((uint8_t *)t288) + (uintptr_t)t290 * 4));
                                                                    gm_l75 = t291;
                                                                } else {
                                                                    void * t292 = (void *)((uint8_t *)&F.l9);
                                                                    void * t293 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                                    uint64_t t294 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                                    uint64_t t295 = gm_l35;
                                                                    if ((uintptr_t)t295 >= (uintptr_t)(t294)) gm_trap_index((uintptr_t)t295, t294, gm_srckdgk7g9hikg0, 76, 89);
                                                                    uint32_t t296 = GM_LD(uint32_t, (((uint8_t *)t293) + (uintptr_t)t295 * 4));
                                                                    gm_t9805qtonbsag t297 = gm_f_get_q3uemcr(t292, t296);
                                                                    gm_l77 = t297;
                                                                    uint8_t t298 = (uint8_t)((((uint8_t *)&gm_l77))[4] != 0);
                                                                    if (t298) {
                                                                        uint32_t t299 = GM_LD(uint32_t, ((uint8_t *)&gm_l77));
                                                                        gm_l76 = t299;
                                                                    } else {
                                                                        void * t300 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                                        uint64_t t301 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                                        uint64_t t302 = gm_l35;
                                                                        if ((uintptr_t)t302 >= (uintptr_t)(t301)) gm_trap_index((uintptr_t)t302, t301, gm_srckdgk7g9hikg0, 76, 102);
                                                                        uint32_t t303 = GM_LD(uint32_t, (((uint8_t *)t300) + (uintptr_t)t302 * 4));
                                                                        gm_l76 = t303;
                                                                    }
                                                                    uint32_t t304 = gm_l76;
                                                                    gm_l75 = t304;
                                                                }
                                                                uint32_t t305 = gm_l75;
                                                                gm_b0_1 t306 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t284, t305);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll272;
                                                                }
                                                                goto gm_lb32;
                                                            }
gm_lb33:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 76, 9);
                                                        }
gm_lb32:;
                                                    }
gm_lb31:;
                                                    uint64_t t307 = gm_l34;
                                                    uint64_t t308 = (uint64_t)((uint64_t)t307 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l34 = t308;
                                                }
                                            }
                                            goto gm_ls309;
gm_ll272:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb29; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb31; }
                                            }
                                            goto gm_ll220;
gm_ls309:;
gm_lb29:;
                                            void * t310 = F.l4;
                                            void * t311 = GM_LD(void *, (((uint8_t *)t310) + 88));
                                            uint64_t t312 = GM_LD(uint64_t, ((((uint8_t *)t310) + 88) + 8));
                                            uint32_t t313 = gm_l26;
                                            if ((uintptr_t)t313 >= (uintptr_t)(t312)) gm_trap_index((uintptr_t)t313, t312, gm_srckdgk7g9hikg0, 77, 18);
                                            gm_b16_8 t314 = GM_LD(gm_b16_8, (((uint8_t *)t311) + (uintptr_t)t313 * 88));
                                            gm_l36 = t314;
                                        }
                                        {
                                            gm_l37 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    {
                                                        uint64_t t316 = gm_l37;
                                                        uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                        uint8_t t318 = (t316 < t317);
                                                        if (!t318) {
                                                            goto gm_lb34;
                                                        }
                                                        {
                                                            {
                                                                void * t319 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                                                uint64_t t320 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                                uint64_t t321 = gm_l37;
                                                                {
                                                                    {
                                                                        {
                                                                            {
                                                                                uint32_t t322 = GM_LD(uint32_t, (((uint8_t *)t319) + (uintptr_t)t321 * 4));
                                                                                gm_l38 = t322;
                                                                                void * t323 = F.l4;
                                                                                void * t324 = GM_LD(void *, (((uint8_t *)t323) + 8));
                                                                                uint64_t t325 = GM_LD(uint64_t, ((((uint8_t *)t323) + 8) + 8));
                                                                                uint32_t t326 = gm_l38;
                                                                                if ((uintptr_t)t326 >= (uintptr_t)(t325)) gm_trap_index((uintptr_t)t326, t325, gm_srckdgk7g9hikg0, 78, 18);
                                                                                memmove(((uint8_t *)&F.l39), (((uint8_t *)t324) + (uintptr_t)t326 * 40), 40);
                                                                                gm_t9qkh0rsooc8d t327 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l39));
                                                                                uint8_t t328 = GM_LD(uint8_t, (((uint8_t *)&t327) + 0));
                                                                                uint8_t t329 = (uint8_t)((t328 == ((uint8_t)7ULL)));
                                                                                gm_t9qkh0rsooc8d t330;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t330 + 0), ((uint8_t)7ULL));
                                                                                if (t329) {
                                                                                    uint64_t t331 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 8));
                                                                                    uint8_t t332 = ((t331 == ((uint64_t)1ULL)));
                                                                                    if (t332) {
                                                                                        void * t333 = F.l4;
                                                                                        void * t334 = GM_LD(void *, (((uint8_t *)t333) + 48));
                                                                                        uint64_t t335 = GM_LD(uint64_t, ((((uint8_t *)t333) + 48) + 8));
                                                                                        uint32_t t336 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                        void * t337 = GM_LD(void *, ((uint8_t *)&F.l28));
                                                                                        uint64_t t338 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 8));
                                                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t338)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t338, gm_srckdgk7g9hikg0, 81, 39);
                                                                                        uint64_t t339 = GM_LD(uint64_t, (((uint8_t *)t337) + (uintptr_t)((uint64_t)0ULL) * 8));
                                                                                        if (!((uint64_t)(t339) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 81, 39);
                                                                                        uint32_t t340 = (uint32_t)t339;
                                                                                        uint32_t r341; bool o342 = __builtin_add_overflow(t336, t340, &r341);
                                                                                        if (o342) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 81, 33);
                                                                                        uint32_t t343 = r341;
                                                                                        if ((uintptr_t)t343 >= (uintptr_t)(t335)) gm_trap_index((uintptr_t)t343, t335, gm_srckdgk7g9hikg0, 81, 26);
                                                                                        uint32_t t344 = GM_LD(uint32_t, (((uint8_t *)t334) + (uintptr_t)t343 * 4));
                                                                                        gm_l40 = t344;
                                                                                        void * t345 = F.l4;
                                                                                        void * t346 = GM_LD(void *, (((uint8_t *)t345) + 8));
                                                                                        uint64_t t347 = GM_LD(uint64_t, ((((uint8_t *)t345) + 8) + 8));
                                                                                        uint32_t t348 = gm_l38;
                                                                                        if ((uintptr_t)t348 >= (uintptr_t)(t347)) gm_trap_index((uintptr_t)t348, t347, gm_srckdgk7g9hikg0, 82, 21);
                                                                                        uint32_t t349 = gm_l40;
                                                                                        uint8_t t350 = ((t349 == ((uint32_t)4294967295ULL)));
                                                                                        if (t350) {
                                                                                            gm_t9qkh0rsooc8d t351 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l39) + 1));
                                                                                            uint8_t t352 = gm_f_is_float_mt_r8s24bo(t351);
                                                                                            if (t352) {
                                                                                                gm_t9qkh0rsooc8d t353;
                                                                                                GM_ST(uint8_t, ((uint8_t *)&t353 + 0), ((uint8_t)2ULL));
                                                                                                gm_l79 = t353;
                                                                                            } else {
                                                                                                gm_t9qkh0rsooc8d t354;
                                                                                                GM_ST(uint8_t, ((uint8_t *)&t354 + 0), ((uint8_t)1ULL));
                                                                                                gm_l79 = t354;
                                                                                            }
                                                                                            gm_t9qkh0rsooc8d t355 = gm_l79;
                                                                                            gm_t9qkh0rsooc8d t356 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l39) + 1));
                                                                                            gm_t9qkh0rsooc8d t357 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                                            gm_t9qkh0rsooc8d t358 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                                                            GM_ST(uint8_t, (uint8_t *)&gm_l78 + 5, 0);
                                                                                            GM_ST(uint16_t, (uint8_t *)&gm_l78 + 6, 0);
                                                                                            GM_ST(uint32_t, (uint8_t *)&gm_l78 + 28, 0);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 0), t355);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 1), t356);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 2), t357);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 3), t358);
                                                                                            GM_ST(uint8_t, ((uint8_t *)&gm_l78 + 4), ((uint8_t)1ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 8), ((uint32_t)4294967295ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 12), ((uint32_t)4294967295ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 16), ((uint32_t)4294967295ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 20), ((uint32_t)0ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 24), ((uint32_t)0ULL));
                                                                                            GM_ST(int64_t, ((uint8_t *)&gm_l78 + 32), ((int64_t)0LL));
                                                                                        } else {
                                                                                            gm_t9qkh0rsooc8d t359 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l39) + 1));
                                                                                            gm_t9qkh0rsooc8d t360 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                                            gm_t9qkh0rsooc8d t361 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                                                            uint32_t t362 = gm_l25;
                                                                                            uint32_t t363 = F.l2;
                                                                                            uint8_t t364 = ((t362 == t363));
                                                                                            gm_t9qkh0rsooc8d t365;
                                                                                            GM_ST(uint8_t, ((uint8_t *)&t365 + 0), ((uint8_t)8ULL));
                                                                                            if (t364) {
                                                                                                uint32_t t366 = gm_l40;
                                                                                                gm_l80 = t366;
                                                                                            } else {
                                                                                                gm_closure t367 = F.l20;
                                                                                                uint32_t t368 = gm_l40;
                                                                                                gm_closure t369 = t367;
                                                                                                gm_node *ccx370 = t369.cx;
                                                                                                void * t371 = t369.code;
                                                                                                uint32_t t372;
                                                                                                if (GM_PTR_TAGGED(t371)) {
                                                                                                    t372 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t371))(t368);
                                                                                                } else {
                                                                                                    t372 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t371)(t369.env, ccx370, NULL, t368);
                                                                                                }
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_ll315;
                                                                                                }
                                                                                                gm_l80 = t372;
                                                                                            }
                                                                                            uint32_t t373 = gm_l80;
                                                                                            GM_ST(uint8_t, (uint8_t *)&gm_l78 + 5, 0);
                                                                                            GM_ST(uint16_t, (uint8_t *)&gm_l78 + 6, 0);
                                                                                            GM_ST(uint32_t, (uint8_t *)&gm_l78 + 28, 0);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 0), t365);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 1), t359);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 2), t360);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 3), t361);
                                                                                            GM_ST(uint8_t, ((uint8_t *)&gm_l78 + 4), ((uint8_t)1ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 8), t373);
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 12), ((uint32_t)4294967295ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 16), ((uint32_t)4294967295ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 20), ((uint32_t)0ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 24), ((uint32_t)0ULL));
                                                                                            GM_ST(int64_t, ((uint8_t *)&gm_l78 + 32), ((int64_t)0LL));
                                                                                        }
                                                                                        memmove((((uint8_t *)t346) + (uintptr_t)t348 * 40), ((uint8_t *)&gm_l78), 40);
                                                                                        goto gm_lb36;
                                                                                    }
                                                                                    void * t374 = F.l4;
                                                                                    uint64_t t375 = GM_LD(uint64_t, ((((uint8_t *)t374) + 48) + 8));
                                                                                    if (!((uint64_t)(t375) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 85, 23);
                                                                                    uint32_t t376 = (uint32_t)t375;
                                                                                    gm_l41 = t376;
                                                                                    gm_b16_8 t377 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
                                                                                    gm_l42 = t377;
                                                                                    gm_l43 = ((uint64_t)0ULL);
                                                                                    {
                                                                                        for (;;) {
                                                                                            uint64_t t379 = gm_l43;
                                                                                            uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                                            uint8_t t381 = (t379 < t380);
                                                                                            if (!t381) {
                                                                                                goto gm_lb39;
                                                                                            }
                                                                                            {
                                                                                                void * t382 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                                                                                uint64_t t383 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                                                uint64_t t384 = gm_l43;
                                                                                                {
                                                                                                    {
                                                                                                        uint64_t t385 = GM_LD(uint64_t, (((uint8_t *)t382) + (uintptr_t)t384 * 8));
                                                                                                        gm_l44 = t385;
                                                                                                        void * t386 = F.l4;
                                                                                                        void * t387 = GM_LD(void *, (((uint8_t *)t386) + 48));
                                                                                                        uint64_t t388 = GM_LD(uint64_t, ((((uint8_t *)t386) + 48) + 8));
                                                                                                        uint32_t t389 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                                        uint64_t t390 = gm_l44;
                                                                                                        if (!((uint64_t)(t390) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 87, 39);
                                                                                                        uint32_t t391 = (uint32_t)t390;
                                                                                                        uint32_t r392; bool o393 = __builtin_add_overflow(t389, t391, &r392);
                                                                                                        if (o393) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 87, 33);
                                                                                                        uint32_t t394 = r392;
                                                                                                        if ((uintptr_t)t394 >= (uintptr_t)(t388)) gm_trap_index((uintptr_t)t394, t388, gm_srckdgk7g9hikg0, 87, 26);
                                                                                                        uint32_t t395 = GM_LD(uint32_t, (((uint8_t *)t387) + (uintptr_t)t394 * 4));
                                                                                                        gm_l45 = t395;
                                                                                                        void * t396 = F.l4;
                                                                                                        void * t397 = (void *)(((uint8_t *)t396) + 48);
                                                                                                        uint32_t t398 = gm_l25;
                                                                                                        uint32_t t399 = F.l2;
                                                                                                        uint8_t t400 = ((t398 == t399));
                                                                                                        if (t400) {
                                                                                                            uint32_t t401 = gm_l45;
                                                                                                            gm_l81 = t401;
                                                                                                        } else {
                                                                                                            gm_closure t402 = F.l20;
                                                                                                            uint32_t t403 = gm_l45;
                                                                                                            gm_closure t404 = t402;
                                                                                                            gm_node *ccx405 = t404.cx;
                                                                                                            void * t406 = t404.code;
                                                                                                            uint32_t t407;
                                                                                                            if (GM_PTR_TAGGED(t406)) {
                                                                                                                t407 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t406))(t403);
                                                                                                            } else {
                                                                                                                t407 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t406)(t404.env, ccx405, NULL, t403);
                                                                                                            }
                                                                                                            if (gm_unw.kind) {
                                                                                                                goto gm_ll378;
                                                                                                            }
                                                                                                            gm_l81 = t407;
                                                                                                        }
                                                                                                        uint32_t t408 = gm_l81;
                                                                                                        gm_b0_1 t409 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t397, t408);
                                                                                                        if (gm_unw.kind) {
                                                                                                            goto gm_ll378;
                                                                                                        }
                                                                                                        goto gm_lb42;
                                                                                                    }
gm_lb43:;
                                                                                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 86, 17);
                                                                                                }
gm_lb42:;
                                                                                            }
gm_lb41:;
                                                                                            uint64_t t410 = gm_l43;
                                                                                            uint64_t t411 = (uint64_t)((uint64_t)t410 + (uint64_t)((uint64_t)1ULL));
                                                                                            gm_l43 = t411;
                                                                                        }
                                                                                    }
                                                                                    goto gm_ls412;
gm_ll378:;
                                                                                    if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                                                                    if (gm_unw.kind == GM_BREAK) {
                                                                                    gm_unw.kind = GM_NONE; goto gm_lb39; }
                                                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                                                    gm_unw.kind = GM_NONE; goto gm_lb41; }
                                                                                    }
                                                                                    goto gm_ll315;
gm_ls412:;
gm_lb39:;
                                                                                    void * t413 = F.l4;
                                                                                    void * t414 = GM_LD(void *, (((uint8_t *)t413) + 8));
                                                                                    uint64_t t415 = GM_LD(uint64_t, ((((uint8_t *)t413) + 8) + 8));
                                                                                    uint32_t t416 = gm_l38;
                                                                                    if ((uintptr_t)t416 >= (uintptr_t)(t415)) gm_trap_index((uintptr_t)t416, t415, gm_srckdgk7g9hikg0, 90, 17);
                                                                                    uint32_t t417 = gm_l41;
                                                                                    GM_ST(uint32_t, ((((uint8_t *)t414) + (uintptr_t)t416 * 40) + 20), t417);
                                                                                    void * t418 = F.l4;
                                                                                    void * t419 = GM_LD(void *, (((uint8_t *)t418) + 8));
                                                                                    uint64_t t420 = GM_LD(uint64_t, ((((uint8_t *)t418) + 8) + 8));
                                                                                    uint32_t t421 = gm_l38;
                                                                                    if ((uintptr_t)t421 >= (uintptr_t)(t420)) gm_trap_index((uintptr_t)t421, t420, gm_srckdgk7g9hikg0, 91, 17);
                                                                                    uint64_t t422 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 8));
                                                                                    if (!((uint64_t)(t422) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 91, 30);
                                                                                    uint32_t t423 = (uint32_t)t422;
                                                                                    GM_ST(uint32_t, ((((uint8_t *)t419) + (uintptr_t)t421 * 40) + 24), t423);
                                                                                    goto gm_lb36;
                                                                                }
                                                                            }
                                                                            {
                                                                                void * t424 = F.l4;
                                                                                void * t425 = GM_LD(void *, (((uint8_t *)t424) + 8));
                                                                                uint64_t t426 = GM_LD(uint64_t, ((((uint8_t *)t424) + 8) + 8));
                                                                                uint32_t t427 = gm_l38;
                                                                                if ((uintptr_t)t427 >= (uintptr_t)(t426)) gm_trap_index((uintptr_t)t427, t426, gm_srckdgk7g9hikg0, 94, 19);
                                                                                void * t428 = (void *)(((uint8_t *)t425) + (uintptr_t)t427 * 40);
                                                                                gm_l46 = t428;
                                                                                void * t429 = gm_l46;
                                                                                gm_closure t430 = F.l20;
                                                                                uint32_t t431 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 8));
                                                                                gm_closure t432 = t430;
                                                                                gm_node *ccx433 = t432.cx;
                                                                                void * t434 = t432.code;
                                                                                uint32_t t435;
                                                                                if (GM_PTR_TAGGED(t434)) {
                                                                                    t435 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t434))(t431);
                                                                                } else {
                                                                                    t435 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t434)(t432.env, ccx433, NULL, t431);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll315;
                                                                                }
                                                                                GM_ST(uint32_t, (((uint8_t *)t429) + 8), t435);
                                                                                void * t436 = gm_l46;
                                                                                gm_closure t437 = F.l20;
                                                                                uint32_t t438 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 12));
                                                                                gm_closure t439 = t437;
                                                                                gm_node *ccx440 = t439.cx;
                                                                                void * t441 = t439.code;
                                                                                uint32_t t442;
                                                                                if (GM_PTR_TAGGED(t441)) {
                                                                                    t442 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t441))(t438);
                                                                                } else {
                                                                                    t442 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t441)(t439.env, ccx440, NULL, t438);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll315;
                                                                                }
                                                                                GM_ST(uint32_t, (((uint8_t *)t436) + 12), t442);
                                                                                gm_t9qkh0rsooc8d t443 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l39));
                                                                                uint8_t t444 = GM_LD(uint8_t, (((uint8_t *)&t443) + 0));
                                                                                uint8_t t445 = (uint8_t)((t444 == ((uint8_t)77ULL)));
                                                                                gm_t9qkh0rsooc8d t446;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t446 + 0), ((uint8_t)77ULL));
                                                                                if (t445) {
                                                                                    void * t447 = F.l4;
                                                                                    uint64_t t448 = GM_LD(uint64_t, ((((uint8_t *)t447) + 48) + 8));
                                                                                    if (!((uint64_t)(t448) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 98, 23);
                                                                                    uint32_t t449 = (uint32_t)t448;
                                                                                    gm_l47 = t449;
                                                                                    uint32_t t450 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                    gm_l49 = t450;
                                                                                    uint32_t t451 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                    uint32_t t452 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 24));
                                                                                    uint32_t r453; bool o454 = __builtin_add_overflow(t451, t452, &r453);
                                                                                    if (o454) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 99, 31);
                                                                                    uint32_t t455 = r453;
                                                                                    gm_l48 = t455;
                                                                                    {
                                                                                        for (;;) {
                                                                                            uint32_t t457 = gm_l49;
                                                                                            uint32_t t458 = gm_l48;
                                                                                            uint8_t t459 = (t457 < t458);
                                                                                            if (!t459) {
                                                                                                goto gm_lb44;
                                                                                            }
                                                                                            {
                                                                                                {
                                                                                                    {
                                                                                                        uint32_t t460 = gm_l49;
                                                                                                        gm_l50 = t460;
                                                                                                        void * t461 = F.l4;
                                                                                                        void * t462 = (void *)(((uint8_t *)t461) + 48);
                                                                                                        gm_closure t463 = gm_l21;
                                                                                                        void * t464 = F.l4;
                                                                                                        void * t465 = GM_LD(void *, (((uint8_t *)t464) + 48));
                                                                                                        uint64_t t466 = GM_LD(uint64_t, ((((uint8_t *)t464) + 48) + 8));
                                                                                                        uint32_t t467 = gm_l50;
                                                                                                        if ((uintptr_t)t467 >= (uintptr_t)(t466)) gm_trap_index((uintptr_t)t467, t466, gm_srckdgk7g9hikg0, 99, 62);
                                                                                                        uint32_t t468 = GM_LD(uint32_t, (((uint8_t *)t465) + (uintptr_t)t467 * 4));
                                                                                                        gm_closure t469 = t463;
                                                                                                        gm_node *ccx470 = t469.cx;
                                                                                                        void * t471 = t469.code;
                                                                                                        uint32_t t472;
                                                                                                        if (GM_PTR_TAGGED(t471)) {
                                                                                                            t472 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t471))(t468);
                                                                                                        } else {
                                                                                                            t472 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t471)(t469.env, ccx470, NULL, t468);
                                                                                                        }
                                                                                                        if (gm_unw.kind) {
                                                                                                            goto gm_ll456;
                                                                                                        }
                                                                                                        gm_b0_1 t473 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t462, t472);
                                                                                                        if (gm_unw.kind) {
                                                                                                            goto gm_ll456;
                                                                                                        }
                                                                                                        goto gm_lb47;
                                                                                                    }
gm_lb48:;
                                                                                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 99, 17);
                                                                                                }
gm_lb47:;
                                                                                            }
gm_lb46:;
                                                                                            uint32_t t474 = gm_l49;
                                                                                            uint32_t t475 = (uint32_t)((uint32_t)t474 + (uint32_t)((uint32_t)1ULL));
                                                                                            gm_l49 = t475;
                                                                                        }
                                                                                    }
                                                                                    goto gm_ls476;
gm_ll456:;
                                                                                    if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                                                                                    if (gm_unw.kind == GM_BREAK) {
                                                                                    gm_unw.kind = GM_NONE; goto gm_lb44; }
                                                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                                                    gm_unw.kind = GM_NONE; goto gm_lb46; }
                                                                                    }
                                                                                    goto gm_ll315;
gm_ls476:;
gm_lb44:;
                                                                                    void * t477 = F.l4;
                                                                                    void * t478 = GM_LD(void *, (((uint8_t *)t477) + 8));
                                                                                    uint64_t t479 = GM_LD(uint64_t, ((((uint8_t *)t477) + 8) + 8));
                                                                                    uint32_t t480 = gm_l38;
                                                                                    if ((uintptr_t)t480 >= (uintptr_t)(t479)) gm_trap_index((uintptr_t)t480, t479, gm_srckdgk7g9hikg0, 100, 22);
                                                                                    void * t481 = (void *)(((uint8_t *)t478) + (uintptr_t)t480 * 40);
                                                                                    gm_l46 = t481;
                                                                                    void * t482 = gm_l46;
                                                                                    uint32_t t483 = gm_l47;
                                                                                    GM_ST(uint32_t, (((uint8_t *)t482) + 20), t483);
                                                                                    void * t484 = gm_l46;
                                                                                    gm_closure t485 = gm_l21;
                                                                                    uint32_t t486 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 16));
                                                                                    gm_closure t487 = t485;
                                                                                    gm_node *ccx488 = t487.cx;
                                                                                    void * t489 = t487.code;
                                                                                    uint32_t t490;
                                                                                    if (GM_PTR_TAGGED(t489)) {
                                                                                        t490 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t489))(t486);
                                                                                    } else {
                                                                                        t490 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t489)(t487.env, ccx488, NULL, t486);
                                                                                    }
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_ll315;
                                                                                    }
                                                                                    GM_ST(uint32_t, (((uint8_t *)t484) + 16), t490);
                                                                                    goto gm_lb36;
                                                                                }
                                                                            }
                                                                            {
                                                                                void * t491 = gm_l46;
                                                                                gm_closure t492 = F.l20;
                                                                                uint32_t t493 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 16));
                                                                                gm_closure t494 = t492;
                                                                                gm_node *ccx495 = t494.cx;
                                                                                void * t496 = t494.code;
                                                                                uint32_t t497;
                                                                                if (GM_PTR_TAGGED(t496)) {
                                                                                    t497 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t496))(t493);
                                                                                } else {
                                                                                    t497 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t496)(t494.env, ccx495, NULL, t493);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll315;
                                                                                }
                                                                                GM_ST(uint32_t, (((uint8_t *)t491) + 16), t497);
                                                                                {
                                                                                    {
                                                                                        uint8_t t498 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                                                                        uint8_t t499 = (uint8_t)(t498 == ((uint8_t)65ULL));
                                                                                        if (!t499) {
                                                                                            goto gm_lb50;
                                                                                        }
                                                                                        void * t500 = F.l4;
                                                                                        uint64_t t501 = GM_LD(uint64_t, ((((uint8_t *)t500) + 48) + 8));
                                                                                        if (!((uint64_t)(t501) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 108, 27);
                                                                                        uint32_t t502 = (uint32_t)t501;
                                                                                        gm_l51 = t502;
                                                                                        uint32_t t503 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                        gm_l53 = t503;
                                                                                        uint32_t t504 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                        uint32_t t505 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 24));
                                                                                        uint32_t r506; bool o507 = __builtin_add_overflow(t504, t505, &r506);
                                                                                        if (o507) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 109, 35);
                                                                                        uint32_t t508 = r506;
                                                                                        gm_l52 = t508;
                                                                                        {
                                                                                            for (;;) {
                                                                                                uint32_t t510 = gm_l53;
                                                                                                uint32_t t511 = gm_l52;
                                                                                                uint8_t t512 = (t510 < t511);
                                                                                                if (!t512) {
                                                                                                    goto gm_lb51;
                                                                                                }
                                                                                                {
                                                                                                    {
                                                                                                        {
                                                                                                            uint32_t t513 = gm_l53;
                                                                                                            gm_l54 = t513;
                                                                                                            void * t514 = F.l4;
                                                                                                            void * t515 = (void *)(((uint8_t *)t514) + 48);
                                                                                                            gm_closure t516 = F.l20;
                                                                                                            void * t517 = F.l4;
                                                                                                            void * t518 = GM_LD(void *, (((uint8_t *)t517) + 48));
                                                                                                            uint64_t t519 = GM_LD(uint64_t, ((((uint8_t *)t517) + 48) + 8));
                                                                                                            uint32_t t520 = gm_l54;
                                                                                                            if ((uintptr_t)t520 >= (uintptr_t)(t519)) gm_trap_index((uintptr_t)t520, t519, gm_srckdgk7g9hikg0, 109, 65);
                                                                                                            uint32_t t521 = GM_LD(uint32_t, (((uint8_t *)t518) + (uintptr_t)t520 * 4));
                                                                                                            gm_closure t522 = t516;
                                                                                                            gm_node *ccx523 = t522.cx;
                                                                                                            void * t524 = t522.code;
                                                                                                            uint32_t t525;
                                                                                                            if (GM_PTR_TAGGED(t524)) {
                                                                                                                t525 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t524))(t521);
                                                                                                            } else {
                                                                                                                t525 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t524)(t522.env, ccx523, NULL, t521);
                                                                                                            }
                                                                                                            if (gm_unw.kind) {
                                                                                                                goto gm_ll509;
                                                                                                            }
                                                                                                            gm_b0_1 t526 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t515, t525);
                                                                                                            if (gm_unw.kind) {
                                                                                                                goto gm_ll509;
                                                                                                            }
                                                                                                            goto gm_lb54;
                                                                                                        }
gm_lb55:;
                                                                                                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 109, 21);
                                                                                                    }
gm_lb54:;
                                                                                                }
gm_lb53:;
                                                                                                uint32_t t527 = gm_l53;
                                                                                                uint32_t t528 = (uint32_t)((uint32_t)t527 + (uint32_t)((uint32_t)1ULL));
                                                                                                gm_l53 = t528;
                                                                                            }
                                                                                        }
                                                                                        goto gm_ls529;
gm_ll509:;
                                                                                        if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                                                                                        if (gm_unw.kind == GM_BREAK) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb51; }
                                                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb53; }
                                                                                        }
                                                                                        goto gm_ll315;
gm_ls529:;
gm_lb51:;
                                                                                        void * t530 = F.l4;
                                                                                        void * t531 = GM_LD(void *, (((uint8_t *)t530) + 8));
                                                                                        uint64_t t532 = GM_LD(uint64_t, ((((uint8_t *)t530) + 8) + 8));
                                                                                        uint32_t t533 = gm_l38;
                                                                                        if ((uintptr_t)t533 >= (uintptr_t)(t532)) gm_trap_index((uintptr_t)t533, t532, gm_srckdgk7g9hikg0, 110, 21);
                                                                                        uint32_t t534 = gm_l51;
                                                                                        GM_ST(uint32_t, ((((uint8_t *)t531) + (uintptr_t)t533 * 40) + 20), t534);
                                                                                        goto gm_lb49;
                                                                                    }
gm_lb50:;
                                                                                    {
                                                                                        uint8_t t535 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                                                                        uint8_t t536 = (uint8_t)(t535 == ((uint8_t)72ULL));
                                                                                        if (!t536) {
                                                                                            goto gm_lb56;
                                                                                        }
                                                                                        void * t537 = gm_l46;
                                                                                        gm_closure t538 = gm_l21;
                                                                                        uint32_t t539 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                        gm_closure t540 = t538;
                                                                                        gm_node *ccx541 = t540.cx;
                                                                                        void * t542 = t540.code;
                                                                                        uint32_t t543;
                                                                                        if (GM_PTR_TAGGED(t542)) {
                                                                                            t543 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t542))(t539);
                                                                                        } else {
                                                                                            t543 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t542)(t540.env, ccx541, NULL, t539);
                                                                                        }
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll315;
                                                                                        }
                                                                                        GM_ST(uint32_t, (((uint8_t *)t537) + 20), t543);
                                                                                        goto gm_lb49;
                                                                                    }
gm_lb56:;
                                                                                    {
                                                                                        {
                                                                                            {
                                                                                                uint8_t t544 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                                                                                uint8_t t545 = (uint8_t)(t544 == ((uint8_t)73ULL));
                                                                                                if (!t545) {
                                                                                                    goto gm_lb59;
                                                                                                }
                                                                                                goto gm_lb58;
                                                                                            }
gm_lb59:;
                                                                                            {
                                                                                                uint8_t t546 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                                                                                uint8_t t547 = (uint8_t)(t546 == ((uint8_t)74ULL));
                                                                                                if (!t547) {
                                                                                                    goto gm_lb60;
                                                                                                }
                                                                                                goto gm_lb58;
                                                                                            }
gm_lb60:;
                                                                                            {
                                                                                                uint8_t t548 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                                                                                uint8_t t549 = (uint8_t)(t548 == ((uint8_t)75ULL));
                                                                                                if (!t549) {
                                                                                                    goto gm_lb61;
                                                                                                }
                                                                                                goto gm_lb58;
                                                                                            }
gm_lb61:;
                                                                                            goto gm_lb57;
                                                                                        }
gm_lb58:;
                                                                                        void * t550 = gm_l46;
                                                                                        gm_closure t551 = gm_l21;
                                                                                        uint32_t t552 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                        gm_closure t553 = t551;
                                                                                        gm_node *ccx554 = t553.cx;
                                                                                        void * t555 = t553.code;
                                                                                        uint32_t t556;
                                                                                        if (GM_PTR_TAGGED(t555)) {
                                                                                            t556 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t555))(t552);
                                                                                        } else {
                                                                                            t556 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t555)(t553.env, ccx554, NULL, t552);
                                                                                        }
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll315;
                                                                                        }
                                                                                        GM_ST(uint32_t, (((uint8_t *)t550) + 20), t556);
                                                                                        void * t557 = gm_l46;
                                                                                        gm_closure t558 = gm_l21;
                                                                                        uint32_t t559 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 24));
                                                                                        gm_closure t560 = t558;
                                                                                        gm_node *ccx561 = t560.cx;
                                                                                        void * t562 = t560.code;
                                                                                        uint32_t t563;
                                                                                        if (GM_PTR_TAGGED(t562)) {
                                                                                            t563 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t562))(t559);
                                                                                        } else {
                                                                                            t563 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t562)(t560.env, ccx561, NULL, t559);
                                                                                        }
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll315;
                                                                                        }
                                                                                        GM_ST(uint32_t, (((uint8_t *)t557) + 24), t563);
                                                                                        goto gm_lb49;
                                                                                    }
gm_lb57:;
                                                                                    {
                                                                                        goto gm_lb49;
                                                                                    }
gm_lb62:;
                                                                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 106, 13);
                                                                                }
gm_lb49:;
                                                                            }
                                                                            {
                                                                                goto gm_lb37;
                                                                            }
                                                                        }
gm_lb38:;
                                                                    }
                                                                    {
                                                                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 77, 9);
                                                                    }
                                                                }
gm_lb37:;
                                                            }
                                                        }
gm_lb36:;
                                                    }
                                                    {
                                                        uint64_t t564 = gm_l37;
                                                        uint64_t t565 = (uint64_t)((uint64_t)t564 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l37 = t565;
                                                    }
                                                }
                                            }
                                            goto gm_ls566;
gm_ll315:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb34; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb36; }
                                            }
                                            goto gm_ll220;
gm_ls566:;
gm_lb34:;
                                        }
                                        {
                                            goto gm_lb19;
                                        }
                                    }
gm_lb20:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 68, 5);
                                }
                            }
gm_lb19:;
                        }
                    }
gm_lb18:;
                }
                {
                    uint64_t t567 = gm_l23;
                    uint64_t t568 = (uint64_t)((uint64_t)t567 + (uint64_t)((uint64_t)1ULL));
                    gm_l23 = t568;
                }
            }
        }
        goto gm_ls569;
gm_ll220:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        }
        goto gm_lad;
gm_ls569:;
gm_lb16:;
    }
    {
        gm_b16_8 t570 = gm_l1;
        gm_l55 = t570;
        gm_l56 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t572 = gm_l56;
                uint64_t t573 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                uint8_t t574 = (t572 < t573);
                if (!t574) {
                    goto gm_lb63;
                }
                {
                    void * t575 = GM_LD(void *, ((uint8_t *)&gm_l55));
                    uint64_t t576 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                    uint64_t t577 = gm_l56;
                    {
                        {
                            uint32_t t578 = GM_LD(uint32_t, (((uint8_t *)t575) + (uintptr_t)t577 * 4));
                            F.l57 = t578;
                            void * t579 = (void *)((uint8_t *)&F.l9);
                            uint32_t t580 = F.l57;
                            gm_t9805qtonbsag t581 = gm_f_get_q3uemcr(t579, t580);
                            gm_l82 = t581;
                            uint8_t t582 = (uint8_t)((((uint8_t *)&gm_l82))[4] != 0);
                            if (!t582) gm_trap("unwrap of null", gm_srckdgk7g9hikg0, 123, 14);
                            uint32_t t583 = GM_LD(uint32_t, ((uint8_t *)&gm_l82));
                            F.l58 = t583;
                            void * t584 = F.l4;
                            uint32_t t585 = F.l58;
                            void * t586 = gm_f_terminator_vfgmu2g(t584, t585);
                            memmove(((uint8_t *)&F.l59), ((uint8_t *)t586), 40);
                            void * t587 = F.l4;
                            void * t588 = (void *)((uint8_t *)&F.l59);
                            gm_closure t589 = ((gm_closure){(void *)gm_f_fn_gtihbom, (void *)&F.h, cx});
                            gm_b0_1 t590 = gm_f_for_each_target_sfeq8sn((void *)NULL, cx, NULL, t587, t588, t589);
                            if (gm_unw.kind) {
                                goto gm_ll571;
                            }
                            goto gm_lb66;
                        }
gm_lb67:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 122, 5);
                    }
gm_lb66:;
                }
gm_lb65:;
                uint64_t t591 = gm_l56;
                uint64_t t592 = (uint64_t)((uint64_t)t591 + (uint64_t)((uint64_t)1ULL));
                gm_l56 = t592;
            }
        }
        goto gm_ls593;
gm_ll571:;
        if (gm_unw.frame == &F.h && gm_unw.label == 10) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb63; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb65; }
        }
        goto gm_lad;
gm_ls593:;
gm_lb63:;
        void * t594 = (void *)((uint8_t *)&F.l9);
        uint32_t t595 = F.l2;
        gm_t9805qtonbsag t596 = gm_f_get_q3uemcr(t594, t595);
        gm_l83 = t596;
        uint8_t t597 = (uint8_t)((((uint8_t *)&gm_l83))[4] != 0);
        if (!t597) gm_trap("unwrap of null", gm_srckdgk7g9hikg0, 144, 14);
        uint32_t t598 = GM_LD(uint32_t, ((uint8_t *)&gm_l83));
        gm_l60 = t598;
        gm_b16_8 t599 = gm_l3;
        gm_l61 = t599;
        gm_l62 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t601 = gm_l62;
                uint64_t t602 = GM_LD(uint64_t, (((uint8_t *)&gm_l61) + 8));
                uint8_t t603 = (t601 < t602);
                if (!t603) {
                    goto gm_lb68;
                }
                {
                    void * t604 = GM_LD(void *, ((uint8_t *)&gm_l61));
                    uint64_t t605 = GM_LD(uint64_t, (((uint8_t *)&gm_l61) + 8));
                    uint64_t t606 = gm_l62;
                    {
                        {
                            uint32_t t607 = GM_LD(uint32_t, (((uint8_t *)t604) + (uintptr_t)t606 * 4));
                            gm_l63 = t607;
                            void * t608 = F.l4;
                            uint32_t t609 = gm_l63;
                            void * t610 = gm_f_terminator_vfgmu2g(t608, t609);
                            gm_l64 = t610;
                            void * t611 = gm_l64;
                            gm_t9qkh0rsooc8d t612 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t611));
                            uint8_t t613 = GM_LD(uint8_t, (((uint8_t *)&t612) + 0));
                            uint8_t t614 = (uint8_t)((t613 == ((uint8_t)77ULL)));
                            gm_t9qkh0rsooc8d t615;
                            GM_ST(uint8_t, ((uint8_t *)&t615 + 0), ((uint8_t)77ULL));
                            if (t614) {
                                void * t616 = gm_l64;
                                uint32_t t617 = GM_LD(uint32_t, (((uint8_t *)t616) + 20));
                                gm_l66 = t617;
                                void * t618 = gm_l64;
                                uint32_t t619 = GM_LD(uint32_t, (((uint8_t *)t618) + 20));
                                void * t620 = gm_l64;
                                uint32_t t621 = GM_LD(uint32_t, (((uint8_t *)t620) + 24));
                                uint32_t r622; bool o623 = __builtin_add_overflow(t619, t621, &r622);
                                if (o623) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 148, 27);
                                uint32_t t624 = r622;
                                gm_l65 = t624;
                                {
                                    for (;;) {
                                        uint32_t t626 = gm_l66;
                                        uint32_t t627 = gm_l65;
                                        uint8_t t628 = (t626 < t627);
                                        if (!t628) {
                                            goto gm_lb73;
                                        }
                                        {
                                            {
                                                {
                                                    uint32_t t629 = gm_l66;
                                                    gm_l67 = t629;
                                                    void * t630 = F.l4;
                                                    void * t631 = GM_LD(void *, (((uint8_t *)t630) + 48));
                                                    uint64_t t632 = GM_LD(uint64_t, ((((uint8_t *)t630) + 48) + 8));
                                                    uint32_t t633 = gm_l67;
                                                    if ((uintptr_t)t633 >= (uintptr_t)(t632)) gm_trap_index((uintptr_t)t633, t632, gm_srckdgk7g9hikg0, 148, 42);
                                                    uint32_t t634 = GM_LD(uint32_t, (((uint8_t *)t631) + (uintptr_t)t633 * 4));
                                                    uint32_t t635 = F.l2;
                                                    uint8_t t636 = ((t634 == t635));
                                                    if (t636) {
                                                        void * t637 = F.l4;
                                                        void * t638 = GM_LD(void *, (((uint8_t *)t637) + 48));
                                                        uint64_t t639 = GM_LD(uint64_t, ((((uint8_t *)t637) + 48) + 8));
                                                        uint32_t t640 = gm_l67;
                                                        if ((uintptr_t)t640 >= (uintptr_t)(t639)) gm_trap_index((uintptr_t)t640, t639, gm_srckdgk7g9hikg0, 148, 62);
                                                        uint32_t t641 = gm_l60;
                                                        GM_ST(uint32_t, (((uint8_t *)t638) + (uintptr_t)t640 * 4), t641);
                                                    }
                                                    goto gm_lb76;
                                                }
gm_lb77:;
                                                gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 148, 13);
                                            }
gm_lb76:;
                                        }
gm_lb75:;
                                        uint32_t t642 = gm_l66;
                                        uint32_t t643 = (uint32_t)((uint32_t)t642 + (uint32_t)((uint32_t)1ULL));
                                        gm_l66 = t643;
                                    }
                                }
gm_lb73:;
                                void * t644 = gm_l64;
                                uint32_t t645 = GM_LD(uint32_t, (((uint8_t *)t644) + 16));
                                uint32_t t646 = F.l2;
                                uint8_t t647 = ((t645 == t646));
                                if (t647) {
                                    void * t648 = gm_l64;
                                    uint32_t t649 = gm_l60;
                                    GM_ST(uint32_t, (((uint8_t *)t648) + 16), t649);
                                }
                            } else {
                                void * t650 = gm_l64;
                                uint32_t t651 = GM_LD(uint32_t, (((uint8_t *)t650) + 20));
                                uint32_t t652 = F.l2;
                                uint8_t t653 = ((t651 == t652));
                                if (t653) {
                                    void * t654 = gm_l64;
                                    uint32_t t655 = gm_l60;
                                    GM_ST(uint32_t, (((uint8_t *)t654) + 20), t655);
                                }
                                {
                                    {
                                        void * t656 = gm_l64;
                                        gm_t9qkh0rsooc8d t657 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t656));
                                        uint8_t t658 = GM_LD(uint8_t, (((uint8_t *)&t657) + 0));
                                        uint8_t t659 = (uint8_t)(!(t658 == ((uint8_t)72ULL)));
                                        if (!t659) {
                                            goto gm_lb79;
                                        }
                                        void * t660 = gm_l64;
                                        uint32_t t661 = GM_LD(uint32_t, (((uint8_t *)t660) + 24));
                                        uint32_t t662 = F.l2;
                                        uint8_t t663 = ((t661 == t662));
                                        if (!t663) {
                                            goto gm_lb79;
                                        }
                                        void * t664 = gm_l64;
                                        uint32_t t665 = gm_l60;
                                        gm_t9qkh0rsooc8d t666;
                                        GM_ST(uint8_t, ((uint8_t *)&t666 + 0), ((uint8_t)72ULL));
                                        GM_ST(uint32_t, (((uint8_t *)t664) + 24), t665);
                                        goto gm_lb78;
                                    }
gm_lb79:;
                                }
gm_lb78:;
                            }
                            void * t667 = F.l4;
                            uint32_t t668 = F.l2;
                            uint32_t t669 = gm_l63;
                            gm_f_drop_pred_hmprk48(t667, t668, t669);
                            goto gm_lb71;
                        }
gm_lb72:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 145, 5);
                    }
gm_lb71:;
                }
gm_lb70:;
                uint64_t t670 = gm_l62;
                uint64_t t671 = (uint64_t)((uint64_t)t670 + (uint64_t)((uint64_t)1ULL));
                gm_l62 = t671;
            }
        }
gm_lb68:;
    }
    {
        gm_l68 = ((uint64_t)0ULL);
        {
            for (;;) {
                void * t673 = F.l4;
                void * t674 = GM_LD(void *, (((uint8_t *)t673) + 128));
                uint64_t t675 = GM_LD(uint64_t, ((((uint8_t *)t673) + 128) + 8));
                uint64_t t676 = gm_l68;
                if ((uintptr_t)t676 >= (uintptr_t)(t675)) gm_trap_index((uintptr_t)t676, t675, gm_srckdgk7g9hikg0, 157, 11);
                uint32_t t677 = GM_LD(uint32_t, (((uint8_t *)t674) + (uintptr_t)t676 * 4));
                uint32_t t678 = F.l2;
                uint8_t t679 = (!(t677 == t678));
                if (!t679) {
                    goto gm_lb80;
                }
                {
                    uint64_t t680 = gm_l68;
                    uint64_t r681; bool o682 = __builtin_add_overflow(t680, ((uint64_t)1ULL), &r681);
                    if (o682) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 157, 37);
                    uint64_t t683 = r681;
                    gm_l68 = t683;
                }
gm_lb82:;
            }
        }
gm_lb80:;
        gm_trqfvmjtt4sij t684;
        gm_f_list_go2qg0b((void *)&t684, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l69 = t684;
        void * t685 = (void *)((uint8_t *)&F.l69);
        void * t686 = F.l4;
        uint64_t t687 = GM_LD(uint64_t, ((((uint8_t *)t686) + 128) + 8));
        uint64_t t688 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
        uint64_t r689; bool o690 = __builtin_add_overflow(t687, t688, &r689);
        if (o690) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 159, 19);
        uint64_t t691 = r689;
        gm_b0_1 t692 = gm_f_reserve_8hbo1q9((void *)NULL, cx, NULL, t685, t691);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t693 = (void *)((uint8_t *)&F.l69);
        void * t694 = F.l4;
        void * t695 = GM_LD(void *, (((uint8_t *)t694) + 128));
        uint64_t t696 = GM_LD(uint64_t, ((((uint8_t *)t694) + 128) + 8));
        uint64_t t697 = gm_l68;
        uint64_t t698 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t699 = (uintptr_t)t697;
        if (t698 > t699 || t699 > (uintptr_t)t696) gm_trap_slice(t698, t699, t696, gm_srckdgk7g9hikg0, 160, 18);
        uint64_t t700 = ((uintptr_t)t697) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t701;
        GM_ST(void *, (uint8_t *)&t701, (void *)(((uint8_t *)t695 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t701 + 8, (uintptr_t)(t700));
        gm_b16_8 t702 = GM_LD(gm_b16_8, ((uint8_t *)&t701));
        gm_b0_1 t703 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t693, t702);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t704 = (void *)((uint8_t *)&F.l69);
        gm_b16_8 t705 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_b16_8 t706 = GM_LD(gm_b16_8, ((uint8_t *)&t705));
        gm_b0_1 t707 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t704, t706);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t708 = (void *)((uint8_t *)&F.l69);
        void * t709 = F.l4;
        void * t710 = GM_LD(void *, (((uint8_t *)t709) + 128));
        uint64_t t711 = GM_LD(uint64_t, ((((uint8_t *)t709) + 128) + 8));
        uint64_t t712 = gm_l68;
        uint64_t t713 = (uintptr_t)t712;
        uint64_t t714 = (uintptr_t)t711;
        if (t713 > t714 || t714 > (uintptr_t)t711) gm_trap_slice(t713, t714, t711, gm_srckdgk7g9hikg0, 162, 18);
        uint64_t t715 = ((uintptr_t)t711) - (uintptr_t)t712;
        gm_b16_8 t716;
        GM_ST(void *, (uint8_t *)&t716, (void *)(((uint8_t *)t710 + (uintptr_t)t712 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t716 + 8, (uintptr_t)(t715));
        gm_b16_8 t717 = GM_LD(gm_b16_8, ((uint8_t *)&t716));
        gm_b0_1 t718 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t708, t717);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t719 = F.l4;
        memmove((((uint8_t *)t719) + 128), ((uint8_t *)&F.l69), 40);
        gm_b16_8 t720 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        F.ret = t720;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_clone_region_867ft3u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2, gm_b16_8 a3) {
    struct gm_fr_clone_region_867ft3u F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* region */
    gm_b16_8 gm_l3; /* moved */
    uint8_t gm_l5; /* again */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* b */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint32_t gm_l14; /* b */
    uint32_t gm_l15; /* n */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint32_t gm_l18; /* v */
    uint32_t gm_l19; /* w */
    gm_closure gm_l21; /* target */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* k */
    uint32_t gm_l25; /* b */
    uint32_t gm_l26; /* n */
    gm_b16_8 gm_l27; /* preds */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* j */
    uint32_t gm_l32; /* p */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* j */
    gm_b16_8 gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint32_t gm_l38; /* w */
    uint32_t gm_l40; /* x */
    uint32_t gm_l41; /* at */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint64_t gm_l44; /* j */
    uint32_t gm_l45; /* x */
    void * gm_l46; /* j */
    uint32_t gm_l47; /* at */
    uint32_t gm_l48; /* <tmp> */
    uint32_t gm_l49; /* <tmp> */
    uint32_t gm_l50; /* t */
    uint32_t gm_l51; /* at */
    uint32_t gm_l52; /* <tmp> */
    uint32_t gm_l53; /* <tmp> */
    uint32_t gm_l54; /* t */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    uint32_t gm_l60; /* entry */
    gm_b16_8 gm_l61; /* <tmp> */
    uint64_t gm_l62; /* <tmp> */
    uint32_t gm_l63; /* p */
    void * gm_l64; /* t */
    uint32_t gm_l65; /* <tmp> */
    uint32_t gm_l66; /* <tmp> */
    uint32_t gm_l67; /* j */
    uint64_t gm_l68; /* at */
    GM_STACK_CHECK(&F, 4824u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    gm_tn68el8d14vku gm_l70;
    gm_tn68el8d14vku gm_l71;
    uint8_t gm_l72;
    uint8_t gm_l73;
    gm_tf5srh4mp4b3i gm_l74;
    uint32_t gm_l75;
    uint32_t gm_l76;
    gm_t9805qtonbsag gm_l77;
    gm_tv02ib90236ti gm_l78;
    gm_t9qkh0rsooc8d gm_l79;
    uint32_t gm_l80;
    uint32_t gm_l81;
    gm_t9805qtonbsag gm_l82;
    gm_t9805qtonbsag gm_l83;
    {
        void * t84 = gm_l0;
        void * t85 = GM_LD(void *, ((uint8_t *)t84));
        F.l4 = t85;
        void * t86 = gm_l0;
        void * t87 = GM_LD(void *, (((uint8_t *)t86) + 8));
        uint64_t t88 = GM_LD(uint64_t, ((((uint8_t *)t86) + 8) + 8));
        uint32_t t89 = F.l2;
        if ((uintptr_t)t89 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t89, t88, gm_srckdgk7g9hikg0, 40, 14);
        uint32_t t90 = GM_LD(uint32_t, (((uint8_t *)t87) + (uintptr_t)t89 * 4));
        uint8_t t91 = (!(t90 == ((uint32_t)0ULL)));
        gm_l5 = t91;
        uint8_t t92 = gm_l5;
        uint8_t t93 = (uint8_t)!t92;
        if (t93) {
            void * t94 = gm_l0;
            void * t95 = gm_l0;
            uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)t95) + 48));
            uint32_t r97; bool o98 = __builtin_add_overflow(t96, ((uint32_t)1ULL), &r97);
            if (o98) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 42, 9);
            uint32_t t99 = r97;
            GM_ST(uint32_t, (((uint8_t *)t94) + 48), t99);
            gm_b16_8 t100 = gm_l1;
            gm_l6 = t100;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t102 = gm_l7;
                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t104 = (t102 < t103);
                    if (!t104) {
                        goto gm_lb1;
                    }
                    {
                        void * t105 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t107 = gm_l7;
                        {
                            {
                                uint32_t t108 = GM_LD(uint32_t, (((uint8_t *)t105) + (uintptr_t)t107 * 4));
                                gm_l8 = t108;
                                void * t109 = gm_l0;
                                void * t110 = GM_LD(void *, (((uint8_t *)t109) + 8));
                                uint64_t t111 = GM_LD(uint64_t, ((((uint8_t *)t109) + 8) + 8));
                                uint32_t t112 = gm_l8;
                                if ((uintptr_t)t112 >= (uintptr_t)(t111)) gm_trap_index((uintptr_t)t112, t111, gm_srckdgk7g9hikg0, 43, 27);
                                void * t113 = gm_l0;
                                uint32_t t114 = GM_LD(uint32_t, (((uint8_t *)t113) + 48));
                                GM_ST(uint32_t, (((uint8_t *)t110) + (uintptr_t)t112 * 4), t114);
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 43, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint64_t t115 = gm_l7;
                    uint64_t t116 = (uint64_t)((uint64_t)t115 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t116;
                }
            }
gm_lb1:;
        }
        gm_ti1pf1a08scv7 t117;
        gm_f_hash_map_8lre197_s8bq5vr((void *)&t117, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t117;
        gm_ti1pf1a08scv7 t118;
        gm_f_hash_map_8lre197_s8bq5vr((void *)&t118, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t118;
        gm_trqfvmjtt4sij t119;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t119, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t119;
        gm_b16_8 t120 = gm_l1;
        gm_l12 = t120;
        gm_l13 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t122 = gm_l13;
                uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint8_t t124 = (t122 < t123);
                if (!t124) {
                    goto gm_lb6;
                }
                {
                    void * t125 = GM_LD(void *, ((uint8_t *)&gm_l12));
                    uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint64_t t127 = gm_l13;
                    {
                        {
                            uint32_t t128 = GM_LD(uint32_t, (((uint8_t *)t125) + (uintptr_t)t127 * 4));
                            gm_l14 = t128;
                            void * t129 = F.l4;
                            uint32_t t130 = gm_f_new_block_9e7d5je_s8bq5vr((void *)NULL, cx, NULL, t129);
                            if (gm_unw.kind) {
                                goto gm_ll121;
                            }
                            gm_l15 = t130;
                            void * t131 = gm_l0;
                            void * t132 = (void *)(((uint8_t *)t131) + 8);
                            gm_b0_1 t133 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t132, ((uint32_t)4294967295ULL));
                            if (gm_unw.kind) {
                                goto gm_ll121;
                            }
                            void * t134 = F.l4;
                            void * t135 = GM_LD(void *, (((uint8_t *)t134) + 88));
                            uint64_t t136 = GM_LD(uint64_t, ((((uint8_t *)t134) + 88) + 8));
                            uint32_t t137 = gm_l15;
                            if ((uintptr_t)t137 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t137, t136, gm_srckdgk7g9hikg0, 51, 9);
                            void * t138 = F.l4;
                            void * t139 = GM_LD(void *, (((uint8_t *)t138) + 88));
                            uint64_t t140 = GM_LD(uint64_t, ((((uint8_t *)t138) + 88) + 8));
                            uint32_t t141 = gm_l14;
                            if ((uintptr_t)t141 >= (uintptr_t)(t140)) gm_trap_index((uintptr_t)t141, t140, gm_srckdgk7g9hikg0, 51, 28);
                            uint8_t t142 = GM_LD(uint8_t, ((((uint8_t *)t139) + (uintptr_t)t141 * 88) + 80));
                            GM_ST(uint8_t, ((((uint8_t *)t135) + (uintptr_t)t137 * 88) + 80), t142);
                            void * t143 = F.l4;
                            void * t144 = GM_LD(void *, (((uint8_t *)t143) + 88));
                            uint64_t t145 = GM_LD(uint64_t, ((((uint8_t *)t143) + 88) + 8));
                            uint32_t t146 = gm_l15;
                            if ((uintptr_t)t146 >= (uintptr_t)(t145)) gm_trap_index((uintptr_t)t146, t145, gm_srckdgk7g9hikg0, 52, 9);
                            void * t147 = F.l4;
                            void * t148 = GM_LD(void *, (((uint8_t *)t147) + 88));
                            uint64_t t149 = GM_LD(uint64_t, ((((uint8_t *)t147) + 88) + 8));
                            uint32_t t150 = gm_l14;
                            if ((uintptr_t)t150 >= (uintptr_t)(t149)) gm_trap_index((uintptr_t)t150, t149, gm_srckdgk7g9hikg0, 52, 28);
                            uint8_t t151 = GM_LD(uint8_t, ((((uint8_t *)t148) + (uintptr_t)t150 * 88) + 81));
                            GM_ST(uint8_t, ((((uint8_t *)t144) + (uintptr_t)t146 * 88) + 81), t151);
                            void * t152 = (void *)((uint8_t *)&F.l9);
                            uint32_t t153 = gm_l14;
                            uint32_t t154 = gm_l15;
                            gm_b0_1 t155 = gm_f_put_33kejrs_s8bq5vr((void *)NULL, cx, NULL, t152, t153, t154);
                            if (gm_unw.kind) {
                                goto gm_ll121;
                            }
                            void * t156 = (void *)((uint8_t *)&F.l11);
                            uint32_t t157 = gm_l15;
                            gm_b0_1 t158 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t156, t157);
                            if (gm_unw.kind) {
                                goto gm_ll121;
                            }
                            void * t159 = F.l4;
                            void * t160 = GM_LD(void *, (((uint8_t *)t159) + 88));
                            uint64_t t161 = GM_LD(uint64_t, ((((uint8_t *)t159) + 88) + 8));
                            uint32_t t162 = gm_l14;
                            if ((uintptr_t)t162 >= (uintptr_t)(t161)) gm_trap_index((uintptr_t)t162, t161, gm_srckdgk7g9hikg0, 55, 18);
                            gm_b16_8 t163 = GM_LD(gm_b16_8, (((uint8_t *)t160) + (uintptr_t)t162 * 88));
                            gm_l16 = t163;
                            gm_l17 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t165 = gm_l17;
                                    uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint8_t t167 = (t165 < t166);
                                    if (!t167) {
                                        goto gm_lb11;
                                    }
                                    {
                                        void * t168 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                        uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                        uint64_t t170 = gm_l17;
                                        {
                                            {
                                                uint32_t t171 = GM_LD(uint32_t, (((uint8_t *)t168) + (uintptr_t)t170 * 4));
                                                gm_l18 = t171;
                                                void * t172 = F.l4;
                                                void * t173 = F.l4;
                                                void * t174 = GM_LD(void *, (((uint8_t *)t173) + 8));
                                                uint64_t t175 = GM_LD(uint64_t, ((((uint8_t *)t173) + 8) + 8));
                                                uint32_t t176 = gm_l18;
                                                if ((uintptr_t)t176 >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)t176, t175, gm_srckdgk7g9hikg0, 56, 28);
                                                uint32_t t177 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t172, &(*(gm_tv02ib90236ti *)(((uint8_t *)t174) + (uintptr_t)t176 * 40)));
                                                if (gm_unw.kind) {
                                                    goto gm_ll164;
                                                }
                                                gm_l19 = t177;
                                                void * t178 = F.l4;
                                                void * t179 = GM_LD(void *, (((uint8_t *)t178) + 88));
                                                uint64_t t180 = GM_LD(uint64_t, ((((uint8_t *)t178) + 88) + 8));
                                                uint32_t t181 = gm_l15;
                                                if ((uintptr_t)t181 >= (uintptr_t)(t180)) gm_trap_index((uintptr_t)t181, t180, gm_srckdgk7g9hikg0, 57, 13);
                                                void * t182 = (void *)(((uint8_t *)t179) + (uintptr_t)t181 * 88);
                                                uint32_t t183 = gm_l19;
                                                gm_b0_1 t184 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t182, t183);
                                                if (gm_unw.kind) {
                                                    goto gm_ll164;
                                                }
                                                void * t185 = (void *)((uint8_t *)&F.l10);
                                                uint32_t t186 = gm_l18;
                                                uint32_t t187 = gm_l19;
                                                gm_b0_1 t188 = gm_f_put_33kejrs_s8bq5vr((void *)NULL, cx, NULL, t185, t186, t187);
                                                if (gm_unw.kind) {
                                                    goto gm_ll164;
                                                }
                                                void * t189 = F.l4;
                                                void * t190 = GM_LD(void *, (((uint8_t *)t189) + 8));
                                                uint64_t t191 = GM_LD(uint64_t, ((((uint8_t *)t189) + 8) + 8));
                                                uint32_t t192 = gm_l18;
                                                if ((uintptr_t)t192 >= (uintptr_t)(t191)) gm_trap_index((uintptr_t)t192, t191, gm_srckdgk7g9hikg0, 59, 27);
                                                void * t193 = (void *)(((uint8_t *)t190) + (uintptr_t)t192 * 40);
                                                uint8_t t194 = gm_f_has_value_179vhtj(t193);
                                                if (t194) {
                                                    uint8_t t195 = gm_l5;
                                                    uint8_t t196 = (uint8_t)!t195;
                                                    if (t196) {
                                                        void * t197 = gm_l0;
                                                        void * t198 = (void *)(((uint8_t *)t197) + 56);
                                                        uint32_t t199 = gm_l18;
                                                        uint32_t t200 = gm_l14;
                                                        uint32_t t201 = gm_l18;
                                                        gm_tl874t2atnlh3 t202;
                                                        GM_ST(uint32_t, ((uint8_t *)&t202 + 0), t199);
                                                        GM_ST(uint32_t, ((uint8_t *)&t202 + 4), t200);
                                                        GM_ST(uint32_t, ((uint8_t *)&t202 + 8), t201);
                                                        gm_b0_1 t203 = gm_f_push_f9bu01m_s8bq5vr((void *)NULL, cx, NULL, t198, t202);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll164;
                                                        }
                                                    }
                                                    void * t204 = gm_l0;
                                                    void * t205 = (void *)(((uint8_t *)t204) + 56);
                                                    uint32_t t206 = gm_l18;
                                                    uint32_t t207 = gm_l15;
                                                    uint32_t t208 = gm_l19;
                                                    gm_tl874t2atnlh3 t209;
                                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 0), t206);
                                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 4), t207);
                                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 8), t208);
                                                    gm_b0_1 t210 = gm_f_push_f9bu01m_s8bq5vr((void *)NULL, cx, NULL, t205, t209);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll164;
                                                    }
                                                }
                                                goto gm_lb14;
                                            }
gm_lb15:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 55, 9);
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    uint64_t t211 = gm_l17;
                                    uint64_t t212 = (uint64_t)((uint64_t)t211 + (uint64_t)((uint64_t)1ULL));
                                    gm_l17 = t212;
                                }
                            }
                            goto gm_ls213;
gm_ll164:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb11; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb13; }
                            }
                            goto gm_ll121;
gm_ls213:;
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 48, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t214 = gm_l13;
                uint64_t t215 = (uint64_t)((uint64_t)t214 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t215;
            }
        }
        goto gm_ls216;
gm_ll121:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls216:;
gm_lb6:;
    }
    {
        gm_closure t217 = ((gm_closure){(void *)gm_f_value_otblfd7, (void *)&F.h, cx});
        F.l20 = t217;
        gm_closure t218 = ((gm_closure){(void *)gm_f_target_aqeip7p, (void *)&F.h, cx});
        gm_l21 = t218;
        gm_b16_8 t219 = gm_l1;
        gm_l22 = t219;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t221 = gm_l23;
                    uint64_t t222 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint8_t t223 = (t221 < t222);
                    if (!t223) {
                        goto gm_lb16;
                    }
                    {
                        {
                            uint64_t t224 = gm_l23;
                            void * t225 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint64_t t227 = gm_l23;
                            uint32_t t228 = GM_LD(uint32_t, (((uint8_t *)t225) + (uintptr_t)t227 * 4));
                            gm_tn68el8d14vku t229;
                            GM_ST(uint32_t, (uint8_t *)&t229 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t229 + 0), t224);
                            GM_ST(uint32_t, ((uint8_t *)&t229 + 8), t228);
                            gm_l70 = t229;
                            {
                                {
                                    {
                                        {
                                            uint64_t t230 = GM_LD(uint64_t, ((uint8_t *)&gm_l70));
                                            gm_l24 = t230;
                                            uint32_t t231 = GM_LD(uint32_t, (((uint8_t *)&gm_l70) + 8));
                                            gm_l25 = t231;
                                            void * t232 = GM_LD(void *, ((uint8_t *)&F.l11));
                                            uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                            uint64_t t234 = gm_l24;
                                            if ((uintptr_t)t234 >= (uintptr_t)(t233)) gm_trap_index((uintptr_t)t234, t233, gm_srckdgk7g9hikg0, 69, 14);
                                            uint32_t t235 = GM_LD(uint32_t, (((uint8_t *)t232) + (uintptr_t)t234 * 4));
                                            gm_l26 = t235;
                                            void * t236 = F.l4;
                                            void * t237 = GM_LD(void *, (((uint8_t *)t236) + 88));
                                            uint64_t t238 = GM_LD(uint64_t, ((((uint8_t *)t236) + 88) + 8));
                                            uint32_t t239 = gm_l25;
                                            if ((uintptr_t)t239 >= (uintptr_t)(t238)) gm_trap_index((uintptr_t)t239, t238, gm_srckdgk7g9hikg0, 70, 18);
                                            gm_b16_8 t240 = GM_LD(gm_b16_8, ((((uint8_t *)t237) + (uintptr_t)t239 * 88) + 40));
                                            gm_l27 = t240;
                                            gm_trqfvmjtt4sij t241;
                                            gm_f_list_5dhgg4i_s8bq5vr((void *)&t241, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll220;
                                            }
                                            F.l28 = t241;
                                            gm_b16_8 t242 = gm_l27;
                                            gm_b16_8 t243 = GM_LD(gm_b16_8, ((uint8_t *)&t242));
                                            gm_l29 = t243;
                                            gm_l30 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t245 = gm_l30;
                                                    uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                    uint8_t t247 = (t245 < t246);
                                                    if (!t247) {
                                                        goto gm_lb21;
                                                    }
                                                    {
                                                        uint64_t t248 = gm_l30;
                                                        void * t249 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                                        uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                        uint64_t t251 = gm_l30;
                                                        uint32_t t252 = GM_LD(uint32_t, (((uint8_t *)t249) + (uintptr_t)t251 * 4));
                                                        gm_tn68el8d14vku t253;
                                                        GM_ST(uint32_t, (uint8_t *)&t253 + 12, 0);
                                                        GM_ST(uint64_t, ((uint8_t *)&t253 + 0), t248);
                                                        GM_ST(uint32_t, ((uint8_t *)&t253 + 8), t252);
                                                        gm_l71 = t253;
                                                        {
                                                            {
                                                                uint64_t t254 = GM_LD(uint64_t, ((uint8_t *)&gm_l71));
                                                                gm_l31 = t254;
                                                                uint32_t t255 = GM_LD(uint32_t, (((uint8_t *)&gm_l71) + 8));
                                                                gm_l32 = t255;
                                                                uint32_t t256 = gm_l25;
                                                                uint32_t t257 = F.l2;
                                                                uint8_t t258 = (!(t256 == t257));
                                                                if (t258) {
                                                                    gm_l72 = ((uint8_t)1);
                                                                } else {
                                                                    gm_b16_8 t259 = gm_l3;
                                                                    uint32_t t260 = gm_l32;
                                                                    gm_tf5srh4mp4b3i t261 = gm_f_index_of_41b084m(t259, t260);
                                                                    gm_l74 = t261;
                                                                    {
                                                                        {
                                                                            uint8_t t262 = (uint8_t)((((uint8_t *)&gm_l74))[8] != 0);
                                                                            if (t262) {
                                                                                goto gm_lb27;
                                                                            }
                                                                            gm_l73 = ((uint8_t)0);
                                                                            goto gm_lb26;
                                                                        }
gm_lb27:;
                                                                        {
                                                                            gm_l73 = ((uint8_t)1);
                                                                            goto gm_lb26;
                                                                        }
gm_lb28:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 74, 33);
                                                                    }
gm_lb26:;
                                                                    uint8_t t263 = gm_l73;
                                                                    gm_l72 = t263;
                                                                }
                                                                uint8_t t264 = gm_l72;
                                                                if (t264) {
                                                                    void * t265 = (void *)((uint8_t *)&F.l28);
                                                                    uint64_t t266 = gm_l31;
                                                                    gm_b0_1 t267 = gm_f_push_ucgmlo2_s8bq5vr((void *)NULL, cx, NULL, t265, t266);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll244;
                                                                    }
                                                                }
                                                                goto gm_lb24;
                                                            }
gm_lb25:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 73, 9);
                                                        }
gm_lb24:;
                                                    }
gm_lb23:;
                                                    uint64_t t268 = gm_l30;
                                                    uint64_t t269 = (uint64_t)((uint64_t)t268 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l30 = t269;
                                                }
                                            }
                                            goto gm_ls270;
gm_ll244:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb21; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                                            }
                                            goto gm_ll220;
gm_ls270:;
gm_lb21:;
                                        }
                                        {
                                            gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
                                            gm_l33 = t271;
                                            gm_l34 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t273 = gm_l34;
                                                    uint64_t t274 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                    uint8_t t275 = (t273 < t274);
                                                    if (!t275) {
                                                        goto gm_lb29;
                                                    }
                                                    {
                                                        void * t276 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                        uint64_t t277 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                        uint64_t t278 = gm_l34;
                                                        {
                                                            {
                                                                uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)t276) + (uintptr_t)t278 * 8));
                                                                gm_l35 = t279;
                                                                void * t280 = F.l4;
                                                                void * t281 = GM_LD(void *, (((uint8_t *)t280) + 88));
                                                                uint64_t t282 = GM_LD(uint64_t, ((((uint8_t *)t280) + 88) + 8));
                                                                uint32_t t283 = gm_l26;
                                                                if ((uintptr_t)t283 >= (uintptr_t)(t282)) gm_trap_index((uintptr_t)t283, t282, gm_srckdgk7g9hikg0, 76, 25);
                                                                void * t284 = (void *)((((uint8_t *)t281) + (uintptr_t)t283 * 88) + 40);
                                                                uint32_t t285 = gm_l25;
                                                                uint32_t t286 = F.l2;
                                                                uint8_t t287 = ((t285 == t286));
                                                                if (t287) {
                                                                    void * t288 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                                    uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                                    uint64_t t290 = gm_l35;
                                                                    if ((uintptr_t)t290 >= (uintptr_t)(t289)) gm_trap_index((uintptr_t)t290, t289, gm_srckdgk7g9hikg0, 76, 64);
                                                                    uint32_t t291 = GM_LD(uint32_t, (((uint8_t *)t288) + (uintptr_t)t290 * 4));
                                                                    gm_l75 = t291;
                                                                } else {
                                                                    void * t292 = (void *)((uint8_t *)&F.l9);
                                                                    void * t293 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                                    uint64_t t294 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                                    uint64_t t295 = gm_l35;
                                                                    if ((uintptr_t)t295 >= (uintptr_t)(t294)) gm_trap_index((uintptr_t)t295, t294, gm_srckdgk7g9hikg0, 76, 89);
                                                                    uint32_t t296 = GM_LD(uint32_t, (((uint8_t *)t293) + (uintptr_t)t295 * 4));
                                                                    gm_t9805qtonbsag t297 = gm_f_get_q3uemcr(t292, t296);
                                                                    gm_l77 = t297;
                                                                    uint8_t t298 = (uint8_t)((((uint8_t *)&gm_l77))[4] != 0);
                                                                    if (t298) {
                                                                        uint32_t t299 = GM_LD(uint32_t, ((uint8_t *)&gm_l77));
                                                                        gm_l76 = t299;
                                                                    } else {
                                                                        void * t300 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                                        uint64_t t301 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                                        uint64_t t302 = gm_l35;
                                                                        if ((uintptr_t)t302 >= (uintptr_t)(t301)) gm_trap_index((uintptr_t)t302, t301, gm_srckdgk7g9hikg0, 76, 102);
                                                                        uint32_t t303 = GM_LD(uint32_t, (((uint8_t *)t300) + (uintptr_t)t302 * 4));
                                                                        gm_l76 = t303;
                                                                    }
                                                                    uint32_t t304 = gm_l76;
                                                                    gm_l75 = t304;
                                                                }
                                                                uint32_t t305 = gm_l75;
                                                                gm_b0_1 t306 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t284, t305);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll272;
                                                                }
                                                                goto gm_lb32;
                                                            }
gm_lb33:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 76, 9);
                                                        }
gm_lb32:;
                                                    }
gm_lb31:;
                                                    uint64_t t307 = gm_l34;
                                                    uint64_t t308 = (uint64_t)((uint64_t)t307 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l34 = t308;
                                                }
                                            }
                                            goto gm_ls309;
gm_ll272:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb29; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb31; }
                                            }
                                            goto gm_ll220;
gm_ls309:;
gm_lb29:;
                                            void * t310 = F.l4;
                                            void * t311 = GM_LD(void *, (((uint8_t *)t310) + 88));
                                            uint64_t t312 = GM_LD(uint64_t, ((((uint8_t *)t310) + 88) + 8));
                                            uint32_t t313 = gm_l26;
                                            if ((uintptr_t)t313 >= (uintptr_t)(t312)) gm_trap_index((uintptr_t)t313, t312, gm_srckdgk7g9hikg0, 77, 18);
                                            gm_b16_8 t314 = GM_LD(gm_b16_8, (((uint8_t *)t311) + (uintptr_t)t313 * 88));
                                            gm_l36 = t314;
                                        }
                                        {
                                            gm_l37 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    {
                                                        uint64_t t316 = gm_l37;
                                                        uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                        uint8_t t318 = (t316 < t317);
                                                        if (!t318) {
                                                            goto gm_lb34;
                                                        }
                                                        {
                                                            {
                                                                void * t319 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                                                uint64_t t320 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                                uint64_t t321 = gm_l37;
                                                                {
                                                                    {
                                                                        {
                                                                            {
                                                                                uint32_t t322 = GM_LD(uint32_t, (((uint8_t *)t319) + (uintptr_t)t321 * 4));
                                                                                gm_l38 = t322;
                                                                                void * t323 = F.l4;
                                                                                void * t324 = GM_LD(void *, (((uint8_t *)t323) + 8));
                                                                                uint64_t t325 = GM_LD(uint64_t, ((((uint8_t *)t323) + 8) + 8));
                                                                                uint32_t t326 = gm_l38;
                                                                                if ((uintptr_t)t326 >= (uintptr_t)(t325)) gm_trap_index((uintptr_t)t326, t325, gm_srckdgk7g9hikg0, 78, 18);
                                                                                memmove(((uint8_t *)&F.l39), (((uint8_t *)t324) + (uintptr_t)t326 * 40), 40);
                                                                                gm_t9qkh0rsooc8d t327 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l39));
                                                                                uint8_t t328 = GM_LD(uint8_t, (((uint8_t *)&t327) + 0));
                                                                                uint8_t t329 = (uint8_t)((t328 == ((uint8_t)7ULL)));
                                                                                gm_t9qkh0rsooc8d t330;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t330 + 0), ((uint8_t)7ULL));
                                                                                if (t329) {
                                                                                    uint64_t t331 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 8));
                                                                                    uint8_t t332 = ((t331 == ((uint64_t)1ULL)));
                                                                                    if (t332) {
                                                                                        void * t333 = F.l4;
                                                                                        void * t334 = GM_LD(void *, (((uint8_t *)t333) + 48));
                                                                                        uint64_t t335 = GM_LD(uint64_t, ((((uint8_t *)t333) + 48) + 8));
                                                                                        uint32_t t336 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                        void * t337 = GM_LD(void *, ((uint8_t *)&F.l28));
                                                                                        uint64_t t338 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 8));
                                                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t338)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t338, gm_srckdgk7g9hikg0, 81, 39);
                                                                                        uint64_t t339 = GM_LD(uint64_t, (((uint8_t *)t337) + (uintptr_t)((uint64_t)0ULL) * 8));
                                                                                        if (!((uint64_t)(t339) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 81, 39);
                                                                                        uint32_t t340 = (uint32_t)t339;
                                                                                        uint32_t r341; bool o342 = __builtin_add_overflow(t336, t340, &r341);
                                                                                        if (o342) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 81, 33);
                                                                                        uint32_t t343 = r341;
                                                                                        if ((uintptr_t)t343 >= (uintptr_t)(t335)) gm_trap_index((uintptr_t)t343, t335, gm_srckdgk7g9hikg0, 81, 26);
                                                                                        uint32_t t344 = GM_LD(uint32_t, (((uint8_t *)t334) + (uintptr_t)t343 * 4));
                                                                                        gm_l40 = t344;
                                                                                        void * t345 = F.l4;
                                                                                        void * t346 = GM_LD(void *, (((uint8_t *)t345) + 8));
                                                                                        uint64_t t347 = GM_LD(uint64_t, ((((uint8_t *)t345) + 8) + 8));
                                                                                        uint32_t t348 = gm_l38;
                                                                                        if ((uintptr_t)t348 >= (uintptr_t)(t347)) gm_trap_index((uintptr_t)t348, t347, gm_srckdgk7g9hikg0, 82, 21);
                                                                                        uint32_t t349 = gm_l40;
                                                                                        uint8_t t350 = ((t349 == ((uint32_t)4294967295ULL)));
                                                                                        if (t350) {
                                                                                            gm_t9qkh0rsooc8d t351 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l39) + 1));
                                                                                            uint8_t t352 = gm_f_is_float_mt_r8s24bo(t351);
                                                                                            if (t352) {
                                                                                                gm_t9qkh0rsooc8d t353;
                                                                                                GM_ST(uint8_t, ((uint8_t *)&t353 + 0), ((uint8_t)2ULL));
                                                                                                gm_l79 = t353;
                                                                                            } else {
                                                                                                gm_t9qkh0rsooc8d t354;
                                                                                                GM_ST(uint8_t, ((uint8_t *)&t354 + 0), ((uint8_t)1ULL));
                                                                                                gm_l79 = t354;
                                                                                            }
                                                                                            gm_t9qkh0rsooc8d t355 = gm_l79;
                                                                                            gm_t9qkh0rsooc8d t356 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l39) + 1));
                                                                                            gm_t9qkh0rsooc8d t357 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                                            gm_t9qkh0rsooc8d t358 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                                                            GM_ST(uint8_t, (uint8_t *)&gm_l78 + 5, 0);
                                                                                            GM_ST(uint16_t, (uint8_t *)&gm_l78 + 6, 0);
                                                                                            GM_ST(uint32_t, (uint8_t *)&gm_l78 + 28, 0);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 0), t355);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 1), t356);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 2), t357);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 3), t358);
                                                                                            GM_ST(uint8_t, ((uint8_t *)&gm_l78 + 4), ((uint8_t)1ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 8), ((uint32_t)4294967295ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 12), ((uint32_t)4294967295ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 16), ((uint32_t)4294967295ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 20), ((uint32_t)0ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 24), ((uint32_t)0ULL));
                                                                                            GM_ST(int64_t, ((uint8_t *)&gm_l78 + 32), ((int64_t)0LL));
                                                                                        } else {
                                                                                            gm_t9qkh0rsooc8d t359 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l39) + 1));
                                                                                            gm_t9qkh0rsooc8d t360 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                                            gm_t9qkh0rsooc8d t361 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                                                            uint32_t t362 = gm_l25;
                                                                                            uint32_t t363 = F.l2;
                                                                                            uint8_t t364 = ((t362 == t363));
                                                                                            gm_t9qkh0rsooc8d t365;
                                                                                            GM_ST(uint8_t, ((uint8_t *)&t365 + 0), ((uint8_t)8ULL));
                                                                                            if (t364) {
                                                                                                uint32_t t366 = gm_l40;
                                                                                                gm_l80 = t366;
                                                                                            } else {
                                                                                                gm_closure t367 = F.l20;
                                                                                                uint32_t t368 = gm_l40;
                                                                                                gm_closure t369 = t367;
                                                                                                gm_node *ccx370 = t369.cx;
                                                                                                void * t371 = t369.code;
                                                                                                uint32_t t372;
                                                                                                if (GM_PTR_TAGGED(t371)) {
                                                                                                    t372 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t371))(t368);
                                                                                                } else {
                                                                                                    t372 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t371)(t369.env, ccx370, NULL, t368);
                                                                                                }
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_ll315;
                                                                                                }
                                                                                                gm_l80 = t372;
                                                                                            }
                                                                                            uint32_t t373 = gm_l80;
                                                                                            GM_ST(uint8_t, (uint8_t *)&gm_l78 + 5, 0);
                                                                                            GM_ST(uint16_t, (uint8_t *)&gm_l78 + 6, 0);
                                                                                            GM_ST(uint32_t, (uint8_t *)&gm_l78 + 28, 0);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 0), t365);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 1), t359);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 2), t360);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 3), t361);
                                                                                            GM_ST(uint8_t, ((uint8_t *)&gm_l78 + 4), ((uint8_t)1ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 8), t373);
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 12), ((uint32_t)4294967295ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 16), ((uint32_t)4294967295ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 20), ((uint32_t)0ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 24), ((uint32_t)0ULL));
                                                                                            GM_ST(int64_t, ((uint8_t *)&gm_l78 + 32), ((int64_t)0LL));
                                                                                        }
                                                                                        memmove((((uint8_t *)t346) + (uintptr_t)t348 * 40), ((uint8_t *)&gm_l78), 40);
                                                                                        goto gm_lb36;
                                                                                    }
                                                                                    void * t374 = F.l4;
                                                                                    uint64_t t375 = GM_LD(uint64_t, ((((uint8_t *)t374) + 48) + 8));
                                                                                    if (!((uint64_t)(t375) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 85, 23);
                                                                                    uint32_t t376 = (uint32_t)t375;
                                                                                    gm_l41 = t376;
                                                                                    gm_b16_8 t377 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
                                                                                    gm_l42 = t377;
                                                                                    gm_l43 = ((uint64_t)0ULL);
                                                                                    {
                                                                                        for (;;) {
                                                                                            uint64_t t379 = gm_l43;
                                                                                            uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                                            uint8_t t381 = (t379 < t380);
                                                                                            if (!t381) {
                                                                                                goto gm_lb39;
                                                                                            }
                                                                                            {
                                                                                                void * t382 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                                                                                uint64_t t383 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                                                uint64_t t384 = gm_l43;
                                                                                                {
                                                                                                    {
                                                                                                        uint64_t t385 = GM_LD(uint64_t, (((uint8_t *)t382) + (uintptr_t)t384 * 8));
                                                                                                        gm_l44 = t385;
                                                                                                        void * t386 = F.l4;
                                                                                                        void * t387 = GM_LD(void *, (((uint8_t *)t386) + 48));
                                                                                                        uint64_t t388 = GM_LD(uint64_t, ((((uint8_t *)t386) + 48) + 8));
                                                                                                        uint32_t t389 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                                        uint64_t t390 = gm_l44;
                                                                                                        if (!((uint64_t)(t390) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 87, 39);
                                                                                                        uint32_t t391 = (uint32_t)t390;
                                                                                                        uint32_t r392; bool o393 = __builtin_add_overflow(t389, t391, &r392);
                                                                                                        if (o393) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 87, 33);
                                                                                                        uint32_t t394 = r392;
                                                                                                        if ((uintptr_t)t394 >= (uintptr_t)(t388)) gm_trap_index((uintptr_t)t394, t388, gm_srckdgk7g9hikg0, 87, 26);
                                                                                                        uint32_t t395 = GM_LD(uint32_t, (((uint8_t *)t387) + (uintptr_t)t394 * 4));
                                                                                                        gm_l45 = t395;
                                                                                                        void * t396 = F.l4;
                                                                                                        void * t397 = (void *)(((uint8_t *)t396) + 48);
                                                                                                        uint32_t t398 = gm_l25;
                                                                                                        uint32_t t399 = F.l2;
                                                                                                        uint8_t t400 = ((t398 == t399));
                                                                                                        if (t400) {
                                                                                                            uint32_t t401 = gm_l45;
                                                                                                            gm_l81 = t401;
                                                                                                        } else {
                                                                                                            gm_closure t402 = F.l20;
                                                                                                            uint32_t t403 = gm_l45;
                                                                                                            gm_closure t404 = t402;
                                                                                                            gm_node *ccx405 = t404.cx;
                                                                                                            void * t406 = t404.code;
                                                                                                            uint32_t t407;
                                                                                                            if (GM_PTR_TAGGED(t406)) {
                                                                                                                t407 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t406))(t403);
                                                                                                            } else {
                                                                                                                t407 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t406)(t404.env, ccx405, NULL, t403);
                                                                                                            }
                                                                                                            if (gm_unw.kind) {
                                                                                                                goto gm_ll378;
                                                                                                            }
                                                                                                            gm_l81 = t407;
                                                                                                        }
                                                                                                        uint32_t t408 = gm_l81;
                                                                                                        gm_b0_1 t409 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t397, t408);
                                                                                                        if (gm_unw.kind) {
                                                                                                            goto gm_ll378;
                                                                                                        }
                                                                                                        goto gm_lb42;
                                                                                                    }
gm_lb43:;
                                                                                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 86, 17);
                                                                                                }
gm_lb42:;
                                                                                            }
gm_lb41:;
                                                                                            uint64_t t410 = gm_l43;
                                                                                            uint64_t t411 = (uint64_t)((uint64_t)t410 + (uint64_t)((uint64_t)1ULL));
                                                                                            gm_l43 = t411;
                                                                                        }
                                                                                    }
                                                                                    goto gm_ls412;
gm_ll378:;
                                                                                    if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                                                                    if (gm_unw.kind == GM_BREAK) {
                                                                                    gm_unw.kind = GM_NONE; goto gm_lb39; }
                                                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                                                    gm_unw.kind = GM_NONE; goto gm_lb41; }
                                                                                    }
                                                                                    goto gm_ll315;
gm_ls412:;
gm_lb39:;
                                                                                    void * t413 = F.l4;
                                                                                    void * t414 = GM_LD(void *, (((uint8_t *)t413) + 8));
                                                                                    uint64_t t415 = GM_LD(uint64_t, ((((uint8_t *)t413) + 8) + 8));
                                                                                    uint32_t t416 = gm_l38;
                                                                                    if ((uintptr_t)t416 >= (uintptr_t)(t415)) gm_trap_index((uintptr_t)t416, t415, gm_srckdgk7g9hikg0, 90, 17);
                                                                                    uint32_t t417 = gm_l41;
                                                                                    GM_ST(uint32_t, ((((uint8_t *)t414) + (uintptr_t)t416 * 40) + 20), t417);
                                                                                    void * t418 = F.l4;
                                                                                    void * t419 = GM_LD(void *, (((uint8_t *)t418) + 8));
                                                                                    uint64_t t420 = GM_LD(uint64_t, ((((uint8_t *)t418) + 8) + 8));
                                                                                    uint32_t t421 = gm_l38;
                                                                                    if ((uintptr_t)t421 >= (uintptr_t)(t420)) gm_trap_index((uintptr_t)t421, t420, gm_srckdgk7g9hikg0, 91, 17);
                                                                                    uint64_t t422 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 8));
                                                                                    if (!((uint64_t)(t422) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 91, 30);
                                                                                    uint32_t t423 = (uint32_t)t422;
                                                                                    GM_ST(uint32_t, ((((uint8_t *)t419) + (uintptr_t)t421 * 40) + 24), t423);
                                                                                    goto gm_lb36;
                                                                                }
                                                                            }
                                                                            {
                                                                                void * t424 = F.l4;
                                                                                void * t425 = GM_LD(void *, (((uint8_t *)t424) + 8));
                                                                                uint64_t t426 = GM_LD(uint64_t, ((((uint8_t *)t424) + 8) + 8));
                                                                                uint32_t t427 = gm_l38;
                                                                                if ((uintptr_t)t427 >= (uintptr_t)(t426)) gm_trap_index((uintptr_t)t427, t426, gm_srckdgk7g9hikg0, 94, 19);
                                                                                void * t428 = (void *)(((uint8_t *)t425) + (uintptr_t)t427 * 40);
                                                                                gm_l46 = t428;
                                                                                void * t429 = gm_l46;
                                                                                gm_closure t430 = F.l20;
                                                                                uint32_t t431 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 8));
                                                                                gm_closure t432 = t430;
                                                                                gm_node *ccx433 = t432.cx;
                                                                                void * t434 = t432.code;
                                                                                uint32_t t435;
                                                                                if (GM_PTR_TAGGED(t434)) {
                                                                                    t435 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t434))(t431);
                                                                                } else {
                                                                                    t435 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t434)(t432.env, ccx433, NULL, t431);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll315;
                                                                                }
                                                                                GM_ST(uint32_t, (((uint8_t *)t429) + 8), t435);
                                                                                void * t436 = gm_l46;
                                                                                gm_closure t437 = F.l20;
                                                                                uint32_t t438 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 12));
                                                                                gm_closure t439 = t437;
                                                                                gm_node *ccx440 = t439.cx;
                                                                                void * t441 = t439.code;
                                                                                uint32_t t442;
                                                                                if (GM_PTR_TAGGED(t441)) {
                                                                                    t442 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t441))(t438);
                                                                                } else {
                                                                                    t442 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t441)(t439.env, ccx440, NULL, t438);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll315;
                                                                                }
                                                                                GM_ST(uint32_t, (((uint8_t *)t436) + 12), t442);
                                                                                gm_t9qkh0rsooc8d t443 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l39));
                                                                                uint8_t t444 = GM_LD(uint8_t, (((uint8_t *)&t443) + 0));
                                                                                uint8_t t445 = (uint8_t)((t444 == ((uint8_t)77ULL)));
                                                                                gm_t9qkh0rsooc8d t446;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t446 + 0), ((uint8_t)77ULL));
                                                                                if (t445) {
                                                                                    void * t447 = F.l4;
                                                                                    uint64_t t448 = GM_LD(uint64_t, ((((uint8_t *)t447) + 48) + 8));
                                                                                    if (!((uint64_t)(t448) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 98, 23);
                                                                                    uint32_t t449 = (uint32_t)t448;
                                                                                    gm_l47 = t449;
                                                                                    uint32_t t450 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                    gm_l49 = t450;
                                                                                    uint32_t t451 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                    uint32_t t452 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 24));
                                                                                    uint32_t r453; bool o454 = __builtin_add_overflow(t451, t452, &r453);
                                                                                    if (o454) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 99, 31);
                                                                                    uint32_t t455 = r453;
                                                                                    gm_l48 = t455;
                                                                                    {
                                                                                        for (;;) {
                                                                                            uint32_t t457 = gm_l49;
                                                                                            uint32_t t458 = gm_l48;
                                                                                            uint8_t t459 = (t457 < t458);
                                                                                            if (!t459) {
                                                                                                goto gm_lb44;
                                                                                            }
                                                                                            {
                                                                                                {
                                                                                                    {
                                                                                                        uint32_t t460 = gm_l49;
                                                                                                        gm_l50 = t460;
                                                                                                        void * t461 = F.l4;
                                                                                                        void * t462 = (void *)(((uint8_t *)t461) + 48);
                                                                                                        gm_closure t463 = gm_l21;
                                                                                                        void * t464 = F.l4;
                                                                                                        void * t465 = GM_LD(void *, (((uint8_t *)t464) + 48));
                                                                                                        uint64_t t466 = GM_LD(uint64_t, ((((uint8_t *)t464) + 48) + 8));
                                                                                                        uint32_t t467 = gm_l50;
                                                                                                        if ((uintptr_t)t467 >= (uintptr_t)(t466)) gm_trap_index((uintptr_t)t467, t466, gm_srckdgk7g9hikg0, 99, 62);
                                                                                                        uint32_t t468 = GM_LD(uint32_t, (((uint8_t *)t465) + (uintptr_t)t467 * 4));
                                                                                                        gm_closure t469 = t463;
                                                                                                        gm_node *ccx470 = t469.cx;
                                                                                                        void * t471 = t469.code;
                                                                                                        uint32_t t472;
                                                                                                        if (GM_PTR_TAGGED(t471)) {
                                                                                                            t472 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t471))(t468);
                                                                                                        } else {
                                                                                                            t472 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t471)(t469.env, ccx470, NULL, t468);
                                                                                                        }
                                                                                                        if (gm_unw.kind) {
                                                                                                            goto gm_ll456;
                                                                                                        }
                                                                                                        gm_b0_1 t473 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t462, t472);
                                                                                                        if (gm_unw.kind) {
                                                                                                            goto gm_ll456;
                                                                                                        }
                                                                                                        goto gm_lb47;
                                                                                                    }
gm_lb48:;
                                                                                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 99, 17);
                                                                                                }
gm_lb47:;
                                                                                            }
gm_lb46:;
                                                                                            uint32_t t474 = gm_l49;
                                                                                            uint32_t t475 = (uint32_t)((uint32_t)t474 + (uint32_t)((uint32_t)1ULL));
                                                                                            gm_l49 = t475;
                                                                                        }
                                                                                    }
                                                                                    goto gm_ls476;
gm_ll456:;
                                                                                    if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                                                                                    if (gm_unw.kind == GM_BREAK) {
                                                                                    gm_unw.kind = GM_NONE; goto gm_lb44; }
                                                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                                                    gm_unw.kind = GM_NONE; goto gm_lb46; }
                                                                                    }
                                                                                    goto gm_ll315;
gm_ls476:;
gm_lb44:;
                                                                                    void * t477 = F.l4;
                                                                                    void * t478 = GM_LD(void *, (((uint8_t *)t477) + 8));
                                                                                    uint64_t t479 = GM_LD(uint64_t, ((((uint8_t *)t477) + 8) + 8));
                                                                                    uint32_t t480 = gm_l38;
                                                                                    if ((uintptr_t)t480 >= (uintptr_t)(t479)) gm_trap_index((uintptr_t)t480, t479, gm_srckdgk7g9hikg0, 100, 22);
                                                                                    void * t481 = (void *)(((uint8_t *)t478) + (uintptr_t)t480 * 40);
                                                                                    gm_l46 = t481;
                                                                                    void * t482 = gm_l46;
                                                                                    uint32_t t483 = gm_l47;
                                                                                    GM_ST(uint32_t, (((uint8_t *)t482) + 20), t483);
                                                                                    void * t484 = gm_l46;
                                                                                    gm_closure t485 = gm_l21;
                                                                                    uint32_t t486 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 16));
                                                                                    gm_closure t487 = t485;
                                                                                    gm_node *ccx488 = t487.cx;
                                                                                    void * t489 = t487.code;
                                                                                    uint32_t t490;
                                                                                    if (GM_PTR_TAGGED(t489)) {
                                                                                        t490 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t489))(t486);
                                                                                    } else {
                                                                                        t490 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t489)(t487.env, ccx488, NULL, t486);
                                                                                    }
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_ll315;
                                                                                    }
                                                                                    GM_ST(uint32_t, (((uint8_t *)t484) + 16), t490);
                                                                                    goto gm_lb36;
                                                                                }
                                                                            }
                                                                            {
                                                                                void * t491 = gm_l46;
                                                                                gm_closure t492 = F.l20;
                                                                                uint32_t t493 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 16));
                                                                                gm_closure t494 = t492;
                                                                                gm_node *ccx495 = t494.cx;
                                                                                void * t496 = t494.code;
                                                                                uint32_t t497;
                                                                                if (GM_PTR_TAGGED(t496)) {
                                                                                    t497 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t496))(t493);
                                                                                } else {
                                                                                    t497 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t496)(t494.env, ccx495, NULL, t493);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll315;
                                                                                }
                                                                                GM_ST(uint32_t, (((uint8_t *)t491) + 16), t497);
                                                                                {
                                                                                    {
                                                                                        uint8_t t498 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                                                                        uint8_t t499 = (uint8_t)(t498 == ((uint8_t)65ULL));
                                                                                        if (!t499) {
                                                                                            goto gm_lb50;
                                                                                        }
                                                                                        void * t500 = F.l4;
                                                                                        uint64_t t501 = GM_LD(uint64_t, ((((uint8_t *)t500) + 48) + 8));
                                                                                        if (!((uint64_t)(t501) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 108, 27);
                                                                                        uint32_t t502 = (uint32_t)t501;
                                                                                        gm_l51 = t502;
                                                                                        uint32_t t503 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                        gm_l53 = t503;
                                                                                        uint32_t t504 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                        uint32_t t505 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 24));
                                                                                        uint32_t r506; bool o507 = __builtin_add_overflow(t504, t505, &r506);
                                                                                        if (o507) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 109, 35);
                                                                                        uint32_t t508 = r506;
                                                                                        gm_l52 = t508;
                                                                                        {
                                                                                            for (;;) {
                                                                                                uint32_t t510 = gm_l53;
                                                                                                uint32_t t511 = gm_l52;
                                                                                                uint8_t t512 = (t510 < t511);
                                                                                                if (!t512) {
                                                                                                    goto gm_lb51;
                                                                                                }
                                                                                                {
                                                                                                    {
                                                                                                        {
                                                                                                            uint32_t t513 = gm_l53;
                                                                                                            gm_l54 = t513;
                                                                                                            void * t514 = F.l4;
                                                                                                            void * t515 = (void *)(((uint8_t *)t514) + 48);
                                                                                                            gm_closure t516 = F.l20;
                                                                                                            void * t517 = F.l4;
                                                                                                            void * t518 = GM_LD(void *, (((uint8_t *)t517) + 48));
                                                                                                            uint64_t t519 = GM_LD(uint64_t, ((((uint8_t *)t517) + 48) + 8));
                                                                                                            uint32_t t520 = gm_l54;
                                                                                                            if ((uintptr_t)t520 >= (uintptr_t)(t519)) gm_trap_index((uintptr_t)t520, t519, gm_srckdgk7g9hikg0, 109, 65);
                                                                                                            uint32_t t521 = GM_LD(uint32_t, (((uint8_t *)t518) + (uintptr_t)t520 * 4));
                                                                                                            gm_closure t522 = t516;
                                                                                                            gm_node *ccx523 = t522.cx;
                                                                                                            void * t524 = t522.code;
                                                                                                            uint32_t t525;
                                                                                                            if (GM_PTR_TAGGED(t524)) {
                                                                                                                t525 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t524))(t521);
                                                                                                            } else {
                                                                                                                t525 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t524)(t522.env, ccx523, NULL, t521);
                                                                                                            }
                                                                                                            if (gm_unw.kind) {
                                                                                                                goto gm_ll509;
                                                                                                            }
                                                                                                            gm_b0_1 t526 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t515, t525);
                                                                                                            if (gm_unw.kind) {
                                                                                                                goto gm_ll509;
                                                                                                            }
                                                                                                            goto gm_lb54;
                                                                                                        }
gm_lb55:;
                                                                                                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 109, 21);
                                                                                                    }
gm_lb54:;
                                                                                                }
gm_lb53:;
                                                                                                uint32_t t527 = gm_l53;
                                                                                                uint32_t t528 = (uint32_t)((uint32_t)t527 + (uint32_t)((uint32_t)1ULL));
                                                                                                gm_l53 = t528;
                                                                                            }
                                                                                        }
                                                                                        goto gm_ls529;
gm_ll509:;
                                                                                        if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                                                                                        if (gm_unw.kind == GM_BREAK) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb51; }
                                                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb53; }
                                                                                        }
                                                                                        goto gm_ll315;
gm_ls529:;
gm_lb51:;
                                                                                        void * t530 = F.l4;
                                                                                        void * t531 = GM_LD(void *, (((uint8_t *)t530) + 8));
                                                                                        uint64_t t532 = GM_LD(uint64_t, ((((uint8_t *)t530) + 8) + 8));
                                                                                        uint32_t t533 = gm_l38;
                                                                                        if ((uintptr_t)t533 >= (uintptr_t)(t532)) gm_trap_index((uintptr_t)t533, t532, gm_srckdgk7g9hikg0, 110, 21);
                                                                                        uint32_t t534 = gm_l51;
                                                                                        GM_ST(uint32_t, ((((uint8_t *)t531) + (uintptr_t)t533 * 40) + 20), t534);
                                                                                        goto gm_lb49;
                                                                                    }
gm_lb50:;
                                                                                    {
                                                                                        uint8_t t535 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                                                                        uint8_t t536 = (uint8_t)(t535 == ((uint8_t)72ULL));
                                                                                        if (!t536) {
                                                                                            goto gm_lb56;
                                                                                        }
                                                                                        void * t537 = gm_l46;
                                                                                        gm_closure t538 = gm_l21;
                                                                                        uint32_t t539 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                        gm_closure t540 = t538;
                                                                                        gm_node *ccx541 = t540.cx;
                                                                                        void * t542 = t540.code;
                                                                                        uint32_t t543;
                                                                                        if (GM_PTR_TAGGED(t542)) {
                                                                                            t543 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t542))(t539);
                                                                                        } else {
                                                                                            t543 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t542)(t540.env, ccx541, NULL, t539);
                                                                                        }
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll315;
                                                                                        }
                                                                                        GM_ST(uint32_t, (((uint8_t *)t537) + 20), t543);
                                                                                        goto gm_lb49;
                                                                                    }
gm_lb56:;
                                                                                    {
                                                                                        {
                                                                                            {
                                                                                                uint8_t t544 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                                                                                uint8_t t545 = (uint8_t)(t544 == ((uint8_t)73ULL));
                                                                                                if (!t545) {
                                                                                                    goto gm_lb59;
                                                                                                }
                                                                                                goto gm_lb58;
                                                                                            }
gm_lb59:;
                                                                                            {
                                                                                                uint8_t t546 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                                                                                uint8_t t547 = (uint8_t)(t546 == ((uint8_t)74ULL));
                                                                                                if (!t547) {
                                                                                                    goto gm_lb60;
                                                                                                }
                                                                                                goto gm_lb58;
                                                                                            }
gm_lb60:;
                                                                                            {
                                                                                                uint8_t t548 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                                                                                uint8_t t549 = (uint8_t)(t548 == ((uint8_t)75ULL));
                                                                                                if (!t549) {
                                                                                                    goto gm_lb61;
                                                                                                }
                                                                                                goto gm_lb58;
                                                                                            }
gm_lb61:;
                                                                                            goto gm_lb57;
                                                                                        }
gm_lb58:;
                                                                                        void * t550 = gm_l46;
                                                                                        gm_closure t551 = gm_l21;
                                                                                        uint32_t t552 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                        gm_closure t553 = t551;
                                                                                        gm_node *ccx554 = t553.cx;
                                                                                        void * t555 = t553.code;
                                                                                        uint32_t t556;
                                                                                        if (GM_PTR_TAGGED(t555)) {
                                                                                            t556 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t555))(t552);
                                                                                        } else {
                                                                                            t556 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t555)(t553.env, ccx554, NULL, t552);
                                                                                        }
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll315;
                                                                                        }
                                                                                        GM_ST(uint32_t, (((uint8_t *)t550) + 20), t556);
                                                                                        void * t557 = gm_l46;
                                                                                        gm_closure t558 = gm_l21;
                                                                                        uint32_t t559 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 24));
                                                                                        gm_closure t560 = t558;
                                                                                        gm_node *ccx561 = t560.cx;
                                                                                        void * t562 = t560.code;
                                                                                        uint32_t t563;
                                                                                        if (GM_PTR_TAGGED(t562)) {
                                                                                            t563 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t562))(t559);
                                                                                        } else {
                                                                                            t563 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t562)(t560.env, ccx561, NULL, t559);
                                                                                        }
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll315;
                                                                                        }
                                                                                        GM_ST(uint32_t, (((uint8_t *)t557) + 24), t563);
                                                                                        goto gm_lb49;
                                                                                    }
gm_lb57:;
                                                                                    {
                                                                                        goto gm_lb49;
                                                                                    }
gm_lb62:;
                                                                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 106, 13);
                                                                                }
gm_lb49:;
                                                                            }
                                                                            {
                                                                                goto gm_lb37;
                                                                            }
                                                                        }
gm_lb38:;
                                                                    }
                                                                    {
                                                                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 77, 9);
                                                                    }
                                                                }
gm_lb37:;
                                                            }
                                                        }
gm_lb36:;
                                                    }
                                                    {
                                                        uint64_t t564 = gm_l37;
                                                        uint64_t t565 = (uint64_t)((uint64_t)t564 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l37 = t565;
                                                    }
                                                }
                                            }
                                            goto gm_ls566;
gm_ll315:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb34; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb36; }
                                            }
                                            goto gm_ll220;
gm_ls566:;
gm_lb34:;
                                        }
                                        {
                                            goto gm_lb19;
                                        }
                                    }
gm_lb20:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 68, 5);
                                }
                            }
gm_lb19:;
                        }
                    }
gm_lb18:;
                }
                {
                    uint64_t t567 = gm_l23;
                    uint64_t t568 = (uint64_t)((uint64_t)t567 + (uint64_t)((uint64_t)1ULL));
                    gm_l23 = t568;
                }
            }
        }
        goto gm_ls569;
gm_ll220:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        }
        goto gm_lad;
gm_ls569:;
gm_lb16:;
    }
    {
        gm_b16_8 t570 = gm_l1;
        gm_l55 = t570;
        gm_l56 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t572 = gm_l56;
                uint64_t t573 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                uint8_t t574 = (t572 < t573);
                if (!t574) {
                    goto gm_lb63;
                }
                {
                    void * t575 = GM_LD(void *, ((uint8_t *)&gm_l55));
                    uint64_t t576 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                    uint64_t t577 = gm_l56;
                    {
                        {
                            uint32_t t578 = GM_LD(uint32_t, (((uint8_t *)t575) + (uintptr_t)t577 * 4));
                            F.l57 = t578;
                            void * t579 = (void *)((uint8_t *)&F.l9);
                            uint32_t t580 = F.l57;
                            gm_t9805qtonbsag t581 = gm_f_get_q3uemcr(t579, t580);
                            gm_l82 = t581;
                            uint8_t t582 = (uint8_t)((((uint8_t *)&gm_l82))[4] != 0);
                            if (!t582) gm_trap("unwrap of null", gm_srckdgk7g9hikg0, 123, 14);
                            uint32_t t583 = GM_LD(uint32_t, ((uint8_t *)&gm_l82));
                            F.l58 = t583;
                            void * t584 = F.l4;
                            uint32_t t585 = F.l58;
                            void * t586 = gm_f_terminator_vfgmu2g(t584, t585);
                            memmove(((uint8_t *)&F.l59), ((uint8_t *)t586), 40);
                            void * t587 = F.l4;
                            void * t588 = (void *)((uint8_t *)&F.l59);
                            gm_closure t589 = ((gm_closure){(void *)gm_f_fn_gtihbom, (void *)&F.h, cx});
                            gm_b0_1 t590 = gm_f_for_each_target_sfeq8sn_s8bq5vr((void *)NULL, cx, NULL, t587, t588, t589);
                            if (gm_unw.kind) {
                                goto gm_ll571;
                            }
                            goto gm_lb66;
                        }
gm_lb67:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 122, 5);
                    }
gm_lb66:;
                }
gm_lb65:;
                uint64_t t591 = gm_l56;
                uint64_t t592 = (uint64_t)((uint64_t)t591 + (uint64_t)((uint64_t)1ULL));
                gm_l56 = t592;
            }
        }
        goto gm_ls593;
gm_ll571:;
        if (gm_unw.frame == &F.h && gm_unw.label == 10) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb63; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb65; }
        }
        goto gm_lad;
gm_ls593:;
gm_lb63:;
        void * t594 = (void *)((uint8_t *)&F.l9);
        uint32_t t595 = F.l2;
        gm_t9805qtonbsag t596 = gm_f_get_q3uemcr(t594, t595);
        gm_l83 = t596;
        uint8_t t597 = (uint8_t)((((uint8_t *)&gm_l83))[4] != 0);
        if (!t597) gm_trap("unwrap of null", gm_srckdgk7g9hikg0, 144, 14);
        uint32_t t598 = GM_LD(uint32_t, ((uint8_t *)&gm_l83));
        gm_l60 = t598;
        gm_b16_8 t599 = gm_l3;
        gm_l61 = t599;
        gm_l62 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t601 = gm_l62;
                uint64_t t602 = GM_LD(uint64_t, (((uint8_t *)&gm_l61) + 8));
                uint8_t t603 = (t601 < t602);
                if (!t603) {
                    goto gm_lb68;
                }
                {
                    void * t604 = GM_LD(void *, ((uint8_t *)&gm_l61));
                    uint64_t t605 = GM_LD(uint64_t, (((uint8_t *)&gm_l61) + 8));
                    uint64_t t606 = gm_l62;
                    {
                        {
                            uint32_t t607 = GM_LD(uint32_t, (((uint8_t *)t604) + (uintptr_t)t606 * 4));
                            gm_l63 = t607;
                            void * t608 = F.l4;
                            uint32_t t609 = gm_l63;
                            void * t610 = gm_f_terminator_vfgmu2g(t608, t609);
                            gm_l64 = t610;
                            void * t611 = gm_l64;
                            gm_t9qkh0rsooc8d t612 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t611));
                            uint8_t t613 = GM_LD(uint8_t, (((uint8_t *)&t612) + 0));
                            uint8_t t614 = (uint8_t)((t613 == ((uint8_t)77ULL)));
                            gm_t9qkh0rsooc8d t615;
                            GM_ST(uint8_t, ((uint8_t *)&t615 + 0), ((uint8_t)77ULL));
                            if (t614) {
                                void * t616 = gm_l64;
                                uint32_t t617 = GM_LD(uint32_t, (((uint8_t *)t616) + 20));
                                gm_l66 = t617;
                                void * t618 = gm_l64;
                                uint32_t t619 = GM_LD(uint32_t, (((uint8_t *)t618) + 20));
                                void * t620 = gm_l64;
                                uint32_t t621 = GM_LD(uint32_t, (((uint8_t *)t620) + 24));
                                uint32_t r622; bool o623 = __builtin_add_overflow(t619, t621, &r622);
                                if (o623) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 148, 27);
                                uint32_t t624 = r622;
                                gm_l65 = t624;
                                {
                                    for (;;) {
                                        uint32_t t626 = gm_l66;
                                        uint32_t t627 = gm_l65;
                                        uint8_t t628 = (t626 < t627);
                                        if (!t628) {
                                            goto gm_lb73;
                                        }
                                        {
                                            {
                                                {
                                                    uint32_t t629 = gm_l66;
                                                    gm_l67 = t629;
                                                    void * t630 = F.l4;
                                                    void * t631 = GM_LD(void *, (((uint8_t *)t630) + 48));
                                                    uint64_t t632 = GM_LD(uint64_t, ((((uint8_t *)t630) + 48) + 8));
                                                    uint32_t t633 = gm_l67;
                                                    if ((uintptr_t)t633 >= (uintptr_t)(t632)) gm_trap_index((uintptr_t)t633, t632, gm_srckdgk7g9hikg0, 148, 42);
                                                    uint32_t t634 = GM_LD(uint32_t, (((uint8_t *)t631) + (uintptr_t)t633 * 4));
                                                    uint32_t t635 = F.l2;
                                                    uint8_t t636 = ((t634 == t635));
                                                    if (t636) {
                                                        void * t637 = F.l4;
                                                        void * t638 = GM_LD(void *, (((uint8_t *)t637) + 48));
                                                        uint64_t t639 = GM_LD(uint64_t, ((((uint8_t *)t637) + 48) + 8));
                                                        uint32_t t640 = gm_l67;
                                                        if ((uintptr_t)t640 >= (uintptr_t)(t639)) gm_trap_index((uintptr_t)t640, t639, gm_srckdgk7g9hikg0, 148, 62);
                                                        uint32_t t641 = gm_l60;
                                                        GM_ST(uint32_t, (((uint8_t *)t638) + (uintptr_t)t640 * 4), t641);
                                                    }
                                                    goto gm_lb76;
                                                }
gm_lb77:;
                                                gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 148, 13);
                                            }
gm_lb76:;
                                        }
gm_lb75:;
                                        uint32_t t642 = gm_l66;
                                        uint32_t t643 = (uint32_t)((uint32_t)t642 + (uint32_t)((uint32_t)1ULL));
                                        gm_l66 = t643;
                                    }
                                }
gm_lb73:;
                                void * t644 = gm_l64;
                                uint32_t t645 = GM_LD(uint32_t, (((uint8_t *)t644) + 16));
                                uint32_t t646 = F.l2;
                                uint8_t t647 = ((t645 == t646));
                                if (t647) {
                                    void * t648 = gm_l64;
                                    uint32_t t649 = gm_l60;
                                    GM_ST(uint32_t, (((uint8_t *)t648) + 16), t649);
                                }
                            } else {
                                void * t650 = gm_l64;
                                uint32_t t651 = GM_LD(uint32_t, (((uint8_t *)t650) + 20));
                                uint32_t t652 = F.l2;
                                uint8_t t653 = ((t651 == t652));
                                if (t653) {
                                    void * t654 = gm_l64;
                                    uint32_t t655 = gm_l60;
                                    GM_ST(uint32_t, (((uint8_t *)t654) + 20), t655);
                                }
                                {
                                    {
                                        void * t656 = gm_l64;
                                        gm_t9qkh0rsooc8d t657 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t656));
                                        uint8_t t658 = GM_LD(uint8_t, (((uint8_t *)&t657) + 0));
                                        uint8_t t659 = (uint8_t)(!(t658 == ((uint8_t)72ULL)));
                                        if (!t659) {
                                            goto gm_lb79;
                                        }
                                        void * t660 = gm_l64;
                                        uint32_t t661 = GM_LD(uint32_t, (((uint8_t *)t660) + 24));
                                        uint32_t t662 = F.l2;
                                        uint8_t t663 = ((t661 == t662));
                                        if (!t663) {
                                            goto gm_lb79;
                                        }
                                        void * t664 = gm_l64;
                                        uint32_t t665 = gm_l60;
                                        gm_t9qkh0rsooc8d t666;
                                        GM_ST(uint8_t, ((uint8_t *)&t666 + 0), ((uint8_t)72ULL));
                                        GM_ST(uint32_t, (((uint8_t *)t664) + 24), t665);
                                        goto gm_lb78;
                                    }
gm_lb79:;
                                }
gm_lb78:;
                            }
                            void * t667 = F.l4;
                            uint32_t t668 = F.l2;
                            uint32_t t669 = gm_l63;
                            gm_f_drop_pred_hmprk48(t667, t668, t669);
                            goto gm_lb71;
                        }
gm_lb72:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 145, 5);
                    }
gm_lb71:;
                }
gm_lb70:;
                uint64_t t670 = gm_l62;
                uint64_t t671 = (uint64_t)((uint64_t)t670 + (uint64_t)((uint64_t)1ULL));
                gm_l62 = t671;
            }
        }
gm_lb68:;
    }
    {
        gm_l68 = ((uint64_t)0ULL);
        {
            for (;;) {
                void * t673 = F.l4;
                void * t674 = GM_LD(void *, (((uint8_t *)t673) + 128));
                uint64_t t675 = GM_LD(uint64_t, ((((uint8_t *)t673) + 128) + 8));
                uint64_t t676 = gm_l68;
                if ((uintptr_t)t676 >= (uintptr_t)(t675)) gm_trap_index((uintptr_t)t676, t675, gm_srckdgk7g9hikg0, 157, 11);
                uint32_t t677 = GM_LD(uint32_t, (((uint8_t *)t674) + (uintptr_t)t676 * 4));
                uint32_t t678 = F.l2;
                uint8_t t679 = (!(t677 == t678));
                if (!t679) {
                    goto gm_lb80;
                }
                {
                    uint64_t t680 = gm_l68;
                    uint64_t r681; bool o682 = __builtin_add_overflow(t680, ((uint64_t)1ULL), &r681);
                    if (o682) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 157, 37);
                    uint64_t t683 = r681;
                    gm_l68 = t683;
                }
gm_lb82:;
            }
        }
gm_lb80:;
        gm_trqfvmjtt4sij t684;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t684, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l69 = t684;
        void * t685 = (void *)((uint8_t *)&F.l69);
        void * t686 = F.l4;
        uint64_t t687 = GM_LD(uint64_t, ((((uint8_t *)t686) + 128) + 8));
        uint64_t t688 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
        uint64_t r689; bool o690 = __builtin_add_overflow(t687, t688, &r689);
        if (o690) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 159, 19);
        uint64_t t691 = r689;
        gm_b0_1 t692 = gm_f_reserve_8hbo1q9_s8bq5vr((void *)NULL, cx, NULL, t685, t691);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t693 = (void *)((uint8_t *)&F.l69);
        void * t694 = F.l4;
        void * t695 = GM_LD(void *, (((uint8_t *)t694) + 128));
        uint64_t t696 = GM_LD(uint64_t, ((((uint8_t *)t694) + 128) + 8));
        uint64_t t697 = gm_l68;
        uint64_t t698 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t699 = (uintptr_t)t697;
        if (t698 > t699 || t699 > (uintptr_t)t696) gm_trap_slice(t698, t699, t696, gm_srckdgk7g9hikg0, 160, 18);
        uint64_t t700 = ((uintptr_t)t697) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t701;
        GM_ST(void *, (uint8_t *)&t701, (void *)(((uint8_t *)t695 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t701 + 8, (uintptr_t)(t700));
        gm_b16_8 t702 = GM_LD(gm_b16_8, ((uint8_t *)&t701));
        gm_b0_1 t703 = gm_f_extend_7hs67uj_s8bq5vr((void *)NULL, cx, NULL, t693, t702);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t704 = (void *)((uint8_t *)&F.l69);
        gm_b16_8 t705 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_b16_8 t706 = GM_LD(gm_b16_8, ((uint8_t *)&t705));
        gm_b0_1 t707 = gm_f_extend_7hs67uj_s8bq5vr((void *)NULL, cx, NULL, t704, t706);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t708 = (void *)((uint8_t *)&F.l69);
        void * t709 = F.l4;
        void * t710 = GM_LD(void *, (((uint8_t *)t709) + 128));
        uint64_t t711 = GM_LD(uint64_t, ((((uint8_t *)t709) + 128) + 8));
        uint64_t t712 = gm_l68;
        uint64_t t713 = (uintptr_t)t712;
        uint64_t t714 = (uintptr_t)t711;
        if (t713 > t714 || t714 > (uintptr_t)t711) gm_trap_slice(t713, t714, t711, gm_srckdgk7g9hikg0, 162, 18);
        uint64_t t715 = ((uintptr_t)t711) - (uintptr_t)t712;
        gm_b16_8 t716;
        GM_ST(void *, (uint8_t *)&t716, (void *)(((uint8_t *)t710 + (uintptr_t)t712 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t716 + 8, (uintptr_t)(t715));
        gm_b16_8 t717 = GM_LD(gm_b16_8, ((uint8_t *)&t716));
        gm_b0_1 t718 = gm_f_extend_7hs67uj_s8bq5vr((void *)NULL, cx, NULL, t708, t717);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t719 = F.l4;
        memmove((((uint8_t *)t719) + 128), ((uint8_t *)&F.l69), 40);
        gm_b16_8 t720 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        F.ret = t720;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_clone_region_867ft3u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2, gm_b16_8 a3) {
    struct gm_fr_clone_region_867ft3u F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* region */
    gm_b16_8 gm_l3; /* moved */
    uint8_t gm_l5; /* again */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* b */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint32_t gm_l14; /* b */
    uint32_t gm_l15; /* n */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint32_t gm_l18; /* v */
    uint32_t gm_l19; /* w */
    gm_closure gm_l21; /* target */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* k */
    uint32_t gm_l25; /* b */
    uint32_t gm_l26; /* n */
    gm_b16_8 gm_l27; /* preds */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* j */
    uint32_t gm_l32; /* p */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* j */
    gm_b16_8 gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint32_t gm_l38; /* w */
    uint32_t gm_l40; /* x */
    uint32_t gm_l41; /* at */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint64_t gm_l44; /* j */
    uint32_t gm_l45; /* x */
    void * gm_l46; /* j */
    uint32_t gm_l47; /* at */
    uint32_t gm_l48; /* <tmp> */
    uint32_t gm_l49; /* <tmp> */
    uint32_t gm_l50; /* t */
    uint32_t gm_l51; /* at */
    uint32_t gm_l52; /* <tmp> */
    uint32_t gm_l53; /* <tmp> */
    uint32_t gm_l54; /* t */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    uint32_t gm_l60; /* entry */
    gm_b16_8 gm_l61; /* <tmp> */
    uint64_t gm_l62; /* <tmp> */
    uint32_t gm_l63; /* p */
    void * gm_l64; /* t */
    uint32_t gm_l65; /* <tmp> */
    uint32_t gm_l66; /* <tmp> */
    uint32_t gm_l67; /* j */
    uint64_t gm_l68; /* at */
    GM_STACK_CHECK(&F, 4824u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    gm_tn68el8d14vku gm_l70;
    gm_tn68el8d14vku gm_l71;
    uint8_t gm_l72;
    uint8_t gm_l73;
    gm_tf5srh4mp4b3i gm_l74;
    uint32_t gm_l75;
    uint32_t gm_l76;
    gm_t9805qtonbsag gm_l77;
    gm_tv02ib90236ti gm_l78;
    gm_t9qkh0rsooc8d gm_l79;
    uint32_t gm_l80;
    uint32_t gm_l81;
    gm_t9805qtonbsag gm_l82;
    gm_t9805qtonbsag gm_l83;
    {
        void * t84 = gm_l0;
        void * t85 = GM_LD(void *, ((uint8_t *)t84));
        F.l4 = t85;
        void * t86 = gm_l0;
        void * t87 = GM_LD(void *, (((uint8_t *)t86) + 8));
        uint64_t t88 = GM_LD(uint64_t, ((((uint8_t *)t86) + 8) + 8));
        uint32_t t89 = F.l2;
        if ((uintptr_t)t89 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t89, t88, gm_srckdgk7g9hikg0, 40, 14);
        uint32_t t90 = GM_LD(uint32_t, (((uint8_t *)t87) + (uintptr_t)t89 * 4));
        uint8_t t91 = (!(t90 == ((uint32_t)0ULL)));
        gm_l5 = t91;
        uint8_t t92 = gm_l5;
        uint8_t t93 = (uint8_t)!t92;
        if (t93) {
            void * t94 = gm_l0;
            void * t95 = gm_l0;
            uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)t95) + 48));
            uint32_t r97; bool o98 = __builtin_add_overflow(t96, ((uint32_t)1ULL), &r97);
            if (o98) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 42, 9);
            uint32_t t99 = r97;
            GM_ST(uint32_t, (((uint8_t *)t94) + 48), t99);
            gm_b16_8 t100 = gm_l1;
            gm_l6 = t100;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t102 = gm_l7;
                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t104 = (t102 < t103);
                    if (!t104) {
                        goto gm_lb1;
                    }
                    {
                        void * t105 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t107 = gm_l7;
                        {
                            {
                                uint32_t t108 = GM_LD(uint32_t, (((uint8_t *)t105) + (uintptr_t)t107 * 4));
                                gm_l8 = t108;
                                void * t109 = gm_l0;
                                void * t110 = GM_LD(void *, (((uint8_t *)t109) + 8));
                                uint64_t t111 = GM_LD(uint64_t, ((((uint8_t *)t109) + 8) + 8));
                                uint32_t t112 = gm_l8;
                                if ((uintptr_t)t112 >= (uintptr_t)(t111)) gm_trap_index((uintptr_t)t112, t111, gm_srckdgk7g9hikg0, 43, 27);
                                void * t113 = gm_l0;
                                uint32_t t114 = GM_LD(uint32_t, (((uint8_t *)t113) + 48));
                                GM_ST(uint32_t, (((uint8_t *)t110) + (uintptr_t)t112 * 4), t114);
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 43, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint64_t t115 = gm_l7;
                    uint64_t t116 = (uint64_t)((uint64_t)t115 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t116;
                }
            }
gm_lb1:;
        }
        gm_ti1pf1a08scv7 t117;
        gm_f_hash_map_8lre197_sso7d0d((void *)&t117, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t117;
        gm_ti1pf1a08scv7 t118;
        gm_f_hash_map_8lre197_sso7d0d((void *)&t118, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t118;
        gm_trqfvmjtt4sij t119;
        gm_f_list_go2qg0b_sso7d0d((void *)&t119, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t119;
        gm_b16_8 t120 = gm_l1;
        gm_l12 = t120;
        gm_l13 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t122 = gm_l13;
                uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint8_t t124 = (t122 < t123);
                if (!t124) {
                    goto gm_lb6;
                }
                {
                    void * t125 = GM_LD(void *, ((uint8_t *)&gm_l12));
                    uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint64_t t127 = gm_l13;
                    {
                        {
                            uint32_t t128 = GM_LD(uint32_t, (((uint8_t *)t125) + (uintptr_t)t127 * 4));
                            gm_l14 = t128;
                            void * t129 = F.l4;
                            uint32_t t130 = gm_f_new_block_9e7d5je_sso7d0d((void *)NULL, cx, NULL, t129);
                            if (gm_unw.kind) {
                                goto gm_ll121;
                            }
                            gm_l15 = t130;
                            void * t131 = gm_l0;
                            void * t132 = (void *)(((uint8_t *)t131) + 8);
                            gm_b0_1 t133 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t132, ((uint32_t)4294967295ULL));
                            if (gm_unw.kind) {
                                goto gm_ll121;
                            }
                            void * t134 = F.l4;
                            void * t135 = GM_LD(void *, (((uint8_t *)t134) + 88));
                            uint64_t t136 = GM_LD(uint64_t, ((((uint8_t *)t134) + 88) + 8));
                            uint32_t t137 = gm_l15;
                            if ((uintptr_t)t137 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t137, t136, gm_srckdgk7g9hikg0, 51, 9);
                            void * t138 = F.l4;
                            void * t139 = GM_LD(void *, (((uint8_t *)t138) + 88));
                            uint64_t t140 = GM_LD(uint64_t, ((((uint8_t *)t138) + 88) + 8));
                            uint32_t t141 = gm_l14;
                            if ((uintptr_t)t141 >= (uintptr_t)(t140)) gm_trap_index((uintptr_t)t141, t140, gm_srckdgk7g9hikg0, 51, 28);
                            uint8_t t142 = GM_LD(uint8_t, ((((uint8_t *)t139) + (uintptr_t)t141 * 88) + 80));
                            GM_ST(uint8_t, ((((uint8_t *)t135) + (uintptr_t)t137 * 88) + 80), t142);
                            void * t143 = F.l4;
                            void * t144 = GM_LD(void *, (((uint8_t *)t143) + 88));
                            uint64_t t145 = GM_LD(uint64_t, ((((uint8_t *)t143) + 88) + 8));
                            uint32_t t146 = gm_l15;
                            if ((uintptr_t)t146 >= (uintptr_t)(t145)) gm_trap_index((uintptr_t)t146, t145, gm_srckdgk7g9hikg0, 52, 9);
                            void * t147 = F.l4;
                            void * t148 = GM_LD(void *, (((uint8_t *)t147) + 88));
                            uint64_t t149 = GM_LD(uint64_t, ((((uint8_t *)t147) + 88) + 8));
                            uint32_t t150 = gm_l14;
                            if ((uintptr_t)t150 >= (uintptr_t)(t149)) gm_trap_index((uintptr_t)t150, t149, gm_srckdgk7g9hikg0, 52, 28);
                            uint8_t t151 = GM_LD(uint8_t, ((((uint8_t *)t148) + (uintptr_t)t150 * 88) + 81));
                            GM_ST(uint8_t, ((((uint8_t *)t144) + (uintptr_t)t146 * 88) + 81), t151);
                            void * t152 = (void *)((uint8_t *)&F.l9);
                            uint32_t t153 = gm_l14;
                            uint32_t t154 = gm_l15;
                            gm_b0_1 t155 = gm_f_put_33kejrs_sso7d0d((void *)NULL, cx, NULL, t152, t153, t154);
                            if (gm_unw.kind) {
                                goto gm_ll121;
                            }
                            void * t156 = (void *)((uint8_t *)&F.l11);
                            uint32_t t157 = gm_l15;
                            gm_b0_1 t158 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t156, t157);
                            if (gm_unw.kind) {
                                goto gm_ll121;
                            }
                            void * t159 = F.l4;
                            void * t160 = GM_LD(void *, (((uint8_t *)t159) + 88));
                            uint64_t t161 = GM_LD(uint64_t, ((((uint8_t *)t159) + 88) + 8));
                            uint32_t t162 = gm_l14;
                            if ((uintptr_t)t162 >= (uintptr_t)(t161)) gm_trap_index((uintptr_t)t162, t161, gm_srckdgk7g9hikg0, 55, 18);
                            gm_b16_8 t163 = GM_LD(gm_b16_8, (((uint8_t *)t160) + (uintptr_t)t162 * 88));
                            gm_l16 = t163;
                            gm_l17 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t165 = gm_l17;
                                    uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint8_t t167 = (t165 < t166);
                                    if (!t167) {
                                        goto gm_lb11;
                                    }
                                    {
                                        void * t168 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                        uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                        uint64_t t170 = gm_l17;
                                        {
                                            {
                                                uint32_t t171 = GM_LD(uint32_t, (((uint8_t *)t168) + (uintptr_t)t170 * 4));
                                                gm_l18 = t171;
                                                void * t172 = F.l4;
                                                void * t173 = F.l4;
                                                void * t174 = GM_LD(void *, (((uint8_t *)t173) + 8));
                                                uint64_t t175 = GM_LD(uint64_t, ((((uint8_t *)t173) + 8) + 8));
                                                uint32_t t176 = gm_l18;
                                                if ((uintptr_t)t176 >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)t176, t175, gm_srckdgk7g9hikg0, 56, 28);
                                                uint32_t t177 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t172, &(*(gm_tv02ib90236ti *)(((uint8_t *)t174) + (uintptr_t)t176 * 40)));
                                                if (gm_unw.kind) {
                                                    goto gm_ll164;
                                                }
                                                gm_l19 = t177;
                                                void * t178 = F.l4;
                                                void * t179 = GM_LD(void *, (((uint8_t *)t178) + 88));
                                                uint64_t t180 = GM_LD(uint64_t, ((((uint8_t *)t178) + 88) + 8));
                                                uint32_t t181 = gm_l15;
                                                if ((uintptr_t)t181 >= (uintptr_t)(t180)) gm_trap_index((uintptr_t)t181, t180, gm_srckdgk7g9hikg0, 57, 13);
                                                void * t182 = (void *)(((uint8_t *)t179) + (uintptr_t)t181 * 88);
                                                uint32_t t183 = gm_l19;
                                                gm_b0_1 t184 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t182, t183);
                                                if (gm_unw.kind) {
                                                    goto gm_ll164;
                                                }
                                                void * t185 = (void *)((uint8_t *)&F.l10);
                                                uint32_t t186 = gm_l18;
                                                uint32_t t187 = gm_l19;
                                                gm_b0_1 t188 = gm_f_put_33kejrs_sso7d0d((void *)NULL, cx, NULL, t185, t186, t187);
                                                if (gm_unw.kind) {
                                                    goto gm_ll164;
                                                }
                                                void * t189 = F.l4;
                                                void * t190 = GM_LD(void *, (((uint8_t *)t189) + 8));
                                                uint64_t t191 = GM_LD(uint64_t, ((((uint8_t *)t189) + 8) + 8));
                                                uint32_t t192 = gm_l18;
                                                if ((uintptr_t)t192 >= (uintptr_t)(t191)) gm_trap_index((uintptr_t)t192, t191, gm_srckdgk7g9hikg0, 59, 27);
                                                void * t193 = (void *)(((uint8_t *)t190) + (uintptr_t)t192 * 40);
                                                uint8_t t194 = gm_f_has_value_179vhtj(t193);
                                                if (t194) {
                                                    uint8_t t195 = gm_l5;
                                                    uint8_t t196 = (uint8_t)!t195;
                                                    if (t196) {
                                                        void * t197 = gm_l0;
                                                        void * t198 = (void *)(((uint8_t *)t197) + 56);
                                                        uint32_t t199 = gm_l18;
                                                        uint32_t t200 = gm_l14;
                                                        uint32_t t201 = gm_l18;
                                                        gm_tl874t2atnlh3 t202;
                                                        GM_ST(uint32_t, ((uint8_t *)&t202 + 0), t199);
                                                        GM_ST(uint32_t, ((uint8_t *)&t202 + 4), t200);
                                                        GM_ST(uint32_t, ((uint8_t *)&t202 + 8), t201);
                                                        gm_b0_1 t203 = gm_f_push_f9bu01m_sso7d0d((void *)NULL, cx, NULL, t198, t202);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll164;
                                                        }
                                                    }
                                                    void * t204 = gm_l0;
                                                    void * t205 = (void *)(((uint8_t *)t204) + 56);
                                                    uint32_t t206 = gm_l18;
                                                    uint32_t t207 = gm_l15;
                                                    uint32_t t208 = gm_l19;
                                                    gm_tl874t2atnlh3 t209;
                                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 0), t206);
                                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 4), t207);
                                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 8), t208);
                                                    gm_b0_1 t210 = gm_f_push_f9bu01m_sso7d0d((void *)NULL, cx, NULL, t205, t209);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll164;
                                                    }
                                                }
                                                goto gm_lb14;
                                            }
gm_lb15:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 55, 9);
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    uint64_t t211 = gm_l17;
                                    uint64_t t212 = (uint64_t)((uint64_t)t211 + (uint64_t)((uint64_t)1ULL));
                                    gm_l17 = t212;
                                }
                            }
                            goto gm_ls213;
gm_ll164:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb11; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb13; }
                            }
                            goto gm_ll121;
gm_ls213:;
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 48, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t214 = gm_l13;
                uint64_t t215 = (uint64_t)((uint64_t)t214 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t215;
            }
        }
        goto gm_ls216;
gm_ll121:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls216:;
gm_lb6:;
    }
    {
        gm_closure t217 = ((gm_closure){(void *)gm_f_value_otblfd7, (void *)&F.h, cx});
        F.l20 = t217;
        gm_closure t218 = ((gm_closure){(void *)gm_f_target_aqeip7p, (void *)&F.h, cx});
        gm_l21 = t218;
        gm_b16_8 t219 = gm_l1;
        gm_l22 = t219;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t221 = gm_l23;
                    uint64_t t222 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint8_t t223 = (t221 < t222);
                    if (!t223) {
                        goto gm_lb16;
                    }
                    {
                        {
                            uint64_t t224 = gm_l23;
                            void * t225 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint64_t t227 = gm_l23;
                            uint32_t t228 = GM_LD(uint32_t, (((uint8_t *)t225) + (uintptr_t)t227 * 4));
                            gm_tn68el8d14vku t229;
                            GM_ST(uint32_t, (uint8_t *)&t229 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t229 + 0), t224);
                            GM_ST(uint32_t, ((uint8_t *)&t229 + 8), t228);
                            gm_l70 = t229;
                            {
                                {
                                    {
                                        {
                                            uint64_t t230 = GM_LD(uint64_t, ((uint8_t *)&gm_l70));
                                            gm_l24 = t230;
                                            uint32_t t231 = GM_LD(uint32_t, (((uint8_t *)&gm_l70) + 8));
                                            gm_l25 = t231;
                                            void * t232 = GM_LD(void *, ((uint8_t *)&F.l11));
                                            uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                            uint64_t t234 = gm_l24;
                                            if ((uintptr_t)t234 >= (uintptr_t)(t233)) gm_trap_index((uintptr_t)t234, t233, gm_srckdgk7g9hikg0, 69, 14);
                                            uint32_t t235 = GM_LD(uint32_t, (((uint8_t *)t232) + (uintptr_t)t234 * 4));
                                            gm_l26 = t235;
                                            void * t236 = F.l4;
                                            void * t237 = GM_LD(void *, (((uint8_t *)t236) + 88));
                                            uint64_t t238 = GM_LD(uint64_t, ((((uint8_t *)t236) + 88) + 8));
                                            uint32_t t239 = gm_l25;
                                            if ((uintptr_t)t239 >= (uintptr_t)(t238)) gm_trap_index((uintptr_t)t239, t238, gm_srckdgk7g9hikg0, 70, 18);
                                            gm_b16_8 t240 = GM_LD(gm_b16_8, ((((uint8_t *)t237) + (uintptr_t)t239 * 88) + 40));
                                            gm_l27 = t240;
                                            gm_trqfvmjtt4sij t241;
                                            gm_f_list_5dhgg4i_sso7d0d((void *)&t241, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll220;
                                            }
                                            F.l28 = t241;
                                            gm_b16_8 t242 = gm_l27;
                                            gm_b16_8 t243 = GM_LD(gm_b16_8, ((uint8_t *)&t242));
                                            gm_l29 = t243;
                                            gm_l30 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t245 = gm_l30;
                                                    uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                    uint8_t t247 = (t245 < t246);
                                                    if (!t247) {
                                                        goto gm_lb21;
                                                    }
                                                    {
                                                        uint64_t t248 = gm_l30;
                                                        void * t249 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                                        uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                        uint64_t t251 = gm_l30;
                                                        uint32_t t252 = GM_LD(uint32_t, (((uint8_t *)t249) + (uintptr_t)t251 * 4));
                                                        gm_tn68el8d14vku t253;
                                                        GM_ST(uint32_t, (uint8_t *)&t253 + 12, 0);
                                                        GM_ST(uint64_t, ((uint8_t *)&t253 + 0), t248);
                                                        GM_ST(uint32_t, ((uint8_t *)&t253 + 8), t252);
                                                        gm_l71 = t253;
                                                        {
                                                            {
                                                                uint64_t t254 = GM_LD(uint64_t, ((uint8_t *)&gm_l71));
                                                                gm_l31 = t254;
                                                                uint32_t t255 = GM_LD(uint32_t, (((uint8_t *)&gm_l71) + 8));
                                                                gm_l32 = t255;
                                                                uint32_t t256 = gm_l25;
                                                                uint32_t t257 = F.l2;
                                                                uint8_t t258 = (!(t256 == t257));
                                                                if (t258) {
                                                                    gm_l72 = ((uint8_t)1);
                                                                } else {
                                                                    gm_b16_8 t259 = gm_l3;
                                                                    uint32_t t260 = gm_l32;
                                                                    gm_tf5srh4mp4b3i t261 = gm_f_index_of_41b084m(t259, t260);
                                                                    gm_l74 = t261;
                                                                    {
                                                                        {
                                                                            uint8_t t262 = (uint8_t)((((uint8_t *)&gm_l74))[8] != 0);
                                                                            if (t262) {
                                                                                goto gm_lb27;
                                                                            }
                                                                            gm_l73 = ((uint8_t)0);
                                                                            goto gm_lb26;
                                                                        }
gm_lb27:;
                                                                        {
                                                                            gm_l73 = ((uint8_t)1);
                                                                            goto gm_lb26;
                                                                        }
gm_lb28:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 74, 33);
                                                                    }
gm_lb26:;
                                                                    uint8_t t263 = gm_l73;
                                                                    gm_l72 = t263;
                                                                }
                                                                uint8_t t264 = gm_l72;
                                                                if (t264) {
                                                                    void * t265 = (void *)((uint8_t *)&F.l28);
                                                                    uint64_t t266 = gm_l31;
                                                                    gm_b0_1 t267 = gm_f_push_ucgmlo2_sso7d0d((void *)NULL, cx, NULL, t265, t266);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll244;
                                                                    }
                                                                }
                                                                goto gm_lb24;
                                                            }
gm_lb25:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 73, 9);
                                                        }
gm_lb24:;
                                                    }
gm_lb23:;
                                                    uint64_t t268 = gm_l30;
                                                    uint64_t t269 = (uint64_t)((uint64_t)t268 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l30 = t269;
                                                }
                                            }
                                            goto gm_ls270;
gm_ll244:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb21; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                                            }
                                            goto gm_ll220;
gm_ls270:;
gm_lb21:;
                                        }
                                        {
                                            gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
                                            gm_l33 = t271;
                                            gm_l34 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t273 = gm_l34;
                                                    uint64_t t274 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                    uint8_t t275 = (t273 < t274);
                                                    if (!t275) {
                                                        goto gm_lb29;
                                                    }
                                                    {
                                                        void * t276 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                        uint64_t t277 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                        uint64_t t278 = gm_l34;
                                                        {
                                                            {
                                                                uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)t276) + (uintptr_t)t278 * 8));
                                                                gm_l35 = t279;
                                                                void * t280 = F.l4;
                                                                void * t281 = GM_LD(void *, (((uint8_t *)t280) + 88));
                                                                uint64_t t282 = GM_LD(uint64_t, ((((uint8_t *)t280) + 88) + 8));
                                                                uint32_t t283 = gm_l26;
                                                                if ((uintptr_t)t283 >= (uintptr_t)(t282)) gm_trap_index((uintptr_t)t283, t282, gm_srckdgk7g9hikg0, 76, 25);
                                                                void * t284 = (void *)((((uint8_t *)t281) + (uintptr_t)t283 * 88) + 40);
                                                                uint32_t t285 = gm_l25;
                                                                uint32_t t286 = F.l2;
                                                                uint8_t t287 = ((t285 == t286));
                                                                if (t287) {
                                                                    void * t288 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                                    uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                                    uint64_t t290 = gm_l35;
                                                                    if ((uintptr_t)t290 >= (uintptr_t)(t289)) gm_trap_index((uintptr_t)t290, t289, gm_srckdgk7g9hikg0, 76, 64);
                                                                    uint32_t t291 = GM_LD(uint32_t, (((uint8_t *)t288) + (uintptr_t)t290 * 4));
                                                                    gm_l75 = t291;
                                                                } else {
                                                                    void * t292 = (void *)((uint8_t *)&F.l9);
                                                                    void * t293 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                                    uint64_t t294 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                                    uint64_t t295 = gm_l35;
                                                                    if ((uintptr_t)t295 >= (uintptr_t)(t294)) gm_trap_index((uintptr_t)t295, t294, gm_srckdgk7g9hikg0, 76, 89);
                                                                    uint32_t t296 = GM_LD(uint32_t, (((uint8_t *)t293) + (uintptr_t)t295 * 4));
                                                                    gm_t9805qtonbsag t297 = gm_f_get_q3uemcr(t292, t296);
                                                                    gm_l77 = t297;
                                                                    uint8_t t298 = (uint8_t)((((uint8_t *)&gm_l77))[4] != 0);
                                                                    if (t298) {
                                                                        uint32_t t299 = GM_LD(uint32_t, ((uint8_t *)&gm_l77));
                                                                        gm_l76 = t299;
                                                                    } else {
                                                                        void * t300 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                                        uint64_t t301 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                                        uint64_t t302 = gm_l35;
                                                                        if ((uintptr_t)t302 >= (uintptr_t)(t301)) gm_trap_index((uintptr_t)t302, t301, gm_srckdgk7g9hikg0, 76, 102);
                                                                        uint32_t t303 = GM_LD(uint32_t, (((uint8_t *)t300) + (uintptr_t)t302 * 4));
                                                                        gm_l76 = t303;
                                                                    }
                                                                    uint32_t t304 = gm_l76;
                                                                    gm_l75 = t304;
                                                                }
                                                                uint32_t t305 = gm_l75;
                                                                gm_b0_1 t306 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t284, t305);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll272;
                                                                }
                                                                goto gm_lb32;
                                                            }
gm_lb33:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 76, 9);
                                                        }
gm_lb32:;
                                                    }
gm_lb31:;
                                                    uint64_t t307 = gm_l34;
                                                    uint64_t t308 = (uint64_t)((uint64_t)t307 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l34 = t308;
                                                }
                                            }
                                            goto gm_ls309;
gm_ll272:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb29; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb31; }
                                            }
                                            goto gm_ll220;
gm_ls309:;
gm_lb29:;
                                            void * t310 = F.l4;
                                            void * t311 = GM_LD(void *, (((uint8_t *)t310) + 88));
                                            uint64_t t312 = GM_LD(uint64_t, ((((uint8_t *)t310) + 88) + 8));
                                            uint32_t t313 = gm_l26;
                                            if ((uintptr_t)t313 >= (uintptr_t)(t312)) gm_trap_index((uintptr_t)t313, t312, gm_srckdgk7g9hikg0, 77, 18);
                                            gm_b16_8 t314 = GM_LD(gm_b16_8, (((uint8_t *)t311) + (uintptr_t)t313 * 88));
                                            gm_l36 = t314;
                                        }
                                        {
                                            gm_l37 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    {
                                                        uint64_t t316 = gm_l37;
                                                        uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                        uint8_t t318 = (t316 < t317);
                                                        if (!t318) {
                                                            goto gm_lb34;
                                                        }
                                                        {
                                                            {
                                                                void * t319 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                                                uint64_t t320 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                                uint64_t t321 = gm_l37;
                                                                {
                                                                    {
                                                                        {
                                                                            {
                                                                                uint32_t t322 = GM_LD(uint32_t, (((uint8_t *)t319) + (uintptr_t)t321 * 4));
                                                                                gm_l38 = t322;
                                                                                void * t323 = F.l4;
                                                                                void * t324 = GM_LD(void *, (((uint8_t *)t323) + 8));
                                                                                uint64_t t325 = GM_LD(uint64_t, ((((uint8_t *)t323) + 8) + 8));
                                                                                uint32_t t326 = gm_l38;
                                                                                if ((uintptr_t)t326 >= (uintptr_t)(t325)) gm_trap_index((uintptr_t)t326, t325, gm_srckdgk7g9hikg0, 78, 18);
                                                                                memmove(((uint8_t *)&F.l39), (((uint8_t *)t324) + (uintptr_t)t326 * 40), 40);
                                                                                gm_t9qkh0rsooc8d t327 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l39));
                                                                                uint8_t t328 = GM_LD(uint8_t, (((uint8_t *)&t327) + 0));
                                                                                uint8_t t329 = (uint8_t)((t328 == ((uint8_t)7ULL)));
                                                                                gm_t9qkh0rsooc8d t330;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t330 + 0), ((uint8_t)7ULL));
                                                                                if (t329) {
                                                                                    uint64_t t331 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 8));
                                                                                    uint8_t t332 = ((t331 == ((uint64_t)1ULL)));
                                                                                    if (t332) {
                                                                                        void * t333 = F.l4;
                                                                                        void * t334 = GM_LD(void *, (((uint8_t *)t333) + 48));
                                                                                        uint64_t t335 = GM_LD(uint64_t, ((((uint8_t *)t333) + 48) + 8));
                                                                                        uint32_t t336 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                        void * t337 = GM_LD(void *, ((uint8_t *)&F.l28));
                                                                                        uint64_t t338 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 8));
                                                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t338)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t338, gm_srckdgk7g9hikg0, 81, 39);
                                                                                        uint64_t t339 = GM_LD(uint64_t, (((uint8_t *)t337) + (uintptr_t)((uint64_t)0ULL) * 8));
                                                                                        if (!((uint64_t)(t339) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 81, 39);
                                                                                        uint32_t t340 = (uint32_t)t339;
                                                                                        uint32_t r341; bool o342 = __builtin_add_overflow(t336, t340, &r341);
                                                                                        if (o342) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 81, 33);
                                                                                        uint32_t t343 = r341;
                                                                                        if ((uintptr_t)t343 >= (uintptr_t)(t335)) gm_trap_index((uintptr_t)t343, t335, gm_srckdgk7g9hikg0, 81, 26);
                                                                                        uint32_t t344 = GM_LD(uint32_t, (((uint8_t *)t334) + (uintptr_t)t343 * 4));
                                                                                        gm_l40 = t344;
                                                                                        void * t345 = F.l4;
                                                                                        void * t346 = GM_LD(void *, (((uint8_t *)t345) + 8));
                                                                                        uint64_t t347 = GM_LD(uint64_t, ((((uint8_t *)t345) + 8) + 8));
                                                                                        uint32_t t348 = gm_l38;
                                                                                        if ((uintptr_t)t348 >= (uintptr_t)(t347)) gm_trap_index((uintptr_t)t348, t347, gm_srckdgk7g9hikg0, 82, 21);
                                                                                        uint32_t t349 = gm_l40;
                                                                                        uint8_t t350 = ((t349 == ((uint32_t)4294967295ULL)));
                                                                                        if (t350) {
                                                                                            gm_t9qkh0rsooc8d t351 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l39) + 1));
                                                                                            uint8_t t352 = gm_f_is_float_mt_r8s24bo(t351);
                                                                                            if (t352) {
                                                                                                gm_t9qkh0rsooc8d t353;
                                                                                                GM_ST(uint8_t, ((uint8_t *)&t353 + 0), ((uint8_t)2ULL));
                                                                                                gm_l79 = t353;
                                                                                            } else {
                                                                                                gm_t9qkh0rsooc8d t354;
                                                                                                GM_ST(uint8_t, ((uint8_t *)&t354 + 0), ((uint8_t)1ULL));
                                                                                                gm_l79 = t354;
                                                                                            }
                                                                                            gm_t9qkh0rsooc8d t355 = gm_l79;
                                                                                            gm_t9qkh0rsooc8d t356 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l39) + 1));
                                                                                            gm_t9qkh0rsooc8d t357 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                                            gm_t9qkh0rsooc8d t358 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                                                            GM_ST(uint8_t, (uint8_t *)&gm_l78 + 5, 0);
                                                                                            GM_ST(uint16_t, (uint8_t *)&gm_l78 + 6, 0);
                                                                                            GM_ST(uint32_t, (uint8_t *)&gm_l78 + 28, 0);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 0), t355);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 1), t356);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 2), t357);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 3), t358);
                                                                                            GM_ST(uint8_t, ((uint8_t *)&gm_l78 + 4), ((uint8_t)1ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 8), ((uint32_t)4294967295ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 12), ((uint32_t)4294967295ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 16), ((uint32_t)4294967295ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 20), ((uint32_t)0ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 24), ((uint32_t)0ULL));
                                                                                            GM_ST(int64_t, ((uint8_t *)&gm_l78 + 32), ((int64_t)0LL));
                                                                                        } else {
                                                                                            gm_t9qkh0rsooc8d t359 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l39) + 1));
                                                                                            gm_t9qkh0rsooc8d t360 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                                            gm_t9qkh0rsooc8d t361 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                                                            uint32_t t362 = gm_l25;
                                                                                            uint32_t t363 = F.l2;
                                                                                            uint8_t t364 = ((t362 == t363));
                                                                                            gm_t9qkh0rsooc8d t365;
                                                                                            GM_ST(uint8_t, ((uint8_t *)&t365 + 0), ((uint8_t)8ULL));
                                                                                            if (t364) {
                                                                                                uint32_t t366 = gm_l40;
                                                                                                gm_l80 = t366;
                                                                                            } else {
                                                                                                gm_closure t367 = F.l20;
                                                                                                uint32_t t368 = gm_l40;
                                                                                                gm_closure t369 = t367;
                                                                                                gm_node *ccx370 = t369.cx;
                                                                                                void * t371 = t369.code;
                                                                                                uint32_t t372;
                                                                                                if (GM_PTR_TAGGED(t371)) {
                                                                                                    t372 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t371))(t368);
                                                                                                } else {
                                                                                                    t372 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t371)(t369.env, ccx370, NULL, t368);
                                                                                                }
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_ll315;
                                                                                                }
                                                                                                gm_l80 = t372;
                                                                                            }
                                                                                            uint32_t t373 = gm_l80;
                                                                                            GM_ST(uint8_t, (uint8_t *)&gm_l78 + 5, 0);
                                                                                            GM_ST(uint16_t, (uint8_t *)&gm_l78 + 6, 0);
                                                                                            GM_ST(uint32_t, (uint8_t *)&gm_l78 + 28, 0);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 0), t365);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 1), t359);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 2), t360);
                                                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l78 + 3), t361);
                                                                                            GM_ST(uint8_t, ((uint8_t *)&gm_l78 + 4), ((uint8_t)1ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 8), t373);
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 12), ((uint32_t)4294967295ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 16), ((uint32_t)4294967295ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 20), ((uint32_t)0ULL));
                                                                                            GM_ST(uint32_t, ((uint8_t *)&gm_l78 + 24), ((uint32_t)0ULL));
                                                                                            GM_ST(int64_t, ((uint8_t *)&gm_l78 + 32), ((int64_t)0LL));
                                                                                        }
                                                                                        memmove((((uint8_t *)t346) + (uintptr_t)t348 * 40), ((uint8_t *)&gm_l78), 40);
                                                                                        goto gm_lb36;
                                                                                    }
                                                                                    void * t374 = F.l4;
                                                                                    uint64_t t375 = GM_LD(uint64_t, ((((uint8_t *)t374) + 48) + 8));
                                                                                    if (!((uint64_t)(t375) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 85, 23);
                                                                                    uint32_t t376 = (uint32_t)t375;
                                                                                    gm_l41 = t376;
                                                                                    gm_b16_8 t377 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
                                                                                    gm_l42 = t377;
                                                                                    gm_l43 = ((uint64_t)0ULL);
                                                                                    {
                                                                                        for (;;) {
                                                                                            uint64_t t379 = gm_l43;
                                                                                            uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                                            uint8_t t381 = (t379 < t380);
                                                                                            if (!t381) {
                                                                                                goto gm_lb39;
                                                                                            }
                                                                                            {
                                                                                                void * t382 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                                                                                uint64_t t383 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                                                uint64_t t384 = gm_l43;
                                                                                                {
                                                                                                    {
                                                                                                        uint64_t t385 = GM_LD(uint64_t, (((uint8_t *)t382) + (uintptr_t)t384 * 8));
                                                                                                        gm_l44 = t385;
                                                                                                        void * t386 = F.l4;
                                                                                                        void * t387 = GM_LD(void *, (((uint8_t *)t386) + 48));
                                                                                                        uint64_t t388 = GM_LD(uint64_t, ((((uint8_t *)t386) + 48) + 8));
                                                                                                        uint32_t t389 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                                        uint64_t t390 = gm_l44;
                                                                                                        if (!((uint64_t)(t390) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 87, 39);
                                                                                                        uint32_t t391 = (uint32_t)t390;
                                                                                                        uint32_t r392; bool o393 = __builtin_add_overflow(t389, t391, &r392);
                                                                                                        if (o393) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 87, 33);
                                                                                                        uint32_t t394 = r392;
                                                                                                        if ((uintptr_t)t394 >= (uintptr_t)(t388)) gm_trap_index((uintptr_t)t394, t388, gm_srckdgk7g9hikg0, 87, 26);
                                                                                                        uint32_t t395 = GM_LD(uint32_t, (((uint8_t *)t387) + (uintptr_t)t394 * 4));
                                                                                                        gm_l45 = t395;
                                                                                                        void * t396 = F.l4;
                                                                                                        void * t397 = (void *)(((uint8_t *)t396) + 48);
                                                                                                        uint32_t t398 = gm_l25;
                                                                                                        uint32_t t399 = F.l2;
                                                                                                        uint8_t t400 = ((t398 == t399));
                                                                                                        if (t400) {
                                                                                                            uint32_t t401 = gm_l45;
                                                                                                            gm_l81 = t401;
                                                                                                        } else {
                                                                                                            gm_closure t402 = F.l20;
                                                                                                            uint32_t t403 = gm_l45;
                                                                                                            gm_closure t404 = t402;
                                                                                                            gm_node *ccx405 = t404.cx;
                                                                                                            void * t406 = t404.code;
                                                                                                            uint32_t t407;
                                                                                                            if (GM_PTR_TAGGED(t406)) {
                                                                                                                t407 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t406))(t403);
                                                                                                            } else {
                                                                                                                t407 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t406)(t404.env, ccx405, NULL, t403);
                                                                                                            }
                                                                                                            if (gm_unw.kind) {
                                                                                                                goto gm_ll378;
                                                                                                            }
                                                                                                            gm_l81 = t407;
                                                                                                        }
                                                                                                        uint32_t t408 = gm_l81;
                                                                                                        gm_b0_1 t409 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t397, t408);
                                                                                                        if (gm_unw.kind) {
                                                                                                            goto gm_ll378;
                                                                                                        }
                                                                                                        goto gm_lb42;
                                                                                                    }
gm_lb43:;
                                                                                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 86, 17);
                                                                                                }
gm_lb42:;
                                                                                            }
gm_lb41:;
                                                                                            uint64_t t410 = gm_l43;
                                                                                            uint64_t t411 = (uint64_t)((uint64_t)t410 + (uint64_t)((uint64_t)1ULL));
                                                                                            gm_l43 = t411;
                                                                                        }
                                                                                    }
                                                                                    goto gm_ls412;
gm_ll378:;
                                                                                    if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                                                                    if (gm_unw.kind == GM_BREAK) {
                                                                                    gm_unw.kind = GM_NONE; goto gm_lb39; }
                                                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                                                    gm_unw.kind = GM_NONE; goto gm_lb41; }
                                                                                    }
                                                                                    goto gm_ll315;
gm_ls412:;
gm_lb39:;
                                                                                    void * t413 = F.l4;
                                                                                    void * t414 = GM_LD(void *, (((uint8_t *)t413) + 8));
                                                                                    uint64_t t415 = GM_LD(uint64_t, ((((uint8_t *)t413) + 8) + 8));
                                                                                    uint32_t t416 = gm_l38;
                                                                                    if ((uintptr_t)t416 >= (uintptr_t)(t415)) gm_trap_index((uintptr_t)t416, t415, gm_srckdgk7g9hikg0, 90, 17);
                                                                                    uint32_t t417 = gm_l41;
                                                                                    GM_ST(uint32_t, ((((uint8_t *)t414) + (uintptr_t)t416 * 40) + 20), t417);
                                                                                    void * t418 = F.l4;
                                                                                    void * t419 = GM_LD(void *, (((uint8_t *)t418) + 8));
                                                                                    uint64_t t420 = GM_LD(uint64_t, ((((uint8_t *)t418) + 8) + 8));
                                                                                    uint32_t t421 = gm_l38;
                                                                                    if ((uintptr_t)t421 >= (uintptr_t)(t420)) gm_trap_index((uintptr_t)t421, t420, gm_srckdgk7g9hikg0, 91, 17);
                                                                                    uint64_t t422 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 8));
                                                                                    if (!((uint64_t)(t422) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 91, 30);
                                                                                    uint32_t t423 = (uint32_t)t422;
                                                                                    GM_ST(uint32_t, ((((uint8_t *)t419) + (uintptr_t)t421 * 40) + 24), t423);
                                                                                    goto gm_lb36;
                                                                                }
                                                                            }
                                                                            {
                                                                                void * t424 = F.l4;
                                                                                void * t425 = GM_LD(void *, (((uint8_t *)t424) + 8));
                                                                                uint64_t t426 = GM_LD(uint64_t, ((((uint8_t *)t424) + 8) + 8));
                                                                                uint32_t t427 = gm_l38;
                                                                                if ((uintptr_t)t427 >= (uintptr_t)(t426)) gm_trap_index((uintptr_t)t427, t426, gm_srckdgk7g9hikg0, 94, 19);
                                                                                void * t428 = (void *)(((uint8_t *)t425) + (uintptr_t)t427 * 40);
                                                                                gm_l46 = t428;
                                                                                void * t429 = gm_l46;
                                                                                gm_closure t430 = F.l20;
                                                                                uint32_t t431 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 8));
                                                                                gm_closure t432 = t430;
                                                                                gm_node *ccx433 = t432.cx;
                                                                                void * t434 = t432.code;
                                                                                uint32_t t435;
                                                                                if (GM_PTR_TAGGED(t434)) {
                                                                                    t435 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t434))(t431);
                                                                                } else {
                                                                                    t435 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t434)(t432.env, ccx433, NULL, t431);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll315;
                                                                                }
                                                                                GM_ST(uint32_t, (((uint8_t *)t429) + 8), t435);
                                                                                void * t436 = gm_l46;
                                                                                gm_closure t437 = F.l20;
                                                                                uint32_t t438 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 12));
                                                                                gm_closure t439 = t437;
                                                                                gm_node *ccx440 = t439.cx;
                                                                                void * t441 = t439.code;
                                                                                uint32_t t442;
                                                                                if (GM_PTR_TAGGED(t441)) {
                                                                                    t442 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t441))(t438);
                                                                                } else {
                                                                                    t442 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t441)(t439.env, ccx440, NULL, t438);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll315;
                                                                                }
                                                                                GM_ST(uint32_t, (((uint8_t *)t436) + 12), t442);
                                                                                gm_t9qkh0rsooc8d t443 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l39));
                                                                                uint8_t t444 = GM_LD(uint8_t, (((uint8_t *)&t443) + 0));
                                                                                uint8_t t445 = (uint8_t)((t444 == ((uint8_t)77ULL)));
                                                                                gm_t9qkh0rsooc8d t446;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t446 + 0), ((uint8_t)77ULL));
                                                                                if (t445) {
                                                                                    void * t447 = F.l4;
                                                                                    uint64_t t448 = GM_LD(uint64_t, ((((uint8_t *)t447) + 48) + 8));
                                                                                    if (!((uint64_t)(t448) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 98, 23);
                                                                                    uint32_t t449 = (uint32_t)t448;
                                                                                    gm_l47 = t449;
                                                                                    uint32_t t450 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                    gm_l49 = t450;
                                                                                    uint32_t t451 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                    uint32_t t452 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 24));
                                                                                    uint32_t r453; bool o454 = __builtin_add_overflow(t451, t452, &r453);
                                                                                    if (o454) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 99, 31);
                                                                                    uint32_t t455 = r453;
                                                                                    gm_l48 = t455;
                                                                                    {
                                                                                        for (;;) {
                                                                                            uint32_t t457 = gm_l49;
                                                                                            uint32_t t458 = gm_l48;
                                                                                            uint8_t t459 = (t457 < t458);
                                                                                            if (!t459) {
                                                                                                goto gm_lb44;
                                                                                            }
                                                                                            {
                                                                                                {
                                                                                                    {
                                                                                                        uint32_t t460 = gm_l49;
                                                                                                        gm_l50 = t460;
                                                                                                        void * t461 = F.l4;
                                                                                                        void * t462 = (void *)(((uint8_t *)t461) + 48);
                                                                                                        gm_closure t463 = gm_l21;
                                                                                                        void * t464 = F.l4;
                                                                                                        void * t465 = GM_LD(void *, (((uint8_t *)t464) + 48));
                                                                                                        uint64_t t466 = GM_LD(uint64_t, ((((uint8_t *)t464) + 48) + 8));
                                                                                                        uint32_t t467 = gm_l50;
                                                                                                        if ((uintptr_t)t467 >= (uintptr_t)(t466)) gm_trap_index((uintptr_t)t467, t466, gm_srckdgk7g9hikg0, 99, 62);
                                                                                                        uint32_t t468 = GM_LD(uint32_t, (((uint8_t *)t465) + (uintptr_t)t467 * 4));
                                                                                                        gm_closure t469 = t463;
                                                                                                        gm_node *ccx470 = t469.cx;
                                                                                                        void * t471 = t469.code;
                                                                                                        uint32_t t472;
                                                                                                        if (GM_PTR_TAGGED(t471)) {
                                                                                                            t472 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t471))(t468);
                                                                                                        } else {
                                                                                                            t472 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t471)(t469.env, ccx470, NULL, t468);
                                                                                                        }
                                                                                                        if (gm_unw.kind) {
                                                                                                            goto gm_ll456;
                                                                                                        }
                                                                                                        gm_b0_1 t473 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t462, t472);
                                                                                                        if (gm_unw.kind) {
                                                                                                            goto gm_ll456;
                                                                                                        }
                                                                                                        goto gm_lb47;
                                                                                                    }
gm_lb48:;
                                                                                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 99, 17);
                                                                                                }
gm_lb47:;
                                                                                            }
gm_lb46:;
                                                                                            uint32_t t474 = gm_l49;
                                                                                            uint32_t t475 = (uint32_t)((uint32_t)t474 + (uint32_t)((uint32_t)1ULL));
                                                                                            gm_l49 = t475;
                                                                                        }
                                                                                    }
                                                                                    goto gm_ls476;
gm_ll456:;
                                                                                    if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                                                                                    if (gm_unw.kind == GM_BREAK) {
                                                                                    gm_unw.kind = GM_NONE; goto gm_lb44; }
                                                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                                                    gm_unw.kind = GM_NONE; goto gm_lb46; }
                                                                                    }
                                                                                    goto gm_ll315;
gm_ls476:;
gm_lb44:;
                                                                                    void * t477 = F.l4;
                                                                                    void * t478 = GM_LD(void *, (((uint8_t *)t477) + 8));
                                                                                    uint64_t t479 = GM_LD(uint64_t, ((((uint8_t *)t477) + 8) + 8));
                                                                                    uint32_t t480 = gm_l38;
                                                                                    if ((uintptr_t)t480 >= (uintptr_t)(t479)) gm_trap_index((uintptr_t)t480, t479, gm_srckdgk7g9hikg0, 100, 22);
                                                                                    void * t481 = (void *)(((uint8_t *)t478) + (uintptr_t)t480 * 40);
                                                                                    gm_l46 = t481;
                                                                                    void * t482 = gm_l46;
                                                                                    uint32_t t483 = gm_l47;
                                                                                    GM_ST(uint32_t, (((uint8_t *)t482) + 20), t483);
                                                                                    void * t484 = gm_l46;
                                                                                    gm_closure t485 = gm_l21;
                                                                                    uint32_t t486 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 16));
                                                                                    gm_closure t487 = t485;
                                                                                    gm_node *ccx488 = t487.cx;
                                                                                    void * t489 = t487.code;
                                                                                    uint32_t t490;
                                                                                    if (GM_PTR_TAGGED(t489)) {
                                                                                        t490 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t489))(t486);
                                                                                    } else {
                                                                                        t490 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t489)(t487.env, ccx488, NULL, t486);
                                                                                    }
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_ll315;
                                                                                    }
                                                                                    GM_ST(uint32_t, (((uint8_t *)t484) + 16), t490);
                                                                                    goto gm_lb36;
                                                                                }
                                                                            }
                                                                            {
                                                                                void * t491 = gm_l46;
                                                                                gm_closure t492 = F.l20;
                                                                                uint32_t t493 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 16));
                                                                                gm_closure t494 = t492;
                                                                                gm_node *ccx495 = t494.cx;
                                                                                void * t496 = t494.code;
                                                                                uint32_t t497;
                                                                                if (GM_PTR_TAGGED(t496)) {
                                                                                    t497 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t496))(t493);
                                                                                } else {
                                                                                    t497 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t496)(t494.env, ccx495, NULL, t493);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll315;
                                                                                }
                                                                                GM_ST(uint32_t, (((uint8_t *)t491) + 16), t497);
                                                                                {
                                                                                    {
                                                                                        uint8_t t498 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                                                                        uint8_t t499 = (uint8_t)(t498 == ((uint8_t)65ULL));
                                                                                        if (!t499) {
                                                                                            goto gm_lb50;
                                                                                        }
                                                                                        void * t500 = F.l4;
                                                                                        uint64_t t501 = GM_LD(uint64_t, ((((uint8_t *)t500) + 48) + 8));
                                                                                        if (!((uint64_t)(t501) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 108, 27);
                                                                                        uint32_t t502 = (uint32_t)t501;
                                                                                        gm_l51 = t502;
                                                                                        uint32_t t503 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                        gm_l53 = t503;
                                                                                        uint32_t t504 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                        uint32_t t505 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 24));
                                                                                        uint32_t r506; bool o507 = __builtin_add_overflow(t504, t505, &r506);
                                                                                        if (o507) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 109, 35);
                                                                                        uint32_t t508 = r506;
                                                                                        gm_l52 = t508;
                                                                                        {
                                                                                            for (;;) {
                                                                                                uint32_t t510 = gm_l53;
                                                                                                uint32_t t511 = gm_l52;
                                                                                                uint8_t t512 = (t510 < t511);
                                                                                                if (!t512) {
                                                                                                    goto gm_lb51;
                                                                                                }
                                                                                                {
                                                                                                    {
                                                                                                        {
                                                                                                            uint32_t t513 = gm_l53;
                                                                                                            gm_l54 = t513;
                                                                                                            void * t514 = F.l4;
                                                                                                            void * t515 = (void *)(((uint8_t *)t514) + 48);
                                                                                                            gm_closure t516 = F.l20;
                                                                                                            void * t517 = F.l4;
                                                                                                            void * t518 = GM_LD(void *, (((uint8_t *)t517) + 48));
                                                                                                            uint64_t t519 = GM_LD(uint64_t, ((((uint8_t *)t517) + 48) + 8));
                                                                                                            uint32_t t520 = gm_l54;
                                                                                                            if ((uintptr_t)t520 >= (uintptr_t)(t519)) gm_trap_index((uintptr_t)t520, t519, gm_srckdgk7g9hikg0, 109, 65);
                                                                                                            uint32_t t521 = GM_LD(uint32_t, (((uint8_t *)t518) + (uintptr_t)t520 * 4));
                                                                                                            gm_closure t522 = t516;
                                                                                                            gm_node *ccx523 = t522.cx;
                                                                                                            void * t524 = t522.code;
                                                                                                            uint32_t t525;
                                                                                                            if (GM_PTR_TAGGED(t524)) {
                                                                                                                t525 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t524))(t521);
                                                                                                            } else {
                                                                                                                t525 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t524)(t522.env, ccx523, NULL, t521);
                                                                                                            }
                                                                                                            if (gm_unw.kind) {
                                                                                                                goto gm_ll509;
                                                                                                            }
                                                                                                            gm_b0_1 t526 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t515, t525);
                                                                                                            if (gm_unw.kind) {
                                                                                                                goto gm_ll509;
                                                                                                            }
                                                                                                            goto gm_lb54;
                                                                                                        }
gm_lb55:;
                                                                                                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 109, 21);
                                                                                                    }
gm_lb54:;
                                                                                                }
gm_lb53:;
                                                                                                uint32_t t527 = gm_l53;
                                                                                                uint32_t t528 = (uint32_t)((uint32_t)t527 + (uint32_t)((uint32_t)1ULL));
                                                                                                gm_l53 = t528;
                                                                                            }
                                                                                        }
                                                                                        goto gm_ls529;
gm_ll509:;
                                                                                        if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                                                                                        if (gm_unw.kind == GM_BREAK) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb51; }
                                                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb53; }
                                                                                        }
                                                                                        goto gm_ll315;
gm_ls529:;
gm_lb51:;
                                                                                        void * t530 = F.l4;
                                                                                        void * t531 = GM_LD(void *, (((uint8_t *)t530) + 8));
                                                                                        uint64_t t532 = GM_LD(uint64_t, ((((uint8_t *)t530) + 8) + 8));
                                                                                        uint32_t t533 = gm_l38;
                                                                                        if ((uintptr_t)t533 >= (uintptr_t)(t532)) gm_trap_index((uintptr_t)t533, t532, gm_srckdgk7g9hikg0, 110, 21);
                                                                                        uint32_t t534 = gm_l51;
                                                                                        GM_ST(uint32_t, ((((uint8_t *)t531) + (uintptr_t)t533 * 40) + 20), t534);
                                                                                        goto gm_lb49;
                                                                                    }
gm_lb50:;
                                                                                    {
                                                                                        uint8_t t535 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                                                                        uint8_t t536 = (uint8_t)(t535 == ((uint8_t)72ULL));
                                                                                        if (!t536) {
                                                                                            goto gm_lb56;
                                                                                        }
                                                                                        void * t537 = gm_l46;
                                                                                        gm_closure t538 = gm_l21;
                                                                                        uint32_t t539 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                        gm_closure t540 = t538;
                                                                                        gm_node *ccx541 = t540.cx;
                                                                                        void * t542 = t540.code;
                                                                                        uint32_t t543;
                                                                                        if (GM_PTR_TAGGED(t542)) {
                                                                                            t543 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t542))(t539);
                                                                                        } else {
                                                                                            t543 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t542)(t540.env, ccx541, NULL, t539);
                                                                                        }
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll315;
                                                                                        }
                                                                                        GM_ST(uint32_t, (((uint8_t *)t537) + 20), t543);
                                                                                        goto gm_lb49;
                                                                                    }
gm_lb56:;
                                                                                    {
                                                                                        {
                                                                                            {
                                                                                                uint8_t t544 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                                                                                uint8_t t545 = (uint8_t)(t544 == ((uint8_t)73ULL));
                                                                                                if (!t545) {
                                                                                                    goto gm_lb59;
                                                                                                }
                                                                                                goto gm_lb58;
                                                                                            }
gm_lb59:;
                                                                                            {
                                                                                                uint8_t t546 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                                                                                uint8_t t547 = (uint8_t)(t546 == ((uint8_t)74ULL));
                                                                                                if (!t547) {
                                                                                                    goto gm_lb60;
                                                                                                }
                                                                                                goto gm_lb58;
                                                                                            }
gm_lb60:;
                                                                                            {
                                                                                                uint8_t t548 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                                                                                uint8_t t549 = (uint8_t)(t548 == ((uint8_t)75ULL));
                                                                                                if (!t549) {
                                                                                                    goto gm_lb61;
                                                                                                }
                                                                                                goto gm_lb58;
                                                                                            }
gm_lb61:;
                                                                                            goto gm_lb57;
                                                                                        }
gm_lb58:;
                                                                                        void * t550 = gm_l46;
                                                                                        gm_closure t551 = gm_l21;
                                                                                        uint32_t t552 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 20));
                                                                                        gm_closure t553 = t551;
                                                                                        gm_node *ccx554 = t553.cx;
                                                                                        void * t555 = t553.code;
                                                                                        uint32_t t556;
                                                                                        if (GM_PTR_TAGGED(t555)) {
                                                                                            t556 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t555))(t552);
                                                                                        } else {
                                                                                            t556 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t555)(t553.env, ccx554, NULL, t552);
                                                                                        }
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll315;
                                                                                        }
                                                                                        GM_ST(uint32_t, (((uint8_t *)t550) + 20), t556);
                                                                                        void * t557 = gm_l46;
                                                                                        gm_closure t558 = gm_l21;
                                                                                        uint32_t t559 = GM_LD(uint32_t, (((uint8_t *)&F.l39) + 24));
                                                                                        gm_closure t560 = t558;
                                                                                        gm_node *ccx561 = t560.cx;
                                                                                        void * t562 = t560.code;
                                                                                        uint32_t t563;
                                                                                        if (GM_PTR_TAGGED(t562)) {
                                                                                            t563 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t562))(t559);
                                                                                        } else {
                                                                                            t563 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t562)(t560.env, ccx561, NULL, t559);
                                                                                        }
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll315;
                                                                                        }
                                                                                        GM_ST(uint32_t, (((uint8_t *)t557) + 24), t563);
                                                                                        goto gm_lb49;
                                                                                    }
gm_lb57:;
                                                                                    {
                                                                                        goto gm_lb49;
                                                                                    }
gm_lb62:;
                                                                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 106, 13);
                                                                                }
gm_lb49:;
                                                                            }
                                                                            {
                                                                                goto gm_lb37;
                                                                            }
                                                                        }
gm_lb38:;
                                                                    }
                                                                    {
                                                                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 77, 9);
                                                                    }
                                                                }
gm_lb37:;
                                                            }
                                                        }
gm_lb36:;
                                                    }
                                                    {
                                                        uint64_t t564 = gm_l37;
                                                        uint64_t t565 = (uint64_t)((uint64_t)t564 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l37 = t565;
                                                    }
                                                }
                                            }
                                            goto gm_ls566;
gm_ll315:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb34; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb36; }
                                            }
                                            goto gm_ll220;
gm_ls566:;
gm_lb34:;
                                        }
                                        {
                                            goto gm_lb19;
                                        }
                                    }
gm_lb20:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 68, 5);
                                }
                            }
gm_lb19:;
                        }
                    }
gm_lb18:;
                }
                {
                    uint64_t t567 = gm_l23;
                    uint64_t t568 = (uint64_t)((uint64_t)t567 + (uint64_t)((uint64_t)1ULL));
                    gm_l23 = t568;
                }
            }
        }
        goto gm_ls569;
gm_ll220:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        }
        goto gm_lad;
gm_ls569:;
gm_lb16:;
    }
    {
        gm_b16_8 t570 = gm_l1;
        gm_l55 = t570;
        gm_l56 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t572 = gm_l56;
                uint64_t t573 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                uint8_t t574 = (t572 < t573);
                if (!t574) {
                    goto gm_lb63;
                }
                {
                    void * t575 = GM_LD(void *, ((uint8_t *)&gm_l55));
                    uint64_t t576 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                    uint64_t t577 = gm_l56;
                    {
                        {
                            uint32_t t578 = GM_LD(uint32_t, (((uint8_t *)t575) + (uintptr_t)t577 * 4));
                            F.l57 = t578;
                            void * t579 = (void *)((uint8_t *)&F.l9);
                            uint32_t t580 = F.l57;
                            gm_t9805qtonbsag t581 = gm_f_get_q3uemcr(t579, t580);
                            gm_l82 = t581;
                            uint8_t t582 = (uint8_t)((((uint8_t *)&gm_l82))[4] != 0);
                            if (!t582) gm_trap("unwrap of null", gm_srckdgk7g9hikg0, 123, 14);
                            uint32_t t583 = GM_LD(uint32_t, ((uint8_t *)&gm_l82));
                            F.l58 = t583;
                            void * t584 = F.l4;
                            uint32_t t585 = F.l58;
                            void * t586 = gm_f_terminator_vfgmu2g(t584, t585);
                            memmove(((uint8_t *)&F.l59), ((uint8_t *)t586), 40);
                            void * t587 = F.l4;
                            void * t588 = (void *)((uint8_t *)&F.l59);
                            gm_closure t589 = ((gm_closure){(void *)gm_f_fn_gtihbom, (void *)&F.h, cx});
                            gm_b0_1 t590 = gm_f_for_each_target_sfeq8sn_sso7d0d((void *)NULL, cx, NULL, t587, t588, t589);
                            if (gm_unw.kind) {
                                goto gm_ll571;
                            }
                            goto gm_lb66;
                        }
gm_lb67:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 122, 5);
                    }
gm_lb66:;
                }
gm_lb65:;
                uint64_t t591 = gm_l56;
                uint64_t t592 = (uint64_t)((uint64_t)t591 + (uint64_t)((uint64_t)1ULL));
                gm_l56 = t592;
            }
        }
        goto gm_ls593;
gm_ll571:;
        if (gm_unw.frame == &F.h && gm_unw.label == 10) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb63; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb65; }
        }
        goto gm_lad;
gm_ls593:;
gm_lb63:;
        void * t594 = (void *)((uint8_t *)&F.l9);
        uint32_t t595 = F.l2;
        gm_t9805qtonbsag t596 = gm_f_get_q3uemcr(t594, t595);
        gm_l83 = t596;
        uint8_t t597 = (uint8_t)((((uint8_t *)&gm_l83))[4] != 0);
        if (!t597) gm_trap("unwrap of null", gm_srckdgk7g9hikg0, 144, 14);
        uint32_t t598 = GM_LD(uint32_t, ((uint8_t *)&gm_l83));
        gm_l60 = t598;
        gm_b16_8 t599 = gm_l3;
        gm_l61 = t599;
        gm_l62 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t601 = gm_l62;
                uint64_t t602 = GM_LD(uint64_t, (((uint8_t *)&gm_l61) + 8));
                uint8_t t603 = (t601 < t602);
                if (!t603) {
                    goto gm_lb68;
                }
                {
                    void * t604 = GM_LD(void *, ((uint8_t *)&gm_l61));
                    uint64_t t605 = GM_LD(uint64_t, (((uint8_t *)&gm_l61) + 8));
                    uint64_t t606 = gm_l62;
                    {
                        {
                            uint32_t t607 = GM_LD(uint32_t, (((uint8_t *)t604) + (uintptr_t)t606 * 4));
                            gm_l63 = t607;
                            void * t608 = F.l4;
                            uint32_t t609 = gm_l63;
                            void * t610 = gm_f_terminator_vfgmu2g(t608, t609);
                            gm_l64 = t610;
                            void * t611 = gm_l64;
                            gm_t9qkh0rsooc8d t612 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t611));
                            uint8_t t613 = GM_LD(uint8_t, (((uint8_t *)&t612) + 0));
                            uint8_t t614 = (uint8_t)((t613 == ((uint8_t)77ULL)));
                            gm_t9qkh0rsooc8d t615;
                            GM_ST(uint8_t, ((uint8_t *)&t615 + 0), ((uint8_t)77ULL));
                            if (t614) {
                                void * t616 = gm_l64;
                                uint32_t t617 = GM_LD(uint32_t, (((uint8_t *)t616) + 20));
                                gm_l66 = t617;
                                void * t618 = gm_l64;
                                uint32_t t619 = GM_LD(uint32_t, (((uint8_t *)t618) + 20));
                                void * t620 = gm_l64;
                                uint32_t t621 = GM_LD(uint32_t, (((uint8_t *)t620) + 24));
                                uint32_t r622; bool o623 = __builtin_add_overflow(t619, t621, &r622);
                                if (o623) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 148, 27);
                                uint32_t t624 = r622;
                                gm_l65 = t624;
                                {
                                    for (;;) {
                                        uint32_t t626 = gm_l66;
                                        uint32_t t627 = gm_l65;
                                        uint8_t t628 = (t626 < t627);
                                        if (!t628) {
                                            goto gm_lb73;
                                        }
                                        {
                                            {
                                                {
                                                    uint32_t t629 = gm_l66;
                                                    gm_l67 = t629;
                                                    void * t630 = F.l4;
                                                    void * t631 = GM_LD(void *, (((uint8_t *)t630) + 48));
                                                    uint64_t t632 = GM_LD(uint64_t, ((((uint8_t *)t630) + 48) + 8));
                                                    uint32_t t633 = gm_l67;
                                                    if ((uintptr_t)t633 >= (uintptr_t)(t632)) gm_trap_index((uintptr_t)t633, t632, gm_srckdgk7g9hikg0, 148, 42);
                                                    uint32_t t634 = GM_LD(uint32_t, (((uint8_t *)t631) + (uintptr_t)t633 * 4));
                                                    uint32_t t635 = F.l2;
                                                    uint8_t t636 = ((t634 == t635));
                                                    if (t636) {
                                                        void * t637 = F.l4;
                                                        void * t638 = GM_LD(void *, (((uint8_t *)t637) + 48));
                                                        uint64_t t639 = GM_LD(uint64_t, ((((uint8_t *)t637) + 48) + 8));
                                                        uint32_t t640 = gm_l67;
                                                        if ((uintptr_t)t640 >= (uintptr_t)(t639)) gm_trap_index((uintptr_t)t640, t639, gm_srckdgk7g9hikg0, 148, 62);
                                                        uint32_t t641 = gm_l60;
                                                        GM_ST(uint32_t, (((uint8_t *)t638) + (uintptr_t)t640 * 4), t641);
                                                    }
                                                    goto gm_lb76;
                                                }
gm_lb77:;
                                                gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 148, 13);
                                            }
gm_lb76:;
                                        }
gm_lb75:;
                                        uint32_t t642 = gm_l66;
                                        uint32_t t643 = (uint32_t)((uint32_t)t642 + (uint32_t)((uint32_t)1ULL));
                                        gm_l66 = t643;
                                    }
                                }
gm_lb73:;
                                void * t644 = gm_l64;
                                uint32_t t645 = GM_LD(uint32_t, (((uint8_t *)t644) + 16));
                                uint32_t t646 = F.l2;
                                uint8_t t647 = ((t645 == t646));
                                if (t647) {
                                    void * t648 = gm_l64;
                                    uint32_t t649 = gm_l60;
                                    GM_ST(uint32_t, (((uint8_t *)t648) + 16), t649);
                                }
                            } else {
                                void * t650 = gm_l64;
                                uint32_t t651 = GM_LD(uint32_t, (((uint8_t *)t650) + 20));
                                uint32_t t652 = F.l2;
                                uint8_t t653 = ((t651 == t652));
                                if (t653) {
                                    void * t654 = gm_l64;
                                    uint32_t t655 = gm_l60;
                                    GM_ST(uint32_t, (((uint8_t *)t654) + 20), t655);
                                }
                                {
                                    {
                                        void * t656 = gm_l64;
                                        gm_t9qkh0rsooc8d t657 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t656));
                                        uint8_t t658 = GM_LD(uint8_t, (((uint8_t *)&t657) + 0));
                                        uint8_t t659 = (uint8_t)(!(t658 == ((uint8_t)72ULL)));
                                        if (!t659) {
                                            goto gm_lb79;
                                        }
                                        void * t660 = gm_l64;
                                        uint32_t t661 = GM_LD(uint32_t, (((uint8_t *)t660) + 24));
                                        uint32_t t662 = F.l2;
                                        uint8_t t663 = ((t661 == t662));
                                        if (!t663) {
                                            goto gm_lb79;
                                        }
                                        void * t664 = gm_l64;
                                        uint32_t t665 = gm_l60;
                                        gm_t9qkh0rsooc8d t666;
                                        GM_ST(uint8_t, ((uint8_t *)&t666 + 0), ((uint8_t)72ULL));
                                        GM_ST(uint32_t, (((uint8_t *)t664) + 24), t665);
                                        goto gm_lb78;
                                    }
gm_lb79:;
                                }
gm_lb78:;
                            }
                            void * t667 = F.l4;
                            uint32_t t668 = F.l2;
                            uint32_t t669 = gm_l63;
                            gm_f_drop_pred_hmprk48(t667, t668, t669);
                            goto gm_lb71;
                        }
gm_lb72:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 145, 5);
                    }
gm_lb71:;
                }
gm_lb70:;
                uint64_t t670 = gm_l62;
                uint64_t t671 = (uint64_t)((uint64_t)t670 + (uint64_t)((uint64_t)1ULL));
                gm_l62 = t671;
            }
        }
gm_lb68:;
    }
    {
        gm_l68 = ((uint64_t)0ULL);
        {
            for (;;) {
                void * t673 = F.l4;
                void * t674 = GM_LD(void *, (((uint8_t *)t673) + 128));
                uint64_t t675 = GM_LD(uint64_t, ((((uint8_t *)t673) + 128) + 8));
                uint64_t t676 = gm_l68;
                if ((uintptr_t)t676 >= (uintptr_t)(t675)) gm_trap_index((uintptr_t)t676, t675, gm_srckdgk7g9hikg0, 157, 11);
                uint32_t t677 = GM_LD(uint32_t, (((uint8_t *)t674) + (uintptr_t)t676 * 4));
                uint32_t t678 = F.l2;
                uint8_t t679 = (!(t677 == t678));
                if (!t679) {
                    goto gm_lb80;
                }
                {
                    uint64_t t680 = gm_l68;
                    uint64_t r681; bool o682 = __builtin_add_overflow(t680, ((uint64_t)1ULL), &r681);
                    if (o682) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 157, 37);
                    uint64_t t683 = r681;
                    gm_l68 = t683;
                }
gm_lb82:;
            }
        }
gm_lb80:;
        gm_trqfvmjtt4sij t684;
        gm_f_list_go2qg0b_sso7d0d((void *)&t684, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l69 = t684;
        void * t685 = (void *)((uint8_t *)&F.l69);
        void * t686 = F.l4;
        uint64_t t687 = GM_LD(uint64_t, ((((uint8_t *)t686) + 128) + 8));
        uint64_t t688 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
        uint64_t r689; bool o690 = __builtin_add_overflow(t687, t688, &r689);
        if (o690) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 159, 19);
        uint64_t t691 = r689;
        gm_b0_1 t692 = gm_f_reserve_8hbo1q9_sso7d0d((void *)NULL, cx, NULL, t685, t691);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t693 = (void *)((uint8_t *)&F.l69);
        void * t694 = F.l4;
        void * t695 = GM_LD(void *, (((uint8_t *)t694) + 128));
        uint64_t t696 = GM_LD(uint64_t, ((((uint8_t *)t694) + 128) + 8));
        uint64_t t697 = gm_l68;
        uint64_t t698 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t699 = (uintptr_t)t697;
        if (t698 > t699 || t699 > (uintptr_t)t696) gm_trap_slice(t698, t699, t696, gm_srckdgk7g9hikg0, 160, 18);
        uint64_t t700 = ((uintptr_t)t697) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t701;
        GM_ST(void *, (uint8_t *)&t701, (void *)(((uint8_t *)t695 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t701 + 8, (uintptr_t)(t700));
        gm_b16_8 t702 = GM_LD(gm_b16_8, ((uint8_t *)&t701));
        gm_b0_1 t703 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t693, t702);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t704 = (void *)((uint8_t *)&F.l69);
        gm_b16_8 t705 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_b16_8 t706 = GM_LD(gm_b16_8, ((uint8_t *)&t705));
        gm_b0_1 t707 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t704, t706);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t708 = (void *)((uint8_t *)&F.l69);
        void * t709 = F.l4;
        void * t710 = GM_LD(void *, (((uint8_t *)t709) + 128));
        uint64_t t711 = GM_LD(uint64_t, ((((uint8_t *)t709) + 128) + 8));
        uint64_t t712 = gm_l68;
        uint64_t t713 = (uintptr_t)t712;
        uint64_t t714 = (uintptr_t)t711;
        if (t713 > t714 || t714 > (uintptr_t)t711) gm_trap_slice(t713, t714, t711, gm_srckdgk7g9hikg0, 162, 18);
        uint64_t t715 = ((uintptr_t)t711) - (uintptr_t)t712;
        gm_b16_8 t716;
        GM_ST(void *, (uint8_t *)&t716, (void *)(((uint8_t *)t710 + (uintptr_t)t712 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t716 + 8, (uintptr_t)(t715));
        gm_b16_8 t717 = GM_LD(gm_b16_8, ((uint8_t *)&t716));
        gm_b0_1 t718 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t708, t717);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t719 = F.l4;
        memmove((((uint8_t *)t719) + 128), ((uint8_t *)&F.l69), 40);
        gm_b16_8 t720 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        F.ret = t720;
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
__attribute__((aligned(4))) void gm_f_drop_pred_hmprk48(void * a0, uint32_t a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_drop_pred_hmprk48 F;
    void * gm_l0; /* f */
    uint32_t gm_l1; /* b */
    uint32_t gm_l2; /* p */
    void * gm_l3; /* ps */
    uint64_t gm_l4; /* k */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* v */
    void * gm_l8; /* i */
    uint32_t gm_l9; /* <tmp> */
    uint32_t gm_l10; /* <tmp> */
    uint32_t gm_l11; /* j */
    GM_STACK_CHECK_SHALLOW(&F, 540u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 88));
    uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 88) + 8));
    uint32_t t18 = gm_l1;
    if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srckdgk7g9hikg0, 169, 12);
    void * t19 = (void *)((((uint8_t *)t16) + (uintptr_t)t18 * 88) + 40);
    gm_l3 = t19;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l4;
            void * t21 = gm_l3;
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 8));
            uint8_t t23 = (t20 < t22);
            if (!t23) {
                goto gm_lb1;
            }
            {
                void * t24 = gm_l3;
                void * t25 = GM_LD(void *, ((uint8_t *)t24));
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t24) + 8));
                uint64_t t27 = gm_l4;
                if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_srckdgk7g9hikg0, 172, 12);
                uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)t25) + (uintptr_t)t27 * 4));
                uint32_t t29 = gm_l2;
                uint8_t t30 = (!(t28 == t29));
                if (t30) {
                    uint64_t t31 = gm_l4;
                    uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
                    if (o33) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 173, 13);
                    uint64_t t34 = r32;
                    gm_l4 = t34;
                    goto gm_lb3;
                }
                void * t35 = gm_l3;
                uint64_t t36 = gm_l4;
                uint32_t t37 = gm_f_remove_10muhi8(t35, t36);
                void * t38 = gm_l0;
                void * t39 = GM_LD(void *, (((uint8_t *)t38) + 88));
                uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t38) + 88) + 8));
                uint32_t t41 = gm_l1;
                if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srckdgk7g9hikg0, 177, 18);
                gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t39) + (uintptr_t)t41 * 88));
                gm_l5 = t42;
                gm_l6 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t43 = gm_l6;
                        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint8_t t45 = (t43 < t44);
                        if (!t45) {
                            goto gm_lb4;
                        }
                        {
                            void * t46 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint64_t t48 = gm_l6;
                            {
                                {
                                    uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)t46) + (uintptr_t)t48 * 4));
                                    gm_l7 = t49;
                                    void * t50 = gm_l0;
                                    void * t51 = GM_LD(void *, (((uint8_t *)t50) + 8));
                                    uint64_t t52 = GM_LD(uint64_t, ((((uint8_t *)t50) + 8) + 8));
                                    uint32_t t53 = gm_l7;
                                    if ((uintptr_t)t53 >= (uintptr_t)(t52)) gm_trap_index((uintptr_t)t53, t52, gm_srckdgk7g9hikg0, 178, 19);
                                    void * t54 = (void *)(((uint8_t *)t51) + (uintptr_t)t53 * 40);
                                    gm_l8 = t54;
                                    void * t55 = gm_l8;
                                    gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t55));
                                    uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&t56) + 0));
                                    uint8_t t58 = (uint8_t)(!(t57 == ((uint8_t)7ULL)));
                                    gm_t9qkh0rsooc8d t59;
                                    GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)7ULL));
                                    if (t58) {
                                        goto gm_lb4;
                                    }
                                    void * t60 = gm_l8;
                                    uint32_t t61 = GM_LD(uint32_t, (((uint8_t *)t60) + 20));
                                    uint64_t t62 = gm_l4;
                                    if (!((uint64_t)(t62) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 180, 28);
                                    uint32_t t63 = (uint32_t)t62;
                                    uint32_t r64; bool o65 = __builtin_add_overflow(t61, t63, &r64);
                                    if (o65) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 180, 22);
                                    uint32_t t66 = r64;
                                    gm_l10 = t66;
                                    void * t67 = gm_l8;
                                    uint32_t t68 = GM_LD(uint32_t, (((uint8_t *)t67) + 20));
                                    void * t69 = gm_l8;
                                    uint32_t t70 = GM_LD(uint32_t, (((uint8_t *)t69) + 24));
                                    uint32_t r71; bool o72 = __builtin_add_overflow(t68, t70, &r71);
                                    if (o72) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 180, 39);
                                    uint32_t t73 = r71;
                                    uint32_t x76 = t73;
                                    uint32_t r74 = (uint32_t)(x76 - ((uint32_t)1ULL)); bool o75 = r74 > x76;
                                    if (o75) gm_trap("integer overflow in `-`", gm_srckdgk7g9hikg0, 180, 39);
                                    uint32_t t77 = r74;
                                    gm_l9 = t77;
                                    {
                                        for (;;) {
                                            uint32_t t78 = gm_l10;
                                            uint32_t t79 = gm_l9;
                                            uint8_t t80 = (t78 < t79);
                                            if (!t80) {
                                                goto gm_lb9;
                                            }
                                            {
                                                {
                                                    {
                                                        uint32_t t81 = gm_l10;
                                                        gm_l11 = t81;
                                                        void * t82 = gm_l0;
                                                        void * t83 = GM_LD(void *, (((uint8_t *)t82) + 48));
                                                        uint64_t t84 = GM_LD(uint64_t, ((((uint8_t *)t82) + 48) + 8));
                                                        uint32_t t85 = gm_l11;
                                                        if ((uintptr_t)t85 >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)t85, t84, gm_srckdgk7g9hikg0, 180, 55);
                                                        void * t86 = gm_l0;
                                                        void * t87 = GM_LD(void *, (((uint8_t *)t86) + 48));
                                                        uint64_t t88 = GM_LD(uint64_t, ((((uint8_t *)t86) + 48) + 8));
                                                        uint32_t t89 = gm_l11;
                                                        uint32_t r90; bool o91 = __builtin_add_overflow(t89, ((uint32_t)1ULL), &r90);
                                                        if (o91) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 180, 74);
                                                        uint32_t t92 = r90;
                                                        if ((uintptr_t)t92 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t92, t88, gm_srckdgk7g9hikg0, 180, 67);
                                                        uint32_t t93 = GM_LD(uint32_t, (((uint8_t *)t87) + (uintptr_t)t92 * 4));
                                                        GM_ST(uint32_t, (((uint8_t *)t83) + (uintptr_t)t85 * 4), t93);
                                                        goto gm_lb12;
                                                    }
gm_lb13:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 180, 13);
                                                }
gm_lb12:;
                                            }
gm_lb11:;
                                            uint32_t t94 = gm_l10;
                                            uint32_t t95 = (uint32_t)((uint32_t)t94 + (uint32_t)((uint32_t)1ULL));
                                            gm_l10 = t95;
                                        }
                                    }
gm_lb9:;
                                    void * t96 = gm_l8;
                                    void * t97 = gm_l8;
                                    uint32_t t98 = GM_LD(uint32_t, (((uint8_t *)t97) + 24));
                                    uint32_t x101 = t98;
                                    uint32_t r99 = (uint32_t)(x101 - ((uint32_t)1ULL)); bool o100 = r99 > x101;
                                    if (o100) gm_trap("integer overflow in `-`", gm_srckdgk7g9hikg0, 181, 13);
                                    uint32_t t102 = r99;
                                    GM_ST(uint32_t, (((uint8_t *)t96) + 24), t102);
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 177, 9);
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint64_t t103 = gm_l6;
                        uint64_t t104 = (uint64_t)((uint64_t)t103 + (uint64_t)((uint64_t)1ULL));
                        gm_l6 = t104;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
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
extern __attribute__((aligned(4))) uint8_t gm_f_fn_31aq2j6(void * a0, void * a1);
extern __attribute__((aligned(4))) uint8_t gm_f_fn_g9qd1in(void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_gtihbom(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_gtihbom F;
    uint32_t gm_l0; /* s */
    uint64_t gm_l1; /* from */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* j */
    uint32_t gm_l5; /* p */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* v */
    uint32_t gm_l10; /* at */
    uint32_t gm_l11; /* <tmp> */
    uint32_t gm_l12; /* <tmp> */
    uint32_t gm_l13; /* j */
    GM_STACK_CHECK(&F, 805u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l14;
    gm_t9805qtonbsag gm_l15;
    gm_tn68el8d14vku gm_l16;
    {
        {
            uint32_t t22 = gm_l0;
            uint32_t t23 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l2));
            uint8_t t24 = (!(t22 == t23));
            if (!t24) {
                goto gm_lb2;
            }
            void * t25 = (void *)((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l9);
            uint32_t t26 = gm_l0;
            gm_t9805qtonbsag t27 = gm_f_get_q3uemcr(t25, t26);
            gm_l15 = t27;
            {
                {
                    uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l15))[4] != 0);
                    if (t28) {
                        goto gm_lb4;
                    }
                    gm_l14 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l14 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 126, 34);
            }
gm_lb3:;
            uint8_t t29 = gm_l14;
            if (!t29) {
                goto gm_lb2;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_l1 = ((uint64_t)18446744073709551615ULL);
    void * t30 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l4));
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 88));
    uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 88) + 8));
    uint32_t t33 = gm_l0;
    if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srckdgk7g9hikg0, 129, 35);
    gm_b16_8 t34 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + (uintptr_t)t33 * 88) + 40));
    gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
    gm_l2 = t35;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t36 = gm_l3;
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb6;
            }
            {
                uint64_t t39 = gm_l3;
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t42 = gm_l3;
                uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)t40) + (uintptr_t)t42 * 4));
                gm_tn68el8d14vku t44;
                GM_ST(uint32_t, (uint8_t *)&t44 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t44 + 0), t39);
                GM_ST(uint32_t, ((uint8_t *)&t44 + 8), t43);
                gm_l16 = t44;
                {
                    {
                        uint64_t t45 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                        gm_l4 = t45;
                        uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 8));
                        gm_l5 = t46;
                        uint32_t t47 = gm_l5;
                        uint32_t t48 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l57));
                        uint8_t t49 = ((t47 == t48));
                        if (t49) {
                            uint64_t t50 = gm_l4;
                            gm_l1 = t50;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 129, 13);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t51 = gm_l3;
            uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t52;
        }
    }
gm_lb6:;
    uint64_t t53 = gm_l1;
    uint8_t t54 = (!(t53 == ((uint64_t)18446744073709551615ULL)));
    gm_f_insist_vokri9m(t54);
    void * t55 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l4));
    void * t56 = GM_LD(void *, (((uint8_t *)t55) + 88));
    uint64_t t57 = GM_LD(uint64_t, ((((uint8_t *)t55) + 88) + 8));
    uint32_t t58 = gm_l0;
    if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srckdgk7g9hikg0, 131, 13);
    void * t59 = (void *)((((uint8_t *)t56) + (uintptr_t)t58 * 88) + 40);
    uint32_t t60 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l58));
    gm_b0_1 t61 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t59, t60);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t62 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l4));
    void * t63 = GM_LD(void *, (((uint8_t *)t62) + 88));
    uint64_t t64 = GM_LD(uint64_t, ((((uint8_t *)t62) + 88) + 8));
    uint32_t t65 = gm_l0;
    if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_srckdgk7g9hikg0, 132, 22);
    gm_b16_8 t66 = GM_LD(gm_b16_8, (((uint8_t *)t63) + (uintptr_t)t65 * 88));
    gm_l6 = t66;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t67 = gm_l7;
            uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t69 = (t67 < t68);
            if (!t69) {
                goto gm_lb11;
            }
            {
                void * t70 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t72 = gm_l7;
                {
                    {
                        uint32_t t73 = GM_LD(uint32_t, (((uint8_t *)t70) + (uintptr_t)t72 * 4));
                        gm_l8 = t73;
                        void * t74 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l4));
                        void * t75 = GM_LD(void *, (((uint8_t *)t74) + 8));
                        uint64_t t76 = GM_LD(uint64_t, ((((uint8_t *)t74) + 8) + 8));
                        uint32_t t77 = gm_l8;
                        if ((uintptr_t)t77 >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)t77, t76, gm_srckdgk7g9hikg0, 133, 22);
                        memmove(((uint8_t *)&F.l9), (((uint8_t *)t75) + (uintptr_t)t77 * 40), 40);
                        gm_t9qkh0rsooc8d t78 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l9));
                        uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&t78) + 0));
                        uint8_t t80 = (uint8_t)(!(t79 == ((uint8_t)7ULL)));
                        gm_t9qkh0rsooc8d t81;
                        GM_ST(uint8_t, ((uint8_t *)&t81 + 0), ((uint8_t)7ULL));
                        if (t80) {
                            goto gm_lb11;
                        }
                        void * t82 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l4));
                        uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)t82) + 48) + 8));
                        if (!((uint64_t)(t83) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 135, 23);
                        uint32_t t84 = (uint32_t)t83;
                        gm_l10 = t84;
                        uint32_t t85 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 20));
                        gm_l12 = t85;
                        uint32_t t86 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 20));
                        uint32_t t87 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 24));
                        uint32_t r88; bool o89 = __builtin_add_overflow(t86, t87, &r88);
                        if (o89) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 136, 31);
                        uint32_t t90 = r88;
                        gm_l11 = t90;
                        {
                            for (;;) {
                                uint32_t t91 = gm_l12;
                                uint32_t t92 = gm_l11;
                                uint8_t t93 = (t91 < t92);
                                if (!t93) {
                                    goto gm_lb16;
                                }
                                {
                                    {
                                        {
                                            uint32_t t94 = gm_l12;
                                            gm_l13 = t94;
                                            void * t95 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l4));
                                            void * t96 = (void *)(((uint8_t *)t95) + 48);
                                            void * t97 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l4));
                                            void * t98 = GM_LD(void *, (((uint8_t *)t97) + 48));
                                            uint64_t t99 = GM_LD(uint64_t, ((((uint8_t *)t97) + 48) + 8));
                                            uint32_t t100 = gm_l13;
                                            if ((uintptr_t)t100 >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)t100, t99, gm_srckdgk7g9hikg0, 136, 55);
                                            uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)t98) + (uintptr_t)t100 * 4));
                                            gm_b0_1 t102 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t96, t101);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb19;
                                        }
gm_lb20:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 136, 17);
                                    }
gm_lb19:;
                                }
gm_lb18:;
                                uint32_t t103 = gm_l12;
                                uint32_t t104 = (uint32_t)((uint32_t)t103 + (uint32_t)((uint32_t)1ULL));
                                gm_l12 = t104;
                            }
                        }
gm_lb16:;
                        void * t105 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l4));
                        void * t106 = (void *)(((uint8_t *)t105) + 48);
                        gm_closure t107 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l20));
                        void * t108 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l4));
                        void * t109 = GM_LD(void *, (((uint8_t *)t108) + 48));
                        uint64_t t110 = GM_LD(uint64_t, ((((uint8_t *)t108) + 48) + 8));
                        uint32_t t111 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 20));
                        uint64_t t112 = gm_l1;
                        if (!((uint64_t)(t112) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 137, 48);
                        uint32_t t113 = (uint32_t)t112;
                        uint32_t r114; bool o115 = __builtin_add_overflow(t111, t113, &r114);
                        if (o115) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 137, 42);
                        uint32_t t116 = r114;
                        if ((uintptr_t)t116 >= (uintptr_t)(t110)) gm_trap_index((uintptr_t)t116, t110, gm_srckdgk7g9hikg0, 137, 35);
                        uint32_t t117 = GM_LD(uint32_t, (((uint8_t *)t109) + (uintptr_t)t116 * 4));
                        gm_closure t118 = t107;
                        gm_node *ccx119 = t118.cx;
                        void * t120 = t118.code;
                        uint32_t t121;
                        if (GM_PTR_TAGGED(t120)) {
                            t121 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t120))(t117);
                        } else {
                            t121 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t120)(t118.env, ccx119, NULL, t117);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t122 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t106, t121);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t123 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l4));
                        void * t124 = GM_LD(void *, (((uint8_t *)t123) + 8));
                        uint64_t t125 = GM_LD(uint64_t, ((((uint8_t *)t123) + 8) + 8));
                        uint32_t t126 = gm_l8;
                        if ((uintptr_t)t126 >= (uintptr_t)(t125)) gm_trap_index((uintptr_t)t126, t125, gm_srckdgk7g9hikg0, 138, 17);
                        uint32_t t127 = gm_l10;
                        GM_ST(uint32_t, ((((uint8_t *)t124) + (uintptr_t)t126 * 40) + 20), t127);
                        void * t128 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_clone_region_867ft3u *)((&F.h)->up))->l4));
                        void * t129 = GM_LD(void *, (((uint8_t *)t128) + 8));
                        uint64_t t130 = GM_LD(uint64_t, ((((uint8_t *)t128) + 8) + 8));
                        uint32_t t131 = gm_l8;
                        if ((uintptr_t)t131 >= (uintptr_t)(t130)) gm_trap_index((uintptr_t)t131, t130, gm_srckdgk7g9hikg0, 139, 17);
                        uint32_t t132 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 24));
                        uint32_t r133; bool o134 = __builtin_add_overflow(t132, ((uint32_t)1ULL), &r133);
                        if (o134) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 139, 30);
                        uint32_t t135 = r133;
                        GM_ST(uint32_t, ((((uint8_t *)t129) + (uintptr_t)t131 * 40) + 24), t135);
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 132, 13);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t136 = gm_l7;
            uint64_t t137 = (uint64_t)((uint64_t)t136 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t137;
        }
    }
gm_lb11:;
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_su0pj4s(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_touched_0lrfoic(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_touched_0lrfoic F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* region */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 164u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t7 = gm_l1;
    gm_l2 = t7;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t8 = gm_l3;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t13 = gm_l3;
                {
                    {
                        uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)t11) + (uintptr_t)t13 * 4));
                        gm_l4 = t14;
                        void * t15 = gm_l0;
                        void * t16 = GM_LD(void *, (((uint8_t *)t15) + 8));
                        uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 8) + 8));
                        uint32_t t18 = gm_l4;
                        if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srckdgk7g9hikg0, 31, 26);
                        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
                        uint8_t t20 = (!(t19 == ((uint32_t)0ULL)));
                        if (t20) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 31, 5);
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
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_join_copies_h5qldds(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_join_copies_h5qldds F;
    void * gm_l1; /* f */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    gm_tl874t2atnlh3 gm_l8; /* d */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    void * gm_l16; /* i */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* k */
    uint32_t gm_l21; /* p */
    uint32_t gm_l22; /* x */
    uint64_t gm_l23; /* m */
    uint32_t gm_l25; /* last */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_thpdbp3q7rdrc gm_l28; /* r */
    uint64_t gm_l29; /* k */
    uint32_t gm_l30; /* x */
    void * gm_l31; /* i */
    uint32_t gm_l32; /* <tmp> */
    uint32_t gm_l33; /* <tmp> */
    uint32_t gm_l34; /* k */
    GM_STACK_CHECK(&F, 2692u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_tkb8hpcqf70t1 gm_l35;
    gm_tn68el8d14vku gm_l36;
    gm_t9qkh0rsooc8d gm_l37;
    {
        void * t41 = F.l0;
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        gm_l1 = t42;
        void * t43 = gm_l1;
        gm_b0_1 t44 = gm_f_update_preds_3o2akde((void *)NULL, cx, NULL, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t45 = F.l0;
        uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 56) + 8));
        uint8_t t47 = ((t46 == ((uint64_t)0ULL)));
        if (t47) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t48 = gm_l1;
        uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t48) + 8) + 8));
        gm_l2 = t49;
        void * t50 = F.l0;
        gm_b16_8 t51 = GM_LD(gm_b16_8, (((uint8_t *)t50) + 56));
        gm_closure t52 = ((gm_closure){GM_PTR_TAG(gm_f_fn_31aq2j6), NULL, cx});
        gm_f_sort_by_qadf6qg(t51, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t53 = gm_l2;
        gm_b16_8 t54 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t53, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kh2k139ai52)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t54;
        uint64_t t55 = gm_l2;
        gm_b16_8 t56 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t55, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_koi7tji8th6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t56;
        void * t57 = F.l0;
        gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)t57) + 56));
        gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
        gm_l5 = t59;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t61 = gm_l6;
                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t63 = (t61 < t62);
                if (!t63) {
                    goto gm_lb1;
                }
                {
                    uint64_t t64 = gm_l6;
                    void * t65 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t67 = gm_l6;
                    gm_tl874t2atnlh3 t68 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t65) + (uintptr_t)t67 * 12));
                    GM_ST(uint32_t, (uint8_t *)&gm_l35 + 20, 0);
                    GM_ST(uint64_t, ((uint8_t *)&gm_l35 + 0), t64);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l35 + 8), t68);
                    {
                        {
                            uint64_t t69 = GM_LD(uint64_t, ((uint8_t *)&gm_l35));
                            gm_l7 = t69;
                            gm_tl874t2atnlh3 t70 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l35) + 8));
                            gm_l8 = t70;
                            void * t71 = GM_LD(void *, ((uint8_t *)&F.l3));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                            uint32_t t73 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                            if ((uintptr_t)t73 >= (uintptr_t)(t72)) gm_trap_index((uintptr_t)t73, t72, gm_srckdgk7g9hikg0, 251, 12);
                            uint32_t t74 = GM_LD(uint32_t, (((uint8_t *)t71) + (uintptr_t)t73 * 4));
                            uint8_t t75 = ((t74 == ((uint32_t)4294967295ULL)));
                            if (t75) {
                                void * t76 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint32_t t78 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                                if ((uintptr_t)t78 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t78, t77, gm_srckdgk7g9hikg0, 251, 33);
                                uint64_t t79 = gm_l7;
                                if (!((uint64_t)(t79) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 251, 46);
                                uint32_t t80 = (uint32_t)t79;
                                GM_ST(uint32_t, (((uint8_t *)t76) + (uintptr_t)t78 * 4), t80);
                            }
                            uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
                            uint32_t t82 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                            uint8_t t83 = ((t81 == t82));
                            if (t83) {
                                void * t84 = GM_LD(void *, ((uint8_t *)&F.l4));
                                uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                uint32_t t86 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                                if ((uintptr_t)t86 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t86, t85, gm_srckdgk7g9hikg0, 252, 27);
                                uint32_t t87 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
                                GM_ST(uint32_t, (((uint8_t *)t84) + (uintptr_t)t86 * 4), t87);
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 250, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t88 = gm_l6;
                uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t89;
            }
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t90;
        gm_f_list_crb3gbl((void *)&t90, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t90;
        void * t91 = gm_l1;
        gm_b16_8 t92 = GM_LD(gm_b16_8, (((uint8_t *)t91) + 128));
        gm_l10 = t92;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t94 = gm_l11;
                uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t96 = (t94 < t95);
                if (!t96) {
                    goto gm_lb6;
                }
                {
                    void * t97 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t99 = gm_l11;
                    {
                        {
                            uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)t97) + (uintptr_t)t99 * 4));
                            F.l12 = t100;
                            void * t101 = gm_l1;
                            void * t102 = GM_LD(void *, (((uint8_t *)t101) + 88));
                            uint64_t t103 = GM_LD(uint64_t, ((((uint8_t *)t101) + 88) + 8));
                            uint32_t t104 = F.l12;
                            if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srckdgk7g9hikg0, 258, 18);
                            gm_b16_8 t105 = GM_LD(gm_b16_8, (((uint8_t *)t102) + (uintptr_t)t104 * 88));
                            gm_l13 = t105;
                            gm_l14 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t107 = gm_l14;
                                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint8_t t109 = (t107 < t108);
                                    if (!t109) {
                                        goto gm_lb11;
                                    }
                                    {
                                        void * t110 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                        uint64_t t112 = gm_l14;
                                        {
                                            {
                                                uint32_t t113 = GM_LD(uint32_t, (((uint8_t *)t110) + (uintptr_t)t112 * 4));
                                                F.l15 = t113;
                                                void * t114 = gm_l1;
                                                void * t115 = GM_LD(void *, (((uint8_t *)t114) + 8));
                                                uint64_t t116 = GM_LD(uint64_t, ((((uint8_t *)t114) + 8) + 8));
                                                uint32_t t117 = F.l15;
                                                if ((uintptr_t)t117 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t117, t116, gm_srckdgk7g9hikg0, 259, 19);
                                                void * t118 = (void *)(((uint8_t *)t115) + (uintptr_t)t117 * 40);
                                                gm_l16 = t118;
                                                gm_closure t119 = ((gm_closure){(void *)gm_f_note_d8t9vko, (void *)&F.h, cx});
                                                F.l17 = t119;
                                                void * t120 = gm_l16;
                                                gm_t9qkh0rsooc8d t121 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t120));
                                                uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&t121) + 0));
                                                uint8_t t123 = (uint8_t)((t122 == ((uint8_t)7ULL)));
                                                gm_t9qkh0rsooc8d t124;
                                                GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)7ULL));
                                                if (t123) {
                                                    void * t125 = gm_l1;
                                                    void * t126 = GM_LD(void *, (((uint8_t *)t125) + 88));
                                                    uint64_t t127 = GM_LD(uint64_t, ((((uint8_t *)t125) + 88) + 8));
                                                    uint32_t t128 = F.l12;
                                                    if ((uintptr_t)t128 >= (uintptr_t)(t127)) gm_trap_index((uintptr_t)t128, t127, gm_srckdgk7g9hikg0, 262, 39);
                                                    gm_b16_8 t129 = GM_LD(gm_b16_8, ((((uint8_t *)t126) + (uintptr_t)t128 * 88) + 40));
                                                    gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&t129));
                                                    gm_l18 = t130;
                                                    gm_l19 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t132 = gm_l19;
                                                            uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                            uint8_t t134 = (t132 < t133);
                                                            if (!t134) {
                                                                goto gm_lb16;
                                                            }
                                                            {
                                                                uint64_t t135 = gm_l19;
                                                                void * t136 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                                                uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                                uint64_t t138 = gm_l19;
                                                                uint32_t t139 = GM_LD(uint32_t, (((uint8_t *)t136) + (uintptr_t)t138 * 4));
                                                                gm_tn68el8d14vku t140;
                                                                GM_ST(uint32_t, (uint8_t *)&t140 + 12, 0);
                                                                GM_ST(uint64_t, ((uint8_t *)&t140 + 0), t135);
                                                                GM_ST(uint32_t, ((uint8_t *)&t140 + 8), t139);
                                                                gm_l36 = t140;
                                                                {
                                                                    {
                                                                        uint64_t t141 = GM_LD(uint64_t, ((uint8_t *)&gm_l36));
                                                                        gm_l20 = t141;
                                                                        uint32_t t142 = GM_LD(uint32_t, (((uint8_t *)&gm_l36) + 8));
                                                                        gm_l21 = t142;
                                                                        void * t143 = gm_l1;
                                                                        void * t144 = GM_LD(void *, (((uint8_t *)t143) + 48));
                                                                        uint64_t t145 = GM_LD(uint64_t, ((((uint8_t *)t143) + 48) + 8));
                                                                        void * t146 = gm_l16;
                                                                        uint32_t t147 = GM_LD(uint32_t, (((uint8_t *)t146) + 20));
                                                                        uint64_t t148 = gm_l20;
                                                                        if (!((uint64_t)(t148) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 263, 39);
                                                                        uint32_t t149 = (uint32_t)t148;
                                                                        uint32_t r150; bool o151 = __builtin_add_overflow(t147, t149, &r150);
                                                                        if (o151) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 263, 33);
                                                                        uint32_t t152 = r150;
                                                                        if ((uintptr_t)t152 >= (uintptr_t)(t145)) gm_trap_index((uintptr_t)t152, t145, gm_srckdgk7g9hikg0, 263, 26);
                                                                        uint32_t t153 = GM_LD(uint32_t, (((uint8_t *)t144) + (uintptr_t)t152 * 4));
                                                                        gm_l22 = t153;
                                                                        {
                                                                            {
                                                                                uint32_t t154 = gm_l22;
                                                                                uint8_t t155 = (!(t154 == ((uint32_t)4294967295ULL)));
                                                                                if (!t155) {
                                                                                    goto gm_lb22;
                                                                                }
                                                                                void * t156 = GM_LD(void *, ((uint8_t *)&F.l3));
                                                                                uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                                                                uint32_t t158 = gm_l22;
                                                                                if ((uintptr_t)t158 >= (uintptr_t)(t157)) gm_trap_index((uintptr_t)t158, t157, gm_srckdgk7g9hikg0, 264, 42);
                                                                                uint32_t t159 = GM_LD(uint32_t, (((uint8_t *)t156) + (uintptr_t)t158 * 4));
                                                                                uint8_t t160 = (!(t159 == ((uint32_t)4294967295ULL)));
                                                                                if (!t160) {
                                                                                    goto gm_lb22;
                                                                                }
                                                                                void * t161 = F.l0;
                                                                                void * t162 = GM_LD(void *, (((uint8_t *)t161) + 8));
                                                                                uint64_t t163 = GM_LD(uint64_t, ((((uint8_t *)t161) + 8) + 8));
                                                                                void * t164 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                                                uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                                                uint32_t t166 = gm_l22;
                                                                                if ((uintptr_t)t166 >= (uintptr_t)(t165)) gm_trap_index((uintptr_t)t166, t165, gm_srckdgk7g9hikg0, 264, 74);
                                                                                uint32_t t167 = GM_LD(uint32_t, (((uint8_t *)t164) + (uintptr_t)t166 * 4));
                                                                                if ((uintptr_t)t167 >= (uintptr_t)(t163)) gm_trap_index((uintptr_t)t167, t163, gm_srckdgk7g9hikg0, 264, 67);
                                                                                uint32_t t168 = GM_LD(uint32_t, (((uint8_t *)t162) + (uintptr_t)t167 * 4));
                                                                                void * t169 = F.l0;
                                                                                void * t170 = GM_LD(void *, (((uint8_t *)t169) + 8));
                                                                                uint64_t t171 = GM_LD(uint64_t, ((((uint8_t *)t169) + 8) + 8));
                                                                                uint32_t t172 = gm_l21;
                                                                                if ((uintptr_t)t172 >= (uintptr_t)(t171)) gm_trap_index((uintptr_t)t172, t171, gm_srckdgk7g9hikg0, 264, 90);
                                                                                uint32_t t173 = GM_LD(uint32_t, (((uint8_t *)t170) + (uintptr_t)t172 * 4));
                                                                                uint8_t t174 = (!(t168 == t173));
                                                                                if (!t174) {
                                                                                    goto gm_lb22;
                                                                                }
                                                                                void * t175 = (void *)((uint8_t *)&F.l9);
                                                                                uint32_t t176 = gm_l22;
                                                                                uint32_t t177 = F.l15;
                                                                                uint32_t t178 = gm_l21;
                                                                                uint64_t t179 = gm_l20;
                                                                                if (!((uint64_t)(t179) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 264, 147);
                                                                                uint32_t t180 = (uint32_t)t179;
                                                                                gm_thpdbp3q7rdrc t181;
                                                                                GM_ST(uint32_t, ((uint8_t *)&t181 + 0), t176);
                                                                                GM_ST(uint32_t, ((uint8_t *)&t181 + 4), t177);
                                                                                GM_ST(uint32_t, ((uint8_t *)&t181 + 8), t178);
                                                                                GM_ST(uint32_t, ((uint8_t *)&t181 + 12), t180);
                                                                                gm_b0_1 t182 = gm_f_push_kcsrotf((void *)NULL, cx, NULL, t175, t181);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll131;
                                                                                }
                                                                                goto gm_lb21;
                                                                            }
gm_lb22:;
                                                                        }
gm_lb21:;
                                                                        goto gm_lb19;
                                                                    }
gm_lb20:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 262, 17);
                                                                }
gm_lb19:;
                                                            }
gm_lb18:;
                                                            uint64_t t183 = gm_l19;
                                                            uint64_t t184 = (uint64_t)((uint64_t)t183 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l19 = t184;
                                                        }
                                                    }
                                                    goto gm_ls185;
gm_ll131:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb16; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb18; }
                                                    }
                                                    goto gm_ll106;
gm_ls185:;
gm_lb16:;
                                                } else {
                                                    void * t186 = gm_l1;
                                                    void * t187 = gm_l16;
                                                    gm_closure t188 = ((gm_closure){(void *)gm_f_fn_su0pj4s, (void *)&F.h, cx});
                                                    gm_b0_1 t189 = gm_f_for_each_operand_9ckpchc((void *)NULL, cx, NULL, t186, t187, t188);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll106;
                                                    }
                                                }
                                                goto gm_lb14;
                                            }
gm_lb15:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 258, 9);
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    uint64_t t190 = gm_l14;
                                    uint64_t t191 = (uint64_t)((uint64_t)t190 + (uint64_t)((uint64_t)1ULL));
                                    gm_l14 = t191;
                                }
                            }
                            goto gm_ls192;
gm_ll106:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb11; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb13; }
                            }
                            goto gm_ll93;
gm_ls192:;
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 257, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t193 = gm_l11;
                uint64_t t194 = (uint64_t)((uint64_t)t193 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t194;
            }
        }
        goto gm_ls195;
gm_ll93:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls195:;
gm_lb6:;
    }
    {
        gm_b16_8 t196 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_closure t197 = ((gm_closure){GM_PTR_TAG(gm_f_fn_g9qd1in), NULL, cx});
        gm_f_sort_by_rs1hlo7(t196, t197);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t198 = gm_l1;
        uint64_t t199 = GM_LD(uint64_t, ((((uint8_t *)t198) + 88) + 8));
        gm_l23 = t199;
        void * t200 = gm_l1;
        uint64_t t201 = gm_l23;
        gm_b16_8 t202 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t201, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k6plhjms6le)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t203 = gm_l23;
        gm_b16_8 t204 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t203, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kas587l5b24)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t205 = gm_l23;
        gm_b16_8 t206 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t205, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klb4tqk5e4s)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t207 = gm_l23;
        gm_b16_8 t208 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t207, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k8jj7v26652)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9qkh0rsooc8d t209 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_3));
        gm_trqfvmjtt4sij t210;
        gm_f_list_go2qg0b((void *)&t210, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6elvmpssnitp t211;
        GM_ST(uint8_t, (uint8_t *)&t211 + 77, 0);
        GM_ST(uint16_t, (uint8_t *)&t211 + 78, 0);
        GM_ST(void *, ((uint8_t *)&t211 + 0), t200);
        GM_ST(gm_b16_8, ((uint8_t *)&t211 + 8), t202);
        GM_ST(gm_b16_8, ((uint8_t *)&t211 + 24), t204);
        GM_ST(gm_b16_8, ((uint8_t *)&t211 + 40), t206);
        GM_ST(gm_b16_8, ((uint8_t *)&t211 + 56), t208);
        GM_ST(uint32_t, ((uint8_t *)&t211 + 72), ((uint32_t)0ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t211 + 76), t209);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t211 + 80), t210);
        F.l24 = t211;
        gm_l25 = ((uint32_t)4294967295ULL);
        gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_l26 = t212;
        gm_l27 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t214 = gm_l27;
                uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                uint8_t t216 = (t214 < t215);
                if (!t216) {
                    goto gm_lb23;
                }
                {
                    void * t217 = GM_LD(void *, ((uint8_t *)&gm_l26));
                    uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                    uint64_t t219 = gm_l27;
                    {
                        {
                            gm_thpdbp3q7rdrc t220 = GM_LD(gm_thpdbp3q7rdrc, (((uint8_t *)t217) + (uintptr_t)t219 * 16));
                            gm_l28 = t220;
                            uint32_t t221 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                            uint32_t t222 = gm_l25;
                            uint8_t t223 = (!(t221 == t222));
                            if (t223) {
                                uint32_t t224 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                gm_l25 = t224;
                                uint32_t t225 = GM_LD(uint32_t, (((uint8_t *)&F.l24) + 72));
                                uint32_t r226; bool o227 = __builtin_add_overflow(t225, ((uint32_t)1ULL), &r226);
                                if (o227) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 278, 13);
                                uint32_t t228 = r226;
                                GM_ST(uint32_t, (((uint8_t *)&F.l24) + 72), t228);
                                void * t229 = gm_l1;
                                uint32_t t230 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                gm_t9qkh0rsooc8d t231 = gm_f_phi_type_vjj049l(t229, t230);
                                GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l24) + 76), t231);
                                void * t232 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint32_t t234 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                if ((uintptr_t)t234 >= (uintptr_t)(t233)) gm_trap_index((uintptr_t)t234, t233, gm_srckdgk7g9hikg0, 280, 24);
                                uint32_t t235 = GM_LD(uint32_t, (((uint8_t *)t232) + (uintptr_t)t234 * 4));
                                uint64_t t236 = (uint64_t)t235;
                                gm_l29 = t236;
                                {
                                    for (;;) {
                                        uint64_t t238 = gm_l29;
                                        void * t239 = F.l0;
                                        uint64_t t240 = GM_LD(uint64_t, ((((uint8_t *)t239) + 56) + 8));
                                        uint8_t t241 = (t238 < t240);
                                        if (!t241) {
                                            goto gm_lb28;
                                        }
                                        void * t242 = F.l0;
                                        void * t243 = GM_LD(void *, (((uint8_t *)t242) + 56));
                                        uint64_t t244 = GM_LD(uint64_t, ((((uint8_t *)t242) + 56) + 8));
                                        uint64_t t245 = gm_l29;
                                        if ((uintptr_t)t245 >= (uintptr_t)(t244)) gm_trap_index((uintptr_t)t245, t244, gm_srckdgk7g9hikg0, 281, 38);
                                        uint32_t t246 = GM_LD(uint32_t, (((uint8_t *)t243) + (uintptr_t)t245 * 12));
                                        uint32_t t247 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                        uint8_t t248 = ((t246 == t247));
                                        if (!t248) {
                                            goto gm_lb28;
                                        }
                                        {
                                            void * t249 = GM_LD(void *, (((uint8_t *)&F.l24) + 56));
                                            uint64_t t250 = GM_LD(uint64_t, ((((uint8_t *)&F.l24) + 56) + 8));
                                            void * t251 = F.l0;
                                            void * t252 = GM_LD(void *, (((uint8_t *)t251) + 56));
                                            uint64_t t253 = GM_LD(uint64_t, ((((uint8_t *)t251) + 56) + 8));
                                            uint64_t t254 = gm_l29;
                                            if ((uintptr_t)t254 >= (uintptr_t)(t253)) gm_trap_index((uintptr_t)t254, t253, gm_srckdgk7g9hikg0, 282, 26);
                                            uint32_t t255 = GM_LD(uint32_t, ((((uint8_t *)t252) + (uintptr_t)t254 * 12) + 4));
                                            if ((uintptr_t)t255 >= (uintptr_t)(t250)) gm_trap_index((uintptr_t)t255, t250, gm_srckdgk7g9hikg0, 282, 17);
                                            uint32_t t256 = GM_LD(uint32_t, (((uint8_t *)&F.l24) + 72));
                                            GM_ST(uint32_t, (((uint8_t *)t249) + (uintptr_t)t255 * 4), t256);
                                            void * t257 = GM_LD(void *, (((uint8_t *)&F.l24) + 40));
                                            uint64_t t258 = GM_LD(uint64_t, ((((uint8_t *)&F.l24) + 40) + 8));
                                            void * t259 = F.l0;
                                            void * t260 = GM_LD(void *, (((uint8_t *)t259) + 56));
                                            uint64_t t261 = GM_LD(uint64_t, ((((uint8_t *)t259) + 56) + 8));
                                            uint64_t t262 = gm_l29;
                                            if ((uintptr_t)t262 >= (uintptr_t)(t261)) gm_trap_index((uintptr_t)t262, t261, gm_srckdgk7g9hikg0, 283, 23);
                                            uint32_t t263 = GM_LD(uint32_t, ((((uint8_t *)t260) + (uintptr_t)t262 * 12) + 4));
                                            if ((uintptr_t)t263 >= (uintptr_t)(t258)) gm_trap_index((uintptr_t)t263, t258, gm_srckdgk7g9hikg0, 283, 17);
                                            void * t264 = F.l0;
                                            void * t265 = GM_LD(void *, (((uint8_t *)t264) + 56));
                                            uint64_t t266 = GM_LD(uint64_t, ((((uint8_t *)t264) + 56) + 8));
                                            uint64_t t267 = gm_l29;
                                            if ((uintptr_t)t267 >= (uintptr_t)(t266)) gm_trap_index((uintptr_t)t267, t266, gm_srckdgk7g9hikg0, 283, 42);
                                            uint32_t t268 = GM_LD(uint32_t, ((((uint8_t *)t265) + (uintptr_t)t267 * 12) + 8));
                                            GM_ST(uint32_t, (((uint8_t *)t257) + (uintptr_t)t263 * 4), t268);
                                            uint64_t t269 = gm_l29;
                                            uint64_t r270; bool o271 = __builtin_add_overflow(t269, ((uint64_t)1ULL), &r270);
                                            if (o271) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 284, 17);
                                            uint64_t t272 = r270;
                                            gm_l29 = t272;
                                        }
gm_lb30:;
                                    }
                                }
gm_lb28:;
                            }
                            uint32_t t273 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 12));
                            uint8_t t274 = (!(t273 == ((uint32_t)4294967295ULL)));
                            if (t274) {
                                void * t275 = (void *)((uint8_t *)&F.l24);
                                uint32_t t276 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                                uint32_t t277 = gm_f_value_after_imta5m0((void *)NULL, cx, NULL, t275, t276);
                                if (gm_unw.kind) {
                                    goto gm_ll213;
                                }
                                gm_l30 = t277;
                            } else {
                                void * t278 = (void *)((uint8_t *)&F.l24);
                                uint32_t t279 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                                uint32_t t280 = gm_f_value_before_a0ti60b((void *)NULL, cx, NULL, t278, t279);
                                if (gm_unw.kind) {
                                    goto gm_ll213;
                                }
                                gm_l30 = t280;
                            }
                            void * t281 = gm_l1;
                            void * t282 = GM_LD(void *, (((uint8_t *)t281) + 8));
                            uint64_t t283 = GM_LD(uint64_t, ((((uint8_t *)t281) + 8) + 8));
                            uint32_t t284 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 4));
                            if ((uintptr_t)t284 >= (uintptr_t)(t283)) gm_trap_index((uintptr_t)t284, t283, gm_srckdgk7g9hikg0, 288, 15);
                            void * t285 = (void *)(((uint8_t *)t282) + (uintptr_t)t284 * 40);
                            gm_l31 = t285;
                            uint32_t t286 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 12));
                            uint8_t t287 = (!(t286 == ((uint32_t)4294967295ULL)));
                            if (t287) {
                                void * t288 = gm_l1;
                                void * t289 = GM_LD(void *, (((uint8_t *)t288) + 48));
                                uint64_t t290 = GM_LD(uint64_t, ((((uint8_t *)t288) + 48) + 8));
                                void * t291 = gm_l31;
                                uint32_t t292 = GM_LD(uint32_t, (((uint8_t *)t291) + 20));
                                uint32_t t293 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 12));
                                uint32_t r294; bool o295 = __builtin_add_overflow(t292, t293, &r294);
                                if (o295) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 290, 20);
                                uint32_t t296 = r294;
                                if ((uintptr_t)t296 >= (uintptr_t)(t290)) gm_trap_index((uintptr_t)t296, t290, gm_srckdgk7g9hikg0, 290, 13);
                                uint32_t t297 = gm_l30;
                                GM_ST(uint32_t, (((uint8_t *)t289) + (uintptr_t)t296 * 4), t297);
                                goto gm_lb25;
                            }
                            uint32_t t298 = gm_l30;
                            uint8_t t299 = ((t298 == ((uint32_t)4294967295ULL)));
                            if (t299) {
                                void * t300 = gm_l1;
                                gm_t9qkh0rsooc8d t301 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l24) + 76));
                                uint8_t t302 = gm_f_is_float_mt_r8s24bo(t301);
                                if (t302) {
                                    gm_t9qkh0rsooc8d t303;
                                    GM_ST(uint8_t, ((uint8_t *)&t303 + 0), ((uint8_t)2ULL));
                                    gm_l37 = t303;
                                } else {
                                    gm_t9qkh0rsooc8d t304;
                                    GM_ST(uint8_t, ((uint8_t *)&t304 + 0), ((uint8_t)1ULL));
                                    gm_l37 = t304;
                                }
                                gm_t9qkh0rsooc8d t305 = gm_l37;
                                gm_t9qkh0rsooc8d t306 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l24) + 76));
                                gm_t9qkh0rsooc8d t307 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t308 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                gm_tv02ib90236ti t309;
                                GM_ST(uint8_t, (uint8_t *)&t309 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t309 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t309 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t309 + 0), t305);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t309 + 1), t306);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t309 + 2), t307);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t309 + 3), t308);
                                GM_ST(uint8_t, ((uint8_t *)&t309 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t309 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t309 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t309 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t309 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t309 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t309 + 32), ((int64_t)0LL));
                                uint32_t t310 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t300, &t309);
                                if (gm_unw.kind) {
                                    goto gm_ll213;
                                }
                                gm_l30 = t310;
                                void * t311 = gm_l1;
                                void * t312 = GM_LD(void *, (((uint8_t *)t311) + 88));
                                uint64_t t313 = GM_LD(uint64_t, ((((uint8_t *)t311) + 88) + 8));
                                void * t314 = gm_l1;
                                void * t315 = GM_LD(void *, (((uint8_t *)t314) + 128));
                                uint64_t t316 = GM_LD(uint64_t, ((((uint8_t *)t314) + 128) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t316)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t316, gm_srckdgk7g9hikg0, 296, 22);
                                uint32_t t317 = GM_LD(uint32_t, (((uint8_t *)t315) + (uintptr_t)((uint64_t)0ULL) * 4));
                                if ((uintptr_t)t317 >= (uintptr_t)(t313)) gm_trap_index((uintptr_t)t317, t313, gm_srckdgk7g9hikg0, 296, 13);
                                void * t318 = (void *)(((uint8_t *)t312) + (uintptr_t)t317 * 88);
                                uint32_t t319 = gm_l30;
                                gm_b0_1 t320 = gm_f_insert_d2f3mei((void *)NULL, cx, NULL, t318, ((uint64_t)0ULL), t319);
                                if (gm_unw.kind) {
                                    goto gm_ll213;
                                }
                                void * t321 = gm_l1;
                                void * t322 = GM_LD(void *, (((uint8_t *)t321) + 8));
                                uint64_t t323 = GM_LD(uint64_t, ((((uint8_t *)t321) + 8) + 8));
                                uint32_t t324 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 4));
                                if ((uintptr_t)t324 >= (uintptr_t)(t323)) gm_trap_index((uintptr_t)t324, t323, gm_srckdgk7g9hikg0, 297, 18);
                                void * t325 = (void *)(((uint8_t *)t322) + (uintptr_t)t324 * 40);
                                gm_l31 = t325;
                            }
                            void * t326 = gm_l31;
                            uint32_t t327 = GM_LD(uint32_t, (((uint8_t *)t326) + 8));
                            uint32_t t328 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                            uint8_t t329 = ((t327 == t328));
                            if (t329) {
                                void * t330 = gm_l31;
                                uint32_t t331 = gm_l30;
                                GM_ST(uint32_t, (((uint8_t *)t330) + 8), t331);
                            }
                            void * t332 = gm_l31;
                            uint32_t t333 = GM_LD(uint32_t, (((uint8_t *)t332) + 12));
                            uint32_t t334 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                            uint8_t t335 = ((t333 == t334));
                            if (t335) {
                                void * t336 = gm_l31;
                                uint32_t t337 = gm_l30;
                                GM_ST(uint32_t, (((uint8_t *)t336) + 12), t337);
                            }
                            {
                                {
                                    void * t338 = gm_l31;
                                    uint32_t t339 = GM_LD(uint32_t, (((uint8_t *)t338) + 16));
                                    uint32_t t340 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                    uint8_t t341 = ((t339 == t340));
                                    if (!t341) {
                                        goto gm_lb32;
                                    }
                                    void * t342 = gm_l31;
                                    gm_t9qkh0rsooc8d t343 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t342));
                                    uint8_t t344 = GM_LD(uint8_t, (((uint8_t *)&t343) + 0));
                                    uint8_t t345 = (uint8_t)(!(t344 == ((uint8_t)77ULL)));
                                    if (!t345) {
                                        goto gm_lb32;
                                    }
                                    void * t346 = gm_l31;
                                    uint32_t t347 = gm_l30;
                                    gm_t9qkh0rsooc8d t348;
                                    GM_ST(uint8_t, ((uint8_t *)&t348 + 0), ((uint8_t)77ULL));
                                    GM_ST(uint32_t, (((uint8_t *)t346) + 16), t347);
                                    goto gm_lb31;
                                }
gm_lb32:;
                            }
gm_lb31:;
                            void * t349 = gm_l31;
                            gm_t9qkh0rsooc8d t350 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t349));
                            uint8_t t351 = gm_f_has_args_f3uehb5(t350);
                            if (t351) {
                                void * t352 = gm_l31;
                                uint32_t t353 = GM_LD(uint32_t, (((uint8_t *)t352) + 20));
                                gm_l33 = t353;
                                void * t354 = gm_l31;
                                uint32_t t355 = GM_LD(uint32_t, (((uint8_t *)t354) + 20));
                                void * t356 = gm_l31;
                                uint32_t t357 = GM_LD(uint32_t, (((uint8_t *)t356) + 24));
                                uint32_t r358; bool o359 = __builtin_add_overflow(t355, t357, &r358);
                                if (o359) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 302, 43);
                                uint32_t t360 = r358;
                                gm_l32 = t360;
                                {
                                    for (;;) {
                                        uint32_t t362 = gm_l33;
                                        uint32_t t363 = gm_l32;
                                        uint8_t t364 = (t362 < t363);
                                        if (!t364) {
                                            goto gm_lb33;
                                        }
                                        {
                                            {
                                                {
                                                    uint32_t t365 = gm_l33;
                                                    gm_l34 = t365;
                                                    {
                                                        {
                                                            void * t366 = gm_l1;
                                                            void * t367 = GM_LD(void *, (((uint8_t *)t366) + 48));
                                                            uint64_t t368 = GM_LD(uint64_t, ((((uint8_t *)t366) + 48) + 8));
                                                            uint32_t t369 = gm_l34;
                                                            if ((uintptr_t)t369 >= (uintptr_t)(t368)) gm_trap_index((uintptr_t)t369, t368, gm_srckdgk7g9hikg0, 302, 58);
                                                            uint32_t t370 = GM_LD(uint32_t, (((uint8_t *)t367) + (uintptr_t)t369 * 4));
                                                            uint32_t t371 = (uint32_t)~((uint32_t)3758096384ULL);
                                                            uint32_t t372 = (uint32_t)(t370 & t371);
                                                            uint32_t t373 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                                            uint8_t t374 = ((t372 == t373));
                                                            if (!t374) {
                                                                goto gm_lb39;
                                                            }
                                                            void * t375 = gm_l1;
                                                            void * t376 = GM_LD(void *, (((uint8_t *)t375) + 48));
                                                            uint64_t t377 = GM_LD(uint64_t, ((((uint8_t *)t375) + 48) + 8));
                                                            uint32_t t378 = gm_l34;
                                                            if ((uintptr_t)t378 >= (uintptr_t)(t377)) gm_trap_index((uintptr_t)t378, t377, gm_srckdgk7g9hikg0, 302, 92);
                                                            uint32_t t379 = GM_LD(uint32_t, (((uint8_t *)t376) + (uintptr_t)t378 * 4));
                                                            uint8_t t380 = (!(t379 == ((uint32_t)4294967295ULL)));
                                                            if (!t380) {
                                                                goto gm_lb39;
                                                            }
                                                            void * t381 = gm_l1;
                                                            void * t382 = GM_LD(void *, (((uint8_t *)t381) + 48));
                                                            uint64_t t383 = GM_LD(uint64_t, ((((uint8_t *)t381) + 48) + 8));
                                                            uint32_t t384 = gm_l34;
                                                            if ((uintptr_t)t384 >= (uintptr_t)(t383)) gm_trap_index((uintptr_t)t384, t383, gm_srckdgk7g9hikg0, 302, 116);
                                                            uint32_t t385 = gm_l30;
                                                            void * t386 = gm_l1;
                                                            void * t387 = GM_LD(void *, (((uint8_t *)t386) + 48));
                                                            uint64_t t388 = GM_LD(uint64_t, ((((uint8_t *)t386) + 48) + 8));
                                                            uint32_t t389 = gm_l34;
                                                            if ((uintptr_t)t389 >= (uintptr_t)(t388)) gm_trap_index((uintptr_t)t389, t388, gm_srckdgk7g9hikg0, 302, 133);
                                                            uint32_t t390 = GM_LD(uint32_t, (((uint8_t *)t387) + (uintptr_t)t389 * 4));
                                                            uint32_t t391 = (uint32_t)(t390 & ((uint32_t)3758096384ULL));
                                                            uint32_t t392 = (uint32_t)(t385 | t391);
                                                            GM_ST(uint32_t, (((uint8_t *)t382) + (uintptr_t)t384 * 4), t392);
                                                            goto gm_lb38;
                                                        }
gm_lb39:;
                                                    }
gm_lb38:;
                                                    goto gm_lb36;
                                                }
gm_lb37:;
                                                gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 302, 29);
                                            }
gm_lb36:;
                                        }
gm_lb35:;
                                        uint32_t t393 = gm_l33;
                                        uint32_t t394 = (uint32_t)((uint32_t)t393 + (uint32_t)((uint32_t)1ULL));
                                        gm_l33 = t394;
                                    }
                                }
gm_lb33:;
                            }
                            goto gm_lb26;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 275, 5);
                    }
gm_lb26:;
                }
gm_lb25:;
                uint64_t t395 = gm_l27;
                uint64_t t396 = (uint64_t)((uint64_t)t395 + (uint64_t)((uint64_t)1ULL));
                gm_l27 = t396;
            }
        }
        goto gm_ls397;
gm_ll213:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb23; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb25; }
        }
        goto gm_lad;
gm_ls397:;
gm_lb23:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_join_copies_h5qldds_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_join_copies_h5qldds F;
    void * gm_l1; /* f */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    gm_tl874t2atnlh3 gm_l8; /* d */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    void * gm_l16; /* i */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* k */
    uint32_t gm_l21; /* p */
    uint32_t gm_l22; /* x */
    uint64_t gm_l23; /* m */
    uint32_t gm_l25; /* last */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_thpdbp3q7rdrc gm_l28; /* r */
    uint64_t gm_l29; /* k */
    uint32_t gm_l30; /* x */
    void * gm_l31; /* i */
    uint32_t gm_l32; /* <tmp> */
    uint32_t gm_l33; /* <tmp> */
    uint32_t gm_l34; /* k */
    GM_STACK_CHECK(&F, 2692u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_tkb8hpcqf70t1 gm_l35;
    gm_tn68el8d14vku gm_l36;
    gm_t9qkh0rsooc8d gm_l37;
    {
        void * t41 = F.l0;
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        gm_l1 = t42;
        void * t43 = gm_l1;
        gm_b0_1 t44 = gm_f_update_preds_3o2akde_s8bq5vr((void *)NULL, cx, NULL, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t45 = F.l0;
        uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 56) + 8));
        uint8_t t47 = ((t46 == ((uint64_t)0ULL)));
        if (t47) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t48 = gm_l1;
        uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t48) + 8) + 8));
        gm_l2 = t49;
        void * t50 = F.l0;
        gm_b16_8 t51 = GM_LD(gm_b16_8, (((uint8_t *)t50) + 56));
        gm_closure t52 = ((gm_closure){GM_PTR_TAG(gm_f_fn_31aq2j6), NULL, cx});
        gm_f_sort_by_qadf6qg(t51, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t53 = gm_l2;
        gm_b16_8 t54 = gm_f_make_fill_bqbf5rp_s8bq5vr((void *)NULL, cx, NULL, t53, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kh2k139ai52)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t54;
        uint64_t t55 = gm_l2;
        gm_b16_8 t56 = gm_f_make_fill_bqbf5rp_s8bq5vr((void *)NULL, cx, NULL, t55, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_koi7tji8th6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t56;
        void * t57 = F.l0;
        gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)t57) + 56));
        gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
        gm_l5 = t59;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t61 = gm_l6;
                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t63 = (t61 < t62);
                if (!t63) {
                    goto gm_lb1;
                }
                {
                    uint64_t t64 = gm_l6;
                    void * t65 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t67 = gm_l6;
                    gm_tl874t2atnlh3 t68 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t65) + (uintptr_t)t67 * 12));
                    GM_ST(uint32_t, (uint8_t *)&gm_l35 + 20, 0);
                    GM_ST(uint64_t, ((uint8_t *)&gm_l35 + 0), t64);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l35 + 8), t68);
                    {
                        {
                            uint64_t t69 = GM_LD(uint64_t, ((uint8_t *)&gm_l35));
                            gm_l7 = t69;
                            gm_tl874t2atnlh3 t70 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l35) + 8));
                            gm_l8 = t70;
                            void * t71 = GM_LD(void *, ((uint8_t *)&F.l3));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                            uint32_t t73 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                            if ((uintptr_t)t73 >= (uintptr_t)(t72)) gm_trap_index((uintptr_t)t73, t72, gm_srckdgk7g9hikg0, 251, 12);
                            uint32_t t74 = GM_LD(uint32_t, (((uint8_t *)t71) + (uintptr_t)t73 * 4));
                            uint8_t t75 = ((t74 == ((uint32_t)4294967295ULL)));
                            if (t75) {
                                void * t76 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint32_t t78 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                                if ((uintptr_t)t78 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t78, t77, gm_srckdgk7g9hikg0, 251, 33);
                                uint64_t t79 = gm_l7;
                                if (!((uint64_t)(t79) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 251, 46);
                                uint32_t t80 = (uint32_t)t79;
                                GM_ST(uint32_t, (((uint8_t *)t76) + (uintptr_t)t78 * 4), t80);
                            }
                            uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
                            uint32_t t82 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                            uint8_t t83 = ((t81 == t82));
                            if (t83) {
                                void * t84 = GM_LD(void *, ((uint8_t *)&F.l4));
                                uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                uint32_t t86 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                                if ((uintptr_t)t86 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t86, t85, gm_srckdgk7g9hikg0, 252, 27);
                                uint32_t t87 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
                                GM_ST(uint32_t, (((uint8_t *)t84) + (uintptr_t)t86 * 4), t87);
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 250, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t88 = gm_l6;
                uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t89;
            }
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t90;
        gm_f_list_crb3gbl_s8bq5vr((void *)&t90, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t90;
        void * t91 = gm_l1;
        gm_b16_8 t92 = GM_LD(gm_b16_8, (((uint8_t *)t91) + 128));
        gm_l10 = t92;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t94 = gm_l11;
                uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t96 = (t94 < t95);
                if (!t96) {
                    goto gm_lb6;
                }
                {
                    void * t97 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t99 = gm_l11;
                    {
                        {
                            uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)t97) + (uintptr_t)t99 * 4));
                            F.l12 = t100;
                            void * t101 = gm_l1;
                            void * t102 = GM_LD(void *, (((uint8_t *)t101) + 88));
                            uint64_t t103 = GM_LD(uint64_t, ((((uint8_t *)t101) + 88) + 8));
                            uint32_t t104 = F.l12;
                            if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srckdgk7g9hikg0, 258, 18);
                            gm_b16_8 t105 = GM_LD(gm_b16_8, (((uint8_t *)t102) + (uintptr_t)t104 * 88));
                            gm_l13 = t105;
                            gm_l14 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t107 = gm_l14;
                                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint8_t t109 = (t107 < t108);
                                    if (!t109) {
                                        goto gm_lb11;
                                    }
                                    {
                                        void * t110 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                        uint64_t t112 = gm_l14;
                                        {
                                            {
                                                uint32_t t113 = GM_LD(uint32_t, (((uint8_t *)t110) + (uintptr_t)t112 * 4));
                                                F.l15 = t113;
                                                void * t114 = gm_l1;
                                                void * t115 = GM_LD(void *, (((uint8_t *)t114) + 8));
                                                uint64_t t116 = GM_LD(uint64_t, ((((uint8_t *)t114) + 8) + 8));
                                                uint32_t t117 = F.l15;
                                                if ((uintptr_t)t117 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t117, t116, gm_srckdgk7g9hikg0, 259, 19);
                                                void * t118 = (void *)(((uint8_t *)t115) + (uintptr_t)t117 * 40);
                                                gm_l16 = t118;
                                                gm_closure t119 = ((gm_closure){(void *)gm_f_note_d8t9vko, (void *)&F.h, cx});
                                                F.l17 = t119;
                                                void * t120 = gm_l16;
                                                gm_t9qkh0rsooc8d t121 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t120));
                                                uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&t121) + 0));
                                                uint8_t t123 = (uint8_t)((t122 == ((uint8_t)7ULL)));
                                                gm_t9qkh0rsooc8d t124;
                                                GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)7ULL));
                                                if (t123) {
                                                    void * t125 = gm_l1;
                                                    void * t126 = GM_LD(void *, (((uint8_t *)t125) + 88));
                                                    uint64_t t127 = GM_LD(uint64_t, ((((uint8_t *)t125) + 88) + 8));
                                                    uint32_t t128 = F.l12;
                                                    if ((uintptr_t)t128 >= (uintptr_t)(t127)) gm_trap_index((uintptr_t)t128, t127, gm_srckdgk7g9hikg0, 262, 39);
                                                    gm_b16_8 t129 = GM_LD(gm_b16_8, ((((uint8_t *)t126) + (uintptr_t)t128 * 88) + 40));
                                                    gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&t129));
                                                    gm_l18 = t130;
                                                    gm_l19 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t132 = gm_l19;
                                                            uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                            uint8_t t134 = (t132 < t133);
                                                            if (!t134) {
                                                                goto gm_lb16;
                                                            }
                                                            {
                                                                uint64_t t135 = gm_l19;
                                                                void * t136 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                                                uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                                uint64_t t138 = gm_l19;
                                                                uint32_t t139 = GM_LD(uint32_t, (((uint8_t *)t136) + (uintptr_t)t138 * 4));
                                                                gm_tn68el8d14vku t140;
                                                                GM_ST(uint32_t, (uint8_t *)&t140 + 12, 0);
                                                                GM_ST(uint64_t, ((uint8_t *)&t140 + 0), t135);
                                                                GM_ST(uint32_t, ((uint8_t *)&t140 + 8), t139);
                                                                gm_l36 = t140;
                                                                {
                                                                    {
                                                                        uint64_t t141 = GM_LD(uint64_t, ((uint8_t *)&gm_l36));
                                                                        gm_l20 = t141;
                                                                        uint32_t t142 = GM_LD(uint32_t, (((uint8_t *)&gm_l36) + 8));
                                                                        gm_l21 = t142;
                                                                        void * t143 = gm_l1;
                                                                        void * t144 = GM_LD(void *, (((uint8_t *)t143) + 48));
                                                                        uint64_t t145 = GM_LD(uint64_t, ((((uint8_t *)t143) + 48) + 8));
                                                                        void * t146 = gm_l16;
                                                                        uint32_t t147 = GM_LD(uint32_t, (((uint8_t *)t146) + 20));
                                                                        uint64_t t148 = gm_l20;
                                                                        if (!((uint64_t)(t148) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 263, 39);
                                                                        uint32_t t149 = (uint32_t)t148;
                                                                        uint32_t r150; bool o151 = __builtin_add_overflow(t147, t149, &r150);
                                                                        if (o151) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 263, 33);
                                                                        uint32_t t152 = r150;
                                                                        if ((uintptr_t)t152 >= (uintptr_t)(t145)) gm_trap_index((uintptr_t)t152, t145, gm_srckdgk7g9hikg0, 263, 26);
                                                                        uint32_t t153 = GM_LD(uint32_t, (((uint8_t *)t144) + (uintptr_t)t152 * 4));
                                                                        gm_l22 = t153;
                                                                        {
                                                                            {
                                                                                uint32_t t154 = gm_l22;
                                                                                uint8_t t155 = (!(t154 == ((uint32_t)4294967295ULL)));
                                                                                if (!t155) {
                                                                                    goto gm_lb22;
                                                                                }
                                                                                void * t156 = GM_LD(void *, ((uint8_t *)&F.l3));
                                                                                uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                                                                uint32_t t158 = gm_l22;
                                                                                if ((uintptr_t)t158 >= (uintptr_t)(t157)) gm_trap_index((uintptr_t)t158, t157, gm_srckdgk7g9hikg0, 264, 42);
                                                                                uint32_t t159 = GM_LD(uint32_t, (((uint8_t *)t156) + (uintptr_t)t158 * 4));
                                                                                uint8_t t160 = (!(t159 == ((uint32_t)4294967295ULL)));
                                                                                if (!t160) {
                                                                                    goto gm_lb22;
                                                                                }
                                                                                void * t161 = F.l0;
                                                                                void * t162 = GM_LD(void *, (((uint8_t *)t161) + 8));
                                                                                uint64_t t163 = GM_LD(uint64_t, ((((uint8_t *)t161) + 8) + 8));
                                                                                void * t164 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                                                uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                                                uint32_t t166 = gm_l22;
                                                                                if ((uintptr_t)t166 >= (uintptr_t)(t165)) gm_trap_index((uintptr_t)t166, t165, gm_srckdgk7g9hikg0, 264, 74);
                                                                                uint32_t t167 = GM_LD(uint32_t, (((uint8_t *)t164) + (uintptr_t)t166 * 4));
                                                                                if ((uintptr_t)t167 >= (uintptr_t)(t163)) gm_trap_index((uintptr_t)t167, t163, gm_srckdgk7g9hikg0, 264, 67);
                                                                                uint32_t t168 = GM_LD(uint32_t, (((uint8_t *)t162) + (uintptr_t)t167 * 4));
                                                                                void * t169 = F.l0;
                                                                                void * t170 = GM_LD(void *, (((uint8_t *)t169) + 8));
                                                                                uint64_t t171 = GM_LD(uint64_t, ((((uint8_t *)t169) + 8) + 8));
                                                                                uint32_t t172 = gm_l21;
                                                                                if ((uintptr_t)t172 >= (uintptr_t)(t171)) gm_trap_index((uintptr_t)t172, t171, gm_srckdgk7g9hikg0, 264, 90);
                                                                                uint32_t t173 = GM_LD(uint32_t, (((uint8_t *)t170) + (uintptr_t)t172 * 4));
                                                                                uint8_t t174 = (!(t168 == t173));
                                                                                if (!t174) {
                                                                                    goto gm_lb22;
                                                                                }
                                                                                void * t175 = (void *)((uint8_t *)&F.l9);
                                                                                uint32_t t176 = gm_l22;
                                                                                uint32_t t177 = F.l15;
                                                                                uint32_t t178 = gm_l21;
                                                                                uint64_t t179 = gm_l20;
                                                                                if (!((uint64_t)(t179) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 264, 147);
                                                                                uint32_t t180 = (uint32_t)t179;
                                                                                gm_thpdbp3q7rdrc t181;
                                                                                GM_ST(uint32_t, ((uint8_t *)&t181 + 0), t176);
                                                                                GM_ST(uint32_t, ((uint8_t *)&t181 + 4), t177);
                                                                                GM_ST(uint32_t, ((uint8_t *)&t181 + 8), t178);
                                                                                GM_ST(uint32_t, ((uint8_t *)&t181 + 12), t180);
                                                                                gm_b0_1 t182 = gm_f_push_kcsrotf_s8bq5vr((void *)NULL, cx, NULL, t175, t181);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll131;
                                                                                }
                                                                                goto gm_lb21;
                                                                            }
gm_lb22:;
                                                                        }
gm_lb21:;
                                                                        goto gm_lb19;
                                                                    }
gm_lb20:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 262, 17);
                                                                }
gm_lb19:;
                                                            }
gm_lb18:;
                                                            uint64_t t183 = gm_l19;
                                                            uint64_t t184 = (uint64_t)((uint64_t)t183 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l19 = t184;
                                                        }
                                                    }
                                                    goto gm_ls185;
gm_ll131:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb16; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb18; }
                                                    }
                                                    goto gm_ll106;
gm_ls185:;
gm_lb16:;
                                                } else {
                                                    void * t186 = gm_l1;
                                                    void * t187 = gm_l16;
                                                    gm_closure t188 = ((gm_closure){(void *)gm_f_fn_su0pj4s, (void *)&F.h, cx});
                                                    gm_b0_1 t189 = gm_f_for_each_operand_9ckpchc_s8bq5vr((void *)NULL, cx, NULL, t186, t187, t188);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll106;
                                                    }
                                                }
                                                goto gm_lb14;
                                            }
gm_lb15:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 258, 9);
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    uint64_t t190 = gm_l14;
                                    uint64_t t191 = (uint64_t)((uint64_t)t190 + (uint64_t)((uint64_t)1ULL));
                                    gm_l14 = t191;
                                }
                            }
                            goto gm_ls192;
gm_ll106:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb11; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb13; }
                            }
                            goto gm_ll93;
gm_ls192:;
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 257, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t193 = gm_l11;
                uint64_t t194 = (uint64_t)((uint64_t)t193 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t194;
            }
        }
        goto gm_ls195;
gm_ll93:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls195:;
gm_lb6:;
    }
    {
        gm_b16_8 t196 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_closure t197 = ((gm_closure){GM_PTR_TAG(gm_f_fn_g9qd1in), NULL, cx});
        gm_f_sort_by_rs1hlo7(t196, t197);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t198 = gm_l1;
        uint64_t t199 = GM_LD(uint64_t, ((((uint8_t *)t198) + 88) + 8));
        gm_l23 = t199;
        void * t200 = gm_l1;
        uint64_t t201 = gm_l23;
        gm_b16_8 t202 = gm_f_make_fill_bqbf5rp_s8bq5vr((void *)NULL, cx, NULL, t201, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k6plhjms6le)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t203 = gm_l23;
        gm_b16_8 t204 = gm_f_make_fill_bqbf5rp_s8bq5vr((void *)NULL, cx, NULL, t203, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kas587l5b24)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t205 = gm_l23;
        gm_b16_8 t206 = gm_f_make_fill_bqbf5rp_s8bq5vr((void *)NULL, cx, NULL, t205, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klb4tqk5e4s)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t207 = gm_l23;
        gm_b16_8 t208 = gm_f_make_fill_bqbf5rp_s8bq5vr((void *)NULL, cx, NULL, t207, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k8jj7v26652)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9qkh0rsooc8d t209 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_3));
        gm_trqfvmjtt4sij t210;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t210, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6elvmpssnitp t211;
        GM_ST(uint8_t, (uint8_t *)&t211 + 77, 0);
        GM_ST(uint16_t, (uint8_t *)&t211 + 78, 0);
        GM_ST(void *, ((uint8_t *)&t211 + 0), t200);
        GM_ST(gm_b16_8, ((uint8_t *)&t211 + 8), t202);
        GM_ST(gm_b16_8, ((uint8_t *)&t211 + 24), t204);
        GM_ST(gm_b16_8, ((uint8_t *)&t211 + 40), t206);
        GM_ST(gm_b16_8, ((uint8_t *)&t211 + 56), t208);
        GM_ST(uint32_t, ((uint8_t *)&t211 + 72), ((uint32_t)0ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t211 + 76), t209);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t211 + 80), t210);
        F.l24 = t211;
        gm_l25 = ((uint32_t)4294967295ULL);
        gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_l26 = t212;
        gm_l27 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t214 = gm_l27;
                uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                uint8_t t216 = (t214 < t215);
                if (!t216) {
                    goto gm_lb23;
                }
                {
                    void * t217 = GM_LD(void *, ((uint8_t *)&gm_l26));
                    uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                    uint64_t t219 = gm_l27;
                    {
                        {
                            gm_thpdbp3q7rdrc t220 = GM_LD(gm_thpdbp3q7rdrc, (((uint8_t *)t217) + (uintptr_t)t219 * 16));
                            gm_l28 = t220;
                            uint32_t t221 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                            uint32_t t222 = gm_l25;
                            uint8_t t223 = (!(t221 == t222));
                            if (t223) {
                                uint32_t t224 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                gm_l25 = t224;
                                uint32_t t225 = GM_LD(uint32_t, (((uint8_t *)&F.l24) + 72));
                                uint32_t r226; bool o227 = __builtin_add_overflow(t225, ((uint32_t)1ULL), &r226);
                                if (o227) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 278, 13);
                                uint32_t t228 = r226;
                                GM_ST(uint32_t, (((uint8_t *)&F.l24) + 72), t228);
                                void * t229 = gm_l1;
                                uint32_t t230 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                gm_t9qkh0rsooc8d t231 = gm_f_phi_type_vjj049l(t229, t230);
                                GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l24) + 76), t231);
                                void * t232 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint32_t t234 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                if ((uintptr_t)t234 >= (uintptr_t)(t233)) gm_trap_index((uintptr_t)t234, t233, gm_srckdgk7g9hikg0, 280, 24);
                                uint32_t t235 = GM_LD(uint32_t, (((uint8_t *)t232) + (uintptr_t)t234 * 4));
                                uint64_t t236 = (uint64_t)t235;
                                gm_l29 = t236;
                                {
                                    for (;;) {
                                        uint64_t t238 = gm_l29;
                                        void * t239 = F.l0;
                                        uint64_t t240 = GM_LD(uint64_t, ((((uint8_t *)t239) + 56) + 8));
                                        uint8_t t241 = (t238 < t240);
                                        if (!t241) {
                                            goto gm_lb28;
                                        }
                                        void * t242 = F.l0;
                                        void * t243 = GM_LD(void *, (((uint8_t *)t242) + 56));
                                        uint64_t t244 = GM_LD(uint64_t, ((((uint8_t *)t242) + 56) + 8));
                                        uint64_t t245 = gm_l29;
                                        if ((uintptr_t)t245 >= (uintptr_t)(t244)) gm_trap_index((uintptr_t)t245, t244, gm_srckdgk7g9hikg0, 281, 38);
                                        uint32_t t246 = GM_LD(uint32_t, (((uint8_t *)t243) + (uintptr_t)t245 * 12));
                                        uint32_t t247 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                        uint8_t t248 = ((t246 == t247));
                                        if (!t248) {
                                            goto gm_lb28;
                                        }
                                        {
                                            void * t249 = GM_LD(void *, (((uint8_t *)&F.l24) + 56));
                                            uint64_t t250 = GM_LD(uint64_t, ((((uint8_t *)&F.l24) + 56) + 8));
                                            void * t251 = F.l0;
                                            void * t252 = GM_LD(void *, (((uint8_t *)t251) + 56));
                                            uint64_t t253 = GM_LD(uint64_t, ((((uint8_t *)t251) + 56) + 8));
                                            uint64_t t254 = gm_l29;
                                            if ((uintptr_t)t254 >= (uintptr_t)(t253)) gm_trap_index((uintptr_t)t254, t253, gm_srckdgk7g9hikg0, 282, 26);
                                            uint32_t t255 = GM_LD(uint32_t, ((((uint8_t *)t252) + (uintptr_t)t254 * 12) + 4));
                                            if ((uintptr_t)t255 >= (uintptr_t)(t250)) gm_trap_index((uintptr_t)t255, t250, gm_srckdgk7g9hikg0, 282, 17);
                                            uint32_t t256 = GM_LD(uint32_t, (((uint8_t *)&F.l24) + 72));
                                            GM_ST(uint32_t, (((uint8_t *)t249) + (uintptr_t)t255 * 4), t256);
                                            void * t257 = GM_LD(void *, (((uint8_t *)&F.l24) + 40));
                                            uint64_t t258 = GM_LD(uint64_t, ((((uint8_t *)&F.l24) + 40) + 8));
                                            void * t259 = F.l0;
                                            void * t260 = GM_LD(void *, (((uint8_t *)t259) + 56));
                                            uint64_t t261 = GM_LD(uint64_t, ((((uint8_t *)t259) + 56) + 8));
                                            uint64_t t262 = gm_l29;
                                            if ((uintptr_t)t262 >= (uintptr_t)(t261)) gm_trap_index((uintptr_t)t262, t261, gm_srckdgk7g9hikg0, 283, 23);
                                            uint32_t t263 = GM_LD(uint32_t, ((((uint8_t *)t260) + (uintptr_t)t262 * 12) + 4));
                                            if ((uintptr_t)t263 >= (uintptr_t)(t258)) gm_trap_index((uintptr_t)t263, t258, gm_srckdgk7g9hikg0, 283, 17);
                                            void * t264 = F.l0;
                                            void * t265 = GM_LD(void *, (((uint8_t *)t264) + 56));
                                            uint64_t t266 = GM_LD(uint64_t, ((((uint8_t *)t264) + 56) + 8));
                                            uint64_t t267 = gm_l29;
                                            if ((uintptr_t)t267 >= (uintptr_t)(t266)) gm_trap_index((uintptr_t)t267, t266, gm_srckdgk7g9hikg0, 283, 42);
                                            uint32_t t268 = GM_LD(uint32_t, ((((uint8_t *)t265) + (uintptr_t)t267 * 12) + 8));
                                            GM_ST(uint32_t, (((uint8_t *)t257) + (uintptr_t)t263 * 4), t268);
                                            uint64_t t269 = gm_l29;
                                            uint64_t r270; bool o271 = __builtin_add_overflow(t269, ((uint64_t)1ULL), &r270);
                                            if (o271) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 284, 17);
                                            uint64_t t272 = r270;
                                            gm_l29 = t272;
                                        }
gm_lb30:;
                                    }
                                }
gm_lb28:;
                            }
                            uint32_t t273 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 12));
                            uint8_t t274 = (!(t273 == ((uint32_t)4294967295ULL)));
                            if (t274) {
                                void * t275 = (void *)((uint8_t *)&F.l24);
                                uint32_t t276 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                                uint32_t t277 = gm_f_value_after_imta5m0_s8bq5vr((void *)NULL, cx, NULL, t275, t276);
                                if (gm_unw.kind) {
                                    goto gm_ll213;
                                }
                                gm_l30 = t277;
                            } else {
                                void * t278 = (void *)((uint8_t *)&F.l24);
                                uint32_t t279 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                                uint32_t t280 = gm_f_value_before_a0ti60b_s8bq5vr((void *)NULL, cx, NULL, t278, t279);
                                if (gm_unw.kind) {
                                    goto gm_ll213;
                                }
                                gm_l30 = t280;
                            }
                            void * t281 = gm_l1;
                            void * t282 = GM_LD(void *, (((uint8_t *)t281) + 8));
                            uint64_t t283 = GM_LD(uint64_t, ((((uint8_t *)t281) + 8) + 8));
                            uint32_t t284 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 4));
                            if ((uintptr_t)t284 >= (uintptr_t)(t283)) gm_trap_index((uintptr_t)t284, t283, gm_srckdgk7g9hikg0, 288, 15);
                            void * t285 = (void *)(((uint8_t *)t282) + (uintptr_t)t284 * 40);
                            gm_l31 = t285;
                            uint32_t t286 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 12));
                            uint8_t t287 = (!(t286 == ((uint32_t)4294967295ULL)));
                            if (t287) {
                                void * t288 = gm_l1;
                                void * t289 = GM_LD(void *, (((uint8_t *)t288) + 48));
                                uint64_t t290 = GM_LD(uint64_t, ((((uint8_t *)t288) + 48) + 8));
                                void * t291 = gm_l31;
                                uint32_t t292 = GM_LD(uint32_t, (((uint8_t *)t291) + 20));
                                uint32_t t293 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 12));
                                uint32_t r294; bool o295 = __builtin_add_overflow(t292, t293, &r294);
                                if (o295) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 290, 20);
                                uint32_t t296 = r294;
                                if ((uintptr_t)t296 >= (uintptr_t)(t290)) gm_trap_index((uintptr_t)t296, t290, gm_srckdgk7g9hikg0, 290, 13);
                                uint32_t t297 = gm_l30;
                                GM_ST(uint32_t, (((uint8_t *)t289) + (uintptr_t)t296 * 4), t297);
                                goto gm_lb25;
                            }
                            uint32_t t298 = gm_l30;
                            uint8_t t299 = ((t298 == ((uint32_t)4294967295ULL)));
                            if (t299) {
                                void * t300 = gm_l1;
                                gm_t9qkh0rsooc8d t301 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l24) + 76));
                                uint8_t t302 = gm_f_is_float_mt_r8s24bo(t301);
                                if (t302) {
                                    gm_t9qkh0rsooc8d t303;
                                    GM_ST(uint8_t, ((uint8_t *)&t303 + 0), ((uint8_t)2ULL));
                                    gm_l37 = t303;
                                } else {
                                    gm_t9qkh0rsooc8d t304;
                                    GM_ST(uint8_t, ((uint8_t *)&t304 + 0), ((uint8_t)1ULL));
                                    gm_l37 = t304;
                                }
                                gm_t9qkh0rsooc8d t305 = gm_l37;
                                gm_t9qkh0rsooc8d t306 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l24) + 76));
                                gm_t9qkh0rsooc8d t307 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t308 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                gm_tv02ib90236ti t309;
                                GM_ST(uint8_t, (uint8_t *)&t309 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t309 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t309 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t309 + 0), t305);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t309 + 1), t306);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t309 + 2), t307);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t309 + 3), t308);
                                GM_ST(uint8_t, ((uint8_t *)&t309 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t309 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t309 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t309 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t309 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t309 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t309 + 32), ((int64_t)0LL));
                                uint32_t t310 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t300, &t309);
                                if (gm_unw.kind) {
                                    goto gm_ll213;
                                }
                                gm_l30 = t310;
                                void * t311 = gm_l1;
                                void * t312 = GM_LD(void *, (((uint8_t *)t311) + 88));
                                uint64_t t313 = GM_LD(uint64_t, ((((uint8_t *)t311) + 88) + 8));
                                void * t314 = gm_l1;
                                void * t315 = GM_LD(void *, (((uint8_t *)t314) + 128));
                                uint64_t t316 = GM_LD(uint64_t, ((((uint8_t *)t314) + 128) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t316)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t316, gm_srckdgk7g9hikg0, 296, 22);
                                uint32_t t317 = GM_LD(uint32_t, (((uint8_t *)t315) + (uintptr_t)((uint64_t)0ULL) * 4));
                                if ((uintptr_t)t317 >= (uintptr_t)(t313)) gm_trap_index((uintptr_t)t317, t313, gm_srckdgk7g9hikg0, 296, 13);
                                void * t318 = (void *)(((uint8_t *)t312) + (uintptr_t)t317 * 88);
                                uint32_t t319 = gm_l30;
                                gm_b0_1 t320 = gm_f_insert_d2f3mei_s8bq5vr((void *)NULL, cx, NULL, t318, ((uint64_t)0ULL), t319);
                                if (gm_unw.kind) {
                                    goto gm_ll213;
                                }
                                void * t321 = gm_l1;
                                void * t322 = GM_LD(void *, (((uint8_t *)t321) + 8));
                                uint64_t t323 = GM_LD(uint64_t, ((((uint8_t *)t321) + 8) + 8));
                                uint32_t t324 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 4));
                                if ((uintptr_t)t324 >= (uintptr_t)(t323)) gm_trap_index((uintptr_t)t324, t323, gm_srckdgk7g9hikg0, 297, 18);
                                void * t325 = (void *)(((uint8_t *)t322) + (uintptr_t)t324 * 40);
                                gm_l31 = t325;
                            }
                            void * t326 = gm_l31;
                            uint32_t t327 = GM_LD(uint32_t, (((uint8_t *)t326) + 8));
                            uint32_t t328 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                            uint8_t t329 = ((t327 == t328));
                            if (t329) {
                                void * t330 = gm_l31;
                                uint32_t t331 = gm_l30;
                                GM_ST(uint32_t, (((uint8_t *)t330) + 8), t331);
                            }
                            void * t332 = gm_l31;
                            uint32_t t333 = GM_LD(uint32_t, (((uint8_t *)t332) + 12));
                            uint32_t t334 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                            uint8_t t335 = ((t333 == t334));
                            if (t335) {
                                void * t336 = gm_l31;
                                uint32_t t337 = gm_l30;
                                GM_ST(uint32_t, (((uint8_t *)t336) + 12), t337);
                            }
                            {
                                {
                                    void * t338 = gm_l31;
                                    uint32_t t339 = GM_LD(uint32_t, (((uint8_t *)t338) + 16));
                                    uint32_t t340 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                    uint8_t t341 = ((t339 == t340));
                                    if (!t341) {
                                        goto gm_lb32;
                                    }
                                    void * t342 = gm_l31;
                                    gm_t9qkh0rsooc8d t343 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t342));
                                    uint8_t t344 = GM_LD(uint8_t, (((uint8_t *)&t343) + 0));
                                    uint8_t t345 = (uint8_t)(!(t344 == ((uint8_t)77ULL)));
                                    if (!t345) {
                                        goto gm_lb32;
                                    }
                                    void * t346 = gm_l31;
                                    uint32_t t347 = gm_l30;
                                    gm_t9qkh0rsooc8d t348;
                                    GM_ST(uint8_t, ((uint8_t *)&t348 + 0), ((uint8_t)77ULL));
                                    GM_ST(uint32_t, (((uint8_t *)t346) + 16), t347);
                                    goto gm_lb31;
                                }
gm_lb32:;
                            }
gm_lb31:;
                            void * t349 = gm_l31;
                            gm_t9qkh0rsooc8d t350 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t349));
                            uint8_t t351 = gm_f_has_args_f3uehb5(t350);
                            if (t351) {
                                void * t352 = gm_l31;
                                uint32_t t353 = GM_LD(uint32_t, (((uint8_t *)t352) + 20));
                                gm_l33 = t353;
                                void * t354 = gm_l31;
                                uint32_t t355 = GM_LD(uint32_t, (((uint8_t *)t354) + 20));
                                void * t356 = gm_l31;
                                uint32_t t357 = GM_LD(uint32_t, (((uint8_t *)t356) + 24));
                                uint32_t r358; bool o359 = __builtin_add_overflow(t355, t357, &r358);
                                if (o359) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 302, 43);
                                uint32_t t360 = r358;
                                gm_l32 = t360;
                                {
                                    for (;;) {
                                        uint32_t t362 = gm_l33;
                                        uint32_t t363 = gm_l32;
                                        uint8_t t364 = (t362 < t363);
                                        if (!t364) {
                                            goto gm_lb33;
                                        }
                                        {
                                            {
                                                {
                                                    uint32_t t365 = gm_l33;
                                                    gm_l34 = t365;
                                                    {
                                                        {
                                                            void * t366 = gm_l1;
                                                            void * t367 = GM_LD(void *, (((uint8_t *)t366) + 48));
                                                            uint64_t t368 = GM_LD(uint64_t, ((((uint8_t *)t366) + 48) + 8));
                                                            uint32_t t369 = gm_l34;
                                                            if ((uintptr_t)t369 >= (uintptr_t)(t368)) gm_trap_index((uintptr_t)t369, t368, gm_srckdgk7g9hikg0, 302, 58);
                                                            uint32_t t370 = GM_LD(uint32_t, (((uint8_t *)t367) + (uintptr_t)t369 * 4));
                                                            uint32_t t371 = (uint32_t)~((uint32_t)3758096384ULL);
                                                            uint32_t t372 = (uint32_t)(t370 & t371);
                                                            uint32_t t373 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                                            uint8_t t374 = ((t372 == t373));
                                                            if (!t374) {
                                                                goto gm_lb39;
                                                            }
                                                            void * t375 = gm_l1;
                                                            void * t376 = GM_LD(void *, (((uint8_t *)t375) + 48));
                                                            uint64_t t377 = GM_LD(uint64_t, ((((uint8_t *)t375) + 48) + 8));
                                                            uint32_t t378 = gm_l34;
                                                            if ((uintptr_t)t378 >= (uintptr_t)(t377)) gm_trap_index((uintptr_t)t378, t377, gm_srckdgk7g9hikg0, 302, 92);
                                                            uint32_t t379 = GM_LD(uint32_t, (((uint8_t *)t376) + (uintptr_t)t378 * 4));
                                                            uint8_t t380 = (!(t379 == ((uint32_t)4294967295ULL)));
                                                            if (!t380) {
                                                                goto gm_lb39;
                                                            }
                                                            void * t381 = gm_l1;
                                                            void * t382 = GM_LD(void *, (((uint8_t *)t381) + 48));
                                                            uint64_t t383 = GM_LD(uint64_t, ((((uint8_t *)t381) + 48) + 8));
                                                            uint32_t t384 = gm_l34;
                                                            if ((uintptr_t)t384 >= (uintptr_t)(t383)) gm_trap_index((uintptr_t)t384, t383, gm_srckdgk7g9hikg0, 302, 116);
                                                            uint32_t t385 = gm_l30;
                                                            void * t386 = gm_l1;
                                                            void * t387 = GM_LD(void *, (((uint8_t *)t386) + 48));
                                                            uint64_t t388 = GM_LD(uint64_t, ((((uint8_t *)t386) + 48) + 8));
                                                            uint32_t t389 = gm_l34;
                                                            if ((uintptr_t)t389 >= (uintptr_t)(t388)) gm_trap_index((uintptr_t)t389, t388, gm_srckdgk7g9hikg0, 302, 133);
                                                            uint32_t t390 = GM_LD(uint32_t, (((uint8_t *)t387) + (uintptr_t)t389 * 4));
                                                            uint32_t t391 = (uint32_t)(t390 & ((uint32_t)3758096384ULL));
                                                            uint32_t t392 = (uint32_t)(t385 | t391);
                                                            GM_ST(uint32_t, (((uint8_t *)t382) + (uintptr_t)t384 * 4), t392);
                                                            goto gm_lb38;
                                                        }
gm_lb39:;
                                                    }
gm_lb38:;
                                                    goto gm_lb36;
                                                }
gm_lb37:;
                                                gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 302, 29);
                                            }
gm_lb36:;
                                        }
gm_lb35:;
                                        uint32_t t393 = gm_l33;
                                        uint32_t t394 = (uint32_t)((uint32_t)t393 + (uint32_t)((uint32_t)1ULL));
                                        gm_l33 = t394;
                                    }
                                }
gm_lb33:;
                            }
                            goto gm_lb26;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 275, 5);
                    }
gm_lb26:;
                }
gm_lb25:;
                uint64_t t395 = gm_l27;
                uint64_t t396 = (uint64_t)((uint64_t)t395 + (uint64_t)((uint64_t)1ULL));
                gm_l27 = t396;
            }
        }
        goto gm_ls397;
gm_ll213:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb23; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb25; }
        }
        goto gm_lad;
gm_ls397:;
gm_lb23:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_join_copies_h5qldds_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_join_copies_h5qldds F;
    void * gm_l1; /* f */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    gm_tl874t2atnlh3 gm_l8; /* d */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    void * gm_l16; /* i */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* k */
    uint32_t gm_l21; /* p */
    uint32_t gm_l22; /* x */
    uint64_t gm_l23; /* m */
    uint32_t gm_l25; /* last */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_thpdbp3q7rdrc gm_l28; /* r */
    uint64_t gm_l29; /* k */
    uint32_t gm_l30; /* x */
    void * gm_l31; /* i */
    uint32_t gm_l32; /* <tmp> */
    uint32_t gm_l33; /* <tmp> */
    uint32_t gm_l34; /* k */
    GM_STACK_CHECK(&F, 2692u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_tkb8hpcqf70t1 gm_l35;
    gm_tn68el8d14vku gm_l36;
    gm_t9qkh0rsooc8d gm_l37;
    {
        void * t41 = F.l0;
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        gm_l1 = t42;
        void * t43 = gm_l1;
        gm_b0_1 t44 = gm_f_update_preds_3o2akde_sso7d0d((void *)NULL, cx, NULL, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t45 = F.l0;
        uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 56) + 8));
        uint8_t t47 = ((t46 == ((uint64_t)0ULL)));
        if (t47) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t48 = gm_l1;
        uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t48) + 8) + 8));
        gm_l2 = t49;
        void * t50 = F.l0;
        gm_b16_8 t51 = GM_LD(gm_b16_8, (((uint8_t *)t50) + 56));
        gm_closure t52 = ((gm_closure){GM_PTR_TAG(gm_f_fn_31aq2j6), NULL, cx});
        gm_f_sort_by_qadf6qg(t51, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t53 = gm_l2;
        gm_b16_8 t54 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t53, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kh2k139ai52)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t54;
        uint64_t t55 = gm_l2;
        gm_b16_8 t56 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t55, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_koi7tji8th6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t56;
        void * t57 = F.l0;
        gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)t57) + 56));
        gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
        gm_l5 = t59;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t61 = gm_l6;
                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t63 = (t61 < t62);
                if (!t63) {
                    goto gm_lb1;
                }
                {
                    uint64_t t64 = gm_l6;
                    void * t65 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t67 = gm_l6;
                    gm_tl874t2atnlh3 t68 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t65) + (uintptr_t)t67 * 12));
                    GM_ST(uint32_t, (uint8_t *)&gm_l35 + 20, 0);
                    GM_ST(uint64_t, ((uint8_t *)&gm_l35 + 0), t64);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l35 + 8), t68);
                    {
                        {
                            uint64_t t69 = GM_LD(uint64_t, ((uint8_t *)&gm_l35));
                            gm_l7 = t69;
                            gm_tl874t2atnlh3 t70 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l35) + 8));
                            gm_l8 = t70;
                            void * t71 = GM_LD(void *, ((uint8_t *)&F.l3));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                            uint32_t t73 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                            if ((uintptr_t)t73 >= (uintptr_t)(t72)) gm_trap_index((uintptr_t)t73, t72, gm_srckdgk7g9hikg0, 251, 12);
                            uint32_t t74 = GM_LD(uint32_t, (((uint8_t *)t71) + (uintptr_t)t73 * 4));
                            uint8_t t75 = ((t74 == ((uint32_t)4294967295ULL)));
                            if (t75) {
                                void * t76 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint32_t t78 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                                if ((uintptr_t)t78 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t78, t77, gm_srckdgk7g9hikg0, 251, 33);
                                uint64_t t79 = gm_l7;
                                if (!((uint64_t)(t79) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 251, 46);
                                uint32_t t80 = (uint32_t)t79;
                                GM_ST(uint32_t, (((uint8_t *)t76) + (uintptr_t)t78 * 4), t80);
                            }
                            uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
                            uint32_t t82 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                            uint8_t t83 = ((t81 == t82));
                            if (t83) {
                                void * t84 = GM_LD(void *, ((uint8_t *)&F.l4));
                                uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                uint32_t t86 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                                if ((uintptr_t)t86 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t86, t85, gm_srckdgk7g9hikg0, 252, 27);
                                uint32_t t87 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
                                GM_ST(uint32_t, (((uint8_t *)t84) + (uintptr_t)t86 * 4), t87);
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 250, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t88 = gm_l6;
                uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t89;
            }
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t90;
        gm_f_list_crb3gbl_sso7d0d((void *)&t90, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t90;
        void * t91 = gm_l1;
        gm_b16_8 t92 = GM_LD(gm_b16_8, (((uint8_t *)t91) + 128));
        gm_l10 = t92;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t94 = gm_l11;
                uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t96 = (t94 < t95);
                if (!t96) {
                    goto gm_lb6;
                }
                {
                    void * t97 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t99 = gm_l11;
                    {
                        {
                            uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)t97) + (uintptr_t)t99 * 4));
                            F.l12 = t100;
                            void * t101 = gm_l1;
                            void * t102 = GM_LD(void *, (((uint8_t *)t101) + 88));
                            uint64_t t103 = GM_LD(uint64_t, ((((uint8_t *)t101) + 88) + 8));
                            uint32_t t104 = F.l12;
                            if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srckdgk7g9hikg0, 258, 18);
                            gm_b16_8 t105 = GM_LD(gm_b16_8, (((uint8_t *)t102) + (uintptr_t)t104 * 88));
                            gm_l13 = t105;
                            gm_l14 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t107 = gm_l14;
                                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint8_t t109 = (t107 < t108);
                                    if (!t109) {
                                        goto gm_lb11;
                                    }
                                    {
                                        void * t110 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                        uint64_t t112 = gm_l14;
                                        {
                                            {
                                                uint32_t t113 = GM_LD(uint32_t, (((uint8_t *)t110) + (uintptr_t)t112 * 4));
                                                F.l15 = t113;
                                                void * t114 = gm_l1;
                                                void * t115 = GM_LD(void *, (((uint8_t *)t114) + 8));
                                                uint64_t t116 = GM_LD(uint64_t, ((((uint8_t *)t114) + 8) + 8));
                                                uint32_t t117 = F.l15;
                                                if ((uintptr_t)t117 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t117, t116, gm_srckdgk7g9hikg0, 259, 19);
                                                void * t118 = (void *)(((uint8_t *)t115) + (uintptr_t)t117 * 40);
                                                gm_l16 = t118;
                                                gm_closure t119 = ((gm_closure){(void *)gm_f_note_d8t9vko, (void *)&F.h, cx});
                                                F.l17 = t119;
                                                void * t120 = gm_l16;
                                                gm_t9qkh0rsooc8d t121 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t120));
                                                uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&t121) + 0));
                                                uint8_t t123 = (uint8_t)((t122 == ((uint8_t)7ULL)));
                                                gm_t9qkh0rsooc8d t124;
                                                GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)7ULL));
                                                if (t123) {
                                                    void * t125 = gm_l1;
                                                    void * t126 = GM_LD(void *, (((uint8_t *)t125) + 88));
                                                    uint64_t t127 = GM_LD(uint64_t, ((((uint8_t *)t125) + 88) + 8));
                                                    uint32_t t128 = F.l12;
                                                    if ((uintptr_t)t128 >= (uintptr_t)(t127)) gm_trap_index((uintptr_t)t128, t127, gm_srckdgk7g9hikg0, 262, 39);
                                                    gm_b16_8 t129 = GM_LD(gm_b16_8, ((((uint8_t *)t126) + (uintptr_t)t128 * 88) + 40));
                                                    gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&t129));
                                                    gm_l18 = t130;
                                                    gm_l19 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t132 = gm_l19;
                                                            uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                            uint8_t t134 = (t132 < t133);
                                                            if (!t134) {
                                                                goto gm_lb16;
                                                            }
                                                            {
                                                                uint64_t t135 = gm_l19;
                                                                void * t136 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                                                uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                                uint64_t t138 = gm_l19;
                                                                uint32_t t139 = GM_LD(uint32_t, (((uint8_t *)t136) + (uintptr_t)t138 * 4));
                                                                gm_tn68el8d14vku t140;
                                                                GM_ST(uint32_t, (uint8_t *)&t140 + 12, 0);
                                                                GM_ST(uint64_t, ((uint8_t *)&t140 + 0), t135);
                                                                GM_ST(uint32_t, ((uint8_t *)&t140 + 8), t139);
                                                                gm_l36 = t140;
                                                                {
                                                                    {
                                                                        uint64_t t141 = GM_LD(uint64_t, ((uint8_t *)&gm_l36));
                                                                        gm_l20 = t141;
                                                                        uint32_t t142 = GM_LD(uint32_t, (((uint8_t *)&gm_l36) + 8));
                                                                        gm_l21 = t142;
                                                                        void * t143 = gm_l1;
                                                                        void * t144 = GM_LD(void *, (((uint8_t *)t143) + 48));
                                                                        uint64_t t145 = GM_LD(uint64_t, ((((uint8_t *)t143) + 48) + 8));
                                                                        void * t146 = gm_l16;
                                                                        uint32_t t147 = GM_LD(uint32_t, (((uint8_t *)t146) + 20));
                                                                        uint64_t t148 = gm_l20;
                                                                        if (!((uint64_t)(t148) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 263, 39);
                                                                        uint32_t t149 = (uint32_t)t148;
                                                                        uint32_t r150; bool o151 = __builtin_add_overflow(t147, t149, &r150);
                                                                        if (o151) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 263, 33);
                                                                        uint32_t t152 = r150;
                                                                        if ((uintptr_t)t152 >= (uintptr_t)(t145)) gm_trap_index((uintptr_t)t152, t145, gm_srckdgk7g9hikg0, 263, 26);
                                                                        uint32_t t153 = GM_LD(uint32_t, (((uint8_t *)t144) + (uintptr_t)t152 * 4));
                                                                        gm_l22 = t153;
                                                                        {
                                                                            {
                                                                                uint32_t t154 = gm_l22;
                                                                                uint8_t t155 = (!(t154 == ((uint32_t)4294967295ULL)));
                                                                                if (!t155) {
                                                                                    goto gm_lb22;
                                                                                }
                                                                                void * t156 = GM_LD(void *, ((uint8_t *)&F.l3));
                                                                                uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                                                                uint32_t t158 = gm_l22;
                                                                                if ((uintptr_t)t158 >= (uintptr_t)(t157)) gm_trap_index((uintptr_t)t158, t157, gm_srckdgk7g9hikg0, 264, 42);
                                                                                uint32_t t159 = GM_LD(uint32_t, (((uint8_t *)t156) + (uintptr_t)t158 * 4));
                                                                                uint8_t t160 = (!(t159 == ((uint32_t)4294967295ULL)));
                                                                                if (!t160) {
                                                                                    goto gm_lb22;
                                                                                }
                                                                                void * t161 = F.l0;
                                                                                void * t162 = GM_LD(void *, (((uint8_t *)t161) + 8));
                                                                                uint64_t t163 = GM_LD(uint64_t, ((((uint8_t *)t161) + 8) + 8));
                                                                                void * t164 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                                                uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                                                uint32_t t166 = gm_l22;
                                                                                if ((uintptr_t)t166 >= (uintptr_t)(t165)) gm_trap_index((uintptr_t)t166, t165, gm_srckdgk7g9hikg0, 264, 74);
                                                                                uint32_t t167 = GM_LD(uint32_t, (((uint8_t *)t164) + (uintptr_t)t166 * 4));
                                                                                if ((uintptr_t)t167 >= (uintptr_t)(t163)) gm_trap_index((uintptr_t)t167, t163, gm_srckdgk7g9hikg0, 264, 67);
                                                                                uint32_t t168 = GM_LD(uint32_t, (((uint8_t *)t162) + (uintptr_t)t167 * 4));
                                                                                void * t169 = F.l0;
                                                                                void * t170 = GM_LD(void *, (((uint8_t *)t169) + 8));
                                                                                uint64_t t171 = GM_LD(uint64_t, ((((uint8_t *)t169) + 8) + 8));
                                                                                uint32_t t172 = gm_l21;
                                                                                if ((uintptr_t)t172 >= (uintptr_t)(t171)) gm_trap_index((uintptr_t)t172, t171, gm_srckdgk7g9hikg0, 264, 90);
                                                                                uint32_t t173 = GM_LD(uint32_t, (((uint8_t *)t170) + (uintptr_t)t172 * 4));
                                                                                uint8_t t174 = (!(t168 == t173));
                                                                                if (!t174) {
                                                                                    goto gm_lb22;
                                                                                }
                                                                                void * t175 = (void *)((uint8_t *)&F.l9);
                                                                                uint32_t t176 = gm_l22;
                                                                                uint32_t t177 = F.l15;
                                                                                uint32_t t178 = gm_l21;
                                                                                uint64_t t179 = gm_l20;
                                                                                if (!((uint64_t)(t179) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 264, 147);
                                                                                uint32_t t180 = (uint32_t)t179;
                                                                                gm_thpdbp3q7rdrc t181;
                                                                                GM_ST(uint32_t, ((uint8_t *)&t181 + 0), t176);
                                                                                GM_ST(uint32_t, ((uint8_t *)&t181 + 4), t177);
                                                                                GM_ST(uint32_t, ((uint8_t *)&t181 + 8), t178);
                                                                                GM_ST(uint32_t, ((uint8_t *)&t181 + 12), t180);
                                                                                gm_b0_1 t182 = gm_f_push_kcsrotf_sso7d0d((void *)NULL, cx, NULL, t175, t181);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll131;
                                                                                }
                                                                                goto gm_lb21;
                                                                            }
gm_lb22:;
                                                                        }
gm_lb21:;
                                                                        goto gm_lb19;
                                                                    }
gm_lb20:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 262, 17);
                                                                }
gm_lb19:;
                                                            }
gm_lb18:;
                                                            uint64_t t183 = gm_l19;
                                                            uint64_t t184 = (uint64_t)((uint64_t)t183 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l19 = t184;
                                                        }
                                                    }
                                                    goto gm_ls185;
gm_ll131:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb16; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb18; }
                                                    }
                                                    goto gm_ll106;
gm_ls185:;
gm_lb16:;
                                                } else {
                                                    void * t186 = gm_l1;
                                                    void * t187 = gm_l16;
                                                    gm_closure t188 = ((gm_closure){(void *)gm_f_fn_su0pj4s, (void *)&F.h, cx});
                                                    gm_b0_1 t189 = gm_f_for_each_operand_9ckpchc_sso7d0d((void *)NULL, cx, NULL, t186, t187, t188);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll106;
                                                    }
                                                }
                                                goto gm_lb14;
                                            }
gm_lb15:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 258, 9);
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    uint64_t t190 = gm_l14;
                                    uint64_t t191 = (uint64_t)((uint64_t)t190 + (uint64_t)((uint64_t)1ULL));
                                    gm_l14 = t191;
                                }
                            }
                            goto gm_ls192;
gm_ll106:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb11; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb13; }
                            }
                            goto gm_ll93;
gm_ls192:;
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 257, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t193 = gm_l11;
                uint64_t t194 = (uint64_t)((uint64_t)t193 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t194;
            }
        }
        goto gm_ls195;
gm_ll93:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls195:;
gm_lb6:;
    }
    {
        gm_b16_8 t196 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_closure t197 = ((gm_closure){GM_PTR_TAG(gm_f_fn_g9qd1in), NULL, cx});
        gm_f_sort_by_rs1hlo7(t196, t197);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t198 = gm_l1;
        uint64_t t199 = GM_LD(uint64_t, ((((uint8_t *)t198) + 88) + 8));
        gm_l23 = t199;
        void * t200 = gm_l1;
        uint64_t t201 = gm_l23;
        gm_b16_8 t202 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t201, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k6plhjms6le)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t203 = gm_l23;
        gm_b16_8 t204 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t203, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kas587l5b24)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t205 = gm_l23;
        gm_b16_8 t206 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t205, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klb4tqk5e4s)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t207 = gm_l23;
        gm_b16_8 t208 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t207, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k8jj7v26652)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9qkh0rsooc8d t209 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_3));
        gm_trqfvmjtt4sij t210;
        gm_f_list_go2qg0b_sso7d0d((void *)&t210, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6elvmpssnitp t211;
        GM_ST(uint8_t, (uint8_t *)&t211 + 77, 0);
        GM_ST(uint16_t, (uint8_t *)&t211 + 78, 0);
        GM_ST(void *, ((uint8_t *)&t211 + 0), t200);
        GM_ST(gm_b16_8, ((uint8_t *)&t211 + 8), t202);
        GM_ST(gm_b16_8, ((uint8_t *)&t211 + 24), t204);
        GM_ST(gm_b16_8, ((uint8_t *)&t211 + 40), t206);
        GM_ST(gm_b16_8, ((uint8_t *)&t211 + 56), t208);
        GM_ST(uint32_t, ((uint8_t *)&t211 + 72), ((uint32_t)0ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t211 + 76), t209);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t211 + 80), t210);
        F.l24 = t211;
        gm_l25 = ((uint32_t)4294967295ULL);
        gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_l26 = t212;
        gm_l27 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t214 = gm_l27;
                uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                uint8_t t216 = (t214 < t215);
                if (!t216) {
                    goto gm_lb23;
                }
                {
                    void * t217 = GM_LD(void *, ((uint8_t *)&gm_l26));
                    uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                    uint64_t t219 = gm_l27;
                    {
                        {
                            gm_thpdbp3q7rdrc t220 = GM_LD(gm_thpdbp3q7rdrc, (((uint8_t *)t217) + (uintptr_t)t219 * 16));
                            gm_l28 = t220;
                            uint32_t t221 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                            uint32_t t222 = gm_l25;
                            uint8_t t223 = (!(t221 == t222));
                            if (t223) {
                                uint32_t t224 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                gm_l25 = t224;
                                uint32_t t225 = GM_LD(uint32_t, (((uint8_t *)&F.l24) + 72));
                                uint32_t r226; bool o227 = __builtin_add_overflow(t225, ((uint32_t)1ULL), &r226);
                                if (o227) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 278, 13);
                                uint32_t t228 = r226;
                                GM_ST(uint32_t, (((uint8_t *)&F.l24) + 72), t228);
                                void * t229 = gm_l1;
                                uint32_t t230 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                gm_t9qkh0rsooc8d t231 = gm_f_phi_type_vjj049l(t229, t230);
                                GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l24) + 76), t231);
                                void * t232 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint32_t t234 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                if ((uintptr_t)t234 >= (uintptr_t)(t233)) gm_trap_index((uintptr_t)t234, t233, gm_srckdgk7g9hikg0, 280, 24);
                                uint32_t t235 = GM_LD(uint32_t, (((uint8_t *)t232) + (uintptr_t)t234 * 4));
                                uint64_t t236 = (uint64_t)t235;
                                gm_l29 = t236;
                                {
                                    for (;;) {
                                        uint64_t t238 = gm_l29;
                                        void * t239 = F.l0;
                                        uint64_t t240 = GM_LD(uint64_t, ((((uint8_t *)t239) + 56) + 8));
                                        uint8_t t241 = (t238 < t240);
                                        if (!t241) {
                                            goto gm_lb28;
                                        }
                                        void * t242 = F.l0;
                                        void * t243 = GM_LD(void *, (((uint8_t *)t242) + 56));
                                        uint64_t t244 = GM_LD(uint64_t, ((((uint8_t *)t242) + 56) + 8));
                                        uint64_t t245 = gm_l29;
                                        if ((uintptr_t)t245 >= (uintptr_t)(t244)) gm_trap_index((uintptr_t)t245, t244, gm_srckdgk7g9hikg0, 281, 38);
                                        uint32_t t246 = GM_LD(uint32_t, (((uint8_t *)t243) + (uintptr_t)t245 * 12));
                                        uint32_t t247 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                        uint8_t t248 = ((t246 == t247));
                                        if (!t248) {
                                            goto gm_lb28;
                                        }
                                        {
                                            void * t249 = GM_LD(void *, (((uint8_t *)&F.l24) + 56));
                                            uint64_t t250 = GM_LD(uint64_t, ((((uint8_t *)&F.l24) + 56) + 8));
                                            void * t251 = F.l0;
                                            void * t252 = GM_LD(void *, (((uint8_t *)t251) + 56));
                                            uint64_t t253 = GM_LD(uint64_t, ((((uint8_t *)t251) + 56) + 8));
                                            uint64_t t254 = gm_l29;
                                            if ((uintptr_t)t254 >= (uintptr_t)(t253)) gm_trap_index((uintptr_t)t254, t253, gm_srckdgk7g9hikg0, 282, 26);
                                            uint32_t t255 = GM_LD(uint32_t, ((((uint8_t *)t252) + (uintptr_t)t254 * 12) + 4));
                                            if ((uintptr_t)t255 >= (uintptr_t)(t250)) gm_trap_index((uintptr_t)t255, t250, gm_srckdgk7g9hikg0, 282, 17);
                                            uint32_t t256 = GM_LD(uint32_t, (((uint8_t *)&F.l24) + 72));
                                            GM_ST(uint32_t, (((uint8_t *)t249) + (uintptr_t)t255 * 4), t256);
                                            void * t257 = GM_LD(void *, (((uint8_t *)&F.l24) + 40));
                                            uint64_t t258 = GM_LD(uint64_t, ((((uint8_t *)&F.l24) + 40) + 8));
                                            void * t259 = F.l0;
                                            void * t260 = GM_LD(void *, (((uint8_t *)t259) + 56));
                                            uint64_t t261 = GM_LD(uint64_t, ((((uint8_t *)t259) + 56) + 8));
                                            uint64_t t262 = gm_l29;
                                            if ((uintptr_t)t262 >= (uintptr_t)(t261)) gm_trap_index((uintptr_t)t262, t261, gm_srckdgk7g9hikg0, 283, 23);
                                            uint32_t t263 = GM_LD(uint32_t, ((((uint8_t *)t260) + (uintptr_t)t262 * 12) + 4));
                                            if ((uintptr_t)t263 >= (uintptr_t)(t258)) gm_trap_index((uintptr_t)t263, t258, gm_srckdgk7g9hikg0, 283, 17);
                                            void * t264 = F.l0;
                                            void * t265 = GM_LD(void *, (((uint8_t *)t264) + 56));
                                            uint64_t t266 = GM_LD(uint64_t, ((((uint8_t *)t264) + 56) + 8));
                                            uint64_t t267 = gm_l29;
                                            if ((uintptr_t)t267 >= (uintptr_t)(t266)) gm_trap_index((uintptr_t)t267, t266, gm_srckdgk7g9hikg0, 283, 42);
                                            uint32_t t268 = GM_LD(uint32_t, ((((uint8_t *)t265) + (uintptr_t)t267 * 12) + 8));
                                            GM_ST(uint32_t, (((uint8_t *)t257) + (uintptr_t)t263 * 4), t268);
                                            uint64_t t269 = gm_l29;
                                            uint64_t r270; bool o271 = __builtin_add_overflow(t269, ((uint64_t)1ULL), &r270);
                                            if (o271) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 284, 17);
                                            uint64_t t272 = r270;
                                            gm_l29 = t272;
                                        }
gm_lb30:;
                                    }
                                }
gm_lb28:;
                            }
                            uint32_t t273 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 12));
                            uint8_t t274 = (!(t273 == ((uint32_t)4294967295ULL)));
                            if (t274) {
                                void * t275 = (void *)((uint8_t *)&F.l24);
                                uint32_t t276 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                                uint32_t t277 = gm_f_value_after_imta5m0_sso7d0d((void *)NULL, cx, NULL, t275, t276);
                                if (gm_unw.kind) {
                                    goto gm_ll213;
                                }
                                gm_l30 = t277;
                            } else {
                                void * t278 = (void *)((uint8_t *)&F.l24);
                                uint32_t t279 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                                uint32_t t280 = gm_f_value_before_a0ti60b_sso7d0d((void *)NULL, cx, NULL, t278, t279);
                                if (gm_unw.kind) {
                                    goto gm_ll213;
                                }
                                gm_l30 = t280;
                            }
                            void * t281 = gm_l1;
                            void * t282 = GM_LD(void *, (((uint8_t *)t281) + 8));
                            uint64_t t283 = GM_LD(uint64_t, ((((uint8_t *)t281) + 8) + 8));
                            uint32_t t284 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 4));
                            if ((uintptr_t)t284 >= (uintptr_t)(t283)) gm_trap_index((uintptr_t)t284, t283, gm_srckdgk7g9hikg0, 288, 15);
                            void * t285 = (void *)(((uint8_t *)t282) + (uintptr_t)t284 * 40);
                            gm_l31 = t285;
                            uint32_t t286 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 12));
                            uint8_t t287 = (!(t286 == ((uint32_t)4294967295ULL)));
                            if (t287) {
                                void * t288 = gm_l1;
                                void * t289 = GM_LD(void *, (((uint8_t *)t288) + 48));
                                uint64_t t290 = GM_LD(uint64_t, ((((uint8_t *)t288) + 48) + 8));
                                void * t291 = gm_l31;
                                uint32_t t292 = GM_LD(uint32_t, (((uint8_t *)t291) + 20));
                                uint32_t t293 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 12));
                                uint32_t r294; bool o295 = __builtin_add_overflow(t292, t293, &r294);
                                if (o295) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 290, 20);
                                uint32_t t296 = r294;
                                if ((uintptr_t)t296 >= (uintptr_t)(t290)) gm_trap_index((uintptr_t)t296, t290, gm_srckdgk7g9hikg0, 290, 13);
                                uint32_t t297 = gm_l30;
                                GM_ST(uint32_t, (((uint8_t *)t289) + (uintptr_t)t296 * 4), t297);
                                goto gm_lb25;
                            }
                            uint32_t t298 = gm_l30;
                            uint8_t t299 = ((t298 == ((uint32_t)4294967295ULL)));
                            if (t299) {
                                void * t300 = gm_l1;
                                gm_t9qkh0rsooc8d t301 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l24) + 76));
                                uint8_t t302 = gm_f_is_float_mt_r8s24bo(t301);
                                if (t302) {
                                    gm_t9qkh0rsooc8d t303;
                                    GM_ST(uint8_t, ((uint8_t *)&t303 + 0), ((uint8_t)2ULL));
                                    gm_l37 = t303;
                                } else {
                                    gm_t9qkh0rsooc8d t304;
                                    GM_ST(uint8_t, ((uint8_t *)&t304 + 0), ((uint8_t)1ULL));
                                    gm_l37 = t304;
                                }
                                gm_t9qkh0rsooc8d t305 = gm_l37;
                                gm_t9qkh0rsooc8d t306 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l24) + 76));
                                gm_t9qkh0rsooc8d t307 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t308 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                gm_tv02ib90236ti t309;
                                GM_ST(uint8_t, (uint8_t *)&t309 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t309 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t309 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t309 + 0), t305);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t309 + 1), t306);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t309 + 2), t307);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t309 + 3), t308);
                                GM_ST(uint8_t, ((uint8_t *)&t309 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t309 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t309 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t309 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t309 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t309 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t309 + 32), ((int64_t)0LL));
                                uint32_t t310 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t300, &t309);
                                if (gm_unw.kind) {
                                    goto gm_ll213;
                                }
                                gm_l30 = t310;
                                void * t311 = gm_l1;
                                void * t312 = GM_LD(void *, (((uint8_t *)t311) + 88));
                                uint64_t t313 = GM_LD(uint64_t, ((((uint8_t *)t311) + 88) + 8));
                                void * t314 = gm_l1;
                                void * t315 = GM_LD(void *, (((uint8_t *)t314) + 128));
                                uint64_t t316 = GM_LD(uint64_t, ((((uint8_t *)t314) + 128) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t316)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t316, gm_srckdgk7g9hikg0, 296, 22);
                                uint32_t t317 = GM_LD(uint32_t, (((uint8_t *)t315) + (uintptr_t)((uint64_t)0ULL) * 4));
                                if ((uintptr_t)t317 >= (uintptr_t)(t313)) gm_trap_index((uintptr_t)t317, t313, gm_srckdgk7g9hikg0, 296, 13);
                                void * t318 = (void *)(((uint8_t *)t312) + (uintptr_t)t317 * 88);
                                uint32_t t319 = gm_l30;
                                gm_b0_1 t320 = gm_f_insert_d2f3mei_sso7d0d((void *)NULL, cx, NULL, t318, ((uint64_t)0ULL), t319);
                                if (gm_unw.kind) {
                                    goto gm_ll213;
                                }
                                void * t321 = gm_l1;
                                void * t322 = GM_LD(void *, (((uint8_t *)t321) + 8));
                                uint64_t t323 = GM_LD(uint64_t, ((((uint8_t *)t321) + 8) + 8));
                                uint32_t t324 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 4));
                                if ((uintptr_t)t324 >= (uintptr_t)(t323)) gm_trap_index((uintptr_t)t324, t323, gm_srckdgk7g9hikg0, 297, 18);
                                void * t325 = (void *)(((uint8_t *)t322) + (uintptr_t)t324 * 40);
                                gm_l31 = t325;
                            }
                            void * t326 = gm_l31;
                            uint32_t t327 = GM_LD(uint32_t, (((uint8_t *)t326) + 8));
                            uint32_t t328 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                            uint8_t t329 = ((t327 == t328));
                            if (t329) {
                                void * t330 = gm_l31;
                                uint32_t t331 = gm_l30;
                                GM_ST(uint32_t, (((uint8_t *)t330) + 8), t331);
                            }
                            void * t332 = gm_l31;
                            uint32_t t333 = GM_LD(uint32_t, (((uint8_t *)t332) + 12));
                            uint32_t t334 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                            uint8_t t335 = ((t333 == t334));
                            if (t335) {
                                void * t336 = gm_l31;
                                uint32_t t337 = gm_l30;
                                GM_ST(uint32_t, (((uint8_t *)t336) + 12), t337);
                            }
                            {
                                {
                                    void * t338 = gm_l31;
                                    uint32_t t339 = GM_LD(uint32_t, (((uint8_t *)t338) + 16));
                                    uint32_t t340 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                    uint8_t t341 = ((t339 == t340));
                                    if (!t341) {
                                        goto gm_lb32;
                                    }
                                    void * t342 = gm_l31;
                                    gm_t9qkh0rsooc8d t343 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t342));
                                    uint8_t t344 = GM_LD(uint8_t, (((uint8_t *)&t343) + 0));
                                    uint8_t t345 = (uint8_t)(!(t344 == ((uint8_t)77ULL)));
                                    if (!t345) {
                                        goto gm_lb32;
                                    }
                                    void * t346 = gm_l31;
                                    uint32_t t347 = gm_l30;
                                    gm_t9qkh0rsooc8d t348;
                                    GM_ST(uint8_t, ((uint8_t *)&t348 + 0), ((uint8_t)77ULL));
                                    GM_ST(uint32_t, (((uint8_t *)t346) + 16), t347);
                                    goto gm_lb31;
                                }
gm_lb32:;
                            }
gm_lb31:;
                            void * t349 = gm_l31;
                            gm_t9qkh0rsooc8d t350 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t349));
                            uint8_t t351 = gm_f_has_args_f3uehb5(t350);
                            if (t351) {
                                void * t352 = gm_l31;
                                uint32_t t353 = GM_LD(uint32_t, (((uint8_t *)t352) + 20));
                                gm_l33 = t353;
                                void * t354 = gm_l31;
                                uint32_t t355 = GM_LD(uint32_t, (((uint8_t *)t354) + 20));
                                void * t356 = gm_l31;
                                uint32_t t357 = GM_LD(uint32_t, (((uint8_t *)t356) + 24));
                                uint32_t r358; bool o359 = __builtin_add_overflow(t355, t357, &r358);
                                if (o359) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 302, 43);
                                uint32_t t360 = r358;
                                gm_l32 = t360;
                                {
                                    for (;;) {
                                        uint32_t t362 = gm_l33;
                                        uint32_t t363 = gm_l32;
                                        uint8_t t364 = (t362 < t363);
                                        if (!t364) {
                                            goto gm_lb33;
                                        }
                                        {
                                            {
                                                {
                                                    uint32_t t365 = gm_l33;
                                                    gm_l34 = t365;
                                                    {
                                                        {
                                                            void * t366 = gm_l1;
                                                            void * t367 = GM_LD(void *, (((uint8_t *)t366) + 48));
                                                            uint64_t t368 = GM_LD(uint64_t, ((((uint8_t *)t366) + 48) + 8));
                                                            uint32_t t369 = gm_l34;
                                                            if ((uintptr_t)t369 >= (uintptr_t)(t368)) gm_trap_index((uintptr_t)t369, t368, gm_srckdgk7g9hikg0, 302, 58);
                                                            uint32_t t370 = GM_LD(uint32_t, (((uint8_t *)t367) + (uintptr_t)t369 * 4));
                                                            uint32_t t371 = (uint32_t)~((uint32_t)3758096384ULL);
                                                            uint32_t t372 = (uint32_t)(t370 & t371);
                                                            uint32_t t373 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                                            uint8_t t374 = ((t372 == t373));
                                                            if (!t374) {
                                                                goto gm_lb39;
                                                            }
                                                            void * t375 = gm_l1;
                                                            void * t376 = GM_LD(void *, (((uint8_t *)t375) + 48));
                                                            uint64_t t377 = GM_LD(uint64_t, ((((uint8_t *)t375) + 48) + 8));
                                                            uint32_t t378 = gm_l34;
                                                            if ((uintptr_t)t378 >= (uintptr_t)(t377)) gm_trap_index((uintptr_t)t378, t377, gm_srckdgk7g9hikg0, 302, 92);
                                                            uint32_t t379 = GM_LD(uint32_t, (((uint8_t *)t376) + (uintptr_t)t378 * 4));
                                                            uint8_t t380 = (!(t379 == ((uint32_t)4294967295ULL)));
                                                            if (!t380) {
                                                                goto gm_lb39;
                                                            }
                                                            void * t381 = gm_l1;
                                                            void * t382 = GM_LD(void *, (((uint8_t *)t381) + 48));
                                                            uint64_t t383 = GM_LD(uint64_t, ((((uint8_t *)t381) + 48) + 8));
                                                            uint32_t t384 = gm_l34;
                                                            if ((uintptr_t)t384 >= (uintptr_t)(t383)) gm_trap_index((uintptr_t)t384, t383, gm_srckdgk7g9hikg0, 302, 116);
                                                            uint32_t t385 = gm_l30;
                                                            void * t386 = gm_l1;
                                                            void * t387 = GM_LD(void *, (((uint8_t *)t386) + 48));
                                                            uint64_t t388 = GM_LD(uint64_t, ((((uint8_t *)t386) + 48) + 8));
                                                            uint32_t t389 = gm_l34;
                                                            if ((uintptr_t)t389 >= (uintptr_t)(t388)) gm_trap_index((uintptr_t)t389, t388, gm_srckdgk7g9hikg0, 302, 133);
                                                            uint32_t t390 = GM_LD(uint32_t, (((uint8_t *)t387) + (uintptr_t)t389 * 4));
                                                            uint32_t t391 = (uint32_t)(t390 & ((uint32_t)3758096384ULL));
                                                            uint32_t t392 = (uint32_t)(t385 | t391);
                                                            GM_ST(uint32_t, (((uint8_t *)t382) + (uintptr_t)t384 * 4), t392);
                                                            goto gm_lb38;
                                                        }
gm_lb39:;
                                                    }
gm_lb38:;
                                                    goto gm_lb36;
                                                }
gm_lb37:;
                                                gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 302, 29);
                                            }
gm_lb36:;
                                        }
gm_lb35:;
                                        uint32_t t393 = gm_l33;
                                        uint32_t t394 = (uint32_t)((uint32_t)t393 + (uint32_t)((uint32_t)1ULL));
                                        gm_l33 = t394;
                                    }
                                }
gm_lb33:;
                            }
                            goto gm_lb26;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 275, 5);
                    }
gm_lb26:;
                }
gm_lb25:;
                uint64_t t395 = gm_l27;
                uint64_t t396 = (uint64_t)((uint64_t)t395 + (uint64_t)((uint64_t)1ULL));
                gm_l27 = t396;
            }
        }
        goto gm_ls397;
gm_ll213:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb23; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb25; }
        }
        goto gm_lad;
gm_ls397:;
gm_lb23:;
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
inline __attribute__((aligned(4))) void gm_f_new_cloner_kbjqogq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_new_cloner_kbjqogq F;
    void * gm_l0; /* f */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 265u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t7 = gm_l0;
        gm_trqfvmjtt4sij t8;
        gm_f_list_go2qg0b((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t9;
        gm_f_list_glg30gi((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tovs8dbk32vt9 t10;
        GM_ST(uint32_t, (uint8_t *)&t10 + 52, 0);
        GM_ST(void *, ((uint8_t *)&t10 + 0), t7);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 8), t8);
        GM_ST(uint32_t, ((uint8_t *)&t10 + 48), ((uint32_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 56), t9);
        F.l1 = t10;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t11) + 88) + 8));
    gm_l2 = t12;
    {
        for (;;) {
            uint64_t t13 = gm_l3;
            uint64_t t14 = gm_l2;
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t16 = (void *)(((uint8_t *)&F.l1) + 8);
                        gm_b0_1 t17 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t16, ((uint32_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 25, 5);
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
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 96);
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
inline __attribute__((aligned(4))) void gm_f_new_cloner_kbjqogq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_new_cloner_kbjqogq F;
    void * gm_l0; /* f */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 265u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t7 = gm_l0;
        gm_trqfvmjtt4sij t8;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t9;
        gm_f_list_glg30gi_s8bq5vr((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tovs8dbk32vt9 t10;
        GM_ST(uint32_t, (uint8_t *)&t10 + 52, 0);
        GM_ST(void *, ((uint8_t *)&t10 + 0), t7);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 8), t8);
        GM_ST(uint32_t, ((uint8_t *)&t10 + 48), ((uint32_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 56), t9);
        F.l1 = t10;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t11) + 88) + 8));
    gm_l2 = t12;
    {
        for (;;) {
            uint64_t t13 = gm_l3;
            uint64_t t14 = gm_l2;
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t16 = (void *)(((uint8_t *)&F.l1) + 8);
                        gm_b0_1 t17 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t16, ((uint32_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 25, 5);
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
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 96);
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
inline __attribute__((aligned(4))) void gm_f_new_cloner_kbjqogq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_new_cloner_kbjqogq F;
    void * gm_l0; /* f */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 265u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t7 = gm_l0;
        gm_trqfvmjtt4sij t8;
        gm_f_list_go2qg0b_sso7d0d((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t9;
        gm_f_list_glg30gi_sso7d0d((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tovs8dbk32vt9 t10;
        GM_ST(uint32_t, (uint8_t *)&t10 + 52, 0);
        GM_ST(void *, ((uint8_t *)&t10 + 0), t7);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 8), t8);
        GM_ST(uint32_t, ((uint8_t *)&t10 + 48), ((uint32_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 56), t9);
        F.l1 = t10;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t11) + 88) + 8));
    gm_l2 = t12;
    {
        for (;;) {
            uint64_t t13 = gm_l3;
            uint64_t t14 = gm_l2;
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t16 = (void *)(((uint8_t *)&F.l1) + 8);
                        gm_b0_1 t17 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t16, ((uint32_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 25, 5);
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
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 96);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_note_d8t9vko(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_note_d8t9vko F;
    uint32_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 150u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_join_copies_h5qldds *)((&F.h)->up))->l3));
            uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_join_copies_h5qldds *)((&F.h)->up))->l3) + 8));
            uint32_t t6 = gm_l0;
            if ((uintptr_t)t6 >= (uintptr_t)(t5)) gm_trap_index((uintptr_t)t6, t5, gm_srckdgk7g9hikg0, 260, 49);
            uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)t4) + (uintptr_t)t6 * 4));
            uint8_t t8 = (!(t7 == ((uint32_t)4294967295ULL)));
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_join_copies_h5qldds *)((&F.h)->up))->l0));
            void * t10 = GM_LD(void *, (((uint8_t *)t9) + 8));
            uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
            void * t12 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_join_copies_h5qldds *)((&F.h)->up))->l4));
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_join_copies_h5qldds *)((&F.h)->up))->l4) + 8));
            uint32_t t14 = gm_l0;
            if ((uintptr_t)t14 >= (uintptr_t)(t13)) gm_trap_index((uintptr_t)t14, t13, gm_srckdgk7g9hikg0, 260, 81);
            uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t12) + (uintptr_t)t14 * 4));
            if ((uintptr_t)t15 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t15, t11, gm_srckdgk7g9hikg0, 260, 74);
            uint32_t t16 = GM_LD(uint32_t, (((uint8_t *)t10) + (uintptr_t)t15 * 4));
            void * t17 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_join_copies_h5qldds *)((&F.h)->up))->l0));
            void * t18 = GM_LD(void *, (((uint8_t *)t17) + 8));
            uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 8) + 8));
            uint32_t t20 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_join_copies_h5qldds *)((&F.h)->up))->l12));
            if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srckdgk7g9hikg0, 260, 97);
            uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t18) + (uintptr_t)t20 * 4));
            uint8_t t22 = (!(t16 == t21));
            if (!t22) {
                goto gm_lb2;
            }
            void * t23 = (void *)((uint8_t *)&((struct gm_fr_join_copies_h5qldds *)((&F.h)->up))->l9);
            uint32_t t24 = gm_l0;
            uint32_t t25 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_join_copies_h5qldds *)((&F.h)->up))->l15));
            uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_join_copies_h5qldds *)((&F.h)->up))->l12));
            gm_thpdbp3q7rdrc t27;
            GM_ST(uint32_t, ((uint8_t *)&t27 + 0), t24);
            GM_ST(uint32_t, ((uint8_t *)&t27 + 4), t25);
            GM_ST(uint32_t, ((uint8_t *)&t27 + 8), t26);
            GM_ST(uint32_t, ((uint8_t *)&t27 + 12), ((uint32_t)4294967295ULL));
            gm_b0_1 t28 = gm_f_push_kcsrotf((void *)NULL, cx, NULL, t23, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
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
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_phi_type_vjj049l(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_phi_type_vjj049l F;
    void * gm_l0; /* f */
    uint32_t gm_l1; /* v */
    void * gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 98u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t9qkh0rsooc8d gm_l3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srckdgk7g9hikg0, 235, 11);
    void * t6 = (void *)(((uint8_t *)t3) + (uintptr_t)t5 * 40);
    gm_l2 = t6;
    void * t7 = gm_l2;
    uint8_t t8 = gm_f_is_float_val_hdprjk5(t7);
    uint8_t t9 = (uint8_t)!t8;
    if (t9) {
        gm_t9qkh0rsooc8d t10;
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)7ULL));
        F.ret = t10;
        goto gm_fret;
    }
    void * t11 = gm_l2;
    gm_t9qkh0rsooc8d t12 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t11));
    gm_t9qkh0rsooc8d t13;
    GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)61ULL));
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)62ULL));
    gm_t9qkh0rsooc8d t15;
    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)63ULL));
    gm_tk22flr9mh3ql t16;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t16 + 0), t13);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t16 + 1), t14);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t16 + 2), t15);
    uint8_t t17 = 0;
    if (gm_eqskds3peaki(((uint8_t *)&t16) + 0, ((uint8_t *)&t12))) t17 = 1;
    if (gm_eqskds3peaki(((uint8_t *)&t16) + 1, ((uint8_t *)&t12))) t17 = 1;
    if (gm_eqskds3peaki(((uint8_t *)&t16) + 2, ((uint8_t *)&t12))) t17 = 1;
    uint8_t t18 = (uint8_t)(t17);
    if (t18) {
        gm_t9qkh0rsooc8d t19;
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)10ULL));
        gm_l3 = t19;
    } else {
        void * t20 = gm_l2;
        gm_t9qkh0rsooc8d t21 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t20) + 1));
        gm_l3 = t21;
    }
    gm_t9qkh0rsooc8d t22 = gm_l3;
    F.ret = t22;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint32_t gm_f_target_aqeip7p(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) uint32_t gm_f_value_after_imta5m0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_value_after_imta5m0 F;
    void * gm_l0; /* j */
    uint32_t gm_l1; /* b */
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 56));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 56) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srckdgk7g9hikg0, 200, 64);
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t3) + (uintptr_t)t5 * 4));
    void * t7 = gm_l0;
    uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)t7) + 72));
    uint8_t t9 = ((t6 == t8));
    if (t9) {
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, (((uint8_t *)t10) + 40));
        uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 40) + 8));
        uint32_t t13 = gm_l1;
        if ((uintptr_t)t13 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t13, t12, gm_srckdgk7g9hikg0, 200, 90);
        uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)t11) + (uintptr_t)t13 * 4));
        gm_l2 = t14;
    } else {
        void * t15 = gm_l0;
        uint32_t t16 = gm_l1;
        uint32_t t17 = gm_f_value_before_a0ti60b((void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t17;
    }
    uint32_t t18 = gm_l2;
    F.ret = t18;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_value_after_imta5m0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_value_after_imta5m0 F;
    void * gm_l0; /* j */
    uint32_t gm_l1; /* b */
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 56));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 56) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srckdgk7g9hikg0, 200, 64);
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t3) + (uintptr_t)t5 * 4));
    void * t7 = gm_l0;
    uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)t7) + 72));
    uint8_t t9 = ((t6 == t8));
    if (t9) {
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, (((uint8_t *)t10) + 40));
        uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 40) + 8));
        uint32_t t13 = gm_l1;
        if ((uintptr_t)t13 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t13, t12, gm_srckdgk7g9hikg0, 200, 90);
        uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)t11) + (uintptr_t)t13 * 4));
        gm_l2 = t14;
    } else {
        void * t15 = gm_l0;
        uint32_t t16 = gm_l1;
        uint32_t t17 = gm_f_value_before_a0ti60b_s8bq5vr((void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t17;
    }
    uint32_t t18 = gm_l2;
    F.ret = t18;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_value_after_imta5m0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_value_after_imta5m0 F;
    void * gm_l0; /* j */
    uint32_t gm_l1; /* b */
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 56));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 56) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srckdgk7g9hikg0, 200, 64);
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t3) + (uintptr_t)t5 * 4));
    void * t7 = gm_l0;
    uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)t7) + 72));
    uint8_t t9 = ((t6 == t8));
    if (t9) {
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, (((uint8_t *)t10) + 40));
        uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 40) + 8));
        uint32_t t13 = gm_l1;
        if ((uintptr_t)t13 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t13, t12, gm_srckdgk7g9hikg0, 200, 90);
        uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)t11) + (uintptr_t)t13 * 4));
        gm_l2 = t14;
    } else {
        void * t15 = gm_l0;
        uint32_t t16 = gm_l1;
        uint32_t t17 = gm_f_value_before_a0ti60b_sso7d0d((void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t17;
    }
    uint32_t t18 = gm_l2;
    F.ret = t18;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint32_t gm_f_value_before_a0ti60b(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_value_before_a0ti60b F;
    void * gm_l0; /* j */
    uint32_t gm_l1; /* b */
    void * gm_l2; /* f */
    uint32_t gm_l3; /* top */
    uint32_t gm_l4; /* r */
    uint64_t gm_l5; /* n */
    uint32_t gm_l6; /* at */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* k */
    uint32_t gm_l12; /* x */
    GM_STACK_CHECK(&F, 1310u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t15 = gm_l0;
        void * t16 = GM_LD(void *, (((uint8_t *)t15) + 24));
        uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 24) + 8));
        uint32_t t18 = gm_l1;
        if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srckdgk7g9hikg0, 204, 8);
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
        void * t20 = gm_l0;
        uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t20) + 72));
        uint8_t t22 = ((t19 == t21));
        if (t22) {
            void * t23 = gm_l0;
            void * t24 = GM_LD(void *, (((uint8_t *)t23) + 8));
            uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 8) + 8));
            uint32_t t26 = gm_l1;
            if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srckdgk7g9hikg0, 204, 42);
            uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
            F.ret = t27;
            goto gm_fret;
        }
        void * t28 = gm_l0;
        void * t29 = GM_LD(void *, ((uint8_t *)t28));
        gm_l2 = t29;
        uint32_t t30 = gm_l1;
        gm_l3 = t30;
        {
            for (;;) {
                void * t31 = gm_l0;
                void * t32 = GM_LD(void *, (((uint8_t *)t31) + 24));
                uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t31) + 24) + 8));
                uint32_t t34 = gm_l3;
                if ((uintptr_t)t34 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t34, t33, gm_srckdgk7g9hikg0, 208, 11);
                uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)t32) + (uintptr_t)t34 * 4));
                void * t36 = gm_l0;
                uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)t36) + 72));
                uint8_t t38 = (!(t35 == t37));
                if (!t38) {
                    goto gm_lb1;
                }
                void * t39 = gm_l2;
                void * t40 = GM_LD(void *, (((uint8_t *)t39) + 88));
                uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 88) + 8));
                uint32_t t42 = gm_l3;
                if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srckdgk7g9hikg0, 208, 46);
                uint64_t t43 = GM_LD(uint64_t, (((((uint8_t *)t40) + (uintptr_t)t42 * 88) + 40) + 8));
                uint8_t t44 = ((t43 == ((uint64_t)1ULL)));
                if (!t44) {
                    goto gm_lb1;
                }
                void * t45 = gm_l0;
                void * t46 = GM_LD(void *, (((uint8_t *)t45) + 56));
                uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)t45) + 56) + 8));
                void * t48 = gm_l2;
                void * t49 = GM_LD(void *, (((uint8_t *)t48) + 88));
                uint64_t t50 = GM_LD(uint64_t, ((((uint8_t *)t48) + 88) + 8));
                uint32_t t51 = gm_l3;
                if ((uintptr_t)t51 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t51, t50, gm_srckdgk7g9hikg0, 208, 88);
                void * t52 = GM_LD(void *, ((((uint8_t *)t49) + (uintptr_t)t51 * 88) + 40));
                uint64_t t53 = GM_LD(uint64_t, (((((uint8_t *)t49) + (uintptr_t)t51 * 88) + 40) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t53, gm_srckdgk7g9hikg0, 208, 88);
                uint32_t t54 = GM_LD(uint32_t, (((uint8_t *)t52) + (uintptr_t)((uint64_t)0ULL) * 4));
                if ((uintptr_t)t54 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t54, t47, gm_srckdgk7g9hikg0, 208, 79);
                uint32_t t55 = GM_LD(uint32_t, (((uint8_t *)t46) + (uintptr_t)t54 * 4));
                void * t56 = gm_l0;
                uint32_t t57 = GM_LD(uint32_t, (((uint8_t *)t56) + 72));
                uint8_t t58 = (!(t55 == t57));
                if (!t58) {
                    goto gm_lb1;
                }
                void * t59 = gm_l2;
                void * t60 = GM_LD(void *, (((uint8_t *)t59) + 88));
                uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t59) + 88) + 8));
                uint32_t t62 = gm_l3;
                if ((uintptr_t)t62 >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)t62, t61, gm_srckdgk7g9hikg0, 208, 131);
                void * t63 = GM_LD(void *, ((((uint8_t *)t60) + (uintptr_t)t62 * 88) + 40));
                uint64_t t64 = GM_LD(uint64_t, (((((uint8_t *)t60) + (uintptr_t)t62 * 88) + 40) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t64, gm_srckdgk7g9hikg0, 208, 131);
                uint32_t t65 = GM_LD(uint32_t, (((uint8_t *)t63) + (uintptr_t)((uint64_t)0ULL) * 4));
                uint32_t t66 = gm_l1;
                uint8_t t67 = (!(t65 == t66));
                if (!t67) {
                    goto gm_lb1;
                }
                {
                    void * t68 = gm_l2;
                    void * t69 = GM_LD(void *, (((uint8_t *)t68) + 88));
                    uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 88) + 8));
                    uint32_t t71 = gm_l3;
                    if ((uintptr_t)t71 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t71, t70, gm_srckdgk7g9hikg0, 208, 171);
                    void * t72 = GM_LD(void *, ((((uint8_t *)t69) + (uintptr_t)t71 * 88) + 40));
                    uint64_t t73 = GM_LD(uint64_t, (((((uint8_t *)t69) + (uintptr_t)t71 * 88) + 40) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t73, gm_srckdgk7g9hikg0, 208, 171);
                    uint32_t t74 = GM_LD(uint32_t, (((uint8_t *)t72) + (uintptr_t)((uint64_t)0ULL) * 4));
                    gm_l3 = t74;
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    {
        gm_l4 = ((uint32_t)4294967295ULL);
        void * t75 = gm_l0;
        void * t76 = GM_LD(void *, (((uint8_t *)t75) + 24));
        uint64_t t77 = GM_LD(uint64_t, ((((uint8_t *)t75) + 24) + 8));
        uint32_t t78 = gm_l3;
        if ((uintptr_t)t78 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t78, t77, gm_srckdgk7g9hikg0, 210, 8);
        uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)t76) + (uintptr_t)t78 * 4));
        void * t80 = gm_l0;
        uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)t80) + 72));
        uint8_t t82 = ((t79 == t81));
        if (t82) {
            void * t83 = gm_l0;
            void * t84 = GM_LD(void *, (((uint8_t *)t83) + 8));
            uint64_t t85 = GM_LD(uint64_t, ((((uint8_t *)t83) + 8) + 8));
            uint32_t t86 = gm_l3;
            if ((uintptr_t)t86 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t86, t85, gm_srckdgk7g9hikg0, 210, 41);
            uint32_t t87 = GM_LD(uint32_t, (((uint8_t *)t84) + (uintptr_t)t86 * 4));
            gm_l4 = t87;
        } else {
            void * t88 = gm_l2;
            void * t89 = GM_LD(void *, (((uint8_t *)t88) + 88));
            uint64_t t90 = GM_LD(uint64_t, ((((uint8_t *)t88) + 88) + 8));
            uint32_t t91 = gm_l3;
            if ((uintptr_t)t91 >= (uintptr_t)(t90)) gm_trap_index((uintptr_t)t91, t90, gm_srckdgk7g9hikg0, 210, 64);
            uint64_t t92 = GM_LD(uint64_t, (((((uint8_t *)t89) + (uintptr_t)t91 * 88) + 40) + 8));
            uint8_t t93 = ((t92 == ((uint64_t)1ULL)));
            if (t93) {
                void * t94 = gm_l0;
                void * t95 = gm_l2;
                void * t96 = GM_LD(void *, (((uint8_t *)t95) + 88));
                uint64_t t97 = GM_LD(uint64_t, ((((uint8_t *)t95) + 88) + 8));
                uint32_t t98 = gm_l3;
                if ((uintptr_t)t98 >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)t98, t97, gm_srckdgk7g9hikg0, 211, 27);
                void * t99 = GM_LD(void *, ((((uint8_t *)t96) + (uintptr_t)t98 * 88) + 40));
                uint64_t t100 = GM_LD(uint64_t, (((((uint8_t *)t96) + (uintptr_t)t98 * 88) + 40) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t100)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t100, gm_srckdgk7g9hikg0, 211, 27);
                uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)t99) + (uintptr_t)((uint64_t)0ULL) * 4));
                uint32_t t102 = gm_f_value_after_imta5m0((void *)NULL, cx, NULL, t94, t101);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l4 = t102;
            } else {
                void * t103 = gm_l2;
                void * t104 = GM_LD(void *, (((uint8_t *)t103) + 88));
                uint64_t t105 = GM_LD(uint64_t, ((((uint8_t *)t103) + 88) + 8));
                uint32_t t106 = gm_l3;
                if ((uintptr_t)t106 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t106, t105, gm_srckdgk7g9hikg0, 212, 15);
                uint64_t t107 = GM_LD(uint64_t, (((((uint8_t *)t104) + (uintptr_t)t106 * 88) + 40) + 8));
                uint8_t t108 = (t107 > ((uint64_t)1ULL));
                if (t108) {
                    void * t109 = gm_l2;
                    void * t110 = GM_LD(void *, (((uint8_t *)t109) + 88));
                    uint64_t t111 = GM_LD(uint64_t, ((((uint8_t *)t109) + 88) + 8));
                    uint32_t t112 = gm_l3;
                    if ((uintptr_t)t112 >= (uintptr_t)(t111)) gm_trap_index((uintptr_t)t112, t111, gm_srckdgk7g9hikg0, 213, 14);
                    uint64_t t113 = GM_LD(uint64_t, (((((uint8_t *)t110) + (uintptr_t)t112 * 88) + 40) + 8));
                    gm_l5 = t113;
                    void * t114 = gm_l2;
                    uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)t114) + 48) + 8));
                    if (!((uint64_t)(t115) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 214, 15);
                    uint32_t t116 = (uint32_t)t115;
                    gm_l6 = t116;
                    gm_l8 = ((uint64_t)0ULL);
                    uint64_t t117 = gm_l5;
                    gm_l7 = t117;
                    {
                        for (;;) {
                            uint64_t t118 = gm_l8;
                            uint64_t t119 = gm_l7;
                            uint8_t t120 = (t118 < t119);
                            if (!t120) {
                                goto gm_lb4;
                            }
                            {
                                {
                                    {
                                        void * t121 = gm_l2;
                                        void * t122 = (void *)(((uint8_t *)t121) + 48);
                                        gm_b0_1 t123 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t122, ((uint32_t)4294967295ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb7;
                                    }
gm_lb8:;
                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 215, 9);
                                }
gm_lb7:;
                            }
gm_lb6:;
                            uint64_t t124 = gm_l8;
                            uint64_t t125 = (uint64_t)((uint64_t)t124 + (uint64_t)((uint64_t)1ULL));
                            gm_l8 = t125;
                        }
                    }
gm_lb4:;
                    void * t126 = gm_l2;
                    void * t127 = gm_l0;
                    gm_t9qkh0rsooc8d t128 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t127) + 76));
                    gm_t9qkh0rsooc8d t129 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                    gm_t9qkh0rsooc8d t130 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                    uint32_t t131 = gm_l6;
                    uint64_t t132 = gm_l5;
                    gm_t9qkh0rsooc8d t133;
                    GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)7ULL));
                    if (!((uint64_t)(t132) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 216, 57);
                    uint32_t t134 = (uint32_t)t132;
                    gm_tv02ib90236ti t135;
                    GM_ST(uint8_t, (uint8_t *)&t135 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t135 + 6, 0);
                    GM_ST(uint32_t, (uint8_t *)&t135 + 28, 0);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 0), t133);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 1), t128);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 2), t129);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 3), t130);
                    GM_ST(uint8_t, ((uint8_t *)&t135 + 4), ((uint8_t)1ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 8), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 12), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 16), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 20), t131);
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 24), t134);
                    GM_ST(int64_t, ((uint8_t *)&t135 + 32), ((int64_t)0LL));
                    uint32_t t136 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t126, &t135);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l4 = t136;
                    void * t137 = gm_l2;
                    void * t138 = GM_LD(void *, (((uint8_t *)t137) + 88));
                    uint64_t t139 = GM_LD(uint64_t, ((((uint8_t *)t137) + 88) + 8));
                    uint32_t t140 = gm_l3;
                    if ((uintptr_t)t140 >= (uintptr_t)(t139)) gm_trap_index((uintptr_t)t140, t139, gm_srckdgk7g9hikg0, 217, 9);
                    void * t141 = (void *)(((uint8_t *)t138) + (uintptr_t)t140 * 88);
                    uint32_t t142 = gm_l4;
                    gm_b0_1 t143 = gm_f_insert_d2f3mei((void *)NULL, cx, NULL, t141, ((uint64_t)0ULL), t142);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t144 = gm_l0;
                    void * t145 = (void *)(((uint8_t *)t144) + 80);
                    uint32_t t146 = gm_l4;
                    gm_b0_1 t147 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t145, t146);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t148 = gm_l0;
                    void * t149 = GM_LD(void *, (((uint8_t *)t148) + 24));
                    uint64_t t150 = GM_LD(uint64_t, ((((uint8_t *)t148) + 24) + 8));
                    uint32_t t151 = gm_l3;
                    if ((uintptr_t)t151 >= (uintptr_t)(t150)) gm_trap_index((uintptr_t)t151, t150, gm_srckdgk7g9hikg0, 219, 9);
                    void * t152 = gm_l0;
                    uint32_t t153 = GM_LD(uint32_t, (((uint8_t *)t152) + 72));
                    GM_ST(uint32_t, (((uint8_t *)t149) + (uintptr_t)t151 * 4), t153);
                    void * t154 = gm_l0;
                    void * t155 = GM_LD(void *, (((uint8_t *)t154) + 8));
                    uint64_t t156 = GM_LD(uint64_t, ((((uint8_t *)t154) + 8) + 8));
                    uint32_t t157 = gm_l3;
                    if ((uintptr_t)t157 >= (uintptr_t)(t156)) gm_trap_index((uintptr_t)t157, t156, gm_srckdgk7g9hikg0, 220, 9);
                    uint32_t t158 = gm_l4;
                    GM_ST(uint32_t, (((uint8_t *)t155) + (uintptr_t)t157 * 4), t158);
                    gm_l10 = ((uint64_t)0ULL);
                    uint64_t t159 = gm_l5;
                    gm_l9 = t159;
                    {
                        for (;;) {
                            uint64_t t160 = gm_l10;
                            uint64_t t161 = gm_l9;
                            uint8_t t162 = (t160 < t161);
                            if (!t162) {
                                goto gm_lb9;
                            }
                            {
                                {
                                    {
                                        uint64_t t163 = gm_l10;
                                        gm_l11 = t163;
                                        void * t164 = gm_l0;
                                        void * t165 = gm_l2;
                                        void * t166 = GM_LD(void *, (((uint8_t *)t165) + 88));
                                        uint64_t t167 = GM_LD(uint64_t, ((((uint8_t *)t165) + 88) + 8));
                                        uint32_t t168 = gm_l3;
                                        if ((uintptr_t)t168 >= (uintptr_t)(t167)) gm_trap_index((uintptr_t)t168, t167, gm_srckdgk7g9hikg0, 222, 32);
                                        void * t169 = GM_LD(void *, ((((uint8_t *)t166) + (uintptr_t)t168 * 88) + 40));
                                        uint64_t t170 = GM_LD(uint64_t, (((((uint8_t *)t166) + (uintptr_t)t168 * 88) + 40) + 8));
                                        uint64_t t171 = gm_l11;
                                        if ((uintptr_t)t171 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t171, t170, gm_srckdgk7g9hikg0, 222, 32);
                                        uint32_t t172 = GM_LD(uint32_t, (((uint8_t *)t169) + (uintptr_t)t171 * 4));
                                        uint32_t t173 = gm_f_value_after_imta5m0((void *)NULL, cx, NULL, t164, t172);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l12 = t173;
                                        void * t174 = gm_l2;
                                        void * t175 = GM_LD(void *, (((uint8_t *)t174) + 48));
                                        uint64_t t176 = GM_LD(uint64_t, ((((uint8_t *)t174) + 48) + 8));
                                        uint32_t t177 = gm_l6;
                                        uint64_t t178 = gm_l11;
                                        if (!((uint64_t)(t178) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 223, 25);
                                        uint32_t t179 = (uint32_t)t178;
                                        uint32_t r180; bool o181 = __builtin_add_overflow(t177, t179, &r180);
                                        if (o181) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 223, 20);
                                        uint32_t t182 = r180;
                                        if ((uintptr_t)t182 >= (uintptr_t)(t176)) gm_trap_index((uintptr_t)t182, t176, gm_srckdgk7g9hikg0, 223, 13);
                                        uint32_t t183 = gm_l12;
                                        GM_ST(uint32_t, (((uint8_t *)t175) + (uintptr_t)t182 * 4), t183);
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 221, 9);
                                }
gm_lb12:;
                            }
gm_lb11:;
                            uint64_t t184 = gm_l10;
                            uint64_t t185 = (uint64_t)((uint64_t)t184 + (uint64_t)((uint64_t)1ULL));
                            gm_l10 = t185;
                        }
                    }
gm_lb9:;
                }
            }
        }
    }
    {
        void * t186 = gm_l0;
        void * t187 = GM_LD(void *, (((uint8_t *)t186) + 24));
        uint64_t t188 = GM_LD(uint64_t, ((((uint8_t *)t186) + 24) + 8));
        uint32_t t189 = gm_l3;
        if ((uintptr_t)t189 >= (uintptr_t)(t188)) gm_trap_index((uintptr_t)t189, t188, gm_srckdgk7g9hikg0, 226, 5);
        void * t190 = gm_l0;
        uint32_t t191 = GM_LD(uint32_t, (((uint8_t *)t190) + 72));
        GM_ST(uint32_t, (((uint8_t *)t187) + (uintptr_t)t189 * 4), t191);
        void * t192 = gm_l0;
        void * t193 = GM_LD(void *, (((uint8_t *)t192) + 8));
        uint64_t t194 = GM_LD(uint64_t, ((((uint8_t *)t192) + 8) + 8));
        uint32_t t195 = gm_l3;
        if ((uintptr_t)t195 >= (uintptr_t)(t194)) gm_trap_index((uintptr_t)t195, t194, gm_srckdgk7g9hikg0, 227, 5);
        uint32_t t196 = gm_l4;
        GM_ST(uint32_t, (((uint8_t *)t193) + (uintptr_t)t195 * 4), t196);
        void * t197 = gm_l0;
        void * t198 = GM_LD(void *, (((uint8_t *)t197) + 24));
        uint64_t t199 = GM_LD(uint64_t, ((((uint8_t *)t197) + 24) + 8));
        uint32_t t200 = gm_l1;
        if ((uintptr_t)t200 >= (uintptr_t)(t199)) gm_trap_index((uintptr_t)t200, t199, gm_srckdgk7g9hikg0, 228, 5);
        void * t201 = gm_l0;
        uint32_t t202 = GM_LD(uint32_t, (((uint8_t *)t201) + 72));
        GM_ST(uint32_t, (((uint8_t *)t198) + (uintptr_t)t200 * 4), t202);
        void * t203 = gm_l0;
        void * t204 = GM_LD(void *, (((uint8_t *)t203) + 8));
        uint64_t t205 = GM_LD(uint64_t, ((((uint8_t *)t203) + 8) + 8));
        uint32_t t206 = gm_l1;
        if ((uintptr_t)t206 >= (uintptr_t)(t205)) gm_trap_index((uintptr_t)t206, t205, gm_srckdgk7g9hikg0, 229, 5);
        uint32_t t207 = gm_l4;
        GM_ST(uint32_t, (((uint8_t *)t204) + (uintptr_t)t206 * 4), t207);
        uint32_t t208 = gm_l4;
        F.ret = t208;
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
__attribute__((aligned(4))) uint32_t gm_f_value_before_a0ti60b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_value_before_a0ti60b F;
    void * gm_l0; /* j */
    uint32_t gm_l1; /* b */
    void * gm_l2; /* f */
    uint32_t gm_l3; /* top */
    uint32_t gm_l4; /* r */
    uint64_t gm_l5; /* n */
    uint32_t gm_l6; /* at */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* k */
    uint32_t gm_l12; /* x */
    GM_STACK_CHECK(&F, 1310u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t15 = gm_l0;
        void * t16 = GM_LD(void *, (((uint8_t *)t15) + 24));
        uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 24) + 8));
        uint32_t t18 = gm_l1;
        if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srckdgk7g9hikg0, 204, 8);
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
        void * t20 = gm_l0;
        uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t20) + 72));
        uint8_t t22 = ((t19 == t21));
        if (t22) {
            void * t23 = gm_l0;
            void * t24 = GM_LD(void *, (((uint8_t *)t23) + 8));
            uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 8) + 8));
            uint32_t t26 = gm_l1;
            if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srckdgk7g9hikg0, 204, 42);
            uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
            F.ret = t27;
            goto gm_fret;
        }
        void * t28 = gm_l0;
        void * t29 = GM_LD(void *, ((uint8_t *)t28));
        gm_l2 = t29;
        uint32_t t30 = gm_l1;
        gm_l3 = t30;
        {
            for (;;) {
                void * t31 = gm_l0;
                void * t32 = GM_LD(void *, (((uint8_t *)t31) + 24));
                uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t31) + 24) + 8));
                uint32_t t34 = gm_l3;
                if ((uintptr_t)t34 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t34, t33, gm_srckdgk7g9hikg0, 208, 11);
                uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)t32) + (uintptr_t)t34 * 4));
                void * t36 = gm_l0;
                uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)t36) + 72));
                uint8_t t38 = (!(t35 == t37));
                if (!t38) {
                    goto gm_lb1;
                }
                void * t39 = gm_l2;
                void * t40 = GM_LD(void *, (((uint8_t *)t39) + 88));
                uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 88) + 8));
                uint32_t t42 = gm_l3;
                if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srckdgk7g9hikg0, 208, 46);
                uint64_t t43 = GM_LD(uint64_t, (((((uint8_t *)t40) + (uintptr_t)t42 * 88) + 40) + 8));
                uint8_t t44 = ((t43 == ((uint64_t)1ULL)));
                if (!t44) {
                    goto gm_lb1;
                }
                void * t45 = gm_l0;
                void * t46 = GM_LD(void *, (((uint8_t *)t45) + 56));
                uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)t45) + 56) + 8));
                void * t48 = gm_l2;
                void * t49 = GM_LD(void *, (((uint8_t *)t48) + 88));
                uint64_t t50 = GM_LD(uint64_t, ((((uint8_t *)t48) + 88) + 8));
                uint32_t t51 = gm_l3;
                if ((uintptr_t)t51 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t51, t50, gm_srckdgk7g9hikg0, 208, 88);
                void * t52 = GM_LD(void *, ((((uint8_t *)t49) + (uintptr_t)t51 * 88) + 40));
                uint64_t t53 = GM_LD(uint64_t, (((((uint8_t *)t49) + (uintptr_t)t51 * 88) + 40) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t53, gm_srckdgk7g9hikg0, 208, 88);
                uint32_t t54 = GM_LD(uint32_t, (((uint8_t *)t52) + (uintptr_t)((uint64_t)0ULL) * 4));
                if ((uintptr_t)t54 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t54, t47, gm_srckdgk7g9hikg0, 208, 79);
                uint32_t t55 = GM_LD(uint32_t, (((uint8_t *)t46) + (uintptr_t)t54 * 4));
                void * t56 = gm_l0;
                uint32_t t57 = GM_LD(uint32_t, (((uint8_t *)t56) + 72));
                uint8_t t58 = (!(t55 == t57));
                if (!t58) {
                    goto gm_lb1;
                }
                void * t59 = gm_l2;
                void * t60 = GM_LD(void *, (((uint8_t *)t59) + 88));
                uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t59) + 88) + 8));
                uint32_t t62 = gm_l3;
                if ((uintptr_t)t62 >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)t62, t61, gm_srckdgk7g9hikg0, 208, 131);
                void * t63 = GM_LD(void *, ((((uint8_t *)t60) + (uintptr_t)t62 * 88) + 40));
                uint64_t t64 = GM_LD(uint64_t, (((((uint8_t *)t60) + (uintptr_t)t62 * 88) + 40) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t64, gm_srckdgk7g9hikg0, 208, 131);
                uint32_t t65 = GM_LD(uint32_t, (((uint8_t *)t63) + (uintptr_t)((uint64_t)0ULL) * 4));
                uint32_t t66 = gm_l1;
                uint8_t t67 = (!(t65 == t66));
                if (!t67) {
                    goto gm_lb1;
                }
                {
                    void * t68 = gm_l2;
                    void * t69 = GM_LD(void *, (((uint8_t *)t68) + 88));
                    uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 88) + 8));
                    uint32_t t71 = gm_l3;
                    if ((uintptr_t)t71 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t71, t70, gm_srckdgk7g9hikg0, 208, 171);
                    void * t72 = GM_LD(void *, ((((uint8_t *)t69) + (uintptr_t)t71 * 88) + 40));
                    uint64_t t73 = GM_LD(uint64_t, (((((uint8_t *)t69) + (uintptr_t)t71 * 88) + 40) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t73, gm_srckdgk7g9hikg0, 208, 171);
                    uint32_t t74 = GM_LD(uint32_t, (((uint8_t *)t72) + (uintptr_t)((uint64_t)0ULL) * 4));
                    gm_l3 = t74;
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    {
        gm_l4 = ((uint32_t)4294967295ULL);
        void * t75 = gm_l0;
        void * t76 = GM_LD(void *, (((uint8_t *)t75) + 24));
        uint64_t t77 = GM_LD(uint64_t, ((((uint8_t *)t75) + 24) + 8));
        uint32_t t78 = gm_l3;
        if ((uintptr_t)t78 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t78, t77, gm_srckdgk7g9hikg0, 210, 8);
        uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)t76) + (uintptr_t)t78 * 4));
        void * t80 = gm_l0;
        uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)t80) + 72));
        uint8_t t82 = ((t79 == t81));
        if (t82) {
            void * t83 = gm_l0;
            void * t84 = GM_LD(void *, (((uint8_t *)t83) + 8));
            uint64_t t85 = GM_LD(uint64_t, ((((uint8_t *)t83) + 8) + 8));
            uint32_t t86 = gm_l3;
            if ((uintptr_t)t86 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t86, t85, gm_srckdgk7g9hikg0, 210, 41);
            uint32_t t87 = GM_LD(uint32_t, (((uint8_t *)t84) + (uintptr_t)t86 * 4));
            gm_l4 = t87;
        } else {
            void * t88 = gm_l2;
            void * t89 = GM_LD(void *, (((uint8_t *)t88) + 88));
            uint64_t t90 = GM_LD(uint64_t, ((((uint8_t *)t88) + 88) + 8));
            uint32_t t91 = gm_l3;
            if ((uintptr_t)t91 >= (uintptr_t)(t90)) gm_trap_index((uintptr_t)t91, t90, gm_srckdgk7g9hikg0, 210, 64);
            uint64_t t92 = GM_LD(uint64_t, (((((uint8_t *)t89) + (uintptr_t)t91 * 88) + 40) + 8));
            uint8_t t93 = ((t92 == ((uint64_t)1ULL)));
            if (t93) {
                void * t94 = gm_l0;
                void * t95 = gm_l2;
                void * t96 = GM_LD(void *, (((uint8_t *)t95) + 88));
                uint64_t t97 = GM_LD(uint64_t, ((((uint8_t *)t95) + 88) + 8));
                uint32_t t98 = gm_l3;
                if ((uintptr_t)t98 >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)t98, t97, gm_srckdgk7g9hikg0, 211, 27);
                void * t99 = GM_LD(void *, ((((uint8_t *)t96) + (uintptr_t)t98 * 88) + 40));
                uint64_t t100 = GM_LD(uint64_t, (((((uint8_t *)t96) + (uintptr_t)t98 * 88) + 40) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t100)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t100, gm_srckdgk7g9hikg0, 211, 27);
                uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)t99) + (uintptr_t)((uint64_t)0ULL) * 4));
                uint32_t t102 = gm_f_value_after_imta5m0_s8bq5vr((void *)NULL, cx, NULL, t94, t101);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l4 = t102;
            } else {
                void * t103 = gm_l2;
                void * t104 = GM_LD(void *, (((uint8_t *)t103) + 88));
                uint64_t t105 = GM_LD(uint64_t, ((((uint8_t *)t103) + 88) + 8));
                uint32_t t106 = gm_l3;
                if ((uintptr_t)t106 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t106, t105, gm_srckdgk7g9hikg0, 212, 15);
                uint64_t t107 = GM_LD(uint64_t, (((((uint8_t *)t104) + (uintptr_t)t106 * 88) + 40) + 8));
                uint8_t t108 = (t107 > ((uint64_t)1ULL));
                if (t108) {
                    void * t109 = gm_l2;
                    void * t110 = GM_LD(void *, (((uint8_t *)t109) + 88));
                    uint64_t t111 = GM_LD(uint64_t, ((((uint8_t *)t109) + 88) + 8));
                    uint32_t t112 = gm_l3;
                    if ((uintptr_t)t112 >= (uintptr_t)(t111)) gm_trap_index((uintptr_t)t112, t111, gm_srckdgk7g9hikg0, 213, 14);
                    uint64_t t113 = GM_LD(uint64_t, (((((uint8_t *)t110) + (uintptr_t)t112 * 88) + 40) + 8));
                    gm_l5 = t113;
                    void * t114 = gm_l2;
                    uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)t114) + 48) + 8));
                    if (!((uint64_t)(t115) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 214, 15);
                    uint32_t t116 = (uint32_t)t115;
                    gm_l6 = t116;
                    gm_l8 = ((uint64_t)0ULL);
                    uint64_t t117 = gm_l5;
                    gm_l7 = t117;
                    {
                        for (;;) {
                            uint64_t t118 = gm_l8;
                            uint64_t t119 = gm_l7;
                            uint8_t t120 = (t118 < t119);
                            if (!t120) {
                                goto gm_lb4;
                            }
                            {
                                {
                                    {
                                        void * t121 = gm_l2;
                                        void * t122 = (void *)(((uint8_t *)t121) + 48);
                                        gm_b0_1 t123 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t122, ((uint32_t)4294967295ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb7;
                                    }
gm_lb8:;
                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 215, 9);
                                }
gm_lb7:;
                            }
gm_lb6:;
                            uint64_t t124 = gm_l8;
                            uint64_t t125 = (uint64_t)((uint64_t)t124 + (uint64_t)((uint64_t)1ULL));
                            gm_l8 = t125;
                        }
                    }
gm_lb4:;
                    void * t126 = gm_l2;
                    void * t127 = gm_l0;
                    gm_t9qkh0rsooc8d t128 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t127) + 76));
                    gm_t9qkh0rsooc8d t129 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                    gm_t9qkh0rsooc8d t130 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                    uint32_t t131 = gm_l6;
                    uint64_t t132 = gm_l5;
                    gm_t9qkh0rsooc8d t133;
                    GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)7ULL));
                    if (!((uint64_t)(t132) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 216, 57);
                    uint32_t t134 = (uint32_t)t132;
                    gm_tv02ib90236ti t135;
                    GM_ST(uint8_t, (uint8_t *)&t135 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t135 + 6, 0);
                    GM_ST(uint32_t, (uint8_t *)&t135 + 28, 0);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 0), t133);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 1), t128);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 2), t129);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 3), t130);
                    GM_ST(uint8_t, ((uint8_t *)&t135 + 4), ((uint8_t)1ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 8), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 12), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 16), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 20), t131);
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 24), t134);
                    GM_ST(int64_t, ((uint8_t *)&t135 + 32), ((int64_t)0LL));
                    uint32_t t136 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t126, &t135);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l4 = t136;
                    void * t137 = gm_l2;
                    void * t138 = GM_LD(void *, (((uint8_t *)t137) + 88));
                    uint64_t t139 = GM_LD(uint64_t, ((((uint8_t *)t137) + 88) + 8));
                    uint32_t t140 = gm_l3;
                    if ((uintptr_t)t140 >= (uintptr_t)(t139)) gm_trap_index((uintptr_t)t140, t139, gm_srckdgk7g9hikg0, 217, 9);
                    void * t141 = (void *)(((uint8_t *)t138) + (uintptr_t)t140 * 88);
                    uint32_t t142 = gm_l4;
                    gm_b0_1 t143 = gm_f_insert_d2f3mei_s8bq5vr((void *)NULL, cx, NULL, t141, ((uint64_t)0ULL), t142);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t144 = gm_l0;
                    void * t145 = (void *)(((uint8_t *)t144) + 80);
                    uint32_t t146 = gm_l4;
                    gm_b0_1 t147 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t145, t146);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t148 = gm_l0;
                    void * t149 = GM_LD(void *, (((uint8_t *)t148) + 24));
                    uint64_t t150 = GM_LD(uint64_t, ((((uint8_t *)t148) + 24) + 8));
                    uint32_t t151 = gm_l3;
                    if ((uintptr_t)t151 >= (uintptr_t)(t150)) gm_trap_index((uintptr_t)t151, t150, gm_srckdgk7g9hikg0, 219, 9);
                    void * t152 = gm_l0;
                    uint32_t t153 = GM_LD(uint32_t, (((uint8_t *)t152) + 72));
                    GM_ST(uint32_t, (((uint8_t *)t149) + (uintptr_t)t151 * 4), t153);
                    void * t154 = gm_l0;
                    void * t155 = GM_LD(void *, (((uint8_t *)t154) + 8));
                    uint64_t t156 = GM_LD(uint64_t, ((((uint8_t *)t154) + 8) + 8));
                    uint32_t t157 = gm_l3;
                    if ((uintptr_t)t157 >= (uintptr_t)(t156)) gm_trap_index((uintptr_t)t157, t156, gm_srckdgk7g9hikg0, 220, 9);
                    uint32_t t158 = gm_l4;
                    GM_ST(uint32_t, (((uint8_t *)t155) + (uintptr_t)t157 * 4), t158);
                    gm_l10 = ((uint64_t)0ULL);
                    uint64_t t159 = gm_l5;
                    gm_l9 = t159;
                    {
                        for (;;) {
                            uint64_t t160 = gm_l10;
                            uint64_t t161 = gm_l9;
                            uint8_t t162 = (t160 < t161);
                            if (!t162) {
                                goto gm_lb9;
                            }
                            {
                                {
                                    {
                                        uint64_t t163 = gm_l10;
                                        gm_l11 = t163;
                                        void * t164 = gm_l0;
                                        void * t165 = gm_l2;
                                        void * t166 = GM_LD(void *, (((uint8_t *)t165) + 88));
                                        uint64_t t167 = GM_LD(uint64_t, ((((uint8_t *)t165) + 88) + 8));
                                        uint32_t t168 = gm_l3;
                                        if ((uintptr_t)t168 >= (uintptr_t)(t167)) gm_trap_index((uintptr_t)t168, t167, gm_srckdgk7g9hikg0, 222, 32);
                                        void * t169 = GM_LD(void *, ((((uint8_t *)t166) + (uintptr_t)t168 * 88) + 40));
                                        uint64_t t170 = GM_LD(uint64_t, (((((uint8_t *)t166) + (uintptr_t)t168 * 88) + 40) + 8));
                                        uint64_t t171 = gm_l11;
                                        if ((uintptr_t)t171 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t171, t170, gm_srckdgk7g9hikg0, 222, 32);
                                        uint32_t t172 = GM_LD(uint32_t, (((uint8_t *)t169) + (uintptr_t)t171 * 4));
                                        uint32_t t173 = gm_f_value_after_imta5m0_s8bq5vr((void *)NULL, cx, NULL, t164, t172);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l12 = t173;
                                        void * t174 = gm_l2;
                                        void * t175 = GM_LD(void *, (((uint8_t *)t174) + 48));
                                        uint64_t t176 = GM_LD(uint64_t, ((((uint8_t *)t174) + 48) + 8));
                                        uint32_t t177 = gm_l6;
                                        uint64_t t178 = gm_l11;
                                        if (!((uint64_t)(t178) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 223, 25);
                                        uint32_t t179 = (uint32_t)t178;
                                        uint32_t r180; bool o181 = __builtin_add_overflow(t177, t179, &r180);
                                        if (o181) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 223, 20);
                                        uint32_t t182 = r180;
                                        if ((uintptr_t)t182 >= (uintptr_t)(t176)) gm_trap_index((uintptr_t)t182, t176, gm_srckdgk7g9hikg0, 223, 13);
                                        uint32_t t183 = gm_l12;
                                        GM_ST(uint32_t, (((uint8_t *)t175) + (uintptr_t)t182 * 4), t183);
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 221, 9);
                                }
gm_lb12:;
                            }
gm_lb11:;
                            uint64_t t184 = gm_l10;
                            uint64_t t185 = (uint64_t)((uint64_t)t184 + (uint64_t)((uint64_t)1ULL));
                            gm_l10 = t185;
                        }
                    }
gm_lb9:;
                }
            }
        }
    }
    {
        void * t186 = gm_l0;
        void * t187 = GM_LD(void *, (((uint8_t *)t186) + 24));
        uint64_t t188 = GM_LD(uint64_t, ((((uint8_t *)t186) + 24) + 8));
        uint32_t t189 = gm_l3;
        if ((uintptr_t)t189 >= (uintptr_t)(t188)) gm_trap_index((uintptr_t)t189, t188, gm_srckdgk7g9hikg0, 226, 5);
        void * t190 = gm_l0;
        uint32_t t191 = GM_LD(uint32_t, (((uint8_t *)t190) + 72));
        GM_ST(uint32_t, (((uint8_t *)t187) + (uintptr_t)t189 * 4), t191);
        void * t192 = gm_l0;
        void * t193 = GM_LD(void *, (((uint8_t *)t192) + 8));
        uint64_t t194 = GM_LD(uint64_t, ((((uint8_t *)t192) + 8) + 8));
        uint32_t t195 = gm_l3;
        if ((uintptr_t)t195 >= (uintptr_t)(t194)) gm_trap_index((uintptr_t)t195, t194, gm_srckdgk7g9hikg0, 227, 5);
        uint32_t t196 = gm_l4;
        GM_ST(uint32_t, (((uint8_t *)t193) + (uintptr_t)t195 * 4), t196);
        void * t197 = gm_l0;
        void * t198 = GM_LD(void *, (((uint8_t *)t197) + 24));
        uint64_t t199 = GM_LD(uint64_t, ((((uint8_t *)t197) + 24) + 8));
        uint32_t t200 = gm_l1;
        if ((uintptr_t)t200 >= (uintptr_t)(t199)) gm_trap_index((uintptr_t)t200, t199, gm_srckdgk7g9hikg0, 228, 5);
        void * t201 = gm_l0;
        uint32_t t202 = GM_LD(uint32_t, (((uint8_t *)t201) + 72));
        GM_ST(uint32_t, (((uint8_t *)t198) + (uintptr_t)t200 * 4), t202);
        void * t203 = gm_l0;
        void * t204 = GM_LD(void *, (((uint8_t *)t203) + 8));
        uint64_t t205 = GM_LD(uint64_t, ((((uint8_t *)t203) + 8) + 8));
        uint32_t t206 = gm_l1;
        if ((uintptr_t)t206 >= (uintptr_t)(t205)) gm_trap_index((uintptr_t)t206, t205, gm_srckdgk7g9hikg0, 229, 5);
        uint32_t t207 = gm_l4;
        GM_ST(uint32_t, (((uint8_t *)t204) + (uintptr_t)t206 * 4), t207);
        uint32_t t208 = gm_l4;
        F.ret = t208;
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
__attribute__((aligned(4))) uint32_t gm_f_value_before_a0ti60b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_value_before_a0ti60b F;
    void * gm_l0; /* j */
    uint32_t gm_l1; /* b */
    void * gm_l2; /* f */
    uint32_t gm_l3; /* top */
    uint32_t gm_l4; /* r */
    uint64_t gm_l5; /* n */
    uint32_t gm_l6; /* at */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* k */
    uint32_t gm_l12; /* x */
    GM_STACK_CHECK(&F, 1310u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t15 = gm_l0;
        void * t16 = GM_LD(void *, (((uint8_t *)t15) + 24));
        uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 24) + 8));
        uint32_t t18 = gm_l1;
        if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srckdgk7g9hikg0, 204, 8);
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
        void * t20 = gm_l0;
        uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t20) + 72));
        uint8_t t22 = ((t19 == t21));
        if (t22) {
            void * t23 = gm_l0;
            void * t24 = GM_LD(void *, (((uint8_t *)t23) + 8));
            uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 8) + 8));
            uint32_t t26 = gm_l1;
            if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srckdgk7g9hikg0, 204, 42);
            uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
            F.ret = t27;
            goto gm_fret;
        }
        void * t28 = gm_l0;
        void * t29 = GM_LD(void *, ((uint8_t *)t28));
        gm_l2 = t29;
        uint32_t t30 = gm_l1;
        gm_l3 = t30;
        {
            for (;;) {
                void * t31 = gm_l0;
                void * t32 = GM_LD(void *, (((uint8_t *)t31) + 24));
                uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t31) + 24) + 8));
                uint32_t t34 = gm_l3;
                if ((uintptr_t)t34 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t34, t33, gm_srckdgk7g9hikg0, 208, 11);
                uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)t32) + (uintptr_t)t34 * 4));
                void * t36 = gm_l0;
                uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)t36) + 72));
                uint8_t t38 = (!(t35 == t37));
                if (!t38) {
                    goto gm_lb1;
                }
                void * t39 = gm_l2;
                void * t40 = GM_LD(void *, (((uint8_t *)t39) + 88));
                uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 88) + 8));
                uint32_t t42 = gm_l3;
                if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srckdgk7g9hikg0, 208, 46);
                uint64_t t43 = GM_LD(uint64_t, (((((uint8_t *)t40) + (uintptr_t)t42 * 88) + 40) + 8));
                uint8_t t44 = ((t43 == ((uint64_t)1ULL)));
                if (!t44) {
                    goto gm_lb1;
                }
                void * t45 = gm_l0;
                void * t46 = GM_LD(void *, (((uint8_t *)t45) + 56));
                uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)t45) + 56) + 8));
                void * t48 = gm_l2;
                void * t49 = GM_LD(void *, (((uint8_t *)t48) + 88));
                uint64_t t50 = GM_LD(uint64_t, ((((uint8_t *)t48) + 88) + 8));
                uint32_t t51 = gm_l3;
                if ((uintptr_t)t51 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t51, t50, gm_srckdgk7g9hikg0, 208, 88);
                void * t52 = GM_LD(void *, ((((uint8_t *)t49) + (uintptr_t)t51 * 88) + 40));
                uint64_t t53 = GM_LD(uint64_t, (((((uint8_t *)t49) + (uintptr_t)t51 * 88) + 40) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t53, gm_srckdgk7g9hikg0, 208, 88);
                uint32_t t54 = GM_LD(uint32_t, (((uint8_t *)t52) + (uintptr_t)((uint64_t)0ULL) * 4));
                if ((uintptr_t)t54 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t54, t47, gm_srckdgk7g9hikg0, 208, 79);
                uint32_t t55 = GM_LD(uint32_t, (((uint8_t *)t46) + (uintptr_t)t54 * 4));
                void * t56 = gm_l0;
                uint32_t t57 = GM_LD(uint32_t, (((uint8_t *)t56) + 72));
                uint8_t t58 = (!(t55 == t57));
                if (!t58) {
                    goto gm_lb1;
                }
                void * t59 = gm_l2;
                void * t60 = GM_LD(void *, (((uint8_t *)t59) + 88));
                uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t59) + 88) + 8));
                uint32_t t62 = gm_l3;
                if ((uintptr_t)t62 >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)t62, t61, gm_srckdgk7g9hikg0, 208, 131);
                void * t63 = GM_LD(void *, ((((uint8_t *)t60) + (uintptr_t)t62 * 88) + 40));
                uint64_t t64 = GM_LD(uint64_t, (((((uint8_t *)t60) + (uintptr_t)t62 * 88) + 40) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t64, gm_srckdgk7g9hikg0, 208, 131);
                uint32_t t65 = GM_LD(uint32_t, (((uint8_t *)t63) + (uintptr_t)((uint64_t)0ULL) * 4));
                uint32_t t66 = gm_l1;
                uint8_t t67 = (!(t65 == t66));
                if (!t67) {
                    goto gm_lb1;
                }
                {
                    void * t68 = gm_l2;
                    void * t69 = GM_LD(void *, (((uint8_t *)t68) + 88));
                    uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 88) + 8));
                    uint32_t t71 = gm_l3;
                    if ((uintptr_t)t71 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t71, t70, gm_srckdgk7g9hikg0, 208, 171);
                    void * t72 = GM_LD(void *, ((((uint8_t *)t69) + (uintptr_t)t71 * 88) + 40));
                    uint64_t t73 = GM_LD(uint64_t, (((((uint8_t *)t69) + (uintptr_t)t71 * 88) + 40) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t73, gm_srckdgk7g9hikg0, 208, 171);
                    uint32_t t74 = GM_LD(uint32_t, (((uint8_t *)t72) + (uintptr_t)((uint64_t)0ULL) * 4));
                    gm_l3 = t74;
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    {
        gm_l4 = ((uint32_t)4294967295ULL);
        void * t75 = gm_l0;
        void * t76 = GM_LD(void *, (((uint8_t *)t75) + 24));
        uint64_t t77 = GM_LD(uint64_t, ((((uint8_t *)t75) + 24) + 8));
        uint32_t t78 = gm_l3;
        if ((uintptr_t)t78 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t78, t77, gm_srckdgk7g9hikg0, 210, 8);
        uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)t76) + (uintptr_t)t78 * 4));
        void * t80 = gm_l0;
        uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)t80) + 72));
        uint8_t t82 = ((t79 == t81));
        if (t82) {
            void * t83 = gm_l0;
            void * t84 = GM_LD(void *, (((uint8_t *)t83) + 8));
            uint64_t t85 = GM_LD(uint64_t, ((((uint8_t *)t83) + 8) + 8));
            uint32_t t86 = gm_l3;
            if ((uintptr_t)t86 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t86, t85, gm_srckdgk7g9hikg0, 210, 41);
            uint32_t t87 = GM_LD(uint32_t, (((uint8_t *)t84) + (uintptr_t)t86 * 4));
            gm_l4 = t87;
        } else {
            void * t88 = gm_l2;
            void * t89 = GM_LD(void *, (((uint8_t *)t88) + 88));
            uint64_t t90 = GM_LD(uint64_t, ((((uint8_t *)t88) + 88) + 8));
            uint32_t t91 = gm_l3;
            if ((uintptr_t)t91 >= (uintptr_t)(t90)) gm_trap_index((uintptr_t)t91, t90, gm_srckdgk7g9hikg0, 210, 64);
            uint64_t t92 = GM_LD(uint64_t, (((((uint8_t *)t89) + (uintptr_t)t91 * 88) + 40) + 8));
            uint8_t t93 = ((t92 == ((uint64_t)1ULL)));
            if (t93) {
                void * t94 = gm_l0;
                void * t95 = gm_l2;
                void * t96 = GM_LD(void *, (((uint8_t *)t95) + 88));
                uint64_t t97 = GM_LD(uint64_t, ((((uint8_t *)t95) + 88) + 8));
                uint32_t t98 = gm_l3;
                if ((uintptr_t)t98 >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)t98, t97, gm_srckdgk7g9hikg0, 211, 27);
                void * t99 = GM_LD(void *, ((((uint8_t *)t96) + (uintptr_t)t98 * 88) + 40));
                uint64_t t100 = GM_LD(uint64_t, (((((uint8_t *)t96) + (uintptr_t)t98 * 88) + 40) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t100)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t100, gm_srckdgk7g9hikg0, 211, 27);
                uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)t99) + (uintptr_t)((uint64_t)0ULL) * 4));
                uint32_t t102 = gm_f_value_after_imta5m0_sso7d0d((void *)NULL, cx, NULL, t94, t101);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l4 = t102;
            } else {
                void * t103 = gm_l2;
                void * t104 = GM_LD(void *, (((uint8_t *)t103) + 88));
                uint64_t t105 = GM_LD(uint64_t, ((((uint8_t *)t103) + 88) + 8));
                uint32_t t106 = gm_l3;
                if ((uintptr_t)t106 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t106, t105, gm_srckdgk7g9hikg0, 212, 15);
                uint64_t t107 = GM_LD(uint64_t, (((((uint8_t *)t104) + (uintptr_t)t106 * 88) + 40) + 8));
                uint8_t t108 = (t107 > ((uint64_t)1ULL));
                if (t108) {
                    void * t109 = gm_l2;
                    void * t110 = GM_LD(void *, (((uint8_t *)t109) + 88));
                    uint64_t t111 = GM_LD(uint64_t, ((((uint8_t *)t109) + 88) + 8));
                    uint32_t t112 = gm_l3;
                    if ((uintptr_t)t112 >= (uintptr_t)(t111)) gm_trap_index((uintptr_t)t112, t111, gm_srckdgk7g9hikg0, 213, 14);
                    uint64_t t113 = GM_LD(uint64_t, (((((uint8_t *)t110) + (uintptr_t)t112 * 88) + 40) + 8));
                    gm_l5 = t113;
                    void * t114 = gm_l2;
                    uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)t114) + 48) + 8));
                    if (!((uint64_t)(t115) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 214, 15);
                    uint32_t t116 = (uint32_t)t115;
                    gm_l6 = t116;
                    gm_l8 = ((uint64_t)0ULL);
                    uint64_t t117 = gm_l5;
                    gm_l7 = t117;
                    {
                        for (;;) {
                            uint64_t t118 = gm_l8;
                            uint64_t t119 = gm_l7;
                            uint8_t t120 = (t118 < t119);
                            if (!t120) {
                                goto gm_lb4;
                            }
                            {
                                {
                                    {
                                        void * t121 = gm_l2;
                                        void * t122 = (void *)(((uint8_t *)t121) + 48);
                                        gm_b0_1 t123 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t122, ((uint32_t)4294967295ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb7;
                                    }
gm_lb8:;
                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 215, 9);
                                }
gm_lb7:;
                            }
gm_lb6:;
                            uint64_t t124 = gm_l8;
                            uint64_t t125 = (uint64_t)((uint64_t)t124 + (uint64_t)((uint64_t)1ULL));
                            gm_l8 = t125;
                        }
                    }
gm_lb4:;
                    void * t126 = gm_l2;
                    void * t127 = gm_l0;
                    gm_t9qkh0rsooc8d t128 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t127) + 76));
                    gm_t9qkh0rsooc8d t129 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                    gm_t9qkh0rsooc8d t130 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                    uint32_t t131 = gm_l6;
                    uint64_t t132 = gm_l5;
                    gm_t9qkh0rsooc8d t133;
                    GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)7ULL));
                    if (!((uint64_t)(t132) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 216, 57);
                    uint32_t t134 = (uint32_t)t132;
                    gm_tv02ib90236ti t135;
                    GM_ST(uint8_t, (uint8_t *)&t135 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t135 + 6, 0);
                    GM_ST(uint32_t, (uint8_t *)&t135 + 28, 0);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 0), t133);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 1), t128);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 2), t129);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 3), t130);
                    GM_ST(uint8_t, ((uint8_t *)&t135 + 4), ((uint8_t)1ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 8), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 12), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 16), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 20), t131);
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 24), t134);
                    GM_ST(int64_t, ((uint8_t *)&t135 + 32), ((int64_t)0LL));
                    uint32_t t136 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t126, &t135);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l4 = t136;
                    void * t137 = gm_l2;
                    void * t138 = GM_LD(void *, (((uint8_t *)t137) + 88));
                    uint64_t t139 = GM_LD(uint64_t, ((((uint8_t *)t137) + 88) + 8));
                    uint32_t t140 = gm_l3;
                    if ((uintptr_t)t140 >= (uintptr_t)(t139)) gm_trap_index((uintptr_t)t140, t139, gm_srckdgk7g9hikg0, 217, 9);
                    void * t141 = (void *)(((uint8_t *)t138) + (uintptr_t)t140 * 88);
                    uint32_t t142 = gm_l4;
                    gm_b0_1 t143 = gm_f_insert_d2f3mei_sso7d0d((void *)NULL, cx, NULL, t141, ((uint64_t)0ULL), t142);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t144 = gm_l0;
                    void * t145 = (void *)(((uint8_t *)t144) + 80);
                    uint32_t t146 = gm_l4;
                    gm_b0_1 t147 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t145, t146);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t148 = gm_l0;
                    void * t149 = GM_LD(void *, (((uint8_t *)t148) + 24));
                    uint64_t t150 = GM_LD(uint64_t, ((((uint8_t *)t148) + 24) + 8));
                    uint32_t t151 = gm_l3;
                    if ((uintptr_t)t151 >= (uintptr_t)(t150)) gm_trap_index((uintptr_t)t151, t150, gm_srckdgk7g9hikg0, 219, 9);
                    void * t152 = gm_l0;
                    uint32_t t153 = GM_LD(uint32_t, (((uint8_t *)t152) + 72));
                    GM_ST(uint32_t, (((uint8_t *)t149) + (uintptr_t)t151 * 4), t153);
                    void * t154 = gm_l0;
                    void * t155 = GM_LD(void *, (((uint8_t *)t154) + 8));
                    uint64_t t156 = GM_LD(uint64_t, ((((uint8_t *)t154) + 8) + 8));
                    uint32_t t157 = gm_l3;
                    if ((uintptr_t)t157 >= (uintptr_t)(t156)) gm_trap_index((uintptr_t)t157, t156, gm_srckdgk7g9hikg0, 220, 9);
                    uint32_t t158 = gm_l4;
                    GM_ST(uint32_t, (((uint8_t *)t155) + (uintptr_t)t157 * 4), t158);
                    gm_l10 = ((uint64_t)0ULL);
                    uint64_t t159 = gm_l5;
                    gm_l9 = t159;
                    {
                        for (;;) {
                            uint64_t t160 = gm_l10;
                            uint64_t t161 = gm_l9;
                            uint8_t t162 = (t160 < t161);
                            if (!t162) {
                                goto gm_lb9;
                            }
                            {
                                {
                                    {
                                        uint64_t t163 = gm_l10;
                                        gm_l11 = t163;
                                        void * t164 = gm_l0;
                                        void * t165 = gm_l2;
                                        void * t166 = GM_LD(void *, (((uint8_t *)t165) + 88));
                                        uint64_t t167 = GM_LD(uint64_t, ((((uint8_t *)t165) + 88) + 8));
                                        uint32_t t168 = gm_l3;
                                        if ((uintptr_t)t168 >= (uintptr_t)(t167)) gm_trap_index((uintptr_t)t168, t167, gm_srckdgk7g9hikg0, 222, 32);
                                        void * t169 = GM_LD(void *, ((((uint8_t *)t166) + (uintptr_t)t168 * 88) + 40));
                                        uint64_t t170 = GM_LD(uint64_t, (((((uint8_t *)t166) + (uintptr_t)t168 * 88) + 40) + 8));
                                        uint64_t t171 = gm_l11;
                                        if ((uintptr_t)t171 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t171, t170, gm_srckdgk7g9hikg0, 222, 32);
                                        uint32_t t172 = GM_LD(uint32_t, (((uint8_t *)t169) + (uintptr_t)t171 * 4));
                                        uint32_t t173 = gm_f_value_after_imta5m0_sso7d0d((void *)NULL, cx, NULL, t164, t172);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l12 = t173;
                                        void * t174 = gm_l2;
                                        void * t175 = GM_LD(void *, (((uint8_t *)t174) + 48));
                                        uint64_t t176 = GM_LD(uint64_t, ((((uint8_t *)t174) + 48) + 8));
                                        uint32_t t177 = gm_l6;
                                        uint64_t t178 = gm_l11;
                                        if (!((uint64_t)(t178) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckdgk7g9hikg0, 223, 25);
                                        uint32_t t179 = (uint32_t)t178;
                                        uint32_t r180; bool o181 = __builtin_add_overflow(t177, t179, &r180);
                                        if (o181) gm_trap("integer overflow in `+`", gm_srckdgk7g9hikg0, 223, 20);
                                        uint32_t t182 = r180;
                                        if ((uintptr_t)t182 >= (uintptr_t)(t176)) gm_trap_index((uintptr_t)t182, t176, gm_srckdgk7g9hikg0, 223, 13);
                                        uint32_t t183 = gm_l12;
                                        GM_ST(uint32_t, (((uint8_t *)t175) + (uintptr_t)t182 * 4), t183);
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srckdgk7g9hikg0, 221, 9);
                                }
gm_lb12:;
                            }
gm_lb11:;
                            uint64_t t184 = gm_l10;
                            uint64_t t185 = (uint64_t)((uint64_t)t184 + (uint64_t)((uint64_t)1ULL));
                            gm_l10 = t185;
                        }
                    }
gm_lb9:;
                }
            }
        }
    }
    {
        void * t186 = gm_l0;
        void * t187 = GM_LD(void *, (((uint8_t *)t186) + 24));
        uint64_t t188 = GM_LD(uint64_t, ((((uint8_t *)t186) + 24) + 8));
        uint32_t t189 = gm_l3;
        if ((uintptr_t)t189 >= (uintptr_t)(t188)) gm_trap_index((uintptr_t)t189, t188, gm_srckdgk7g9hikg0, 226, 5);
        void * t190 = gm_l0;
        uint32_t t191 = GM_LD(uint32_t, (((uint8_t *)t190) + 72));
        GM_ST(uint32_t, (((uint8_t *)t187) + (uintptr_t)t189 * 4), t191);
        void * t192 = gm_l0;
        void * t193 = GM_LD(void *, (((uint8_t *)t192) + 8));
        uint64_t t194 = GM_LD(uint64_t, ((((uint8_t *)t192) + 8) + 8));
        uint32_t t195 = gm_l3;
        if ((uintptr_t)t195 >= (uintptr_t)(t194)) gm_trap_index((uintptr_t)t195, t194, gm_srckdgk7g9hikg0, 227, 5);
        uint32_t t196 = gm_l4;
        GM_ST(uint32_t, (((uint8_t *)t193) + (uintptr_t)t195 * 4), t196);
        void * t197 = gm_l0;
        void * t198 = GM_LD(void *, (((uint8_t *)t197) + 24));
        uint64_t t199 = GM_LD(uint64_t, ((((uint8_t *)t197) + 24) + 8));
        uint32_t t200 = gm_l1;
        if ((uintptr_t)t200 >= (uintptr_t)(t199)) gm_trap_index((uintptr_t)t200, t199, gm_srckdgk7g9hikg0, 228, 5);
        void * t201 = gm_l0;
        uint32_t t202 = GM_LD(uint32_t, (((uint8_t *)t201) + 72));
        GM_ST(uint32_t, (((uint8_t *)t198) + (uintptr_t)t200 * 4), t202);
        void * t203 = gm_l0;
        void * t204 = GM_LD(void *, (((uint8_t *)t203) + 8));
        uint64_t t205 = GM_LD(uint64_t, ((((uint8_t *)t203) + 8) + 8));
        uint32_t t206 = gm_l1;
        if ((uintptr_t)t206 >= (uintptr_t)(t205)) gm_trap_index((uintptr_t)t206, t205, gm_srckdgk7g9hikg0, 229, 5);
        uint32_t t207 = gm_l4;
        GM_ST(uint32_t, (((uint8_t *)t204) + (uintptr_t)t206 * 4), t207);
        uint32_t t208 = gm_l4;
        F.ret = t208;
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
extern __attribute__((aligned(4))) uint32_t gm_f_value_otblfd7(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
