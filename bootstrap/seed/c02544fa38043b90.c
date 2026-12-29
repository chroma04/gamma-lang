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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c3t36dlh4g5_t;
typedef struct gm_csc7lc6jlkqkuq { uint64_t f0; uint64_t f1; } gm_csc7lc6jlkqkuq;
typedef struct { const void *f0; uint8_t f1[8]; } gm_csd3p6j3fi7_t;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3g87bhjcmn_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km7q0ie45th_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kt5h0kaajkp_t;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; } gm_t2abnvcnt53ot;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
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
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_csc7lc6jlkqkuq) == 16 && _Alignof(gm_csc7lc6jlkqkuq) == 8 && offsetof(gm_csc7lc6jlkqkuq, f0) == 0 && offsetof(gm_csc7lc6jlkqkuq, f1) == 8, "layout of `Mark`");
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t2abnvcnt53ot) == 4 && _Alignof(gm_t2abnvcnt53ot) == 1 && offsetof(gm_t2abnvcnt53ot, f0) == 0 && offsetof(gm_t2abnvcnt53ot, f1) == 1 && offsetof(gm_t2abnvcnt53ot, f2) == 2 && offsetof(gm_t2abnvcnt53ot, f3) == 3, "layout of `(u8, u8, u8, u8)`");
typedef struct { uint64_t f0; gm_b16_8 f1; gm_t88rcucg1b7uk f2; uint8_t p3[4]; gm_b16_8 f3; } gm_t2b8bn9g6c03m;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; gm_b16_8 f2; gm_t88rcucg1b7uk f3; uint8_t p4[4]; void * f4; } gm_t4tm0650nn5to;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint64_t v0; gm_t88rcucg1b7uk v1; } f1; } gm_t5e6kkuq21nig;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; uint8_t f2; uint8_t pe[3]; } gm_t5gbni51lo843;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_t5v0c8ia6a5mo;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(u64, u64, u64, u64)`");
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; void * f2; } gm_t6f9getr6gcpr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
typedef struct { uint64_t f0; void * f1; gm_t88rcucg1b7uk f2; gm_t9805qtonbsag f3; uint8_t pe[4]; } gm_t9710lf0s8d2q;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; } gm_t9d4sf0vqn7dt;
_Static_assert(sizeof(gm_t9p38b040grms) == 32 && _Alignof(gm_t9p38b040grms) == 16 && offsetof(gm_t9p38b040grms, f0) == 0 && offsetof(gm_t9p38b040grms, f1) == 16, "layout of `?u128`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; gm_b16_8 f3; } gm_tammvh1iespi3;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_b16_8 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_tdgfduqjheqdm;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; void * f1; } gm_tigq7qi6cu756;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t pe[3]; } gm_toceffb697p0u;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; } gm_tplpbqf3duvn3;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_tl874t2atnlh3 f0; gm_t88rcucg1b7uk f1; } gm_trlabqsjjp0ds;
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
_Static_assert(sizeof(gm_t2b8bn9g6c03m) == 48 && _Alignof(gm_t2b8bn9g6c03m) == 8 && offsetof(gm_t2b8bn9g6c03m, f0) == 0 && offsetof(gm_t2b8bn9g6c03m, f1) == 8 && offsetof(gm_t2b8bn9g6c03m, f2) == 24 && offsetof(gm_t2b8bn9g6c03m, f3) == 32, "layout of `(usize, string, Ty, []const u32)`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t4tm0650nn5to) == 56 && _Alignof(gm_t4tm0650nn5to) == 8 && offsetof(gm_t4tm0650nn5to, f0) == 0 && offsetof(gm_t4tm0650nn5to, f1) == 16 && offsetof(gm_t4tm0650nn5to, f2) == 24 && offsetof(gm_t4tm0650nn5to, f3) == 40 && offsetof(gm_t4tm0650nn5to, f4) == 48, "layout of `OpInfo`");
_Static_assert(sizeof(gm_t5e6kkuq21nig) == 16 && _Alignof(gm_t5e6kkuq21nig) == 8 && offsetof(gm_t5e6kkuq21nig, f0) == 0 && offsetof(gm_t5e6kkuq21nig, f1) == 8, "layout of `ArrayLen`");
_Static_assert(sizeof(gm_t5gbni51lo843) == 20 && _Alignof(gm_t5gbni51lo843) == 4 && offsetof(gm_t5gbni51lo843, f0) == 0 && offsetof(gm_t5gbni51lo843, f1) == 4 && offsetof(gm_t5gbni51lo843, f2) == 16, "layout of `(t: Ty, span: Span, arg: bool)`");
_Static_assert(sizeof(gm_t5v0c8ia6a5mo) == 56 && _Alignof(gm_t5v0c8ia6a5mo) == 8 && offsetof(gm_t5v0c8ia6a5mo, f0) == 0 && offsetof(gm_t5v0c8ia6a5mo, f1) == 16 && offsetof(gm_t5v0c8ia6a5mo, f2) == 20 && offsetof(gm_t5v0c8ia6a5mo, f3) == 32 && offsetof(gm_t5v0c8ia6a5mo, f4) == 40 && offsetof(gm_t5v0c8ia6a5mo, f5) == 48, "layout of `ParamInfo`");
_Static_assert(sizeof(gm_t6f9getr6gcpr) == 24 && _Alignof(gm_t6f9getr6gcpr) == 8 && offsetof(gm_t6f9getr6gcpr, f0) == 0 && offsetof(gm_t6f9getr6gcpr, f1) == 4 && offsetof(gm_t6f9getr6gcpr, f2) == 16, "layout of `Prechecked`");
typedef struct { gm_trqfvmjtt4sij f0; gm_b16_8 f1; } gm_t6igi6646q59o;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { gm_t6f9getr6gcpr f0; uint8_t f1; uint8_t pe[7]; } gm_t6o9qfcuqmagd;
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
typedef struct { void * f0; void * f1; uint64_t f2; uint64_t f3; uint32_t f4; uint8_t p5[4]; gm_trqfvmjtt4sij f5; uint64_t f6; gm_trqfvmjtt4sij f7; uint32_t f8; uint8_t pe[4]; } gm_t72vjnq98v7qn;
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_t9710lf0s8d2q) == 32 && _Alignof(gm_t9710lf0s8d2q) == 8 && offsetof(gm_t9710lf0s8d2q, f0) == 0 && offsetof(gm_t9710lf0s8d2q, f1) == 8 && offsetof(gm_t9710lf0s8d2q, f2) == 16 && offsetof(gm_t9710lf0s8d2q, f3) == 20, "layout of `PendingConst`");
_Static_assert(sizeof(gm_t9d4sf0vqn7dt) == 16 && _Alignof(gm_t9d4sf0vqn7dt) == 4 && offsetof(gm_t9d4sf0vqn7dt, f0) == 0 && offsetof(gm_t9d4sf0vqn7dt, f1) == 4, "layout of `(u32, Span)`");
_Static_assert(sizeof(gm_tammvh1iespi3) == 56 && _Alignof(gm_tammvh1iespi3) == 8 && offsetof(gm_tammvh1iespi3, f0) == 0 && offsetof(gm_tammvh1iespi3, f1) == 16 && offsetof(gm_tammvh1iespi3, f2) == 24 && offsetof(gm_tammvh1iespi3, f3) == 40, "layout of `EffectInfo`");
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; gm_tl874t2atnlh3 f3; uint8_t f4; uint8_t p5[3]; void * f5; gm_b16_8 f6; void * f7; } gm_tblkd491pk4cr;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tdgfduqjheqdm) == 64 && _Alignof(gm_tdgfduqjheqdm) == 8 && offsetof(gm_tdgfduqjheqdm, f0) == 0 && offsetof(gm_tdgfduqjheqdm, f1) == 8 && offsetof(gm_tdgfduqjheqdm, f2) == 24 && offsetof(gm_tdgfduqjheqdm, f3) == 40 && offsetof(gm_tdgfduqjheqdm, f4) == 48 && offsetof(gm_tdgfduqjheqdm, f5) == 56, "layout of `FnDef`");
typedef struct { gm_tdgfduqjheqdm f0; uint8_t f1; uint8_t pe[7]; } gm_tdn4erebgflsv;
typedef struct { gm_tiilmfd16v3fc f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tdskrbqu6vg0m;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tigq7qi6cu756) == 24 && _Alignof(gm_tigq7qi6cu756) == 8 && offsetof(gm_tigq7qi6cu756, f0) == 0 && offsetof(gm_tigq7qi6cu756, f1) == 16, "layout of `Slot(Span, ?^Expr)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; uint64_t f3; void * f4; gm_tkn42u7na3t81 f5; uint64_t f6; void * f7; gm_t9qkh0rsooc8d f8; uint8_t p9[7]; void * f9; } gm_tjcptv9sagfq8;
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_tkaapcii86udk f0; uint64_t f1; } gm_to6glrduves6o;
_Static_assert(sizeof(gm_toceffb697p0u) == 16 && _Alignof(gm_toceffb697p0u) == 4 && offsetof(gm_toceffb697p0u, f0) == 0 && offsetof(gm_toceffb697p0u, f1) == 12, "layout of `?Span`");
typedef struct { gm_t2b8bn9g6c03m f0; uint32_t f1; uint8_t pe[4]; } gm_tp3bh60nheb1p;
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
_Static_assert(sizeof(gm_tplpbqf3duvn3) == 8 && _Alignof(gm_tplpbqf3duvn3) == 4 && offsetof(gm_tplpbqf3duvn3, f0) == 0 && offsetof(gm_tplpbqf3duvn3, f1) == 4, "layout of `WithSlot`");
typedef struct { gm_tiilmfd16v3fc f0; uint8_t f1; uint8_t pe[7]; } gm_tqu3m2l3n8mnc;
typedef struct { gm_toceffb697p0u f0; uint8_t f1; uint8_t pe[3]; } gm_trj4m8pa99qp7;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trlabqsjjp0ds) == 16 && _Alignof(gm_trlabqsjjp0ds) == 4 && offsetof(gm_trlabqsjjp0ds, f0) == 0 && offsetof(gm_trlabqsjjp0ds, f1) == 12, "layout of `(Span, Ty)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { gm_th2lqbo77pvsc f0; uint32_t f1; uint8_t pe[4]; } gm_tuanp0jbrlb6j;
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { unsigned __int128 v0; double v1; uint8_t v2; void * v3; gm_tkaapcii86udk v4; gm_to6glrduves6o v5; void * v6; void * v7; void * v8; gm_ttggq7ng4kp3p v9; uint32_t v10; gm_ttggq7ng4kp3p v11; gm_ttggq7ng4kp3p v12; } f1; } gm_t6evimt84lndq;
_Static_assert(sizeof(gm_t6igi6646q59o) == 56 && _Alignof(gm_t6igi6646q59o) == 8 && offsetof(gm_t6igi6646q59o, f0) == 0 && offsetof(gm_t6igi6646q59o, f1) == 40, "layout of `InferTable`");
_Static_assert(sizeof(gm_t6o9qfcuqmagd) == 32 && _Alignof(gm_t6o9qfcuqmagd) == 8 && offsetof(gm_t6o9qfcuqmagd, f0) == 0 && offsetof(gm_t6o9qfcuqmagd, f1) == 24, "layout of `?Prechecked`");
_Static_assert(sizeof(gm_t72vjnq98v7qn) == 136 && _Alignof(gm_t72vjnq98v7qn) == 8 && offsetof(gm_t72vjnq98v7qn, f0) == 0 && offsetof(gm_t72vjnq98v7qn, f1) == 8 && offsetof(gm_t72vjnq98v7qn, f2) == 16 && offsetof(gm_t72vjnq98v7qn, f3) == 24 && offsetof(gm_t72vjnq98v7qn, f4) == 32 && offsetof(gm_t72vjnq98v7qn, f5) == 40 && offsetof(gm_t72vjnq98v7qn, f6) == 80 && offsetof(gm_t72vjnq98v7qn, f7) == 88 && offsetof(gm_t72vjnq98v7qn, f8) == 128, "layout of `Machine`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tblkd491pk4cr) == 144 && _Alignof(gm_tblkd491pk4cr) == 8 && offsetof(gm_tblkd491pk4cr, f0) == 0 && offsetof(gm_tblkd491pk4cr, f1) == 16 && offsetof(gm_tblkd491pk4cr, f2) == 56 && offsetof(gm_tblkd491pk4cr, f3) == 96 && offsetof(gm_tblkd491pk4cr, f4) == 108 && offsetof(gm_tblkd491pk4cr, f5) == 112 && offsetof(gm_tblkd491pk4cr, f6) == 120 && offsetof(gm_tblkd491pk4cr, f7) == 136, "layout of `MonoCx`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdn4erebgflsv) == 72 && _Alignof(gm_tdn4erebgflsv) == 8 && offsetof(gm_tdn4erebgflsv, f0) == 0 && offsetof(gm_tdn4erebgflsv, f1) == 64, "layout of `?FnDef`");
_Static_assert(sizeof(gm_tdskrbqu6vg0m) == 32 && _Alignof(gm_tdskrbqu6vg0m) == 8 && offsetof(gm_tdskrbqu6vg0m, f0) == 0 && offsetof(gm_tdskrbqu6vg0m, f1) == 24, "layout of `Slot((u32, []const Ty), Ty)`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
_Static_assert(sizeof(gm_tjcptv9sagfq8) == 88 && _Alignof(gm_tjcptv9sagfq8) == 8 && offsetof(gm_tjcptv9sagfq8, f0) == 0 && offsetof(gm_tjcptv9sagfq8, f1) == 16 && offsetof(gm_tjcptv9sagfq8, f2) == 28 && offsetof(gm_tjcptv9sagfq8, f3) == 32 && offsetof(gm_tjcptv9sagfq8, f4) == 40 && offsetof(gm_tjcptv9sagfq8, f5) == 48 && offsetof(gm_tjcptv9sagfq8, f6) == 56 && offsetof(gm_tjcptv9sagfq8, f7) == 64 && offsetof(gm_tjcptv9sagfq8, f8) == 72 && offsetof(gm_tjcptv9sagfq8, f9) == 80, "layout of `ConstDef`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
typedef struct { gm_tuanp0jbrlb6j f0; uint8_t f1; uint8_t pe[7]; } gm_tjvtgq0p0sehv;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; uint64_t f2; gm_b16_8 f3; gm_t88rcucg1b7uk f4; uint8_t p5[4]; gm_tnpifv20irnph f5; gm_b16_8 f6; gm_tqu3m2l3n8mnc f7; uint8_t f8; uint8_t p9[3]; gm_t9805qtonbsag f9; uint8_t p10[4]; uint64_t f10; gm_b16_8 f11; gm_b16_8 f12; gm_b16_8 f13; } gm_tl3kk5hlfr2df;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_to6glrduves6o) == 32 && _Alignof(gm_to6glrduves6o) == 8 && offsetof(gm_to6glrduves6o, f0) == 0 && offsetof(gm_to6glrduves6o, f1) == 24, "layout of `(start: Place, len: u64)`");
_Static_assert(sizeof(gm_tp3bh60nheb1p) == 56 && _Alignof(gm_tp3bh60nheb1p) == 8 && offsetof(gm_tp3bh60nheb1p, f0) == 0 && offsetof(gm_tp3bh60nheb1p, f1) == 48, "layout of `Slot((usize, string, Ty, []const u32), u32)`");
_Static_assert(sizeof(gm_tqu3m2l3n8mnc) == 32 && _Alignof(gm_tqu3m2l3n8mnc) == 8 && offsetof(gm_tqu3m2l3n8mnc, f0) == 0 && offsetof(gm_tqu3m2l3n8mnc, f1) == 24, "layout of `?FnInstance`");
typedef struct { gm_t428ue2u3hf5g f0; uint8_t f1; uint8_t pe[7]; } gm_trgmlgt2gmmjs;
_Static_assert(sizeof(gm_trj4m8pa99qp7) == 20 && _Alignof(gm_trj4m8pa99qp7) == 4 && offsetof(gm_trj4m8pa99qp7, f0) == 0 && offsetof(gm_trj4m8pa99qp7, f1) == 16, "layout of `?NeedsAt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_tuanp0jbrlb6j) == 32 && _Alignof(gm_tuanp0jbrlb6j) == 8 && offsetof(gm_tuanp0jbrlb6j, f0) == 0 && offsetof(gm_tuanp0jbrlb6j, f1) == 24, "layout of `ForLabel`");
_Static_assert(sizeof(gm_t6evimt84lndq) == 48 && _Alignof(gm_t6evimt84lndq) == 16 && offsetof(gm_t6evimt84lndq, f0) == 0 && offsetof(gm_t6evimt84lndq, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
typedef struct { gm_t6evimt84lndq f0; uint8_t f1; uint8_t pe[15]; } gm_tjoi8o798ne9k;
_Static_assert(sizeof(gm_tjvtgq0p0sehv) == 40 && _Alignof(gm_tjvtgq0p0sehv) == 8 && offsetof(gm_tjvtgq0p0sehv, f0) == 0 && offsetof(gm_tjvtgq0p0sehv, f1) == 32, "layout of `?ForLabel`");
_Static_assert(sizeof(gm_tl3kk5hlfr2df) == 200 && _Alignof(gm_tl3kk5hlfr2df) == 8 && offsetof(gm_tl3kk5hlfr2df, f0) == 0 && offsetof(gm_tl3kk5hlfr2df, f1) == 16 && offsetof(gm_tl3kk5hlfr2df, f2) == 32 && offsetof(gm_tl3kk5hlfr2df, f3) == 40 && offsetof(gm_tl3kk5hlfr2df, f4) == 56 && offsetof(gm_tl3kk5hlfr2df, f5) == 64 && offsetof(gm_tl3kk5hlfr2df, f6) == 80 && offsetof(gm_tl3kk5hlfr2df, f7) == 96 && offsetof(gm_tl3kk5hlfr2df, f8) == 128 && offsetof(gm_tl3kk5hlfr2df, f9) == 132 && offsetof(gm_tl3kk5hlfr2df, f10) == 144 && offsetof(gm_tl3kk5hlfr2df, f11) == 152 && offsetof(gm_tl3kk5hlfr2df, f12) == 168 && offsetof(gm_tl3kk5hlfr2df, f13) == 184, "layout of `FnSig`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t9805qtonbsag f1; gm_t9805qtonbsag f2; gm_tkn42u7na3t81 f3; uint8_t p4[4]; gm_tjvtgq0p0sehv f4; gm_tkn42u7na3t81 f5; gm_tqu3m2l3n8mnc f6; } gm_tnqmlaad6uchl;
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t6evimt84lndq v0; void * v1; gm_tbgd14esf0jvi v2; } f1; } gm_tr7bagvonfqmg;
_Static_assert(sizeof(gm_trgmlgt2gmmjs) == 40 && _Alignof(gm_trgmlgt2gmmjs) == 8 && offsetof(gm_trgmlgt2gmmjs, f0) == 0 && offsetof(gm_trgmlgt2gmmjs, f1) == 32, "layout of `?ConstKey`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
typedef struct { gm_tnqmlaad6uchl f0; uint8_t f1; uint8_t pe[7]; } gm_t403eokj7ifg9;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_tjoi8o798ne9k) == 64 && _Alignof(gm_tjoi8o798ne9k) == 16 && offsetof(gm_tjoi8o798ne9k, f0) == 0 && offsetof(gm_tjoi8o798ne9k, f1) == 48, "layout of `?Value`");
_Static_assert(sizeof(gm_tnqmlaad6uchl) == 112 && _Alignof(gm_tnqmlaad6uchl) == 8 && offsetof(gm_tnqmlaad6uchl, f0) == 0 && offsetof(gm_tnqmlaad6uchl, f1) == 4 && offsetof(gm_tnqmlaad6uchl, f2) == 12 && offsetof(gm_tnqmlaad6uchl, f3) == 20 && offsetof(gm_tnqmlaad6uchl, f4) == 32 && offsetof(gm_tnqmlaad6uchl, f5) == 72 && offsetof(gm_tnqmlaad6uchl, f6) == 80, "layout of `ClauseInfo`");
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_tr7bagvonfqmg) == 64 && _Alignof(gm_tr7bagvonfqmg) == 16 && offsetof(gm_tr7bagvonfqmg, f0) == 0 && offsetof(gm_tr7bagvonfqmg, f1) == 16, "layout of `EvalResult`");
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_t403eokj7ifg9) == 120 && _Alignof(gm_t403eokj7ifg9) == 8 && offsetof(gm_t403eokj7ifg9, f0) == 0 && offsetof(gm_t403eokj7ifg9, f1) == 112, "layout of `?ClauseInfo`");
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
typedef struct { gm_t5si4verbkncp f0; uint8_t f1; uint8_t pe[7]; } gm_ti19qe78ki36r;
typedef struct { gm_trqfvmjtt4sij f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; uint32_t f5; uint8_t f6; uint8_t p7[3]; uint64_t f7; gm_t9805qtonbsag f8; uint8_t f9; uint8_t f10; uint8_t p11[2]; gm_tkn42u7na3t81 f11; uint8_t p12[4]; gm_t403eokj7ifg9 f12; gm_trqfvmjtt4sij f13; gm_trqfvmjtt4sij f14; } gm_tjhr0bdm69ios;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
typedef struct { gm_tjhr0bdm69ios f0; void * f1; uint64_t f2; gm_trqfvmjtt4sij f3; gm_t6igi6646q59o f4; gm_trqfvmjtt4sij f5; gm_trqfvmjtt4sij f6; gm_trqfvmjtt4sij f7; gm_trqfvmjtt4sij f8; gm_trj4m8pa99qp7 f9; uint8_t p10[4]; gm_trqfvmjtt4sij f10; uint8_t f11; uint8_t p12[7]; gm_t6o9qfcuqmagd f12; gm_trqfvmjtt4sij f13; gm_trqfvmjtt4sij f14; gm_trqfvmjtt4sij f15; gm_trqfvmjtt4sij f16; gm_trqfvmjtt4sij f17; gm_trqfvmjtt4sij f18; gm_trqfvmjtt4sij f19; gm_trqfvmjtt4sij f20; gm_trqfvmjtt4sij f21; gm_trqfvmjtt4sij f22; gm_trqfvmjtt4sij f23; gm_trqfvmjtt4sij f24; gm_trqfvmjtt4sij f25; gm_trqfvmjtt4sij f26; uint8_t f27; uint8_t p28[7]; gm_trqfvmjtt4sij f28; void * f29; } gm_t3jjh873ae1da;
_Static_assert(sizeof(gm_ti19qe78ki36r) == 104 && _Alignof(gm_ti19qe78ki36r) == 8 && offsetof(gm_ti19qe78ki36r, f0) == 0 && offsetof(gm_ti19qe78ki36r, f1) == 96, "layout of `?Expr`");
_Static_assert(sizeof(gm_tjhr0bdm69ios) == 384 && _Alignof(gm_tjhr0bdm69ios) == 8 && offsetof(gm_tjhr0bdm69ios, f0) == 0 && offsetof(gm_tjhr0bdm69ios, f1) == 40 && offsetof(gm_tjhr0bdm69ios, f2) == 48 && offsetof(gm_tjhr0bdm69ios, f3) == 64 && offsetof(gm_tjhr0bdm69ios, f4) == 104 && offsetof(gm_tjhr0bdm69ios, f5) == 144 && offsetof(gm_tjhr0bdm69ios, f6) == 148 && offsetof(gm_tjhr0bdm69ios, f7) == 152 && offsetof(gm_tjhr0bdm69ios, f8) == 160 && offsetof(gm_tjhr0bdm69ios, f9) == 168 && offsetof(gm_tjhr0bdm69ios, f10) == 169 && offsetof(gm_tjhr0bdm69ios, f11) == 172 && offsetof(gm_tjhr0bdm69ios, f12) == 184 && offsetof(gm_tjhr0bdm69ios, f13) == 304 && offsetof(gm_tjhr0bdm69ios, f14) == 344, "layout of `Frame`");
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
_Static_assert(sizeof(gm_t3jjh873ae1da) == 1376 && _Alignof(gm_t3jjh873ae1da) == 8 && offsetof(gm_t3jjh873ae1da, f0) == 0 && offsetof(gm_t3jjh873ae1da, f1) == 384 && offsetof(gm_t3jjh873ae1da, f2) == 392 && offsetof(gm_t3jjh873ae1da, f3) == 400 && offsetof(gm_t3jjh873ae1da, f4) == 440 && offsetof(gm_t3jjh873ae1da, f5) == 496 && offsetof(gm_t3jjh873ae1da, f6) == 536 && offsetof(gm_t3jjh873ae1da, f7) == 576 && offsetof(gm_t3jjh873ae1da, f8) == 616 && offsetof(gm_t3jjh873ae1da, f9) == 656 && offsetof(gm_t3jjh873ae1da, f10) == 680 && offsetof(gm_t3jjh873ae1da, f11) == 720 && offsetof(gm_t3jjh873ae1da, f12) == 728 && offsetof(gm_t3jjh873ae1da, f13) == 760 && offsetof(gm_t3jjh873ae1da, f14) == 800 && offsetof(gm_t3jjh873ae1da, f15) == 840 && offsetof(gm_t3jjh873ae1da, f16) == 880 && offsetof(gm_t3jjh873ae1da, f17) == 920 && offsetof(gm_t3jjh873ae1da, f18) == 960 && offsetof(gm_t3jjh873ae1da, f19) == 1000 && offsetof(gm_t3jjh873ae1da, f20) == 1040 && offsetof(gm_t3jjh873ae1da, f21) == 1080 && offsetof(gm_t3jjh873ae1da, f22) == 1120 && offsetof(gm_t3jjh873ae1da, f23) == 1160 && offsetof(gm_t3jjh873ae1da, f24) == 1200 && offsetof(gm_t3jjh873ae1da, f25) == 1240 && offsetof(gm_t3jjh873ae1da, f26) == 1280 && offsetof(gm_t3jjh873ae1da, f27) == 1320 && offsetof(gm_t3jjh873ae1da, f28) == 1328 && offsetof(gm_t3jjh873ae1da, f29) == 1368, "layout of `FnCx`");
struct gm_fr_add_label_50fj7vv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_array_length_f852tll {
    gm_frame h;
    void * l0; /* s */
    uint8_t l6; /* has_value_param */
    uint8_t l7; /* on_type */
    gm_t5e6kkuq21nig ret;
};
struct gm_fr_body_when_cond_2coms3p {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_check_const_expr_2ot4q9v {
    gm_frame h;
    gm_t3jjh873ae1da l5; /* cx */
    void * ret;
};
struct gm_fr_check_consts_fsj0q4a {
    gm_frame h;
    gm_tjcptv9sagfq8 l2; /* c */
    gm_b0_1 ret;
};
struct gm_fr_check_declared_defaults_m12p6ao {
    gm_frame h;
    gm_tl3kk5hlfr2df l4; /* f */
    gm_t5v0c8ia6a5mo l7; /* p */
    gm_tammvh1iespi3 l12; /* e */
    gm_t4tm0650nn5to l15; /* o */
    gm_b0_1 ret;
};
struct gm_fr_check_static_assert_s4f7i6i {
    gm_frame h;
    gm_t6evimt84lndq l5; /* v */
    gm_t4gut2c9fj1kt l7; /* d */
    gm_b0_1 ret;
};
struct gm_fr_compile_error_qlau792 {
    gm_frame h;
    gm_t5si4verbkncp l5; /* m */
    gm_b0_1 ret;
};
struct gm_fr_computed_arg_8ochfmp {
    gm_frame h;
    gm_trqfvmjtt4sij l7; /* text */
    gm_t2b8bn9g6c03m l12; /* key */
    gm_trqfvmjtt4sij l15; /* args */
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_computed_expr_k563gpl {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* map */
    gm_trqfvmjtt4sij l10; /* locals */
    gm_tblkd491pk4cr l11; /* mc */
    void * ret;
};
struct gm_fr_computed_text_cgahd4q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_const_hook_2qtf05o {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_const_id_2mlh0og {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_const_string_jdjj62s {
    gm_frame h;
    gm_t6evimt84lndq l4; /* v */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_const_value_fr4coi4 {
    gm_frame h;
    gm_tjcptv9sagfq8 l4; /* c */
    void * ret;
};
struct gm_fr_contains_gkki4kq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_def_of_m512sbu {
    gm_frame h;
    gm_tdgfduqjheqdm l2; /* d */
    gm_tdgfduqjheqdm ret;
};
struct gm_fr_default_const_k60bpu4 {
    gm_frame h;
    gm_tjcptv9sagfq8 l5; /* c */
    uint8_t ret;
};
struct gm_fr_depends_on_params_khui57h {
    gm_frame h;
    void * l0; /* s */
    uint8_t l2; /* found */
    uint8_t ret;
};
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_empty_effects_r0iv3pv {
    gm_frame h;
    gm_tnpifv20irnph ret;
};
struct gm_fr_empty_slice_2m8gj6q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_6trg8r7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8fnsr5h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_92arfe8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_he774nl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_jbu9fo3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lpero57 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_obvrmf4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_9v5hgl3 {
    gm_frame h;
    gm_t2b8bn9g6c03m l1; /* k */
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_r57c8pl {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_rk2q65k {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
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
struct gm_fr_escapes_0j96sk5 {
    gm_frame h;
    gm_t6evimt84lndq l0; /* v */
    gm_t6evimt84lndq l7; /* x */
    uint8_t ret;
};
struct gm_fr_eval_computed_bk58m2t {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* map */
    gm_trqfvmjtt4sij l11; /* locals */
    gm_tblkd491pk4cr l12; /* mc */
    gm_t6evimt84lndq l15; /* value */
    gm_trqfvmjtt4sij l18; /* names */
    gm_trqfvmjtt4sij l25; /* owned */
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_eval_typed_m82ie8p {
    gm_frame h;
    gm_tjoi8o798ne9k ret;
};
struct gm_fr_evaluate_ukvgal2 {
    gm_frame h;
    gm_t6evimt84lndq l3; /* v */
    gm_tjoi8o798ne9k ret;
};
struct gm_fr_extend_lfqasgq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_file_o15fqku {
    gm_frame h;
    void * ret;
};
struct gm_fr_find_8gjlcrm {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_8kid9ah {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_72aakis {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_7jfh8ok {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_mgbjoc7 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_rrfhis8 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_obkd1ja {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_pl7csb5 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_finish_const_tk4l20a {
    gm_frame h;
    gm_tjcptv9sagfq8 l2; /* c */
    gm_t6evimt84lndq l5; /* v */
    uint8_t ret;
};
struct gm_fr_fn_9a1fl4j {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_b1hf3tu_46 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_61 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_62 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_da11bji {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_j96r63t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_mt9tuaa {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_06lg16a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_3ahqitg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_80i8qff {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e79cvtl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h4jcodi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_j4sks15 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_smsifvs {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_uthdi26 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vom8db6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_generic_arg_c40ue9u {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_generic_default_q9pl1b6 {
    gm_frame h;
    void * ret;
};
struct gm_fr_get_2r4ruu5 {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_get_3m6kqv9 {
    gm_frame h;
    gm_tsplfr33dsvji ret;
};
struct gm_fr_get_pk8ncss {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_get_untrdve {
    gm_frame h;
    gm_t2b8bn9g6c03m l1; /* k */
    gm_t9805qtonbsag ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_072iase {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_5od0tsu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_mn77c08 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_has_param_u9t0efs {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_install_db2gf1l {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_int_ci6airg {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_site_8sr7vam {
    gm_frame h;
    gm_tet9guhev5r4u l2; /* i */
    uint8_t ret;
};
struct gm_fr_key_eq_18aook6 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_d5vn1ip {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_g427kh8 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_qbdovsi {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_9mr9j1u {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_ckite1s {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_hj5j24t {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_qa443hf {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_len_ty_nkbf2gl {
    gm_frame h;
    gm_tbil905j7kv47 l3; /* i */
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_oalq03d {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_p9s2t99 {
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
struct gm_fr_local_const_b6dhg2g {
    gm_frame h;
    gm_t6evimt84lndq l11; /* v */
    gm_t6evimt84lndq l12; /* x */
    gm_t9805qtonbsag ret;
};
struct gm_fr_mark_vedqs3l {
    gm_frame h;
    gm_t2lqu8jsj511d ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_mentions_error_37knu7r {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_names_params_oiufeim {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_new_computed_i71gntn {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_non_constant_part_itk7b0v {
    gm_frame h;
    void * l0; /* s */
    gm_tkn42u7na3t81 l2; /* bad */
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_one_expr_q6kn0hn {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* l */
    gm_b16_8 ret;
};
struct gm_fr_open_instance_nj3k7la {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_param_n8kgsdm {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_param_name_rbnop5l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_0rapspb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_atdh66p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_brfdjgi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_tu9od693vb52r l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_h69n5fi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_kiclmcn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_84l3tjc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_jlravlt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_vk84h2s {
    gm_frame h;
    gm_t2b8bn9g6c03m l1; /* k */
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_1sqb3ir {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8d9s646 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8skjmj4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_rfr29fg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_vdhjifc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_trap_1kollts {
    gm_frame h;
    gm_t4gut2c9fj1kt l3; /* d */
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
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_slice_5dt9121 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_static_assert_k8dt551 {
    gm_frame h;
    gm_ti19qe78ki36r l4; /* cond */
    gm_t5si4verbkncp l5; /* c */
    gm_t5si4verbkncp l6; /* c */
    gm_t5si4verbkncp l9; /* m */
    void * ret;
};
struct gm_fr_string_bytes_l9peo43 {
    gm_frame h;
    gm_t6evimt84lndq l1; /* v */
    gm_t72vjnq98v7qn l2; /* m */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_string_ty_j74ff0o {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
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
struct gm_fr_type_of_expr_l8qm9vv {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_u8_ty_afkvj25 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unscope_type_params_bofhhep {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unsupported_t7lgvp9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_visit_terhk74 {
    gm_frame h;
    gm_closure l1; /* f */
    gm_b0_1 ret;
};
struct gm_fr_walk_v858co7 {
    gm_frame h;
    void * l0; /* s */
    gm_closure l2; /* f */
    gm_tlehlk3mrhb8h l3; /* k */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq1r633cskta(const uint8_t *a, const uint8_t *b);
inline bool gm_eq454mmfkqbo(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqf8lvnv0fhh(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqj8l93j9lm3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
inline bool gm_eqrmvoa03cpj(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) uint32_t gm_f_add_const_8u8b1ja(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_add_const_8u8b1ja_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_any_since_o1kpm84(void * a0, gm_csc7lc6jlkqkuq a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t5e6kkuq21nig gm_f_array_length_f852tll(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint8_t a3);
__attribute__((aligned(4))) void gm_f_backtrace_name_of_aa66v2g(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_backtrace_name_of_aa66v2g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_body_when_cond_2coms3p(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_body_when_cond_2coms3p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_check_const_expr_2ot4q9v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tkn42u7na3t81 a3);
__attribute__((aligned(4))) void * gm_f_check_const_expr_2ot4q9v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tkn42u7na3t81 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_consts_fsj0q4a(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_consts_fsj0q4a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_declared_defaults_m12p6ao(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_declared_defaults_m12p6ao_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_static_assert_s4f7i6i(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_tl874t2atnlh3 a3, gm_toceffb697p0u a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_static_assert_s4f7i6i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_tl874t2atnlh3 a3, gm_toceffb697p0u a4);
__attribute__((aligned(4))) void * gm_f_clone_expr_af0u1qc(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_clone_expr_af0u1qc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_compile_error_qlau792(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_compile_error_qlau792_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_computed_arg_8ochfmp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, void * a3, gm_t88rcucg1b7uk a4);
__attribute__((aligned(4))) void * gm_f_computed_expr_k563gpl(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_computed_expr_k563gpl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_computed_text_cgahd4q(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_hook_2qtf05o(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tkn42u7na3t81 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_hook_2qtf05o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tkn42u7na3t81 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_id_2mlh0og(void * a0, gm_cseahvg8v7p0vs a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) void gm_f_const_string_jdjj62s(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_const_string_jdjj62s_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void * gm_f_const_value_fr4coi4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_const_value_fr4coi4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_def_of_m512sbu(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_default_const_k60bpu4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) uint8_t gm_f_default_const_k60bpu4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) uint8_t gm_f_depends_on_params_khui57h(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2m8gj6q(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6trg8r7(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8fnsr5h(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_he774nl(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jbu9fo3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lpero57(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_obvrmf4(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_9v5hgl3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_r57c8pl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_rk2q65k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_rk2q65k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_error_count_omtt6qd(void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_escapes_0j96sk5(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_escapes_0j96sk5_c(gm_t6evimt84lndq a0);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_eval_computed_bk58m2t(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_eval_typed_m82ie8p(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void gm_f_eval_typed_m82ie8p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void gm_f_evaluate_ukvgal2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_evaluate_ukvgal2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_lfqasgq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_8gjlcrm(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_8kid9ah(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_72aakis(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_7jfh8ok(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_mgbjoc7(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_rrfhis8(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_nab29co(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_obkd1ja(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_pl7csb5(void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_finish_const_tk4l20a(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_finish_const_tk4l20a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_finish_m8t0599(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_finish_m8t0599_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_9a1fl4j(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_46(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_61(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_62(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_fn_cx_hgvq15e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2, gm_tnpifv20irnph a3);
__attribute__((aligned(4))) void gm_f_fn_cx_hgvq15e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2, gm_tnpifv20irnph a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_da11bji(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_j96r63t(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_mt9tuaa(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_ucigeht(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_for_each_component_o5cuh7c(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_06lg16a(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_06lg16a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3ahqitg(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3ahqitg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_80i8qff(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_80i8qff_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h4jcodi(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h4jcodi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_he6jnp0(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j4sks15(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j4sks15_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_smsifvs(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uthdi26(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uthdi26_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vom8db6(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_generic_arg_c40ue9u(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_generic_default_q9pl1b6(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, void * a3, gm_t88rcucg1b7uk a4);
__attribute__((aligned(4))) void * gm_f_generic_default_q9pl1b6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, void * a3, gm_t88rcucg1b7uk a4);
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_get_2r4ruu5(void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_tsplfr33dsvji gm_f_get_3m6kqv9(void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) void gm_f_get_mk00hfd(void *gm_out, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_pk8ncss(void * a0, gm_trlabqsjjp0ds a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_untrdve(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_072iase(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_5od0tsu(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_mn77c08(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_mn77c08_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_install_db2gf1l(void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_signed_integer_s66djm7(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_site_8sr7vam(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_18aook6(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_d5vn1ip(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_g427kh8(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_qbdovsi(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_9mr9j1u(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_ckite1s(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_hj5j24t(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_qa443hf(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_len_expr_i134fvg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_len_ty_nkbf2gl(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_oalq03d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_oalq03d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_local_const_b6dhg2g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tkn42u7na3t81 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_local_const_b6dhg2g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tkn42u7na3t81 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_low128_j3ssqrq(void *gm_out, const void * a0);
__attribute__((aligned(4))) void gm_f_machine_mv7ob92(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_machine_mv7ob92_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_csc7lc6jlkqkuq gm_f_mark_vedqs3l(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_mentions_error_37knu7r(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void gm_f_mono_cx_msi2ev2(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_tl874t2atnlh3 a1, void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_mono_cx_msi2ev2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_tl874t2atnlh3 a1, void * a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_mono_expr_p8qb7fe(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_mono_expr_p8qb7fe_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_names_params_oiufeim(void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_new_15vqrvd(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_15vqrvd_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_computed_i71gntn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint32_t gm_f_new_nested_fn_r5u4ioo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint64_t a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, gm_tnpifv20irnph a7);
__attribute__((aligned(4))) uint32_t gm_f_new_nested_fn_r5u4ioo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint64_t a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, gm_tnpifv20irnph a7);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_non_constant_part_itk7b0v(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_expr_q6kn0hn(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_expr_q6kn0hn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_open_instance_nj3k7la(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_param_n8kgsdm(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_name_rbnop5l(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_prepare_0r9bic7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_prepare_0r9bic7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0rapspb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0rapspb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_atdh66p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_brfdjgi(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_84l3tjc(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_jlravlt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_jlravlt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_vk84h2s(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8d9s646(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_rfr29fg(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vdhjifc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vdhjifc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_trap_1kollts(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_trap_1kollts_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_reset_dg0kphe(void * a0, gm_csc7lc6jlkqkuq a1);
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_run_rq2eqmk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_run_rq2eqmk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_scope_adt_params_goha1a6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_scope_adt_params_goha1a6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_scoped_params_ntb2k5e(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_static_assert_k8dt551(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_static_assert_k8dt551_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) void gm_f_string_bytes_l9peo43(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_string_bytes_l9peo43_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_string_of_plna4gu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_string_of_plna4gu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_to_u128_6mpj0l5(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da(const void * a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_r5ea3is(const void * a0);
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_type_of_expr_l8qm9vv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_unscope_type_params_bofhhep(void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_usize_key_rs1gk1r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_value_key_vki574i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) void gm_f_visit_terhk74(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) void gm_f_walk_v858co7(void * a0, gm_csguankko4lmhd a1, gm_closure a2);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash1r633cskta(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash454mmfkqbo(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash9m6mvtmgde(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashf8lvnv0fhh(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashff85ac10o3(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashj8l93j9lm3(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashrmvoa03cpj(const uint8_t *v, uint64_t h);
extern const gm_c3t36dlh4g5_t gm_c3t36dlh4g5[1] __attribute__((aligned(8)));
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const gm_csd3p6j3fi7_t gm_csd3p6j3fi7[1] __attribute__((aligned(8)));
extern const gm_k3g87bhjcmn_t gm_k3g87bhjcmn[1] __attribute__((aligned(8)));
extern const gm_km7q0ie45th_t gm_km7q0ie45th[1] __attribute__((aligned(8)));
extern const gm_kt5h0kaajkp_t gm_kt5h0kaajkp[1] __attribute__((aligned(8)));
extern const uint8_t gm_s32428dkdndn7[141];
extern const uint8_t gm_s33hvuvcdjs1b[11];
extern const uint8_t gm_s403c4opvpe1m[86];
extern const uint8_t gm_s88n2j7klshfh[11];
extern const uint8_t gm_s8ckgohq4msba[19];
extern const uint8_t gm_s8ta4feq24fk9[12];
extern const uint8_t gm_s98novtk49ooh[28];
extern const uint8_t gm_s9gu0s8i5nn2u[9];
extern const uint8_t gm_sa9e77lq9q04p[16];
extern const uint8_t gm_sbd6ket0ql5ab[9];
extern const uint8_t gm_sblodmj4vs4nd[24];
extern const uint8_t gm_sg12s7bns50dg[201];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_shcail1g86pp0[26];
extern const uint8_t gm_sig8ahbvm8eb8[10];
extern const uint8_t gm_siic7p394dov6[13];
extern const uint8_t gm_sj4cbut2umg1f[35];
extern const uint8_t gm_sjguhtmsnuhlj[58];
extern const uint8_t gm_sk5d5fbcb3pir[10];
extern const uint8_t gm_skhd03cqcl7er[28];
extern const uint8_t gm_slg1gdqpr4sdg[49];
extern const uint8_t gm_smsf0v36m37b1[66];
extern const uint8_t gm_sna4vk4o059d0[10];
extern const uint8_t gm_so0m8vf92uemo[66];
extern const uint8_t gm_sotq953jaddja[58];
extern const uint8_t gm_sp5mk8jqu8dn0[70];
extern const uint8_t gm_sqa5rf17c57e4[5];
extern const uint8_t gm_sqk4m1hc1n4b5[49];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src3d0v42kavhv7[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclv0dcbbfhves[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcstmd1b5da98l[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_ss75kiikq7m3h[28];
extern const uint8_t gm_sta9bvnin7dlr[36];
extern const gm_tmpl gm_tple7i0r0sg6sjs;
extern const gm_tmpl gm_tplg21ilonldhva;
extern const gm_tmpl gm_tplgjeridtvkml4;
extern const gm_tmpl gm_tpljhar6jmbtsst;
extern const gm_tmpl gm_tpll8q455cp9mhi;
extern const gm_tmpl gm_tplm0bsttjtt8b0;
extern const gm_tmpl gm_tplq5m29vuvogu6;
extern const gm_tmpl gm_tplruf3ms5lqgst;
extern const gm_tmpl gm_tplsbqgr9k4itq0;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq1r633cskta(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqff85ac10o3(a + 0, b + 0)) return false;
    if (!gm_eq9m6mvtmgde(a + 12, b + 12)) return false;
    return true;
}
inline bool gm_eq454mmfkqbo(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 4) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint64_t, a) == GM_LD(uint64_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eqf8lvnv0fhh(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eqrmvoa03cpj(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eqj8l93j9lm3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq6groq37ram(a + 0, b + 0)) return false;
    if (!gm_eq0iqiubfm7e(a + 8, b + 8)) return false;
    if (!gm_eq9m6mvtmgde(a + 24, b + 24)) return false;
    if (!gm_eq454mmfkqbo(a + 32, b + 32)) return false;
    return true;
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline bool gm_eqrmvoa03cpj(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    for (uintptr_t i = 0; i < n; i++) if (!gm_eq9m6mvtmgde(pa + i * 4, pb + i * 4)) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_add_label_50fj7vv F;
    void * gm_l0; /* d */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 40);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_tbgd14esf0jvi t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b0_1 t7 = gm_f_push_kiclmcn((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_add_label_50fj7vv F;
    void * gm_l0; /* d */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 40);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_tbgd14esf0jvi t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b0_1 t7 = gm_f_push_kiclmcn_sso7d0d((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_computed_text_cgahd4q(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_computed_text_cgahd4q F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 304));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 304) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 367, 64);
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t3) + (uintptr_t)t5 * 16));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_id_2mlh0og(void * a0, gm_cseahvg8v7p0vs a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_const_id_2mlh0og F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 2320);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l2;
    gm_trlabqsjjp0ds t6;
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t6 + 12), t5);
    gm_t9805qtonbsag t7 = gm_f_get_pk8ncss(t3, t6);
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_contains_gkki4kq F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* needle */
    GM_STACK_CHECK_SHALLOW(&F, 101u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_tf5srh4mp4b3i gm_l3;
    gm_b16_8 t5 = gm_l0;
    gm_b16_8 t6 = gm_l1;
    gm_tf5srh4mp4b3i t7 = gm_f_find_nab29co(t5, t6);
    gm_l3 = t7;
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
            if (t8) {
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
        gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 113, 50);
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
inline __attribute__((aligned(4))) void gm_f_def_of_m512sbu(void *gm_out, void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_def_of_m512sbu F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tdn4erebgflsv gm_l3;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = (void *)(((uint8_t *)t4) + 2448);
                uint32_t t6 = gm_l1;
                gm_f_get_mk00hfd((void *)&gm_l3, t5, t6);
            }
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[64] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 64);
            }
            {
                memmove(gm_out, ((uint8_t *)&F.l2), 64);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 496));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 496) + 8));
    uint32_t t11 = gm_l1;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srclv0dcbbfhves, 687, 5);
    memmove(gm_out, (((uint8_t *)t9) + (uintptr_t)t11 * 64), 64);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_depends_on_params_khui57h(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_depends_on_params_khui57h F;
    void * gm_l1; /* e */
    GM_STACK_CHECK(&F, 43u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = ((uint8_t)0);
    void * t2 = gm_l1;
    gm_closure t3 = ((gm_closure){(void *)gm_f_fn_da11bji, (void *)&F.h, cx});
    gm_f_visit_terhk74(t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t4 = F.l2;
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
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_effects_r0iv3pv F;
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)&t2));
    gm_tnpifv20irnph t4;
    GM_ST(gm_b16_8, ((uint8_t *)&t4 + 0), t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2m8gj6q(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_2m8gj6q F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 20)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6trg8r7(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_6trg8r7 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8fnsr5h(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8fnsr5h F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_92arfe8 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_he774nl(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_he774nl F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jbu9fo3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_jbu9fo3 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lpero57(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lpero57 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_obvrmf4(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_obvrmf4 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_9v5hgl3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2) {
    struct gm_fr_entry_9v5hgl3 F;
    void * gm_l0; /* m */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 605u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&F.l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_9mr9j1u(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&F.l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_mgbjoc7(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 56);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 56) + 48);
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
        gm_b0_1 t29 = gm_f_grow_5od0tsu((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 56);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        uint32_t t63 = gm_l2;
        gm_t2b8bn9g6c03m t64 = GM_LD(gm_t2b8bn9g6c03m, ((uint8_t *)&F.l1));
        gm_tp3bh60nheb1p t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 52, 0);
        GM_ST(gm_t2b8bn9g6c03m, ((uint8_t *)&t65 + 0), t64);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 48), t63);
        GM_ST(gm_tp3bh60nheb1p, ((uint8_t *)t62), t65);
    }
    {
        void * t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)t66);
        void * t68 = gm_l6;
        void * t69 = (void *)(((uint8_t *)t68) + 48);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
        GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
        GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_r57c8pl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_entry_r57c8pl F;
    void * gm_l0; /* m */
    gm_tiilmfd16v3fc gm_l1; /* k */
    gm_t88rcucg1b7uk gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 581u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_ckite1s(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_7jfh8ok(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 32);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 32) + 24);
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
        gm_b0_1 t29 = gm_f_grow_072iase((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 32);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        gm_t88rcucg1b7uk t63 = gm_l2;
        gm_tiilmfd16v3fc t64 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l1));
        gm_tdskrbqu6vg0m t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 28, 0);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t65 + 0), t64);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t65 + 24), t63);
        GM_ST(gm_tdskrbqu6vg0m, ((uint8_t *)t62), t65);
    }
    {
        void * t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)t66);
        void * t68 = gm_l6;
        void * t69 = (void *)(((uint8_t *)t68) + 24);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
        GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
        GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_rk2q65k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2) {
    struct gm_fr_entry_rk2q65k F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    void * gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 557u);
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
    uint64_t t7 = gm_f_key_hash_hj5j24t(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_rrfhis8(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 24);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 24) + 16);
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
        gm_b0_1 t29 = gm_f_grow_mn77c08((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 24);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        gm_tl874t2atnlh3 t63 = gm_l1;
        void * t64 = gm_l2;
        gm_tigq7qi6cu756 t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t65 + 0), t63);
        GM_ST(void *, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_tigq7qi6cu756, ((uint8_t *)t62), t65);
    }
    {
        void * t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)t66);
        void * t68 = gm_l6;
        void * t69 = (void *)(((uint8_t *)t68) + 16);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
        GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
        GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_rk2q65k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2) {
    struct gm_fr_entry_rk2q65k F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    void * gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 557u);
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
    uint64_t t7 = gm_f_key_hash_hj5j24t(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_rrfhis8(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 24);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 24) + 16);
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
        gm_b0_1 t29 = gm_f_grow_mn77c08_sso7d0d((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 24);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        gm_tl874t2atnlh3 t63 = gm_l1;
        void * t64 = gm_l2;
        gm_tigq7qi6cu756 t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t65 + 0), t63);
        GM_ST(void *, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_tigq7qi6cu756, ((uint8_t *)t62), t65);
    }
    {
        void * t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)t66);
        void * t68 = gm_l6;
        void * t69 = (void *)(((uint8_t *)t68) + 16);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
        GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
        GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_lfqasgq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_lfqasgq F;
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
        gm_b0_1 t16 = gm_f_regrow_j4iu2lk((void *)NULL, cx, NULL, t13, t14, t15);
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
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_file_o15fqku F;
    void * gm_l0; /* sm */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcv1nri2247d2r, 115, 75);
    void * t6 = (void *)(((uint8_t *)t3) + (uintptr_t)t5 * 80);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_8gjlcrm(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_8gjlcrm F;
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
    uint64_t t11 = gm_f_key_hash_qa443hf(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_72aakis(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_8kid9ah(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_8kid9ah F;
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
    uint64_t t11 = gm_f_key_hash_hj5j24t(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_rrfhis8(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_72aakis(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_72aakis F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 20);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_g427kh8(t60, t61);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_7jfh8ok(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_7jfh8ok F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 32);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_18aook6(t60, t61);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_mgbjoc7(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_mgbjoc7 F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 56);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_qbdovsi(t60, t61);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_rrfhis8(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_rrfhis8 F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 24);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_d5vn1ip(t60, t61);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_obkd1ja(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_obkd1ja F;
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
    uint64_t t11 = gm_f_key_hash_9mr9j1u(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_mgbjoc7(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_pl7csb5(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_pl7csb5 F;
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
    uint64_t t11 = gm_f_key_hash_ckite1s(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_7jfh8ok(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_9a1fl4j(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_9a1fl4j F;
    gm_t88rcucg1b7uk gm_l0; /* c */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_walk_v858co7 *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t3 = gm_l0;
    gm_closure t4 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_walk_v858co7 *)((&F.h)->up))->l2));
    gm_f_walk_v858co7(t2, GM_CONV(gm_csguankko4lmhd, t3), t4);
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_46(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_46 F;
    void * gm_l0; /* slot */
    uint64_t gm_l1; /* seed */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    if ((uintptr_t)t2 % 8 != 0) gm_trap_misaligned((uintptr_t)t2, 8, gm_srcbsc23is03ttm, 129, 142);
    void * t3 = t2;
    void * t4 = (void *)((uint8_t *)t3);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_f_key_hash_hj5j24t(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_61(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_61 F;
    void * gm_l0; /* slot */
    uint64_t gm_l1; /* seed */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    if ((uintptr_t)t2 % 8 != 0) gm_trap_misaligned((uintptr_t)t2, 8, gm_srcbsc23is03ttm, 129, 142);
    void * t3 = t2;
    void * t4 = (void *)((uint8_t *)t3);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_f_key_hash_ckite1s(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_62(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_62 F;
    void * gm_l0; /* slot */
    uint64_t gm_l1; /* seed */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    if ((uintptr_t)t2 % 8 != 0) gm_trap_misaligned((uintptr_t)t2, 8, gm_srcbsc23is03ttm, 129, 142);
    void * t3 = t2;
    void * t4 = (void *)((uint8_t *)t3);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_f_key_hash_9mr9j1u(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_j96r63t(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_j96r63t F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_closure t3 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_visit_terhk74 *)((&F.h)->up))->l1));
    gm_f_visit_terhk74(t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_06lg16a(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_06lg16a F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skhd03cqcl7er));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(27));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tple7i0r0sg6sjs), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_06lg16a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_06lg16a F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skhd03cqcl7er));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(27));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tple7i0r0sg6sjs), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3ahqitg(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3ahqitg F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s98novtk49ooh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(27));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpljhar6jmbtsst), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3ahqitg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3ahqitg F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s98novtk49ooh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(27));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpljhar6jmbtsst), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_80i8qff(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_80i8qff F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8ckgohq4msba));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplruf3ms5lqgst), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_80i8qff_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_80i8qff F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8ckgohq4msba));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplruf3ms5lqgst), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_e79cvtl F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sig8ahbvm8eb8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpll8q455cp9mhi), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_e79cvtl F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sig8ahbvm8eb8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpll8q455cp9mhi), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h4jcodi(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h4jcodi F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqa5rf17c57e4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsbqgr9k4itq0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h4jcodi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h4jcodi F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqa5rf17c57e4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsbqgr9k4itq0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j4sks15(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_j4sks15 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjguhtmsnuhlj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(57));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplm0bsttjtt8b0), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j4sks15_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_j4sks15 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjguhtmsnuhlj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(57));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplm0bsttjtt8b0), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_smsifvs(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_smsifvs F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sotq953jaddja));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(57));
    gm_b16_8 t3 = gm_f_format_he6jnp0((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplq5m29vuvogu6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uthdi26(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_uthdi26 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sj4cbut2umg1f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(34));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgjeridtvkml4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uthdi26_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_uthdi26 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sj4cbut2umg1f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(34));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgjeridtvkml4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vom8db6(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vom8db6 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sk5d5fbcb3pir));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplg21ilonldhva), t2);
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
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_get_2r4ruu5(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_2r4ruu5 F;
    void * gm_l0; /* m */
    gm_tiilmfd16v3fc gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 165u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_pl7csb5(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tkn42u7na3t81 t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    gm_t88rcucg1b7uk t12 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t9) + (uintptr_t)t11 * 32) + 24));
    gm_tkn42u7na3t81 t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[4] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tsplfr33dsvji gm_f_get_3m6kqv9(void * a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_3m6kqv9 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 189u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_8kid9ah(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tsplfr33dsvji t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    void * t12 = GM_LD(void *, ((((uint8_t *)t9) + (uintptr_t)t11 * 24) + 16));
    gm_tsplfr33dsvji t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t13 + 12, 0);
    GM_ST(void *, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[8] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_pk8ncss(void * a0, gm_trlabqsjjp0ds a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_pk8ncss F;
    void * gm_l0; /* m */
    gm_trlabqsjjp0ds gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 157u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_8gjlcrm(t2, t3);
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
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 20) + 16));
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_untrdve(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_untrdve F;
    void * gm_l0; /* m */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 141u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_obkd1ja(t2, t3);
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
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 56) + 48));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_072iase(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_072iase F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)32ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_61));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_5od0tsu(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_5od0tsu F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)56ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_62));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_mn77c08(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_mn77c08 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_46));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_mn77c08_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_mn77c08 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_46));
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_param_u9t0efs F;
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 317, 57);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    uint8_t t7 = (uint8_t)(t6 & ((uint8_t)1ULL));
    uint8_t t8 = (!(t7 == ((uint8_t)0ULL)));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_install_db2gf1l(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_install_db2gf1l F;
    void * gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    GM_ST(void *, (((uint8_t *)t2) + 2560), ((void *)gm_f_const_hook_2qtf05o));
    void * t3 = gm_l0;
    GM_ST(void *, (((uint8_t *)t3) + 2568), ((void *)gm_f_array_length_f852tll));
    void * t4 = gm_l0;
    GM_ST(void *, (((uint8_t *)t4) + 2576), ((void *)gm_f_type_of_expr_l8qm9vv));
    void * t5 = gm_l0;
    GM_ST(void *, (((uint8_t *)t5) + 2584), ((void *)gm_f_generic_arg_c40ue9u));
    void * t6 = gm_l0;
    GM_ST(void *, (((uint8_t *)t6) + 2592), ((void *)gm_f_eval_computed_bk58m2t));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_site_8sr7vam(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_site_8sr7vam F;
    void * gm_l0; /* p */
    void * gm_l1; /* d */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l3;
    void * t4 = gm_l0;
    uint8_t t5 = (uint8_t)(GM_LD(void *, (((uint8_t *)t4) + 32)) != 0);
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)t4) + 32));
        gm_l1 = t6;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        {
            void * t7 = gm_l1;
            uint8_t t8 = GM_LD(uint8_t, ((((uint8_t *)t7) + 8) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)48ULL));
            if (!t9) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l2), ((((uint8_t *)t7) + 8) + 8), 56);
            gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sa9e77lq9q04p));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(15));
            uint8_t t12 = (gm_eq0iqiubfm7e(((uint8_t *)&t10), ((uint8_t *)&t11)));
            gm_l3 = t12;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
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
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_18aook6(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_18aook6 F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 141u);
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
    {
        void * t11 = gm_l0;
        void * t12 = gm_l1;
        gm_tiilmfd16v3fc t13 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)t11));
        gm_tiilmfd16v3fc t14 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)t12));
        uint8_t t15 = (gm_eqf8lvnv0fhh(((uint8_t *)&t13), ((uint8_t *)&t14)));
        F.ret = t15;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_d5vn1ip(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_d5vn1ip F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 117u);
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
    gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)t11));
    void * t13 = gm_l1;
    gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)t13));
    uint8_t t15 = (gm_eqff85ac10o3(((uint8_t *)&t12), ((uint8_t *)&t14)));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_g427kh8(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_g427kh8 F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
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
    gm_trlabqsjjp0ds t12 = GM_LD(gm_trlabqsjjp0ds, ((uint8_t *)t11));
    void * t13 = gm_l1;
    gm_trlabqsjjp0ds t14 = GM_LD(gm_trlabqsjjp0ds, ((uint8_t *)t13));
    uint8_t t15 = (gm_eq1r633cskta(((uint8_t *)&t12), ((uint8_t *)&t14)));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_qbdovsi(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_qbdovsi F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 189u);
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
    {
        void * t11 = gm_l0;
        void * t12 = gm_l1;
        gm_t2b8bn9g6c03m t13 = GM_LD(gm_t2b8bn9g6c03m, ((uint8_t *)t11));
        gm_t2b8bn9g6c03m t14 = GM_LD(gm_t2b8bn9g6c03m, ((uint8_t *)t12));
        uint8_t t15 = (gm_eqj8l93j9lm3(((uint8_t *)&t13), ((uint8_t *)&t14)));
        F.ret = t15;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_9mr9j1u(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_9mr9j1u F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 169u);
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
    uint64_t t12 = gm_l1;
    gm_t2b8bn9g6c03m t13 = GM_LD(gm_t2b8bn9g6c03m, ((uint8_t *)t11));
    uint64_t t14 = gm_hashj8l93j9lm3(((uint8_t *)&t13), 0xcbf29ce484222325ULL ^ (uint64_t)t12);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_ckite1s(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_ckite1s F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 145u);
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
    uint64_t t12 = gm_l1;
    gm_tiilmfd16v3fc t13 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)t11));
    uint64_t t14 = gm_hashf8lvnv0fhh(((uint8_t *)&t13), 0xcbf29ce484222325ULL ^ (uint64_t)t12);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_hj5j24t(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_hj5j24t F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 133u);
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
    gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hashff85ac10o3(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_qa443hf(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_qa443hf F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 137u);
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
    gm_trlabqsjjp0ds t12 = GM_LD(gm_trlabqsjjp0ds, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash1r633cskta(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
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
inline __attribute__((aligned(4))) void gm_f_list_oalq03d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_oalq03d F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8fnsr5h();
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
inline __attribute__((aligned(4))) void gm_f_list_oalq03d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_oalq03d F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8fnsr5h();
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
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_p9s2t99 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6trg8r7();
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
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_p9s2t99 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6trg8r7();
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
inline __attribute__((aligned(4))) gm_csc7lc6jlkqkuq gm_f_mark_vedqs3l(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mark_vedqs3l F;
    void * gm_l0; /* ds */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 48));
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
inline __attribute__((aligned(4))) uint8_t gm_f_mentions_error_37knu7r(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mentions_error_37knu7r F;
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 323, 62);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    uint8_t t7 = (uint8_t)(t6 & ((uint8_t)4ULL));
    uint8_t t8 = (!(t7 == ((uint8_t)0ULL)));
    F.ret = t8;
    goto gm_fret;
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_computed_i71gntn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_new_computed_i71gntn F;
    void * gm_l0; /* t */
    gm_b16_8 gm_l1; /* text */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 304);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 304) + 8));
    uint64_t x10 = t7;
    uint64_t r8 = (uint64_t)(x10 - ((uint64_t)1ULL)); bool o9 = r8 > x10;
    if (o9) gm_trap("integer overflow in `-`", gm_src0ih77f43mhf2, 363, 6);
    uint64_t t11 = r8;
    if (!((uint64_t)(t11) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src0ih77f43mhf2, 363, 5);
    uint32_t t12 = (uint32_t)t11;
    F.ret = t12;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_non_constant_part_itk7b0v(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_non_constant_part_itk7b0v F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_tkn42u7na3t81 t2;
    memset(&t2, 0, sizeof t2);
    F.l2 = t2;
    void * t3 = F.l0;
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_closure t5 = ((gm_closure){(void *)gm_f_fn_ucigeht, (void *)&F.h, cx});
    gm_f_walk_v858co7(t3, GM_CONV(gm_csguankko4lmhd, t4), t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tkn42u7na3t81 t6 = F.l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_expr_q6kn0hn(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_one_expr_q6kn0hn F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_vp1djv1_2((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        void * t4 = gm_l0;
        gm_b0_1 t5 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t3, &(*(gm_tu9od693vb52r *)((uint8_t *)t4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_expr_q6kn0hn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_one_expr_q6kn0hn F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_vp1djv1_2_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        void * t4 = gm_l0;
        gm_b0_1 t5 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tu9od693vb52r *)((uint8_t *)t4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_param_n8kgsdm(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_param_n8kgsdm F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_tlehlk3mrhb8h t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)19ULL));
    GM_ST(uint32_t, ((uint8_t *)&t4 + 8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_name_rbnop5l(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_param_name_rbnop5l F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 264));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 264) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 358, 61);
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t3) + (uintptr_t)t5 * 16));
    F.ret = t6;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0rapspb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0rapspb F;
    void * gm_l0; /* l */
    gm_th2lqbo77pvsc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_lpero57();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vdhjifc((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0rapspb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0rapspb F;
    void * gm_l0; /* l */
    gm_th2lqbo77pvsc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_lpero57();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vdhjifc_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_atdh66p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_atdh66p F;
    void * gm_l0; /* l */
    gm_tkaapcii86udk gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_obvrmf4();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8d9s646((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_brfdjgi(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_brfdjgi F;
    void * gm_l0; /* l */
    gm_t5gbni51lo843 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_2m8gj6q();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_rfr29fg((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 20), ((uint8_t *)a1), 20);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 20)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1) {
    struct gm_fr_push_h69n5fi F;
    void * gm_l0; /* l */
    gm_tplpbqf3duvn3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_8fnsr5h();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1sqb3ir((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tplpbqf3duvn3 t15 = gm_l1;
    GM_ST(gm_tplpbqf3duvn3, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1) {
    struct gm_fr_push_h69n5fi F;
    void * gm_l0; /* l */
    gm_tplpbqf3duvn3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_8fnsr5h();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1sqb3ir_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tplpbqf3duvn3 t15 = gm_l1;
    GM_ST(gm_tplpbqf3duvn3, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_kiclmcn F;
    void * gm_l0; /* l */
    gm_tbgd14esf0jvi gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_jbu9fo3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8skjmj4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_kiclmcn F;
    void * gm_l0; /* l */
    gm_tbgd14esf0jvi gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_jbu9fo3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8skjmj4_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_t83rg2m F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ijtp9lo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_84l3tjc(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_put_84l3tjc F;
    void * gm_l0; /* m */
    gm_tiilmfd16v3fc gm_l1; /* k */
    gm_t88rcucg1b7uk gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 109u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l2;
        gm_tiilmfd16v3fc t4 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)a1));
        gm_f_entry_r57c8pl((void *)&gm_l3, (void *)NULL, cx, NULL, t2, &t4, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_t88rcucg1b7uk t7 = gm_l2;
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_jlravlt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2) {
    struct gm_fr_put_jlravlt F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    void * gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_f_entry_rk2q65k((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        void * t7 = gm_l2;
        GM_ST(void *, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_jlravlt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2) {
    struct gm_fr_put_jlravlt F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    void * gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_f_entry_rk2q65k_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        void * t7 = gm_l2;
        GM_ST(void *, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_vk84h2s(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2) {
    struct gm_fr_put_vk84h2s F;
    void * gm_l0; /* m */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 109u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l2;
        gm_t2b8bn9g6c03m t4 = GM_LD(gm_t2b8bn9g6c03m, ((uint8_t *)a1));
        gm_f_entry_9v5hgl3((void *)&gm_l3, (void *)NULL, cx, NULL, t2, &t4, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1sqb3ir F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1sqb3ir F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8d9s646(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8d9s646 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8skjmj4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8skjmj4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_rfr29fg(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_rfr29fg F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)20ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vdhjifc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vdhjifc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vdhjifc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vdhjifc F;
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
inline __attribute__((aligned(4))) void gm_f_string_bytes_l9peo43(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_string_bytes_l9peo43 F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        gm_t72vjnq98v7qn t3;
        gm_f_machine_mv7ob92((void *)&t3, (void *)NULL, cx, NULL, t2, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t3;
    }
    {
        void * t4 = (void *)((uint8_t *)&F.l2);
        gm_t6evimt84lndq t5 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a1));
        gm_f_string_of_plna4gu((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t4, &t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_string_bytes_l9peo43_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_string_bytes_l9peo43 F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        gm_t72vjnq98v7qn t3;
        gm_f_machine_mv7ob92_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, t2, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t3;
    }
    {
        void * t4 = (void *)((uint8_t *)&F.l2);
        gm_t6evimt84lndq t5 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a1));
        gm_f_string_of_plna4gu_sso7d0d((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t4, &t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_type_of_expr_l8qm9vv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_type_of_expr_l8qm9vv F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    void * gm_l3; /* ex */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l4;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    void * t4 = gm_l2;
    gm_tkn42u7na3t81 t5;
    memset(&t5, 0, sizeof t5);
    void * t6 = gm_f_check_const_expr_2ot4q9v((void *)NULL, cx, NULL, t2, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t6;
    uint8_t t7 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
    if (t7) {
        void * t8 = GM_LD(void *, ((uint8_t *)&gm_l4));
        gm_l3 = t8;
    } else {
        void * t9 = gm_l0;
        void * t10 = (void *)(((uint8_t *)t9) + 8);
        gm_t88rcucg1b7uk t11 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t11;
        goto gm_fret;
    }
    void * t12 = gm_l3;
    gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t12));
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
inline __attribute__((aligned(4))) void gm_f_unscope_type_params_bofhhep(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_unscope_type_params_bofhhep F;
    void * gm_l0; /* s */
    gm_t66j1im9ip128 gm_l1; /* before */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_f_restore_scope_edqq1v8(t2, &(*(gm_t66j1im9ip128 *)((uint8_t *)a1)));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_t7lgvp9 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3t36dlh4g5));
    gm_b16_8 t5 = gm_l2;
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b16_8 t7 = gm_f_format_e79cvtl((void *)NULL, cx, NULL, &t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b0_1 t9 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t2, t3, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_t7lgvp9 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3t36dlh4g5));
    gm_b16_8 t5 = gm_l2;
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b16_8 t7 = gm_f_format_e79cvtl_sso7d0d((void *)NULL, cx, NULL, &t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b0_1 t9 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t2, t3, t8);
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
inline __attribute__((aligned(4))) void gm_f_visit_terhk74(void * a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_visit_terhk74 F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_closure t2 = F.l1;
    void * t3 = gm_l0;
    gm_closure t4 = t2;
    gm_node *ccx5 = t4.cx;
    void * t6 = t4.code;
    gm_b0_1 t7;
    if (GM_PTR_TAGGED(t6)) {
        ((void (*)(void *))GM_PTR_UNTAG(t6))(t3);
    } else {
        t7 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t6)(t4.env, ccx5, NULL, t3);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = gm_l0;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_j96r63t, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t8, t9);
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
inline __attribute__((aligned(4))) void gm_f_walk_v858co7(void * a0, gm_csguankko4lmhd a1, gm_closure a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_walk_v858co7 F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 172u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    F.l2 = a2;
    gm_closure t2 = F.l2;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_closure t4 = t2;
    gm_node *ccx5 = t4.cx;
    void * t6 = t4.code;
    gm_b0_1 t7;
    if (GM_PTR_TAGGED(t6)) {
        ((void (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t6))(GM_CONV(gm_csguankko4lmhd, t3));
    } else {
        t7 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t6)(t4.env, ccx5, NULL, t3);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = F.l0;
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_tlehlk3mrhb8h t11;
    gm_f_kind_jcnt4hm((void *)&t11, t9, GM_CONV(gm_csguankko4lmhd, t10));
    F.l3 = t11;
    void * t12 = (void *)((uint8_t *)&F.l3);
    gm_closure t13 = ((gm_closure){(void *)gm_f_fn_9a1fl4j, (void *)&F.h, cx});
    gm_f_for_each_component_o5cuh7c(t12, t13);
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
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h) {
    uint64_t n = GM_LD(uintptr_t, v + 8); const uint8_t *d = GM_LD(void *, v);
    h = gm_mix64(h, n);
    h = gm_mix_bytes(h, d, n);
    return h;
}
inline uint64_t gm_hash1r633cskta(const uint8_t *v, uint64_t h) {
    h = gm_hashff85ac10o3(v + 0, h);
    h = gm_hash9m6mvtmgde(v + 12, h);
    return h;
}
inline uint64_t gm_hash454mmfkqbo(const uint8_t *v, uint64_t h) {
    uint64_t n = GM_LD(uintptr_t, v + 8); const uint8_t *d = GM_LD(void *, v);
    h = gm_mix64(h, n);
    for (uint64_t i = 0; i < n; i++) h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, d + i * 4));
    return h;
}
inline uint64_t gm_hash9m6mvtmgde(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    return h;
}
inline uint64_t gm_hashf8lvnv0fhh(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_hashrmvoa03cpj(v + 8, h);
    return h;
}
inline uint64_t gm_hashff85ac10o3(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 4));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 8));
    return h;
}
inline uint64_t gm_hashj8l93j9lm3(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint64_t, v + 0));
    h = gm_hash0iqiubfm7e(v + 8, h);
    h = gm_hash9m6mvtmgde(v + 24, h);
    h = gm_hash454mmfkqbo(v + 32, h);
    return h;
}
inline uint64_t gm_hashrmvoa03cpj(const uint8_t *v, uint64_t h) {
    uint64_t n = GM_LD(uintptr_t, v + 8); const uint8_t *d = GM_LD(void *, v);
    h = gm_mix64(h, n);
    for (uint64_t i = 0; i < n; i++) h = gm_hash9m6mvtmgde(d + i * 4, h);
    return h;
}
__attribute__((aligned(4))) gm_t5e6kkuq21nig gm_f_array_length_f852tll(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint8_t a3) {
    struct gm_fr_array_length_f852tll F;
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    uint8_t gm_l3; /* arg */
    uint64_t gm_l4; /* errors */
    void * gm_l5; /* ex */
    gm_t88rcucg1b7uk gm_l8; /* t */
    uint8_t gm_l9; /* known */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t5gbni51lo843 gm_l12; /* le */
    uint32_t gm_l13; /* id */
    void * gm_l14; /* cell */
    unsigned __int128 gm_l15; /* n */
    GM_STACK_CHECK(&F, 1364u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_tkn42u7na3t81 gm_l21;
    gm_tkn42u7na3t81 gm_l22;
    uint8_t gm_l23;
    gm_tlehlk3mrhb8h gm_l24;
    gm_t5e6kkuq21nig gm_l25;
    void * t21 = F.l0;
    void * t22 = GM_LD(void *, ((uint8_t *)t21));
    void * t23 = GM_LD(void *, (((uint8_t *)t22) + 8));
    uint64_t t24 = gm_f_error_count_omtt6qd(t23);
    gm_l4 = t24;
    void * t25 = F.l0;
    uint64_t t26 = gm_l1;
    void * t27 = gm_l2;
    void * t28 = F.l0;
    void * t29 = (void *)(((uint8_t *)t28) + 8);
    gm_t88rcucg1b7uk t30 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tkn42u7na3t81 t31;
    GM_ST(uint8_t, (uint8_t *)&t31 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t31 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t31), t30);
    ((uint8_t *)&t31)[4] = 1;
    void * t32 = gm_f_check_const_expr_2ot4q9v((void *)NULL, cx, NULL, t25, t26, t27, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t32;
    uint8_t t33 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
    if (t33) {
        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l16));
        gm_l5 = t34;
    } else {
        gm_t5e6kkuq21nig t35;
        GM_ST(uint8_t, (uint8_t *)&t35 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t35 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t35 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t35 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)2ULL));
        F.ret = t35;
        goto gm_fret;
    }
    void * t36 = F.l0;
    void * t37 = GM_LD(void *, ((uint8_t *)t36));
    void * t38 = GM_LD(void *, (((uint8_t *)t37) + 8));
    uint64_t t39 = gm_f_error_count_omtt6qd(t38);
    uint64_t t40 = gm_l4;
    uint8_t t41 = (!(t39 == t40));
    if (t41) {
        gm_l17 = ((uint8_t)1);
    } else {
        void * t42 = F.l0;
        void * t43 = (void *)(((uint8_t *)t42) + 8);
        void * t44 = gm_l5;
        gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t44));
        uint8_t t46 = gm_f_is_error_8k27gd1(t43, GM_CONV(gm_csguankko4lmhd, t45));
        gm_l17 = t46;
    }
    uint8_t t47 = gm_l17;
    if (t47) {
        gm_t5e6kkuq21nig t48;
        GM_ST(uint8_t, (uint8_t *)&t48 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t48 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t48 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t48 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)2ULL));
        F.ret = t48;
        goto gm_fret;
    }
    F.l6 = ((uint8_t)0);
    F.l7 = ((uint8_t)0);
    void * t49 = gm_l5;
    gm_closure t50 = ((gm_closure){(void *)gm_f_fn_mt9tuaa, (void *)&F.h, cx});
    gm_f_visit_terhk74(t49, t50);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t51 = gm_l3;
            if (!t51) {
                goto gm_lb2;
            }
            uint8_t t52 = F.l7;
            if (t52) {
                gm_l18 = ((uint8_t)1);
            } else {
                uint8_t t53 = F.l6;
                gm_l18 = t53;
            }
            uint8_t t54 = gm_l18;
            if (!t54) {
                goto gm_lb2;
            }
            uint8_t t55 = F.l6;
            uint8_t t56 = (uint8_t)!t55;
            if (t56) {
                gm_l19 = ((uint8_t)1);
            } else {
                void * t57 = F.l0;
                void * t58 = gm_l5;
                gm_tkn42u7na3t81 t59 = gm_f_len_ty_nkbf2gl((void *)NULL, cx, NULL, t57, t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l21 = t59;
                {
                    {
                        uint8_t t60 = (uint8_t)((((uint8_t *)&gm_l21))[4] != 0);
                        if (t60) {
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
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 142, 73);
                }
gm_lb3:;
                uint8_t t61 = gm_l20;
                gm_l19 = t61;
            }
            uint8_t t62 = gm_l19;
            if (!t62) {
                goto gm_lb2;
            }
            void * t63 = F.l0;
            uint64_t t64 = gm_l1;
            void * t65 = gm_l2;
            void * t66 = gm_l5;
            void * t67 = F.l0;
            void * t68 = (void *)(((uint8_t *)t67) + 8);
            gm_t88rcucg1b7uk t69 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t88rcucg1b7uk t70 = gm_f_computed_arg_8ochfmp((void *)NULL, cx, NULL, t63, t64, t65, t66, t69);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t5e6kkuq21nig t71;
            GM_ST(uint8_t, (uint8_t *)&t71 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t71 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t71 + 12, 0);
            GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t71 + 8), t70);
            F.ret = t71;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t72 = F.l7;
            if (!t72) {
                goto gm_lb7;
            }
            uint8_t t73 = F.l6;
            uint8_t t74 = (uint8_t)!t73;
            if (!t74) {
                goto gm_lb7;
            }
            void * t75 = F.l0;
            void * t76 = gm_l2;
            gm_tl874t2atnlh3 t77 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t76) + 80));
            gm_b16_8 t78;
            GM_ST(void *, (uint8_t *)&t78, (void *)(gm_s32428dkdndn7));
            GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(140));
            gm_b0_1 t79 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t75, t77, t78);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t5e6kkuq21nig t80;
            GM_ST(uint8_t, (uint8_t *)&t80 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t80 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t80 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t80 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)2ULL));
            F.ret = t80;
            goto gm_fret;
        }
gm_lb7:;
    }
gm_lb6:;
    uint8_t t81 = F.l6;
    if (t81) {
        void * t82 = F.l0;
        void * t83 = gm_l5;
        gm_tkn42u7na3t81 t84 = gm_f_len_ty_nkbf2gl((void *)NULL, cx, NULL, t82, t83);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t84;
        uint8_t t85 = (uint8_t)((((uint8_t *)&gm_l22))[4] != 0);
        if (t85) {
            gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l22));
            gm_l8 = t86;
        } else {
            void * t87 = F.l0;
            void * t88 = gm_l2;
            gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t88) + 80));
            gm_b16_8 t90;
            GM_ST(void *, (uint8_t *)&t90, (void *)(gm_sg12s7bns50dg));
            GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(200));
            gm_b0_1 t91 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t87, t89, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t5e6kkuq21nig t92;
            GM_ST(uint8_t, (uint8_t *)&t92 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t92 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t92 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t92 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)2ULL));
            F.ret = t92;
            goto gm_fret;
        }
        void * t93 = F.l0;
        void * t94 = (void *)(((uint8_t *)t93) + 8);
        gm_t88rcucg1b7uk t95 = gm_l8;
        gm_f_kind_jcnt4hm((void *)&gm_l24, t94, GM_CONV(gm_csguankko4lmhd, t95));
        {
            {
                uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                uint8_t t97 = (uint8_t)(t96 == ((uint8_t)22ULL));
                if (!t97) {
                    goto gm_lb9;
                }
                gm_l23 = ((uint8_t)1);
                goto gm_lb8;
            }
gm_lb9:;
            {
                gm_l23 = ((uint8_t)0);
                goto gm_lb8;
            }
gm_lb10:;
            gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 153, 12);
        }
gm_lb8:;
        uint8_t t98 = gm_l23;
        if (t98) {
            gm_l9 = ((uint8_t)0);
            void * t99 = F.l0;
            gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)t99) + 2808));
            gm_l10 = t100;
            gm_l11 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t102 = gm_l11;
                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t104 = (t102 < t103);
                    if (!t104) {
                        goto gm_lb11;
                    }
                    {
                        void * t105 = GM_LD(void *, ((uint8_t *)&gm_l10));
                        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                        uint64_t t107 = gm_l11;
                        {
                            {
                                memmove(((uint8_t *)&gm_l12), (((uint8_t *)t105) + (uintptr_t)t107 * 20), 20);
                                {
                                    {
                                        gm_t88rcucg1b7uk t108 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l12));
                                        gm_t88rcucg1b7uk t109 = gm_l8;
                                        uint8_t t110 = (gm_eq9m6mvtmgde(((uint8_t *)&t108), ((uint8_t *)&t109)));
                                        if (!t110) {
                                            goto gm_lb17;
                                        }
                                        gm_tl874t2atnlh3 t111 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l12) + 4));
                                        void * t112 = gm_l2;
                                        gm_tl874t2atnlh3 t113 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t112) + 80));
                                        uint8_t t114 = (gm_eqff85ac10o3(((uint8_t *)&t111), ((uint8_t *)&t113)));
                                        if (!t114) {
                                            goto gm_lb17;
                                        }
                                        gm_l9 = ((uint8_t)1);
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                }
gm_lb16:;
                                goto gm_lb14;
                            }
gm_lb15:;
                            gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 155, 13);
                        }
gm_lb14:;
                    }
gm_lb13:;
                    uint64_t t115 = gm_l11;
                    uint64_t t116 = (uint64_t)((uint64_t)t115 + (uint64_t)((uint64_t)1ULL));
                    gm_l11 = t116;
                }
            }
gm_lb11:;
            uint8_t t117 = gm_l9;
            uint8_t t118 = (uint8_t)!t117;
            if (t118) {
                void * t119 = F.l0;
                void * t120 = (void *)(((uint8_t *)t119) + 2808);
                gm_t88rcucg1b7uk t121 = gm_l8;
                void * t122 = gm_l2;
                gm_tl874t2atnlh3 t123 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t122) + 80));
                uint8_t t124 = gm_l3;
                gm_t5gbni51lo843 t125;
                GM_ST(uint8_t, (uint8_t *)&t125 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t125 + 18, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t125 + 0), t121);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t125 + 4), t123);
                GM_ST(uint8_t, ((uint8_t *)&t125 + 16), t124);
                gm_b0_1 t126 = gm_f_push_brfdjgi((void *)NULL, cx, NULL, t120, &t125);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
        gm_t88rcucg1b7uk t127 = gm_l8;
        gm_t5e6kkuq21nig t128;
        GM_ST(uint8_t, (uint8_t *)&t128 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t128 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t128 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t128 + 12, 0);
        GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)1ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t128 + 8), t127);
        F.ret = t128;
        goto gm_fret;
    }
    void * t129 = F.l0;
    gm_b16_8 t130;
    GM_ST(void *, (uint8_t *)&t130, (void *)(gm_s9gu0s8i5nn2u));
    GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(8));
    void * t131 = gm_l2;
    gm_tl874t2atnlh3 t132 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t131) + 80));
    void * t133 = gm_l5;
    gm_t88rcucg1b7uk t134 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t133));
    uint64_t t135 = gm_l1;
    void * t136 = gm_l2;
    void * t137 = F.l0;
    void * t138 = (void *)(((uint8_t *)t137) + 8);
    gm_t88rcucg1b7uk t139 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t138);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tkn42u7na3t81 t140;
    GM_ST(uint8_t, (uint8_t *)&t140 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t140 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t140), t139);
    ((uint8_t *)&t140)[4] = 1;
    void * t141 = F.l0;
    uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)t141) + 3096));
    void * t143 = gm_l5;
    gm_t9qkh0rsooc8d t144;
    GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)1ULL));
    gm_tjcptv9sagfq8 t145;
    GM_ST(uint8_t, (uint8_t *)&t145 + 73, 0);
    GM_ST(uint16_t, (uint8_t *)&t145 + 74, 0);
    GM_ST(uint32_t, (uint8_t *)&t145 + 76, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t145 + 0), t130);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t145 + 16), t132);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t145 + 28), t134);
    GM_ST(uint64_t, ((uint8_t *)&t145 + 32), t135);
    GM_ST(void *, ((uint8_t *)&t145 + 40), t136);
    GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t145 + 48), t140);
    GM_ST(uint64_t, ((uint8_t *)&t145 + 56), t142);
    GM_ST(void *, ((uint8_t *)&t145 + 64), t143);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t145 + 72), t144);
    GM_ST(void *, ((uint8_t *)&t145 + 80), ((void *)0));
    uint32_t t146 = gm_f_add_const_8u8b1ja((void *)NULL, cx, NULL, t129, &t145);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t146;
    void * t147 = F.l0;
    uint32_t t148 = gm_l13;
    uint8_t t149 = gm_f_finish_const_tk4l20a((void *)NULL, cx, NULL, t147, t148);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t150 = (uint8_t)!t149;
    if (t150) {
        gm_t5e6kkuq21nig t151;
        GM_ST(uint8_t, (uint8_t *)&t151 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t151 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t151 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t151 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)2ULL));
        F.ret = t151;
        goto gm_fret;
    }
    void * t152 = F.l0;
    void * t153 = GM_LD(void *, (((uint8_t *)t152) + 2280));
    uint64_t t154 = GM_LD(uint64_t, ((((uint8_t *)t152) + 2280) + 8));
    uint32_t t155 = gm_l13;
    if ((uintptr_t)t155 >= (uintptr_t)(t154)) gm_trap_index((uintptr_t)t155, t154, gm_srcstmd1b5da98l, 164, 13);
    uint8_t t156 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t153) + (uintptr_t)t155 * 88) + 80)) != 0);
    if (t156) {
        void * t157 = GM_LD(void *, ((((uint8_t *)t153) + (uintptr_t)t155 * 88) + 80));
        gm_l14 = t157;
    } else {
        gm_t5e6kkuq21nig t158;
        GM_ST(uint8_t, (uint8_t *)&t158 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t158 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t158 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t158 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t158 + 0), ((uint8_t)2ULL));
        F.ret = t158;
        goto gm_fret;
    }
    {
        {
            void * t159 = gm_l14;
            uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)t159) + 0));
            uint8_t t161 = (uint8_t)(t160 == ((uint8_t)0ULL));
            if (!t161) {
                goto gm_lb19;
            }
            unsigned __int128 t162 = GM_LD(unsigned __int128, (((uint8_t *)t159) + 16));
            gm_l15 = t162;
            unsigned __int128 t163 = gm_l15;
            if (!((unsigned __int128)(t163) <= (((unsigned __int128)0ULL << 64) | 18446744073709551615ULL))) gm_trap("integer conversion out of range", gm_srcstmd1b5da98l, 166, 12);
            uint64_t t164 = (uint64_t)t163;
            gm_t5e6kkuq21nig t165;
            GM_ST(uint8_t, (uint8_t *)&t165 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t165 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t165 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)0ULL));
            GM_ST(uint64_t, ((uint8_t *)&t165 + 8), t164);
            gm_l25 = t165;
            goto gm_lb18;
        }
gm_lb19:;
        gm_t5e6kkuq21nig t166;
        GM_ST(uint8_t, (uint8_t *)&t166 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t166 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t166 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t166 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t166 + 0), ((uint8_t)2ULL));
        F.ret = t166;
        goto gm_fret;
        gm_l25 = GM_ZERO(gm_t5e6kkuq21nig);
    }
gm_lb18:;
    gm_t5e6kkuq21nig t167 = gm_l25;
    F.ret = t167;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_body_when_cond_2coms3p(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_body_when_cond_2coms3p F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* cond */
    void * gm_l3; /* ex */
    uint8_t gm_l4; /* b */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l5;
    gm_tqs5p4n2tq19v gm_l6;
    gm_tjoi8o798ne9k gm_l7;
    void * t4 = gm_l0;
    uint64_t t5 = gm_l1;
    void * t6 = gm_l2;
    void * t7 = gm_l0;
    void * t8 = (void *)(((uint8_t *)t7) + 8);
    gm_t88rcucg1b7uk t9 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tkn42u7na3t81 t10;
    GM_ST(uint8_t, (uint8_t *)&t10 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t10), t9);
    ((uint8_t *)&t10)[4] = 1;
    void * t11 = gm_f_check_const_expr_2ot4q9v((void *)NULL, cx, NULL, t4, t5, t6, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t11;
    uint8_t t12 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
    if (t12) {
        void * t13 = GM_LD(void *, ((uint8_t *)&gm_l5));
        gm_l3 = t13;
    } else {
        gm_tqs5p4n2tq19v t14;
        memset(&t14, 0, sizeof t14);
        F.ret = t14;
        goto gm_fret;
    }
    void * t15 = gm_l0;
    void * t16 = gm_l3;
    uint8_t t17 = gm_f_depends_on_params_khui57h(t15, t16);
    if (t17) {
        void * t18 = gm_l0;
        void * t19 = gm_l2;
        gm_tl874t2atnlh3 t20 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t19) + 80));
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_smsf0v36m37b1));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(65));
        gm_b0_1 t22 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t18, t20, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tqs5p4n2tq19v t23;
        memset(&t23, 0, sizeof t23);
        F.ret = t23;
        goto gm_fret;
    }
    {
        {
            void * t24 = gm_l0;
            void * t25 = gm_l3;
            void * t26 = gm_l0;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)t26) + 3096));
            gm_f_evaluate_ukvgal2((void *)&gm_l7, (void *)NULL, cx, NULL, t24, t25, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l7))[48] != 0);
            if (!t28) {
                goto gm_lb2;
            }
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)2ULL));
            if (!t30) {
                goto gm_lb2;
            }
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 16));
            gm_l4 = t31;
            uint8_t t32 = gm_l4;
            gm_tqs5p4n2tq19v t33;
            GM_ST(uint8_t, ((uint8_t *)&t33), t32);
            ((uint8_t *)&t33)[1] = 1;
            gm_l6 = t33;
            goto gm_lb1;
        }
gm_lb2:;
        gm_tqs5p4n2tq19v t34;
        memset(&t34, 0, sizeof t34);
        F.ret = t34;
        goto gm_fret;
        gm_l6 = GM_ZERO(gm_tqs5p4n2tq19v);
    }
gm_lb1:;
    gm_tqs5p4n2tq19v t35 = gm_l6;
    F.ret = t35;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_body_when_cond_2coms3p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_body_when_cond_2coms3p F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* cond */
    void * gm_l3; /* ex */
    uint8_t gm_l4; /* b */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l5;
    gm_tqs5p4n2tq19v gm_l6;
    gm_tjoi8o798ne9k gm_l7;
    void * t4 = gm_l0;
    uint64_t t5 = gm_l1;
    void * t6 = gm_l2;
    void * t7 = gm_l0;
    void * t8 = (void *)(((uint8_t *)t7) + 8);
    gm_t88rcucg1b7uk t9 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tkn42u7na3t81 t10;
    GM_ST(uint8_t, (uint8_t *)&t10 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t10), t9);
    ((uint8_t *)&t10)[4] = 1;
    void * t11 = gm_f_check_const_expr_2ot4q9v_sso7d0d((void *)NULL, cx, NULL, t4, t5, t6, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t11;
    uint8_t t12 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
    if (t12) {
        void * t13 = GM_LD(void *, ((uint8_t *)&gm_l5));
        gm_l3 = t13;
    } else {
        gm_tqs5p4n2tq19v t14;
        memset(&t14, 0, sizeof t14);
        F.ret = t14;
        goto gm_fret;
    }
    void * t15 = gm_l0;
    void * t16 = gm_l3;
    uint8_t t17 = gm_f_depends_on_params_khui57h(t15, t16);
    if (t17) {
        void * t18 = gm_l0;
        void * t19 = gm_l2;
        gm_tl874t2atnlh3 t20 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t19) + 80));
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_smsf0v36m37b1));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(65));
        gm_b0_1 t22 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t18, t20, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tqs5p4n2tq19v t23;
        memset(&t23, 0, sizeof t23);
        F.ret = t23;
        goto gm_fret;
    }
    {
        {
            void * t24 = gm_l0;
            void * t25 = gm_l3;
            void * t26 = gm_l0;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)t26) + 3096));
            gm_f_evaluate_ukvgal2_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t24, t25, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l7))[48] != 0);
            if (!t28) {
                goto gm_lb2;
            }
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)2ULL));
            if (!t30) {
                goto gm_lb2;
            }
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 16));
            gm_l4 = t31;
            uint8_t t32 = gm_l4;
            gm_tqs5p4n2tq19v t33;
            GM_ST(uint8_t, ((uint8_t *)&t33), t32);
            ((uint8_t *)&t33)[1] = 1;
            gm_l6 = t33;
            goto gm_lb1;
        }
gm_lb2:;
        gm_tqs5p4n2tq19v t34;
        memset(&t34, 0, sizeof t34);
        F.ret = t34;
        goto gm_fret;
        gm_l6 = GM_ZERO(gm_tqs5p4n2tq19v);
    }
gm_lb1:;
    gm_tqs5p4n2tq19v t35 = gm_l6;
    F.ret = t35;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_check_const_expr_2ot4q9v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tkn42u7na3t81 a3) {
    struct gm_fr_check_const_expr_2ot4q9v F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    gm_tkn42u7na3t81 gm_l3; /* expected */
    uint64_t gm_l4; /* errors */
    void * gm_l6; /* ex */
    gm_t88rcucg1b7uk gm_l7; /* t */
    uint32_t gm_l8; /* f */
    GM_STACK_CHECK(&F, 2194u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 8));
    uint64_t t7 = gm_f_error_count_omtt6qd(t6);
    gm_l4 = t7;
    {
        void * t8 = gm_l0;
        uint64_t t9 = gm_l1;
        void * t10 = gm_l0;
        void * t11 = (void *)(((uint8_t *)t10) + 8);
        gm_t88rcucg1b7uk t12 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t13 = gm_f_empty_effects_r0iv3pv();
        gm_t3jjh873ae1da t14;
        gm_f_fn_cx_hgvq15e((void *)&t14, (void *)NULL, cx, NULL, t8, t9, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t14;
    }
    GM_ST(uint8_t, (((uint8_t *)&F.l5) + 1320), ((uint8_t)1));
    void * t15 = (void *)((uint8_t *)&F.l5);
    void * t16 = gm_l2;
    gm_tkn42u7na3t81 t17 = gm_l3;
    void * t18 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t15, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t18;
    {
        {
            uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
            if (!t19) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
            gm_l7 = t20;
            void * t21 = (void *)((uint8_t *)&F.l5);
            void * t22 = gm_l6;
            gm_t88rcucg1b7uk t23 = gm_l7;
            void * t24 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t21, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t24;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 64) + 8));
    uint8_t t26 = (t25 > ((uint64_t)0ULL));
    if (t26) {
        void * t27 = (void *)((uint8_t *)&F.l5);
        void * t28 = GM_LD(void *, (((uint8_t *)&F.l5) + 64));
        uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 64) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t29, gm_srcstmd1b5da98l, 226, 40);
        gm_tl874t2atnlh3 t30 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t28) + (uintptr_t)((uint64_t)0ULL) * 40) + 24));
        gm_b16_8 t31;
        GM_ST(void *, (uint8_t *)&t31, (void *)(gm_slg1gdqpr4sdg));
        GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(48));
        gm_b0_1 t32 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t27, t30, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t33 = (void *)((uint8_t *)&F.l5);
    void * t34 = gm_l6;
    gm_b0_1 t35 = gm_f_finish_m8t0599((void *)NULL, cx, NULL, t33, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t36 = gm_l0;
    void * t37 = GM_LD(void *, ((uint8_t *)t36));
    void * t38 = GM_LD(void *, (((uint8_t *)t37) + 8));
    uint64_t t39 = gm_f_error_count_omtt6qd(t38);
    uint64_t t40 = gm_l4;
    uint8_t t41 = (!(t39 == t40));
    if (t41) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
    uint8_t t43 = ((t42 == ((uint64_t)0ULL)));
    if (t43) {
        void * t44 = gm_l6;
        F.ret = t44;
        goto gm_fret;
    }
    void * t45 = gm_l0;
    gm_b16_8 t46;
    GM_ST(void *, (uint8_t *)&t46, (void *)(gm_s88n2j7klshfh));
    GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(10));
    void * t47 = gm_l6;
    gm_tl874t2atnlh3 t48 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t47) + 72));
    uint64_t t49 = gm_l1;
    gm_t9qkh0rsooc8d t50;
    GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)0ULL));
    gm_b16_8 t51 = gm_f_empty_slice_he774nl();
    void * t52 = gm_l6;
    gm_t88rcucg1b7uk t53 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t52));
    gm_tnpifv20irnph t54 = gm_f_empty_effects_r0iv3pv();
    uint32_t t55 = gm_f_new_nested_fn_r5u4ioo((void *)NULL, cx, NULL, t45, t50, t46, t48, t49, t51, t53, t54);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t55;
    {
        void * t56 = gm_l0;
        void * t57 = GM_LD(void *, (((uint8_t *)t56) + 496));
        uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t56) + 496) + 8));
        uint32_t t59 = gm_l8;
        if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_srcstmd1b5da98l, 233, 5);
        gm_t9qkh0rsooc8d t60;
        GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)0ULL));
        gm_b16_8 t61 = gm_f_empty_slice_d914i5u();
        gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        void * t63 = gm_l6;
        gm_t9805qtonbsag t64;
        memset(&t64, 0, sizeof t64);
        gm_tdgfduqjheqdm t65;
        GM_ST(uint8_t, (uint8_t *)&t65 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t65 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t65 + 57, 0);
        GM_ST(uint16_t, (uint8_t *)&t65 + 58, 0);
        GM_ST(uint32_t, (uint8_t *)&t65 + 60, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t65 + 0), t60);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 8), t61);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 24), t62);
        GM_ST(void *, ((uint8_t *)&t65 + 40), t63);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t65 + 48), t64);
        GM_ST(uint8_t, ((uint8_t *)&t65 + 56), ((uint8_t)0));
        GM_ST(gm_tdgfduqjheqdm, (((uint8_t *)t57) + (uintptr_t)t59 * 64), t65);
    }
    {
        void * t66 = gm_l6;
        gm_t88rcucg1b7uk t67 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t66));
        uint32_t t68 = gm_l8;
        gm_tsth9qu1dv0g3 t69;
        memset(&t69, 0, sizeof t69);
        GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t69 + 8), t68);
        gm_b16_8 t70 = gm_f_empty_slice_g3tddrb_2();
        gm_to76jli3bqddq t71;
        GM_ST(gm_tsth9qu1dv0g3, ((uint8_t *)&t71 + 0), t69);
        GM_ST(gm_b16_8, ((uint8_t *)&t71 + 40), t70);
        void * t72 = gm_l6;
        gm_tl874t2atnlh3 t73 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t72) + 72));
        gm_t2utdmquh0c0o t74;
        GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)35ULL));
        GM_ST(gm_to76jli3bqddq, ((uint8_t *)&t74 + 8), t71);
        void * t75 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t67, &t74, t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t75;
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
__attribute__((aligned(4))) void * gm_f_check_const_expr_2ot4q9v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tkn42u7na3t81 a3) {
    struct gm_fr_check_const_expr_2ot4q9v F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    gm_tkn42u7na3t81 gm_l3; /* expected */
    uint64_t gm_l4; /* errors */
    void * gm_l6; /* ex */
    gm_t88rcucg1b7uk gm_l7; /* t */
    uint32_t gm_l8; /* f */
    GM_STACK_CHECK(&F, 2194u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 8));
    uint64_t t7 = gm_f_error_count_omtt6qd(t6);
    gm_l4 = t7;
    {
        void * t8 = gm_l0;
        uint64_t t9 = gm_l1;
        void * t10 = gm_l0;
        void * t11 = (void *)(((uint8_t *)t10) + 8);
        gm_t88rcucg1b7uk t12 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t13 = gm_f_empty_effects_r0iv3pv();
        gm_t3jjh873ae1da t14;
        gm_f_fn_cx_hgvq15e_sso7d0d((void *)&t14, (void *)NULL, cx, NULL, t8, t9, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t14;
    }
    GM_ST(uint8_t, (((uint8_t *)&F.l5) + 1320), ((uint8_t)1));
    void * t15 = (void *)((uint8_t *)&F.l5);
    void * t16 = gm_l2;
    gm_tkn42u7na3t81 t17 = gm_l3;
    void * t18 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t15, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t18;
    {
        {
            uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
            if (!t19) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
            gm_l7 = t20;
            void * t21 = (void *)((uint8_t *)&F.l5);
            void * t22 = gm_l6;
            gm_t88rcucg1b7uk t23 = gm_l7;
            void * t24 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t21, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t24;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 64) + 8));
    uint8_t t26 = (t25 > ((uint64_t)0ULL));
    if (t26) {
        void * t27 = (void *)((uint8_t *)&F.l5);
        void * t28 = GM_LD(void *, (((uint8_t *)&F.l5) + 64));
        uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 64) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t29, gm_srcstmd1b5da98l, 226, 40);
        gm_tl874t2atnlh3 t30 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t28) + (uintptr_t)((uint64_t)0ULL) * 40) + 24));
        gm_b16_8 t31;
        GM_ST(void *, (uint8_t *)&t31, (void *)(gm_slg1gdqpr4sdg));
        GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(48));
        gm_b0_1 t32 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t27, t30, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t33 = (void *)((uint8_t *)&F.l5);
    void * t34 = gm_l6;
    gm_b0_1 t35 = gm_f_finish_m8t0599_sso7d0d((void *)NULL, cx, NULL, t33, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t36 = gm_l0;
    void * t37 = GM_LD(void *, ((uint8_t *)t36));
    void * t38 = GM_LD(void *, (((uint8_t *)t37) + 8));
    uint64_t t39 = gm_f_error_count_omtt6qd(t38);
    uint64_t t40 = gm_l4;
    uint8_t t41 = (!(t39 == t40));
    if (t41) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
    uint8_t t43 = ((t42 == ((uint64_t)0ULL)));
    if (t43) {
        void * t44 = gm_l6;
        F.ret = t44;
        goto gm_fret;
    }
    void * t45 = gm_l0;
    gm_b16_8 t46;
    GM_ST(void *, (uint8_t *)&t46, (void *)(gm_s88n2j7klshfh));
    GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(10));
    void * t47 = gm_l6;
    gm_tl874t2atnlh3 t48 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t47) + 72));
    uint64_t t49 = gm_l1;
    gm_t9qkh0rsooc8d t50;
    GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)0ULL));
    gm_b16_8 t51 = gm_f_empty_slice_he774nl();
    void * t52 = gm_l6;
    gm_t88rcucg1b7uk t53 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t52));
    gm_tnpifv20irnph t54 = gm_f_empty_effects_r0iv3pv();
    uint32_t t55 = gm_f_new_nested_fn_r5u4ioo_sso7d0d((void *)NULL, cx, NULL, t45, t50, t46, t48, t49, t51, t53, t54);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t55;
    {
        void * t56 = gm_l0;
        void * t57 = GM_LD(void *, (((uint8_t *)t56) + 496));
        uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t56) + 496) + 8));
        uint32_t t59 = gm_l8;
        if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_srcstmd1b5da98l, 233, 5);
        gm_t9qkh0rsooc8d t60;
        GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)0ULL));
        gm_b16_8 t61 = gm_f_empty_slice_d914i5u();
        gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        void * t63 = gm_l6;
        gm_t9805qtonbsag t64;
        memset(&t64, 0, sizeof t64);
        gm_tdgfduqjheqdm t65;
        GM_ST(uint8_t, (uint8_t *)&t65 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t65 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t65 + 57, 0);
        GM_ST(uint16_t, (uint8_t *)&t65 + 58, 0);
        GM_ST(uint32_t, (uint8_t *)&t65 + 60, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t65 + 0), t60);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 8), t61);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 24), t62);
        GM_ST(void *, ((uint8_t *)&t65 + 40), t63);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t65 + 48), t64);
        GM_ST(uint8_t, ((uint8_t *)&t65 + 56), ((uint8_t)0));
        GM_ST(gm_tdgfduqjheqdm, (((uint8_t *)t57) + (uintptr_t)t59 * 64), t65);
    }
    {
        void * t66 = gm_l6;
        gm_t88rcucg1b7uk t67 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t66));
        uint32_t t68 = gm_l8;
        gm_tsth9qu1dv0g3 t69;
        memset(&t69, 0, sizeof t69);
        GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t69 + 8), t68);
        gm_b16_8 t70 = gm_f_empty_slice_g3tddrb_2();
        gm_to76jli3bqddq t71;
        GM_ST(gm_tsth9qu1dv0g3, ((uint8_t *)&t71 + 0), t69);
        GM_ST(gm_b16_8, ((uint8_t *)&t71 + 40), t70);
        void * t72 = gm_l6;
        gm_tl874t2atnlh3 t73 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t72) + 72));
        gm_t2utdmquh0c0o t74;
        GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)35ULL));
        GM_ST(gm_to76jli3bqddq, ((uint8_t *)&t74 + 8), t71);
        void * t75 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t67, &t74, t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t75;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_check_consts_fsj0q4a(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_consts_fsj0q4a F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* i */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* j */
    gm_t9710lf0s8d2q gm_l6; /* c */
    uint32_t gm_l7; /* adt */
    GM_STACK_CHECK(&F, 496u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l1;
            void * t15 = gm_l0;
            uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 2280) + 8));
            uint8_t t17 = (t14 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = gm_l0;
                void * t19 = GM_LD(void *, (((uint8_t *)t18) + 2280));
                uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t18) + 2280) + 8));
                uint64_t t21 = gm_l1;
                if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_srcstmd1b5da98l, 345, 14);
                memmove(((uint8_t *)&F.l2), (((uint8_t *)t19) + (uintptr_t)t21 * 88), 88);
                uint64_t t22 = gm_l1;
                uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                if (o24) gm_trap("integer overflow in `+`", gm_srcstmd1b5da98l, 346, 9);
                uint64_t t25 = r23;
                gm_l1 = t25;
                {
                    {
                        gm_t9qkh0rsooc8d t26 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 72));
                        uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&t26) + 0));
                        uint8_t t28 = (uint8_t)((t27 == ((uint8_t)0ULL)));
                        if (!t28) {
                            goto gm_lb5;
                        }
                        void * t29 = gm_l0;
                        void * t30 = GM_LD(void *, ((uint8_t *)t29));
                        void * t31 = GM_LD(void *, (((uint8_t *)t30) + 200));
                        uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 200) + 8));
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 32));
                        if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srcstmd1b5da98l, 347, 42);
                        uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t31) + (uintptr_t)t33 * 192) + 120));
                        uint8_t t35 = (uint8_t)!t34;
                        if (!t35) {
                            goto gm_lb5;
                        }
                        void * t36 = gm_l0;
                        gm_tl874t2atnlh3 t37 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 16));
                        gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 28));
                        gm_t9qkh0rsooc8d t39;
                        GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)0ULL));
                        void * t40 = gm_f_const_value_fr4coi4((void *)NULL, cx, NULL, t36, t37, t38);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_l4 = ((uint64_t)0ULL);
    void * t41 = gm_l0;
    uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)t41) + 576) + 8));
    gm_l3 = t42;
    {
        for (;;) {
            uint64_t t43 = gm_l4;
            uint64_t t44 = gm_l3;
            uint8_t t45 = (t43 < t44);
            if (!t45) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t46 = gm_l4;
                        gm_l5 = t46;
                        void * t47 = gm_l0;
                        void * t48 = GM_LD(void *, (((uint8_t *)t47) + 576));
                        uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 576) + 8));
                        uint64_t t50 = gm_l5;
                        if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srcstmd1b5da98l, 352, 14);
                        memmove(((uint8_t *)&gm_l6), (((uint8_t *)t48) + (uintptr_t)t50 * 32), 32);
                        void * t51 = gm_l0;
                        void * t52 = GM_LD(void *, ((uint8_t *)t51));
                        void * t53 = GM_LD(void *, (((uint8_t *)t52) + 200));
                        uint64_t t54 = GM_LD(uint64_t, ((((uint8_t *)t52) + 200) + 8));
                        uint64_t t55 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        if ((uintptr_t)t55 >= (uintptr_t)(t54)) gm_trap_index((uintptr_t)t55, t54, gm_srcstmd1b5da98l, 353, 12);
                        uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)t53) + (uintptr_t)t55 * 192) + 120));
                        if (t56) {
                            goto gm_lb8;
                        }
                        {
                            {
                                uint8_t t57 = (uint8_t)(((((uint8_t *)&gm_l6) + 20))[4] != 0);
                                if (!t57) {
                                    goto gm_lb12;
                                }
                                uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 20));
                                gm_l7 = t58;
                                void * t59 = gm_l0;
                                uint32_t t60 = gm_l7;
                                uint64_t t61 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                                void * t62 = GM_LD(void *, (((uint8_t *)&gm_l6) + 8));
                                gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 16));
                                void * t64 = gm_f_generic_default_q9pl1b6((void *)NULL, cx, NULL, t59, t60, t61, t62, t63);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb8;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        void * t65 = gm_l0;
                        void * t66 = (void *)(((uint8_t *)t65) + 8);
                        gm_t88rcucg1b7uk t67 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 16));
                        uint8_t t68 = gm_f_has_param_u9t0efs(t66, GM_CONV(gm_csguankko4lmhd, t67));
                        if (t68) {
                            void * t69 = gm_l0;
                            void * t70 = GM_LD(void *, (((uint8_t *)&gm_l6) + 8));
                            gm_tl874t2atnlh3 t71 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t70) + 80));
                            gm_b16_8 t72;
                            GM_ST(void *, (uint8_t *)&t72, (void *)(gm_sta9bvnin7dlr));
                            GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(35));
                            gm_b0_1 t73 = gm_f_unsupported_t7lgvp9((void *)NULL, cx, NULL, t69, t71, t72);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb8;
                        }
                        void * t74 = gm_l0;
                        uint64_t t75 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        void * t76 = GM_LD(void *, (((uint8_t *)&gm_l6) + 8));
                        gm_t88rcucg1b7uk t77 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 16));
                        uint8_t t78 = gm_f_default_const_k60bpu4((void *)NULL, cx, NULL, t74, t75, t76, t77);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 351, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t79 = gm_l4;
            uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t80;
        }
    }
gm_lb6:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_check_consts_fsj0q4a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_consts_fsj0q4a F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* i */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* j */
    gm_t9710lf0s8d2q gm_l6; /* c */
    uint32_t gm_l7; /* adt */
    GM_STACK_CHECK(&F, 496u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l1;
            void * t15 = gm_l0;
            uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 2280) + 8));
            uint8_t t17 = (t14 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = gm_l0;
                void * t19 = GM_LD(void *, (((uint8_t *)t18) + 2280));
                uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t18) + 2280) + 8));
                uint64_t t21 = gm_l1;
                if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_srcstmd1b5da98l, 345, 14);
                memmove(((uint8_t *)&F.l2), (((uint8_t *)t19) + (uintptr_t)t21 * 88), 88);
                uint64_t t22 = gm_l1;
                uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                if (o24) gm_trap("integer overflow in `+`", gm_srcstmd1b5da98l, 346, 9);
                uint64_t t25 = r23;
                gm_l1 = t25;
                {
                    {
                        gm_t9qkh0rsooc8d t26 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 72));
                        uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&t26) + 0));
                        uint8_t t28 = (uint8_t)((t27 == ((uint8_t)0ULL)));
                        if (!t28) {
                            goto gm_lb5;
                        }
                        void * t29 = gm_l0;
                        void * t30 = GM_LD(void *, ((uint8_t *)t29));
                        void * t31 = GM_LD(void *, (((uint8_t *)t30) + 200));
                        uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 200) + 8));
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 32));
                        if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srcstmd1b5da98l, 347, 42);
                        uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t31) + (uintptr_t)t33 * 192) + 120));
                        uint8_t t35 = (uint8_t)!t34;
                        if (!t35) {
                            goto gm_lb5;
                        }
                        void * t36 = gm_l0;
                        gm_tl874t2atnlh3 t37 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 16));
                        gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 28));
                        gm_t9qkh0rsooc8d t39;
                        GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)0ULL));
                        void * t40 = gm_f_const_value_fr4coi4_sso7d0d((void *)NULL, cx, NULL, t36, t37, t38);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_l4 = ((uint64_t)0ULL);
    void * t41 = gm_l0;
    uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)t41) + 576) + 8));
    gm_l3 = t42;
    {
        for (;;) {
            uint64_t t43 = gm_l4;
            uint64_t t44 = gm_l3;
            uint8_t t45 = (t43 < t44);
            if (!t45) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t46 = gm_l4;
                        gm_l5 = t46;
                        void * t47 = gm_l0;
                        void * t48 = GM_LD(void *, (((uint8_t *)t47) + 576));
                        uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 576) + 8));
                        uint64_t t50 = gm_l5;
                        if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srcstmd1b5da98l, 352, 14);
                        memmove(((uint8_t *)&gm_l6), (((uint8_t *)t48) + (uintptr_t)t50 * 32), 32);
                        void * t51 = gm_l0;
                        void * t52 = GM_LD(void *, ((uint8_t *)t51));
                        void * t53 = GM_LD(void *, (((uint8_t *)t52) + 200));
                        uint64_t t54 = GM_LD(uint64_t, ((((uint8_t *)t52) + 200) + 8));
                        uint64_t t55 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        if ((uintptr_t)t55 >= (uintptr_t)(t54)) gm_trap_index((uintptr_t)t55, t54, gm_srcstmd1b5da98l, 353, 12);
                        uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)t53) + (uintptr_t)t55 * 192) + 120));
                        if (t56) {
                            goto gm_lb8;
                        }
                        {
                            {
                                uint8_t t57 = (uint8_t)(((((uint8_t *)&gm_l6) + 20))[4] != 0);
                                if (!t57) {
                                    goto gm_lb12;
                                }
                                uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 20));
                                gm_l7 = t58;
                                void * t59 = gm_l0;
                                uint32_t t60 = gm_l7;
                                uint64_t t61 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                                void * t62 = GM_LD(void *, (((uint8_t *)&gm_l6) + 8));
                                gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 16));
                                void * t64 = gm_f_generic_default_q9pl1b6_sso7d0d((void *)NULL, cx, NULL, t59, t60, t61, t62, t63);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb8;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        void * t65 = gm_l0;
                        void * t66 = (void *)(((uint8_t *)t65) + 8);
                        gm_t88rcucg1b7uk t67 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 16));
                        uint8_t t68 = gm_f_has_param_u9t0efs(t66, GM_CONV(gm_csguankko4lmhd, t67));
                        if (t68) {
                            void * t69 = gm_l0;
                            void * t70 = GM_LD(void *, (((uint8_t *)&gm_l6) + 8));
                            gm_tl874t2atnlh3 t71 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t70) + 80));
                            gm_b16_8 t72;
                            GM_ST(void *, (uint8_t *)&t72, (void *)(gm_sta9bvnin7dlr));
                            GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(35));
                            gm_b0_1 t73 = gm_f_unsupported_t7lgvp9_sso7d0d((void *)NULL, cx, NULL, t69, t71, t72);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb8;
                        }
                        void * t74 = gm_l0;
                        uint64_t t75 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        void * t76 = GM_LD(void *, (((uint8_t *)&gm_l6) + 8));
                        gm_t88rcucg1b7uk t77 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 16));
                        uint8_t t78 = gm_f_default_const_k60bpu4_sso7d0d((void *)NULL, cx, NULL, t74, t75, t76, t77);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 351, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t79 = gm_l4;
            uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t80;
        }
    }
gm_lb6:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_check_declared_defaults_m12p6ao(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_declared_defaults_m12p6ao F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* i */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    void * gm_l8; /* d */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    void * gm_l16; /* d */
    GM_STACK_CHECK(&F, 659u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    uint8_t gm_l22;
    gm_l2 = ((uint64_t)0ULL);
    void * t28 = gm_l0;
    uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t28) + 456) + 8));
    gm_l1 = t29;
    {
        for (;;) {
            uint64_t t30 = gm_l2;
            uint64_t t31 = gm_l1;
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t33 = gm_l2;
                        gm_l3 = t33;
                        void * t34 = gm_l0;
                        void * t35 = GM_LD(void *, (((uint8_t *)t34) + 456));
                        uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 456) + 8));
                        uint64_t t37 = gm_l3;
                        if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_srcstmd1b5da98l, 403, 14);
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t35) + (uintptr_t)t37 * 200), 200);
                        {
                            {
                                uint8_t t38 = (uint8_t)(((((uint8_t *)&F.l4) + 96))[24] != 0);
                                if (t38) {
                                    goto gm_lb7;
                                }
                                gm_l18 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l18 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 404, 12);
                        }
gm_lb6:;
                        uint8_t t39 = gm_l18;
                        if (t39) {
                            gm_l17 = ((uint8_t)1);
                        } else {
                            void * t40 = gm_l0;
                            void * t41 = GM_LD(void *, ((uint8_t *)t40));
                            void * t42 = GM_LD(void *, (((uint8_t *)t41) + 200));
                            uint64_t t43 = GM_LD(uint64_t, ((((uint8_t *)t41) + 200) + 8));
                            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 32));
                            if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_srcstmd1b5da98l, 404, 38);
                            uint8_t t45 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t44 * 192) + 120));
                            gm_l17 = t45;
                        }
                        uint8_t t46 = gm_l17;
                        if (t46) {
                            goto gm_lb3;
                        }
                        gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 40));
                        gm_l5 = t47;
                        gm_l6 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t48 = gm_l6;
                                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint8_t t50 = (t48 < t49);
                                if (!t50) {
                                    goto gm_lb9;
                                }
                                {
                                    void * t51 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t53 = gm_l6;
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t51) + (uintptr_t)t53 * 56), 56);
                                            uint8_t t54 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l7) + 32)) != 0);
                                            if (t54) {
                                                void * t55 = GM_LD(void *, (((uint8_t *)&F.l7) + 32));
                                                gm_l8 = t55;
                                            } else {
                                                goto gm_lb11;
                                            }
                                            void * t56 = (void *)((uint8_t *)&F.l7);
                                            uint8_t t57 = gm_f_is_site_8sr7vam(t56);
                                            if (t57) {
                                                gm_l20 = ((uint8_t)1);
                                            } else {
                                                void * t58 = gm_l0;
                                                void * t59 = (void *)(((uint8_t *)t58) + 8);
                                                gm_t88rcucg1b7uk t60 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 16));
                                                uint8_t t61 = gm_f_has_param_u9t0efs(t59, GM_CONV(gm_csguankko4lmhd, t60));
                                                gm_l20 = t61;
                                            }
                                            uint8_t t62 = gm_l20;
                                            if (t62) {
                                                gm_l19 = ((uint8_t)1);
                                            } else {
                                                {
                                                    {
                                                        uint8_t t63 = (uint8_t)(((((uint8_t *)&F.l7) + 40))[4] != 0);
                                                        if (t63) {
                                                            goto gm_lb15;
                                                        }
                                                        gm_l21 = ((uint8_t)0);
                                                        goto gm_lb14;
                                                    }
gm_lb15:;
                                                    {
                                                        gm_l21 = ((uint8_t)1);
                                                        goto gm_lb14;
                                                    }
gm_lb16:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 407, 61);
                                                }
gm_lb14:;
                                                uint8_t t64 = gm_l21;
                                                gm_l19 = t64;
                                            }
                                            uint8_t t65 = gm_l19;
                                            if (t65) {
                                                goto gm_lb11;
                                            }
                                            void * t66 = gm_l0;
                                            uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 32));
                                            void * t68 = gm_l8;
                                            gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 16));
                                            uint8_t t70 = gm_f_default_const_k60bpu4((void *)NULL, cx, NULL, t66, t67, t68, t69);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb12;
                                        }
gm_lb13:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 405, 9);
                                    }
gm_lb12:;
                                }
gm_lb11:;
                                uint64_t t71 = gm_l6;
                                uint64_t t72 = (uint64_t)((uint64_t)t71 + (uint64_t)((uint64_t)1ULL));
                                gm_l6 = t72;
                            }
                        }
gm_lb9:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 402, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t73 = gm_l2;
            uint64_t t74 = (uint64_t)((uint64_t)t73 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t74;
        }
    }
gm_lb1:;
    gm_l10 = ((uint64_t)0ULL);
    void * t75 = gm_l0;
    uint64_t t76 = GM_LD(uint64_t, ((((uint8_t *)t75) + 1160) + 8));
    gm_l9 = t76;
    {
        for (;;) {
            uint64_t t77 = gm_l10;
            uint64_t t78 = gm_l9;
            uint8_t t79 = (t77 < t78);
            if (!t79) {
                goto gm_lb17;
            }
            {
                {
                    {
                        uint64_t t80 = gm_l10;
                        gm_l11 = t80;
                        void * t81 = gm_l0;
                        void * t82 = GM_LD(void *, (((uint8_t *)t81) + 1160));
                        uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)t81) + 1160) + 8));
                        uint64_t t84 = gm_l11;
                        if ((uintptr_t)t84 >= (uintptr_t)(t83)) gm_trap_index((uintptr_t)t84, t83, gm_srcstmd1b5da98l, 413, 14);
                        memmove(((uint8_t *)&F.l12), (((uint8_t *)t82) + (uintptr_t)t84 * 56), 56);
                        void * t85 = gm_l0;
                        void * t86 = GM_LD(void *, ((uint8_t *)t85));
                        void * t87 = GM_LD(void *, (((uint8_t *)t86) + 200));
                        uint64_t t88 = GM_LD(uint64_t, ((((uint8_t *)t86) + 200) + 8));
                        uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 16));
                        if ((uintptr_t)t89 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t89, t88, gm_srcstmd1b5da98l, 414, 12);
                        uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t87) + (uintptr_t)t89 * 192) + 120));
                        if (t90) {
                            gm_l22 = ((uint8_t)1);
                        } else {
                            uint64_t t91 = GM_LD(uint64_t, ((((uint8_t *)&F.l12) + 24) + 8));
                            uint8_t t92 = (t91 > ((uint64_t)0ULL));
                            gm_l22 = t92;
                        }
                        uint8_t t93 = gm_l22;
                        if (t93) {
                            goto gm_lb19;
                        }
                        gm_b16_8 t94 = GM_LD(gm_b16_8, (((uint8_t *)&F.l12) + 40));
                        gm_l13 = t94;
                        gm_l14 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t95 = gm_l14;
                                uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint8_t t97 = (t95 < t96);
                                if (!t97) {
                                    goto gm_lb22;
                                }
                                {
                                    void * t98 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                    uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint64_t t100 = gm_l14;
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l15), (((uint8_t *)t98) + (uintptr_t)t100 * 56), 56);
                                            uint8_t t101 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l15) + 48)) != 0);
                                            if (t101) {
                                                void * t102 = GM_LD(void *, (((uint8_t *)&F.l15) + 48));
                                                gm_l16 = t102;
                                            } else {
                                                goto gm_lb24;
                                            }
                                            gm_t9qkh0rsooc8d t103 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l15) + 16));
                                            uint8_t t104 = GM_LD(uint8_t, (((uint8_t *)&t103) + 0));
                                            uint8_t t105 = (uint8_t)((t104 == ((uint8_t)0ULL)));
                                            gm_t9qkh0rsooc8d t106;
                                            GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)0ULL));
                                            if (t105) {
                                                void * t107 = gm_l0;
                                                uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 16));
                                                void * t109 = gm_l16;
                                                gm_t88rcucg1b7uk t110 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l15) + 40));
                                                uint8_t t111 = gm_f_default_const_k60bpu4((void *)NULL, cx, NULL, t107, t108, t109, t110);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb25;
                                        }
gm_lb26:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 415, 9);
                                    }
gm_lb25:;
                                }
gm_lb24:;
                                uint64_t t112 = gm_l14;
                                uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
                                gm_l14 = t113;
                            }
                        }
gm_lb22:;
                        goto gm_lb20;
                    }
gm_lb21:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 412, 5);
                }
gm_lb20:;
            }
gm_lb19:;
            uint64_t t114 = gm_l10;
            uint64_t t115 = (uint64_t)((uint64_t)t114 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t115;
        }
    }
gm_lb17:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_check_declared_defaults_m12p6ao_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_declared_defaults_m12p6ao F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* i */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    void * gm_l8; /* d */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    void * gm_l16; /* d */
    GM_STACK_CHECK(&F, 659u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    uint8_t gm_l22;
    gm_l2 = ((uint64_t)0ULL);
    void * t28 = gm_l0;
    uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t28) + 456) + 8));
    gm_l1 = t29;
    {
        for (;;) {
            uint64_t t30 = gm_l2;
            uint64_t t31 = gm_l1;
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t33 = gm_l2;
                        gm_l3 = t33;
                        void * t34 = gm_l0;
                        void * t35 = GM_LD(void *, (((uint8_t *)t34) + 456));
                        uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 456) + 8));
                        uint64_t t37 = gm_l3;
                        if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_srcstmd1b5da98l, 403, 14);
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t35) + (uintptr_t)t37 * 200), 200);
                        {
                            {
                                uint8_t t38 = (uint8_t)(((((uint8_t *)&F.l4) + 96))[24] != 0);
                                if (t38) {
                                    goto gm_lb7;
                                }
                                gm_l18 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l18 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 404, 12);
                        }
gm_lb6:;
                        uint8_t t39 = gm_l18;
                        if (t39) {
                            gm_l17 = ((uint8_t)1);
                        } else {
                            void * t40 = gm_l0;
                            void * t41 = GM_LD(void *, ((uint8_t *)t40));
                            void * t42 = GM_LD(void *, (((uint8_t *)t41) + 200));
                            uint64_t t43 = GM_LD(uint64_t, ((((uint8_t *)t41) + 200) + 8));
                            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 32));
                            if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_srcstmd1b5da98l, 404, 38);
                            uint8_t t45 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t44 * 192) + 120));
                            gm_l17 = t45;
                        }
                        uint8_t t46 = gm_l17;
                        if (t46) {
                            goto gm_lb3;
                        }
                        gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 40));
                        gm_l5 = t47;
                        gm_l6 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t48 = gm_l6;
                                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint8_t t50 = (t48 < t49);
                                if (!t50) {
                                    goto gm_lb9;
                                }
                                {
                                    void * t51 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t53 = gm_l6;
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t51) + (uintptr_t)t53 * 56), 56);
                                            uint8_t t54 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l7) + 32)) != 0);
                                            if (t54) {
                                                void * t55 = GM_LD(void *, (((uint8_t *)&F.l7) + 32));
                                                gm_l8 = t55;
                                            } else {
                                                goto gm_lb11;
                                            }
                                            void * t56 = (void *)((uint8_t *)&F.l7);
                                            uint8_t t57 = gm_f_is_site_8sr7vam(t56);
                                            if (t57) {
                                                gm_l20 = ((uint8_t)1);
                                            } else {
                                                void * t58 = gm_l0;
                                                void * t59 = (void *)(((uint8_t *)t58) + 8);
                                                gm_t88rcucg1b7uk t60 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 16));
                                                uint8_t t61 = gm_f_has_param_u9t0efs(t59, GM_CONV(gm_csguankko4lmhd, t60));
                                                gm_l20 = t61;
                                            }
                                            uint8_t t62 = gm_l20;
                                            if (t62) {
                                                gm_l19 = ((uint8_t)1);
                                            } else {
                                                {
                                                    {
                                                        uint8_t t63 = (uint8_t)(((((uint8_t *)&F.l7) + 40))[4] != 0);
                                                        if (t63) {
                                                            goto gm_lb15;
                                                        }
                                                        gm_l21 = ((uint8_t)0);
                                                        goto gm_lb14;
                                                    }
gm_lb15:;
                                                    {
                                                        gm_l21 = ((uint8_t)1);
                                                        goto gm_lb14;
                                                    }
gm_lb16:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 407, 61);
                                                }
gm_lb14:;
                                                uint8_t t64 = gm_l21;
                                                gm_l19 = t64;
                                            }
                                            uint8_t t65 = gm_l19;
                                            if (t65) {
                                                goto gm_lb11;
                                            }
                                            void * t66 = gm_l0;
                                            uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 32));
                                            void * t68 = gm_l8;
                                            gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 16));
                                            uint8_t t70 = gm_f_default_const_k60bpu4_sso7d0d((void *)NULL, cx, NULL, t66, t67, t68, t69);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb12;
                                        }
gm_lb13:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 405, 9);
                                    }
gm_lb12:;
                                }
gm_lb11:;
                                uint64_t t71 = gm_l6;
                                uint64_t t72 = (uint64_t)((uint64_t)t71 + (uint64_t)((uint64_t)1ULL));
                                gm_l6 = t72;
                            }
                        }
gm_lb9:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 402, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t73 = gm_l2;
            uint64_t t74 = (uint64_t)((uint64_t)t73 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t74;
        }
    }
gm_lb1:;
    gm_l10 = ((uint64_t)0ULL);
    void * t75 = gm_l0;
    uint64_t t76 = GM_LD(uint64_t, ((((uint8_t *)t75) + 1160) + 8));
    gm_l9 = t76;
    {
        for (;;) {
            uint64_t t77 = gm_l10;
            uint64_t t78 = gm_l9;
            uint8_t t79 = (t77 < t78);
            if (!t79) {
                goto gm_lb17;
            }
            {
                {
                    {
                        uint64_t t80 = gm_l10;
                        gm_l11 = t80;
                        void * t81 = gm_l0;
                        void * t82 = GM_LD(void *, (((uint8_t *)t81) + 1160));
                        uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)t81) + 1160) + 8));
                        uint64_t t84 = gm_l11;
                        if ((uintptr_t)t84 >= (uintptr_t)(t83)) gm_trap_index((uintptr_t)t84, t83, gm_srcstmd1b5da98l, 413, 14);
                        memmove(((uint8_t *)&F.l12), (((uint8_t *)t82) + (uintptr_t)t84 * 56), 56);
                        void * t85 = gm_l0;
                        void * t86 = GM_LD(void *, ((uint8_t *)t85));
                        void * t87 = GM_LD(void *, (((uint8_t *)t86) + 200));
                        uint64_t t88 = GM_LD(uint64_t, ((((uint8_t *)t86) + 200) + 8));
                        uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 16));
                        if ((uintptr_t)t89 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t89, t88, gm_srcstmd1b5da98l, 414, 12);
                        uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t87) + (uintptr_t)t89 * 192) + 120));
                        if (t90) {
                            gm_l22 = ((uint8_t)1);
                        } else {
                            uint64_t t91 = GM_LD(uint64_t, ((((uint8_t *)&F.l12) + 24) + 8));
                            uint8_t t92 = (t91 > ((uint64_t)0ULL));
                            gm_l22 = t92;
                        }
                        uint8_t t93 = gm_l22;
                        if (t93) {
                            goto gm_lb19;
                        }
                        gm_b16_8 t94 = GM_LD(gm_b16_8, (((uint8_t *)&F.l12) + 40));
                        gm_l13 = t94;
                        gm_l14 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t95 = gm_l14;
                                uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint8_t t97 = (t95 < t96);
                                if (!t97) {
                                    goto gm_lb22;
                                }
                                {
                                    void * t98 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                    uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint64_t t100 = gm_l14;
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l15), (((uint8_t *)t98) + (uintptr_t)t100 * 56), 56);
                                            uint8_t t101 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l15) + 48)) != 0);
                                            if (t101) {
                                                void * t102 = GM_LD(void *, (((uint8_t *)&F.l15) + 48));
                                                gm_l16 = t102;
                                            } else {
                                                goto gm_lb24;
                                            }
                                            gm_t9qkh0rsooc8d t103 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l15) + 16));
                                            uint8_t t104 = GM_LD(uint8_t, (((uint8_t *)&t103) + 0));
                                            uint8_t t105 = (uint8_t)((t104 == ((uint8_t)0ULL)));
                                            gm_t9qkh0rsooc8d t106;
                                            GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)0ULL));
                                            if (t105) {
                                                void * t107 = gm_l0;
                                                uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 16));
                                                void * t109 = gm_l16;
                                                gm_t88rcucg1b7uk t110 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l15) + 40));
                                                uint8_t t111 = gm_f_default_const_k60bpu4_sso7d0d((void *)NULL, cx, NULL, t107, t108, t109, t110);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb25;
                                        }
gm_lb26:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 415, 9);
                                    }
gm_lb25:;
                                }
gm_lb24:;
                                uint64_t t112 = gm_l14;
                                uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
                                gm_l14 = t113;
                            }
                        }
gm_lb22:;
                        goto gm_lb20;
                    }
gm_lb21:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 412, 5);
                }
gm_lb20:;
            }
gm_lb19:;
            uint64_t t114 = gm_l10;
            uint64_t t115 = (uint64_t)((uint64_t)t114 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t115;
        }
    }
gm_lb17:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_static_assert_s4f7i6i(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_tl874t2atnlh3 a3, gm_toceffb697p0u a4) {
    struct gm_fr_check_static_assert_s4f7i6i F;
    void * gm_l0; /* s */
    void * gm_l1; /* ex */
    gm_th2lqbo77pvsc gm_l2; /* msg */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_toceffb697p0u gm_l4; /* instance */
    gm_b16_8 gm_l6; /* text */
    gm_tl874t2atnlh3 gm_l8; /* at */
    GM_STACK_CHECK(&F, 691u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tjoi8o798ne9k gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    {
        void * t4 = gm_l0;
        void * t5 = gm_l1;
        void * t6 = gm_l0;
        uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 3096));
        gm_f_evaluate_ukvgal2((void *)&gm_l9, (void *)NULL, cx, NULL, t4, t5, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l9))[48] != 0);
    if (t8) {
        memmove(((uint8_t *)&F.l5), ((uint8_t *)&gm_l9), 48);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        gm_t6evimt84lndq t9 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l5));
        uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&t9) + 0));
        uint8_t t11 = (uint8_t)(t10 == ((uint8_t)2ULL));
        if (t11) {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t9) + 16));
            t11 = (uint8_t)(t12 == ((uint8_t)0));
        }
        uint8_t t13 = (uint8_t)(t11);
        gm_t6evimt84lndq t14;
        memset(&t14, 0, sizeof t14);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)2ULL));
        GM_ST(uint8_t, ((uint8_t *)&t14 + 16), ((uint8_t)0));
        if (t13) {
            {
                gm_th2lqbo77pvsc t15 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l2));
                gm_l10 = (*(gm_th2lqbo77pvsc *)(((uint8_t *)&t15) + 0));
            }
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
            if (t16) {
                gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                gm_l6 = t17;
            } else {
                gm_b16_8 t18;
                GM_ST(void *, (uint8_t *)&t18, (void *)(gm_siic7p394dov6));
                GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(12));
                gm_l6 = t18;
            }
            {
                gm_tl874t2atnlh3 t19 = gm_l3;
                gm_b16_8 t20 = gm_l6;
                gm_tnpifv20irnph t21;
                GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
                gm_b16_8 t22 = gm_f_format_3ahqitg((void *)NULL, cx, NULL, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
                gm_t4gut2c9fj1kt t24;
                gm_f_error_s6hn871((void *)&t24, (void *)NULL, cx, NULL, t19, t23);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l7 = t24;
            }
            {
                {
                    uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l4))[12] != 0);
                    if (!t25) {
                        goto gm_lb2;
                    }
                    gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l4));
                    gm_l8 = t26;
                    void * t27 = (void *)((uint8_t *)&F.l7);
                    gm_tl874t2atnlh3 t28 = gm_l8;
                    gm_b16_8 t29;
                    GM_ST(void *, (uint8_t *)&t29, (void *)(gm_shcail1g86pp0));
                    GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(25));
                    gm_b0_1 t30 = gm_f_add_label_50fj7vv((void *)NULL, cx, NULL, t27, t28, t29);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
gm_lb1:;
            {
                void * t31 = gm_l0;
                gm_b0_1 t32 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t31, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l7)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_static_assert_s4f7i6i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_tl874t2atnlh3 a3, gm_toceffb697p0u a4) {
    struct gm_fr_check_static_assert_s4f7i6i F;
    void * gm_l0; /* s */
    void * gm_l1; /* ex */
    gm_th2lqbo77pvsc gm_l2; /* msg */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_toceffb697p0u gm_l4; /* instance */
    gm_b16_8 gm_l6; /* text */
    gm_tl874t2atnlh3 gm_l8; /* at */
    GM_STACK_CHECK(&F, 691u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tjoi8o798ne9k gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    {
        void * t4 = gm_l0;
        void * t5 = gm_l1;
        void * t6 = gm_l0;
        uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 3096));
        gm_f_evaluate_ukvgal2_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t4, t5, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l9))[48] != 0);
    if (t8) {
        memmove(((uint8_t *)&F.l5), ((uint8_t *)&gm_l9), 48);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        gm_t6evimt84lndq t9 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l5));
        uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&t9) + 0));
        uint8_t t11 = (uint8_t)(t10 == ((uint8_t)2ULL));
        if (t11) {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t9) + 16));
            t11 = (uint8_t)(t12 == ((uint8_t)0));
        }
        uint8_t t13 = (uint8_t)(t11);
        gm_t6evimt84lndq t14;
        memset(&t14, 0, sizeof t14);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)2ULL));
        GM_ST(uint8_t, ((uint8_t *)&t14 + 16), ((uint8_t)0));
        if (t13) {
            {
                gm_th2lqbo77pvsc t15 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l2));
                gm_l10 = (*(gm_th2lqbo77pvsc *)(((uint8_t *)&t15) + 0));
            }
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
            if (t16) {
                gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                gm_l6 = t17;
            } else {
                gm_b16_8 t18;
                GM_ST(void *, (uint8_t *)&t18, (void *)(gm_siic7p394dov6));
                GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(12));
                gm_l6 = t18;
            }
            {
                gm_tl874t2atnlh3 t19 = gm_l3;
                gm_b16_8 t20 = gm_l6;
                gm_tnpifv20irnph t21;
                GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
                gm_b16_8 t22 = gm_f_format_3ahqitg_sso7d0d((void *)NULL, cx, NULL, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
                gm_t4gut2c9fj1kt t24;
                gm_f_error_s6hn871_sso7d0d((void *)&t24, (void *)NULL, cx, NULL, t19, t23);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l7 = t24;
            }
            {
                {
                    uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l4))[12] != 0);
                    if (!t25) {
                        goto gm_lb2;
                    }
                    gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l4));
                    gm_l8 = t26;
                    void * t27 = (void *)((uint8_t *)&F.l7);
                    gm_tl874t2atnlh3 t28 = gm_l8;
                    gm_b16_8 t29;
                    GM_ST(void *, (uint8_t *)&t29, (void *)(gm_shcail1g86pp0));
                    GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(25));
                    gm_b0_1 t30 = gm_f_add_label_50fj7vv_sso7d0d((void *)NULL, cx, NULL, t27, t28, t29);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
gm_lb1:;
            {
                void * t31 = gm_l0;
                gm_b0_1 t32 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t31, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l7)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_compile_error_qlau792(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_compile_error_qlau792 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_th2lqbo77pvsc gm_l4; /* msg */
    gm_b16_8 gm_l6; /* t */
    GM_STACK_CHECK(&F, 240u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memset(&gm_l4, 0, sizeof gm_l4);
    {
        {
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t7 = (t6 > ((uint64_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            {
                void * t8 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t8) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
                if (!t11) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l5), ((((uint8_t *)t8) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
            }
            {
                void * t12 = gm_l0;
                uint64_t t13 = gm_l1;
                void * t14 = (void *)((uint8_t *)&F.l5);
                gm_f_const_string_jdjj62s((void *)&gm_l4, (void *)NULL, cx, NULL, t12, t13, t14);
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
        {
            uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
            if (!t15) {
                goto gm_lb4;
            }
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
            gm_l6 = t16;
            void * t17 = gm_l0;
            gm_tl874t2atnlh3 t18 = gm_l3;
            gm_b16_8 t19 = gm_l6;
            gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
            gm_b0_1 t21 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t17, t18, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
        void * t22 = gm_l0;
        gm_tl874t2atnlh3 t23 = gm_l3;
        gm_b16_8 t24;
        GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sqk4m1hc1n4b5));
        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(48));
        gm_b0_1 t25 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t22, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
gm_lb3:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_compile_error_qlau792_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_compile_error_qlau792 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_th2lqbo77pvsc gm_l4; /* msg */
    gm_b16_8 gm_l6; /* t */
    GM_STACK_CHECK(&F, 240u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memset(&gm_l4, 0, sizeof gm_l4);
    {
        {
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t7 = (t6 > ((uint64_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            {
                void * t8 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t8) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
                if (!t11) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l5), ((((uint8_t *)t8) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
            }
            {
                void * t12 = gm_l0;
                uint64_t t13 = gm_l1;
                void * t14 = (void *)((uint8_t *)&F.l5);
                gm_f_const_string_jdjj62s_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t12, t13, t14);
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
        {
            uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
            if (!t15) {
                goto gm_lb4;
            }
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
            gm_l6 = t16;
            void * t17 = gm_l0;
            gm_tl874t2atnlh3 t18 = gm_l3;
            gm_b16_8 t19 = gm_l6;
            gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
            gm_b0_1 t21 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t17, t18, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
        void * t22 = gm_l0;
        gm_tl874t2atnlh3 t23 = gm_l3;
        gm_b16_8 t24;
        GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sqk4m1hc1n4b5));
        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(48));
        gm_b0_1 t25 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t22, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
gm_lb3:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_computed_arg_8ochfmp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, void * a3, gm_t88rcucg1b7uk a4) {
    struct gm_fr_computed_arg_8ochfmp F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    void * gm_l3; /* ex */
    gm_t88rcucg1b7uk gm_l4; /* ty */
    gm_b16_8 gm_l5; /* params */
    gm_b16_8 gm_l6; /* raw */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint8_t gm_l10; /* c */
    gm_b16_8 gm_l11; /* written */
    uint32_t gm_l13; /* id */
    uint32_t gm_l14; /* known */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint32_t gm_l18; /* p */
    GM_STACK_CHECK(&F, 1024u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t9805qtonbsag gm_l19;
    void * t16 = gm_l0;
    gm_b16_8 t17 = gm_f_scoped_params_ntb2k5e((void *)NULL, cx, NULL, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t17;
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    void * t21 = gm_l2;
    uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)t21) + 80));
    void * t23 = gm_f_file_o15fqku(t20, t22);
    void * t24 = GM_LD(void *, (((uint8_t *)t23) + 16));
    uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 16) + 8));
    void * t26 = gm_l2;
    uint32_t t27 = GM_LD(uint32_t, ((((uint8_t *)t26) + 80) + 4));
    uint64_t t28 = (uint64_t)t27;
    void * t29 = gm_l2;
    uint32_t t30 = GM_LD(uint32_t, ((((uint8_t *)t29) + 80) + 8));
    uint64_t t31 = (uint64_t)t30;
    uint64_t t32 = (uintptr_t)t28;
    uint64_t t33 = (uintptr_t)t31;
    if (t32 > t33 || t33 > (uintptr_t)t25) gm_trap_slice(t32, t33, t25, gm_srcstmd1b5da98l, 40, 12);
    uint64_t t34 = ((uintptr_t)t31) - (uintptr_t)t28;
    gm_b16_8 t35;
    GM_ST(void *, (uint8_t *)&t35, (void *)(((uint8_t *)t24 + (uintptr_t)t28 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(t34));
    gm_l6 = t35;
    {
        gm_trqfvmjtt4sij t36;
        gm_f_list_uvfu1k1((void *)&t36, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t36;
    }
    gm_b16_8 t37 = gm_l6;
    gm_l8 = t37;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t38 = gm_l9;
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb1;
            }
            {
                void * t41 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t43 = gm_l9;
                {
                    {
                        uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)t41) + (uintptr_t)t43 * 1));
                        gm_l10 = t44;
                        uint8_t t45 = gm_l10;
                        gm_t2abnvcnt53ot t46;
                        GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)32ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t46 + 1), ((uint8_t)9ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t46 + 2), ((uint8_t)10ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t46 + 3), ((uint8_t)13ULL));
                        uint8_t t47 = 0;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t46) + 0, ((uint8_t *)&t45))) t47 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t46) + 1, ((uint8_t *)&t45))) t47 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t46) + 2, ((uint8_t *)&t45))) t47 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t46) + 3, ((uint8_t *)&t45))) t47 = 1;
                        uint8_t t48 = (uint8_t)(t47);
                        if (t48) {
                            {
                                {
                                    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                                    uint8_t t50 = (t49 > ((uint64_t)0ULL));
                                    if (!t50) {
                                        goto gm_lb7;
                                    }
                                    void * t51 = GM_LD(void *, ((uint8_t *)&F.l7));
                                    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                                    uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                                    uint64_t x56 = t53;
                                    uint64_t r54 = (uint64_t)(x56 - ((uint64_t)1ULL)); bool o55 = r54 > x56;
                                    if (o55) gm_trap("integer overflow in `-`", gm_srcstmd1b5da98l, 44, 38);
                                    uint64_t t57 = r54;
                                    if ((uintptr_t)t57 >= (uintptr_t)(t52)) gm_trap_index((uintptr_t)t57, t52, gm_srcstmd1b5da98l, 44, 33);
                                    uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)t51) + (uintptr_t)t57 * 1));
                                    uint8_t t59 = (!(t58 == ((uint8_t)32ULL)));
                                    if (!t59) {
                                        goto gm_lb7;
                                    }
                                    void * t60 = (void *)((uint8_t *)&F.l7);
                                    gm_b0_1 t61 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t60, ((uint8_t)32ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                            }
gm_lb6:;
                        } else {
                            void * t62 = (void *)((uint8_t *)&F.l7);
                            uint8_t t63 = gm_l10;
                            gm_b0_1 t64 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t62, t63);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 42, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t65 = gm_l9;
            uint64_t t66 = (uint64_t)((uint64_t)t65 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t66;
        }
    }
gm_lb1:;
    gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
    gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
    gm_l11 = t68;
    {
        uint64_t t69 = gm_l1;
        gm_b16_8 t70 = gm_l11;
        gm_t88rcucg1b7uk t71 = gm_l4;
        gm_b16_8 t72 = gm_l5;
        GM_ST(uint32_t, (uint8_t *)&F.l12 + 28, 0);
        GM_ST(uint64_t, ((uint8_t *)&F.l12 + 0), t69);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l12 + 8), t70);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&F.l12 + 24), t71);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l12 + 32), t72);
    }
    gm_l13 = ((uint32_t)0ULL);
    {
        {
            void * t73 = gm_l0;
            void * t74 = (void *)(((uint8_t *)t73) + 2680);
            gm_t9805qtonbsag t75 = gm_f_get_untrdve(t74, &(*(gm_t2b8bn9g6c03m *)((uint8_t *)&F.l12)));
            gm_l19 = t75;
            uint8_t t76 = (uint8_t)((((uint8_t *)&gm_l19))[4] != 0);
            if (!t76) {
                goto gm_lb9;
            }
            uint32_t t77 = GM_LD(uint32_t, ((uint8_t *)&gm_l19));
            gm_l14 = t77;
            uint32_t t78 = gm_l14;
            gm_l13 = t78;
            goto gm_lb8;
        }
gm_lb9:;
        void * t79 = gm_l0;
        void * t80 = (void *)(((uint8_t *)t79) + 8);
        gm_b16_8 t81 = gm_l11;
        uint32_t t82 = gm_f_new_computed_i71gntn((void *)NULL, cx, NULL, t80, t81);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t82;
        {
            void * t83 = gm_l0;
            void * t84 = (void *)(((uint8_t *)t83) + 2640);
            void * t85 = gm_l3;
            gm_b16_8 t86 = gm_l5;
            gm_tkaapcii86udk t87;
            GM_ST(void *, ((uint8_t *)&t87 + 0), t85);
            GM_ST(gm_b16_8, ((uint8_t *)&t87 + 8), t86);
            gm_b0_1 t88 = gm_f_push_atdh66p((void *)NULL, cx, NULL, t84, &t87);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t89 = gm_l0;
            void * t90 = (void *)(((uint8_t *)t89) + 2680);
            uint32_t t91 = gm_l13;
            gm_b0_1 t92 = gm_f_put_vk84h2s((void *)NULL, cx, NULL, t90, &(*(gm_t2b8bn9g6c03m *)((uint8_t *)&F.l12)), t91);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
gm_lb8:;
    {
        gm_trqfvmjtt4sij t93;
        gm_f_list_nof7vfj((void *)&t93, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l15 = t93;
    }
    gm_b16_8 t94 = gm_l5;
    gm_l16 = t94;
    gm_l17 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t95 = gm_l17;
            uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
            uint8_t t97 = (t95 < t96);
            if (!t97) {
                goto gm_lb10;
            }
            {
                void * t98 = GM_LD(void *, ((uint8_t *)&gm_l16));
                uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                uint64_t t100 = gm_l17;
                {
                    {
                        uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)t98) + (uintptr_t)t100 * 4));
                        gm_l18 = t101;
                        void * t102 = (void *)((uint8_t *)&F.l15);
                        void * t103 = gm_l0;
                        void * t104 = (void *)(((uint8_t *)t103) + 8);
                        uint32_t t105 = gm_l18;
                        gm_t88rcucg1b7uk t106 = gm_f_param_n8kgsdm((void *)NULL, cx, NULL, t104, t105);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t107 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t102, t106);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb13;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 60, 5);
                }
gm_lb13:;
            }
gm_lb12:;
            uint64_t t108 = gm_l17;
            uint64_t t109 = (uint64_t)((uint64_t)t108 + (uint64_t)((uint64_t)1ULL));
            gm_l17 = t109;
        }
    }
gm_lb10:;
    {
        void * t110 = gm_l0;
        void * t111 = (void *)(((uint8_t *)t110) + 8);
        uint32_t t112 = gm_l13;
        gm_t88rcucg1b7uk t113 = gm_l4;
        gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
        gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
        gm_tlv5gb1b0f4cq t116;
        GM_ST(uint32_t, ((uint8_t *)&t116 + 0), t112);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t116 + 4), t113);
        GM_ST(gm_b16_8, ((uint8_t *)&t116 + 8), t115);
        gm_tlehlk3mrhb8h t117;
        GM_ST(uint8_t, (uint8_t *)&t117 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t117 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t117 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t117 + 32, 0);
        GM_ST(uint64_t, (uint8_t *)&t117 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t117 + 48, 0);
        GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)23ULL));
        GM_ST(gm_tlv5gb1b0f4cq, ((uint8_t *)&t117 + 8), t116);
        gm_t88rcucg1b7uk t118 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t111, &t117);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t118;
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
inline __attribute__((aligned(4))) void * gm_f_computed_expr_k563gpl(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_computed_expr_k563gpl F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* id */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_tkaapcii86udk gm_l4; /* rec */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint32_t gm_l9; /* p */
    void * gm_l12; /* v */
    GM_STACK_CHECK(&F, 670u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tn68el8d14vku gm_l13;
    {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, (((uint8_t *)t7) + 2640));
        uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t7) + 2640) + 8));
        uint32_t t10 = gm_l1;
        if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcstmd1b5da98l, 108, 12);
        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t8) + (uintptr_t)t10 * 24), 24);
    }
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_oalq03d((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t11;
    }
    gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
    gm_l6 = t12;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l7;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                uint64_t t16 = gm_l7;
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t19 = gm_l7;
                uint32_t t20 = GM_LD(uint32_t, (((uint8_t *)t17) + (uintptr_t)t19 * 4));
                gm_tn68el8d14vku t21;
                GM_ST(uint32_t, (uint8_t *)&t21 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t21 + 0), t16);
                GM_ST(uint32_t, ((uint8_t *)&t21 + 8), t20);
                gm_l13 = t21;
                {
                    {
                        uint64_t t22 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                        gm_l8 = t22;
                        uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)&gm_l13) + 8));
                        gm_l9 = t23;
                        uint64_t t24 = gm_l8;
                        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint8_t t26 = (t24 < t25);
                        if (t26) {
                            void * t27 = (void *)((uint8_t *)&F.l5);
                            uint32_t t28 = gm_l9;
                            void * t29 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t31 = gm_l8;
                            gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t29) + (uintptr_t)t31 * 4));
                            gm_tplpbqf3duvn3 t33;
                            GM_ST(uint32_t, ((uint8_t *)&t33 + 0), t28);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t33 + 4), t32);
                            gm_b0_1 t34 = gm_f_push_h69n5fi((void *)NULL, cx, NULL, t27, t33);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 110, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t35 = gm_l7;
            uint64_t t36 = (uint64_t)((uint64_t)t35 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t36;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t37;
        gm_f_list_p9s2t99((void *)&t37, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t37;
    }
    {
        gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
        gm_tl874t2atnlh3 t40 = gm_l3;
        void * t41 = (void *)((uint8_t *)&F.l10);
        gm_tblkd491pk4cr t42;
        gm_f_mono_cx_msi2ev2((void *)&t42, (void *)NULL, cx, NULL, t39, t40, t41, ((void *)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t42;
    }
    void * t43 = GM_LD(void *, ((uint8_t *)&gm_l4));
    void * t44 = gm_f_clone_expr_af0u1qc((void *)NULL, cx, NULL, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t44;
    void * t45 = gm_l0;
    void * t46 = (void *)((uint8_t *)&F.l11);
    void * t47 = gm_l12;
    gm_b0_1 t48 = gm_f_mono_expr_p8qb7fe((void *)NULL, cx, NULL, t45, t46, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t49 = gm_l12;
    F.ret = t49;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_computed_expr_k563gpl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_computed_expr_k563gpl F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* id */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_tkaapcii86udk gm_l4; /* rec */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint32_t gm_l9; /* p */
    void * gm_l12; /* v */
    GM_STACK_CHECK(&F, 670u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tn68el8d14vku gm_l13;
    {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, (((uint8_t *)t7) + 2640));
        uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t7) + 2640) + 8));
        uint32_t t10 = gm_l1;
        if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcstmd1b5da98l, 108, 12);
        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t8) + (uintptr_t)t10 * 24), 24);
    }
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_oalq03d_sso7d0d((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t11;
    }
    gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
    gm_l6 = t12;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l7;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                uint64_t t16 = gm_l7;
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t19 = gm_l7;
                uint32_t t20 = GM_LD(uint32_t, (((uint8_t *)t17) + (uintptr_t)t19 * 4));
                gm_tn68el8d14vku t21;
                GM_ST(uint32_t, (uint8_t *)&t21 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t21 + 0), t16);
                GM_ST(uint32_t, ((uint8_t *)&t21 + 8), t20);
                gm_l13 = t21;
                {
                    {
                        uint64_t t22 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                        gm_l8 = t22;
                        uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)&gm_l13) + 8));
                        gm_l9 = t23;
                        uint64_t t24 = gm_l8;
                        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint8_t t26 = (t24 < t25);
                        if (t26) {
                            void * t27 = (void *)((uint8_t *)&F.l5);
                            uint32_t t28 = gm_l9;
                            void * t29 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t31 = gm_l8;
                            gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t29) + (uintptr_t)t31 * 4));
                            gm_tplpbqf3duvn3 t33;
                            GM_ST(uint32_t, ((uint8_t *)&t33 + 0), t28);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t33 + 4), t32);
                            gm_b0_1 t34 = gm_f_push_h69n5fi_sso7d0d((void *)NULL, cx, NULL, t27, t33);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 110, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t35 = gm_l7;
            uint64_t t36 = (uint64_t)((uint64_t)t35 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t36;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t37;
        gm_f_list_p9s2t99_sso7d0d((void *)&t37, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t37;
    }
    {
        gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
        gm_tl874t2atnlh3 t40 = gm_l3;
        void * t41 = (void *)((uint8_t *)&F.l10);
        gm_tblkd491pk4cr t42;
        gm_f_mono_cx_msi2ev2_sso7d0d((void *)&t42, (void *)NULL, cx, NULL, t39, t40, t41, ((void *)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t42;
    }
    void * t43 = GM_LD(void *, ((uint8_t *)&gm_l4));
    void * t44 = gm_f_clone_expr_af0u1qc_sso7d0d((void *)NULL, cx, NULL, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t44;
    void * t45 = gm_l0;
    void * t46 = (void *)((uint8_t *)&F.l11);
    void * t47 = gm_l12;
    gm_b0_1 t48 = gm_f_mono_expr_p8qb7fe_sso7d0d((void *)NULL, cx, NULL, t45, t46, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t49 = gm_l12;
    F.ret = t49;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_hook_2qtf05o(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tkn42u7na3t81 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_const_hook_2qtf05o F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    gm_tkn42u7na3t81 gm_l3; /* expected */
    gm_b16_8 gm_l4; /* name */
    gm_tl874t2atnlh3 gm_l5; /* span */
    uint64_t gm_l6; /* errors */
    void * gm_l7; /* ex */
    gm_t88rcucg1b7uk gm_l8; /* bad */
    uint32_t gm_l9; /* id */
    GM_STACK_CHECK(&F, 1017u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    void * gm_l10;
    uint8_t gm_l11;
    gm_tkn42u7na3t81 gm_l12;
    gm_t9805qtonbsag gm_l13;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 8));
    uint64_t t9 = gm_f_error_count_omtt6qd(t8);
    gm_l6 = t9;
    void * t10 = gm_l0;
    uint64_t t11 = gm_l1;
    void * t12 = gm_l2;
    gm_tkn42u7na3t81 t13 = gm_l3;
    void * t14 = gm_f_check_const_expr_2ot4q9v((void *)NULL, cx, NULL, t10, t11, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t14;
    uint8_t t15 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l10)) != 0);
    if (t15) {
        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l10));
        gm_l7 = t16;
    } else {
        gm_t9805qtonbsag t17;
        memset(&t17, 0, sizeof t17);
        F.ret = t17;
        goto gm_fret;
    }
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    void * t20 = GM_LD(void *, (((uint8_t *)t19) + 8));
    uint64_t t21 = gm_f_error_count_omtt6qd(t20);
    uint64_t t22 = gm_l6;
    uint8_t t23 = (!(t21 == t22));
    if (t23) {
        gm_l11 = ((uint8_t)1);
    } else {
        void * t24 = gm_l0;
        void * t25 = (void *)(((uint8_t *)t24) + 8);
        void * t26 = gm_l7;
        gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t26));
        uint8_t t28 = gm_f_is_error_8k27gd1(t25, GM_CONV(gm_csguankko4lmhd, t27));
        gm_l11 = t28;
    }
    uint8_t t29 = gm_l11;
    if (t29) {
        gm_t9805qtonbsag t30;
        memset(&t30, 0, sizeof t30);
        F.ret = t30;
        goto gm_fret;
    }
    {
        {
            gm_b16_8 t31 = gm_l4;
            gm_b16_8 t32;
            GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s9gu0s8i5nn2u));
            GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(8));
            gm_b16_8 t33;
            GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s33hvuvcdjs1b));
            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(10));
            gm_t6j6smj7qoctu t34;
            GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t32);
            GM_ST(gm_b16_8, ((uint8_t *)&t34 + 16), t33);
            uint8_t t35 = 0;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t34) + 0, ((uint8_t *)&t31))) t35 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t34) + 16, ((uint8_t *)&t31))) t35 = 1;
            uint8_t t36 = (uint8_t)(t35);
            if (!t36) {
                goto gm_lb2;
            }
            void * t37 = gm_l0;
            void * t38 = gm_l7;
            uint8_t t39 = gm_f_depends_on_params_khui57h(t37, t38);
            if (!t39) {
                goto gm_lb2;
            }
            void * t40 = gm_l0;
            void * t41 = gm_l2;
            gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t41) + 80));
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s403c4opvpe1m));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(85));
            gm_b0_1 t44 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t40, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t45;
            memset(&t45, 0, sizeof t45);
            F.ret = t45;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_b16_8 t46 = gm_l4;
        gm_b16_8 t47;
        GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sna4vk4o059d0));
        GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(9));
        gm_b16_8 t48;
        GM_ST(void *, (uint8_t *)&t48, (void *)(gm_s9gu0s8i5nn2u));
        GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(8));
        gm_b16_8 t49;
        GM_ST(void *, (uint8_t *)&t49, (void *)(gm_s33hvuvcdjs1b));
        GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(10));
        gm_b16_8 t50;
        GM_ST(void *, (uint8_t *)&t50, (void *)(gm_sbd6ket0ql5ab));
        GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(8));
        gm_t0uuhaljsf410 t51;
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t47);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 16), t48);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 32), t49);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 48), t50);
        uint8_t t52 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t51) + 0, ((uint8_t *)&t46))) t52 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t51) + 16, ((uint8_t *)&t46))) t52 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t51) + 32, ((uint8_t *)&t46))) t52 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t51) + 48, ((uint8_t *)&t46))) t52 = 1;
        uint8_t t53 = (uint8_t)(!t52);
        if (t53) {
            {
                {
                    void * t54 = gm_l0;
                    void * t55 = gm_l7;
                    gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t55));
                    gm_tkn42u7na3t81 t57 = gm_f_non_constant_part_itk7b0v(t54, GM_CONV(gm_csguankko4lmhd, t56));
                    gm_l12 = t57;
                    uint8_t t58 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                    if (!t58) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l12));
                    gm_l8 = t59;
                    void * t60 = gm_l0;
                    void * t61 = gm_l2;
                    gm_tl874t2atnlh3 t62 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t61) + 80));
                    void * t63 = gm_l0;
                    void * t64 = gm_l7;
                    gm_t88rcucg1b7uk t65 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t64));
                    gm_b16_8 t66 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t63, t65);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t67 = gm_l0;
                    gm_t88rcucg1b7uk t68 = gm_l8;
                    gm_b16_8 t69 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t67, t68);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t6j6smj7qoctu t70;
                    GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t66);
                    GM_ST(gm_b16_8, ((uint8_t *)&t70 + 16), t69);
                    gm_b16_8 t71 = gm_f_format_j4sks15((void *)NULL, cx, NULL, &t70);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
                    gm_b0_1 t73 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t60, t62, t72);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t9805qtonbsag t74;
                    memset(&t74, 0, sizeof t74);
                    F.ret = t74;
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
    {
        void * t75 = gm_l0;
        gm_b16_8 t76 = gm_l4;
        gm_tl874t2atnlh3 t77 = gm_l5;
        void * t78 = gm_l7;
        gm_t88rcucg1b7uk t79 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t78));
        uint64_t t80 = gm_l1;
        void * t81 = gm_l2;
        gm_tkn42u7na3t81 t82 = gm_l3;
        void * t83 = gm_l0;
        uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)t83) + 3096));
        void * t85 = gm_l7;
        gm_t9qkh0rsooc8d t86;
        GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)1ULL));
        gm_tjcptv9sagfq8 t87;
        GM_ST(uint8_t, (uint8_t *)&t87 + 73, 0);
        GM_ST(uint16_t, (uint8_t *)&t87 + 74, 0);
        GM_ST(uint32_t, (uint8_t *)&t87 + 76, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t87 + 0), t76);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t87 + 16), t77);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t87 + 28), t79);
        GM_ST(uint64_t, ((uint8_t *)&t87 + 32), t80);
        GM_ST(void *, ((uint8_t *)&t87 + 40), t81);
        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t87 + 48), t82);
        GM_ST(uint64_t, ((uint8_t *)&t87 + 56), t84);
        GM_ST(void *, ((uint8_t *)&t87 + 64), t85);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t87 + 72), t86);
        GM_ST(void *, ((uint8_t *)&t87 + 80), ((void *)0));
        uint32_t t88 = gm_f_add_const_8u8b1ja((void *)NULL, cx, NULL, t75, &t87);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t88;
    }
    void * t89 = gm_l0;
    uint32_t t90 = gm_l9;
    uint8_t t91 = gm_f_finish_const_tk4l20a((void *)NULL, cx, NULL, t89, t90);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t91) {
        uint32_t t92 = gm_l9;
        gm_t9805qtonbsag t93;
        GM_ST(uint8_t, (uint8_t *)&t93 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t93), t92);
        ((uint8_t *)&t93)[4] = 1;
        gm_l13 = t93;
    } else {
        gm_t9805qtonbsag t94;
        memset(&t94, 0, sizeof t94);
        gm_l13 = t94;
    }
    gm_t9805qtonbsag t95 = gm_l13;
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
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_hook_2qtf05o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tkn42u7na3t81 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_const_hook_2qtf05o F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    gm_tkn42u7na3t81 gm_l3; /* expected */
    gm_b16_8 gm_l4; /* name */
    gm_tl874t2atnlh3 gm_l5; /* span */
    uint64_t gm_l6; /* errors */
    void * gm_l7; /* ex */
    gm_t88rcucg1b7uk gm_l8; /* bad */
    uint32_t gm_l9; /* id */
    GM_STACK_CHECK(&F, 1017u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    void * gm_l10;
    uint8_t gm_l11;
    gm_tkn42u7na3t81 gm_l12;
    gm_t9805qtonbsag gm_l13;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 8));
    uint64_t t9 = gm_f_error_count_omtt6qd(t8);
    gm_l6 = t9;
    void * t10 = gm_l0;
    uint64_t t11 = gm_l1;
    void * t12 = gm_l2;
    gm_tkn42u7na3t81 t13 = gm_l3;
    void * t14 = gm_f_check_const_expr_2ot4q9v_sso7d0d((void *)NULL, cx, NULL, t10, t11, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t14;
    uint8_t t15 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l10)) != 0);
    if (t15) {
        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l10));
        gm_l7 = t16;
    } else {
        gm_t9805qtonbsag t17;
        memset(&t17, 0, sizeof t17);
        F.ret = t17;
        goto gm_fret;
    }
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    void * t20 = GM_LD(void *, (((uint8_t *)t19) + 8));
    uint64_t t21 = gm_f_error_count_omtt6qd(t20);
    uint64_t t22 = gm_l6;
    uint8_t t23 = (!(t21 == t22));
    if (t23) {
        gm_l11 = ((uint8_t)1);
    } else {
        void * t24 = gm_l0;
        void * t25 = (void *)(((uint8_t *)t24) + 8);
        void * t26 = gm_l7;
        gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t26));
        uint8_t t28 = gm_f_is_error_8k27gd1(t25, GM_CONV(gm_csguankko4lmhd, t27));
        gm_l11 = t28;
    }
    uint8_t t29 = gm_l11;
    if (t29) {
        gm_t9805qtonbsag t30;
        memset(&t30, 0, sizeof t30);
        F.ret = t30;
        goto gm_fret;
    }
    {
        {
            gm_b16_8 t31 = gm_l4;
            gm_b16_8 t32;
            GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s9gu0s8i5nn2u));
            GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(8));
            gm_b16_8 t33;
            GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s33hvuvcdjs1b));
            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(10));
            gm_t6j6smj7qoctu t34;
            GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t32);
            GM_ST(gm_b16_8, ((uint8_t *)&t34 + 16), t33);
            uint8_t t35 = 0;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t34) + 0, ((uint8_t *)&t31))) t35 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t34) + 16, ((uint8_t *)&t31))) t35 = 1;
            uint8_t t36 = (uint8_t)(t35);
            if (!t36) {
                goto gm_lb2;
            }
            void * t37 = gm_l0;
            void * t38 = gm_l7;
            uint8_t t39 = gm_f_depends_on_params_khui57h(t37, t38);
            if (!t39) {
                goto gm_lb2;
            }
            void * t40 = gm_l0;
            void * t41 = gm_l2;
            gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t41) + 80));
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s403c4opvpe1m));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(85));
            gm_b0_1 t44 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t40, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t45;
            memset(&t45, 0, sizeof t45);
            F.ret = t45;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_b16_8 t46 = gm_l4;
        gm_b16_8 t47;
        GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sna4vk4o059d0));
        GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(9));
        gm_b16_8 t48;
        GM_ST(void *, (uint8_t *)&t48, (void *)(gm_s9gu0s8i5nn2u));
        GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(8));
        gm_b16_8 t49;
        GM_ST(void *, (uint8_t *)&t49, (void *)(gm_s33hvuvcdjs1b));
        GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(10));
        gm_b16_8 t50;
        GM_ST(void *, (uint8_t *)&t50, (void *)(gm_sbd6ket0ql5ab));
        GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(8));
        gm_t0uuhaljsf410 t51;
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t47);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 16), t48);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 32), t49);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 48), t50);
        uint8_t t52 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t51) + 0, ((uint8_t *)&t46))) t52 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t51) + 16, ((uint8_t *)&t46))) t52 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t51) + 32, ((uint8_t *)&t46))) t52 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t51) + 48, ((uint8_t *)&t46))) t52 = 1;
        uint8_t t53 = (uint8_t)(!t52);
        if (t53) {
            {
                {
                    void * t54 = gm_l0;
                    void * t55 = gm_l7;
                    gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t55));
                    gm_tkn42u7na3t81 t57 = gm_f_non_constant_part_itk7b0v(t54, GM_CONV(gm_csguankko4lmhd, t56));
                    gm_l12 = t57;
                    uint8_t t58 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                    if (!t58) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l12));
                    gm_l8 = t59;
                    void * t60 = gm_l0;
                    void * t61 = gm_l2;
                    gm_tl874t2atnlh3 t62 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t61) + 80));
                    void * t63 = gm_l0;
                    void * t64 = gm_l7;
                    gm_t88rcucg1b7uk t65 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t64));
                    gm_b16_8 t66 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t63, t65);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t67 = gm_l0;
                    gm_t88rcucg1b7uk t68 = gm_l8;
                    gm_b16_8 t69 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t67, t68);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t6j6smj7qoctu t70;
                    GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t66);
                    GM_ST(gm_b16_8, ((uint8_t *)&t70 + 16), t69);
                    gm_b16_8 t71 = gm_f_format_j4sks15_sso7d0d((void *)NULL, cx, NULL, &t70);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
                    gm_b0_1 t73 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t60, t62, t72);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t9805qtonbsag t74;
                    memset(&t74, 0, sizeof t74);
                    F.ret = t74;
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
    {
        void * t75 = gm_l0;
        gm_b16_8 t76 = gm_l4;
        gm_tl874t2atnlh3 t77 = gm_l5;
        void * t78 = gm_l7;
        gm_t88rcucg1b7uk t79 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t78));
        uint64_t t80 = gm_l1;
        void * t81 = gm_l2;
        gm_tkn42u7na3t81 t82 = gm_l3;
        void * t83 = gm_l0;
        uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)t83) + 3096));
        void * t85 = gm_l7;
        gm_t9qkh0rsooc8d t86;
        GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)1ULL));
        gm_tjcptv9sagfq8 t87;
        GM_ST(uint8_t, (uint8_t *)&t87 + 73, 0);
        GM_ST(uint16_t, (uint8_t *)&t87 + 74, 0);
        GM_ST(uint32_t, (uint8_t *)&t87 + 76, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t87 + 0), t76);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t87 + 16), t77);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t87 + 28), t79);
        GM_ST(uint64_t, ((uint8_t *)&t87 + 32), t80);
        GM_ST(void *, ((uint8_t *)&t87 + 40), t81);
        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t87 + 48), t82);
        GM_ST(uint64_t, ((uint8_t *)&t87 + 56), t84);
        GM_ST(void *, ((uint8_t *)&t87 + 64), t85);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t87 + 72), t86);
        GM_ST(void *, ((uint8_t *)&t87 + 80), ((void *)0));
        uint32_t t88 = gm_f_add_const_8u8b1ja_sso7d0d((void *)NULL, cx, NULL, t75, &t87);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t88;
    }
    void * t89 = gm_l0;
    uint32_t t90 = gm_l9;
    uint8_t t91 = gm_f_finish_const_tk4l20a_sso7d0d((void *)NULL, cx, NULL, t89, t90);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t91) {
        uint32_t t92 = gm_l9;
        gm_t9805qtonbsag t93;
        GM_ST(uint8_t, (uint8_t *)&t93 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t93), t92);
        ((uint8_t *)&t93)[4] = 1;
        gm_l13 = t93;
    } else {
        gm_t9805qtonbsag t94;
        memset(&t94, 0, sizeof t94);
        gm_l13 = t94;
    }
    gm_t9805qtonbsag t95 = gm_l13;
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
inline __attribute__((aligned(4))) void gm_f_const_string_jdjj62s(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_const_string_jdjj62s F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    void * gm_l3; /* ex */
    GM_STACK_CHECK(&F, 262u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l5;
    gm_tjoi8o798ne9k gm_l6;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    void * t4 = gm_l2;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_t88rcucg1b7uk t7 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tkn42u7na3t81 t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t8), t7);
    ((uint8_t *)&t8)[4] = 1;
    void * t9 = gm_f_check_const_expr_2ot4q9v((void *)NULL, cx, NULL, t2, t3, t4, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t9;
    uint8_t t10 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
    if (t10) {
        void * t11 = GM_LD(void *, ((uint8_t *)&gm_l5));
        gm_l3 = t11;
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        void * t12 = gm_l0;
        void * t13 = gm_l3;
        void * t14 = gm_l0;
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 3096));
        gm_f_evaluate_ukvgal2((void *)&gm_l6, (void *)NULL, cx, NULL, t12, t13, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l6))[48] != 0);
    if (t16) {
        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l6), 48);
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        void * t17 = gm_l0;
        gm_t6evimt84lndq t18 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
        gm_f_string_bytes_l9peo43((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t17, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_const_string_jdjj62s_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_const_string_jdjj62s F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    void * gm_l3; /* ex */
    GM_STACK_CHECK(&F, 262u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l5;
    gm_tjoi8o798ne9k gm_l6;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    void * t4 = gm_l2;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_t88rcucg1b7uk t7 = gm_f_string_ty_j74ff0o_sso7d0d((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tkn42u7na3t81 t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t8), t7);
    ((uint8_t *)&t8)[4] = 1;
    void * t9 = gm_f_check_const_expr_2ot4q9v_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t9;
    uint8_t t10 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
    if (t10) {
        void * t11 = GM_LD(void *, ((uint8_t *)&gm_l5));
        gm_l3 = t11;
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        void * t12 = gm_l0;
        void * t13 = gm_l3;
        void * t14 = gm_l0;
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 3096));
        gm_f_evaluate_ukvgal2_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t12, t13, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l6))[48] != 0);
    if (t16) {
        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l6), 48);
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        void * t17 = gm_l0;
        gm_t6evimt84lndq t18 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
        gm_f_string_bytes_l9peo43_sso7d0d((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t17, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void * gm_f_const_value_fr4coi4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_const_value_fr4coi4 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    uint32_t gm_l3; /* id */
    void * gm_l5; /* ex */
    GM_STACK_CHECK(&F, 354u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l6;
    void * gm_l7;
    void * gm_l8;
    void * t6 = gm_l0;
    gm_tl874t2atnlh3 t7 = gm_l1;
    gm_t88rcucg1b7uk t8 = gm_l2;
    gm_t9805qtonbsag t9 = gm_f_const_id_2mlh0og(t6, GM_CONV(gm_cseahvg8v7p0vs, t7), GM_CONV(gm_csguankko4lmhd, t8));
    gm_l6 = t9;
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
    if (t10) {
        uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
        gm_l3 = t11;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 2280));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 2280) + 8));
    uint32_t t15 = gm_l3;
    if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcstmd1b5da98l, 307, 10);
    memmove(((uint8_t *)&F.l4), (((uint8_t *)t13) + (uintptr_t)t15 * 88), 88);
    {
        {
            uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 72) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)2ULL));
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = GM_LD(void *, (((uint8_t *)&F.l4) + 80));
            gm_l7 = t18;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 72) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
            if (!t20) {
                goto gm_lb3;
            }
            void * t21 = gm_l0;
            void * t22 = GM_LD(void *, (((uint8_t *)t21) + 2280));
            uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 2280) + 8));
            uint32_t t24 = gm_l3;
            if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srcstmd1b5da98l, 311, 13);
            gm_t9qkh0rsooc8d t25;
            GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t22) + (uintptr_t)t24 * 88) + 72), t25);
            void * t26 = gm_l0;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 32));
            void * t28 = GM_LD(void *, (((uint8_t *)&F.l4) + 40));
            gm_tkn42u7na3t81 t29 = GM_LD(gm_tkn42u7na3t81, (((uint8_t *)&F.l4) + 48));
            void * t30 = gm_f_check_const_expr_2ot4q9v((void *)NULL, cx, NULL, t26, t27, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t30;
            uint8_t t31 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
            if (t31) {
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l8));
                gm_l5 = t32;
            } else {
                void * t33 = gm_l0;
                void * t34 = GM_LD(void *, (((uint8_t *)t33) + 2280));
                uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 2280) + 8));
                uint32_t t36 = gm_l3;
                if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srcstmd1b5da98l, 313, 17);
                gm_t9qkh0rsooc8d t37;
                GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)3ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t34) + (uintptr_t)t36 * 88) + 72), t37);
                F.ret = ((void *)0);
                goto gm_fret;
            }
            void * t38 = gm_l0;
            void * t39 = GM_LD(void *, (((uint8_t *)t38) + 2280));
            uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t38) + 2280) + 8));
            uint32_t t41 = gm_l3;
            if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srcstmd1b5da98l, 316, 13);
            void * t42 = gm_l5;
            GM_ST(void *, ((((uint8_t *)t39) + (uintptr_t)t41 * 88) + 64), t42);
            void * t43 = gm_l0;
            uint32_t t44 = gm_l3;
            uint8_t t45 = gm_f_finish_const_tk4l20a((void *)NULL, cx, NULL, t43, t44);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t46 = (uint8_t)!t45;
            if (t46) {
                F.ret = ((void *)0);
                goto gm_fret;
            }
            void * t47 = gm_l0;
            void * t48 = GM_LD(void *, (((uint8_t *)t47) + 2280));
            uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 2280) + 8));
            uint32_t t50 = gm_l3;
            if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srcstmd1b5da98l, 318, 13);
            void * t51 = GM_LD(void *, ((((uint8_t *)t48) + (uintptr_t)t50 * 88) + 80));
            gm_l7 = t51;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l7 = ((void *)0);
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 308, 5);
    }
gm_lb1:;
    void * t52 = gm_l7;
    F.ret = t52;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_const_value_fr4coi4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_const_value_fr4coi4 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    uint32_t gm_l3; /* id */
    void * gm_l5; /* ex */
    GM_STACK_CHECK(&F, 354u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l6;
    void * gm_l7;
    void * gm_l8;
    void * t6 = gm_l0;
    gm_tl874t2atnlh3 t7 = gm_l1;
    gm_t88rcucg1b7uk t8 = gm_l2;
    gm_t9805qtonbsag t9 = gm_f_const_id_2mlh0og(t6, GM_CONV(gm_cseahvg8v7p0vs, t7), GM_CONV(gm_csguankko4lmhd, t8));
    gm_l6 = t9;
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
    if (t10) {
        uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
        gm_l3 = t11;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 2280));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 2280) + 8));
    uint32_t t15 = gm_l3;
    if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcstmd1b5da98l, 307, 10);
    memmove(((uint8_t *)&F.l4), (((uint8_t *)t13) + (uintptr_t)t15 * 88), 88);
    {
        {
            uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 72) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)2ULL));
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = GM_LD(void *, (((uint8_t *)&F.l4) + 80));
            gm_l7 = t18;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 72) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
            if (!t20) {
                goto gm_lb3;
            }
            void * t21 = gm_l0;
            void * t22 = GM_LD(void *, (((uint8_t *)t21) + 2280));
            uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 2280) + 8));
            uint32_t t24 = gm_l3;
            if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srcstmd1b5da98l, 311, 13);
            gm_t9qkh0rsooc8d t25;
            GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t22) + (uintptr_t)t24 * 88) + 72), t25);
            void * t26 = gm_l0;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 32));
            void * t28 = GM_LD(void *, (((uint8_t *)&F.l4) + 40));
            gm_tkn42u7na3t81 t29 = GM_LD(gm_tkn42u7na3t81, (((uint8_t *)&F.l4) + 48));
            void * t30 = gm_f_check_const_expr_2ot4q9v_sso7d0d((void *)NULL, cx, NULL, t26, t27, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t30;
            uint8_t t31 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
            if (t31) {
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l8));
                gm_l5 = t32;
            } else {
                void * t33 = gm_l0;
                void * t34 = GM_LD(void *, (((uint8_t *)t33) + 2280));
                uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 2280) + 8));
                uint32_t t36 = gm_l3;
                if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srcstmd1b5da98l, 313, 17);
                gm_t9qkh0rsooc8d t37;
                GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)3ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t34) + (uintptr_t)t36 * 88) + 72), t37);
                F.ret = ((void *)0);
                goto gm_fret;
            }
            void * t38 = gm_l0;
            void * t39 = GM_LD(void *, (((uint8_t *)t38) + 2280));
            uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t38) + 2280) + 8));
            uint32_t t41 = gm_l3;
            if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srcstmd1b5da98l, 316, 13);
            void * t42 = gm_l5;
            GM_ST(void *, ((((uint8_t *)t39) + (uintptr_t)t41 * 88) + 64), t42);
            void * t43 = gm_l0;
            uint32_t t44 = gm_l3;
            uint8_t t45 = gm_f_finish_const_tk4l20a_sso7d0d((void *)NULL, cx, NULL, t43, t44);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t46 = (uint8_t)!t45;
            if (t46) {
                F.ret = ((void *)0);
                goto gm_fret;
            }
            void * t47 = gm_l0;
            void * t48 = GM_LD(void *, (((uint8_t *)t47) + 2280));
            uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 2280) + 8));
            uint32_t t50 = gm_l3;
            if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srcstmd1b5da98l, 318, 13);
            void * t51 = GM_LD(void *, ((((uint8_t *)t48) + (uintptr_t)t50 * 88) + 80));
            gm_l7 = t51;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l7 = ((void *)0);
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 308, 5);
    }
gm_lb1:;
    void * t52 = gm_l7;
    F.ret = t52;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_default_const_k60bpu4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_default_const_k60bpu4 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* d */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    uint32_t gm_l4; /* id */
    GM_STACK_CHECK(&F, 313u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9805qtonbsag gm_l6;
    uint8_t gm_l7;
    void * gm_l8;
    uint8_t gm_l9;
    gm_t9805qtonbsag gm_l10;
    {
        {
            void * t10 = gm_l0;
            void * t11 = gm_l2;
            gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t11) + 80));
            gm_t88rcucg1b7uk t13 = gm_l3;
            gm_t9805qtonbsag t14 = gm_f_const_id_2mlh0og(t10, GM_CONV(gm_cseahvg8v7p0vs, t12), GM_CONV(gm_csguankko4lmhd, t13));
            gm_l6 = t14;
            uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
            if (!t15) {
                goto gm_lb2;
            }
            uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
            gm_l4 = t16;
            void * t17 = gm_l0;
            void * t18 = GM_LD(void *, (((uint8_t *)t17) + 2280));
            uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 2280) + 8));
            uint32_t t20 = gm_l4;
            if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srcstmd1b5da98l, 329, 14);
            memmove(((uint8_t *)&F.l5), (((uint8_t *)t18) + (uintptr_t)t20 * 88), 88);
            gm_t9qkh0rsooc8d t21 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l5) + 72));
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&t21) + 0));
            uint8_t t23 = (uint8_t)((t22 == ((uint8_t)0ULL)));
            gm_t9qkh0rsooc8d t24;
            GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)0ULL));
            if (t23) {
                void * t25 = gm_l0;
                void * t26 = gm_l2;
                gm_tl874t2atnlh3 t27 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t26) + 80));
                gm_t88rcucg1b7uk t28 = gm_l3;
                void * t29 = gm_f_const_value_fr4coi4((void *)NULL, cx, NULL, t25, t27, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t29;
                {
                    {
                        uint8_t t30 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                        if (t30) {
                            goto gm_lb4;
                        }
                        gm_l7 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l7 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 330, 43);
                }
gm_lb3:;
                uint8_t t31 = gm_l7;
                F.ret = t31;
                goto gm_fret;
            }
            gm_t9qkh0rsooc8d t32 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l5) + 72));
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&t32) + 0));
            uint8_t t34 = (uint8_t)((t33 == ((uint8_t)1ULL)));
            gm_t9qkh0rsooc8d t35;
            GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)1ULL));
            if (t34) {
                void * t36 = gm_l0;
                void * t37 = gm_l2;
                gm_tl874t2atnlh3 t38 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t37) + 80));
                gm_b16_8 t39;
                GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sp5mk8jqu8dn0));
                GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(69));
                gm_b0_1 t40 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t36, t38, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            gm_t9qkh0rsooc8d t41 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l5) + 72));
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&t41) + 0));
            uint8_t t43 = (uint8_t)((t42 == ((uint8_t)2ULL)));
            gm_t9qkh0rsooc8d t44;
            GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)2ULL));
            F.ret = t43;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t45 = gm_l0;
    uint64_t t46 = gm_l1;
    void * t47 = gm_l2;
    gm_t88rcucg1b7uk t48 = gm_l3;
    gm_tkn42u7na3t81 t49;
    GM_ST(uint8_t, (uint8_t *)&t49 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t49 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t49), t48);
    ((uint8_t *)&t49)[4] = 1;
    gm_b16_8 t50;
    GM_ST(void *, (uint8_t *)&t50, (void *)(gm_sna4vk4o059d0));
    GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(9));
    void * t51 = gm_l2;
    gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t51) + 80));
    gm_t9805qtonbsag t53 = gm_f_const_hook_2qtf05o((void *)NULL, cx, NULL, t45, t46, t47, t49, t50, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t53;
    {
        {
            uint8_t t54 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
            if (t54) {
                goto gm_lb7;
            }
            gm_l9 = ((uint8_t)0);
            goto gm_lb6;
        }
gm_lb7:;
        {
            gm_l9 = ((uint8_t)1);
            goto gm_lb6;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 337, 5);
    }
gm_lb6:;
    uint8_t t55 = gm_l9;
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
inline __attribute__((aligned(4))) uint8_t gm_f_default_const_k60bpu4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_default_const_k60bpu4 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* d */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    uint32_t gm_l4; /* id */
    GM_STACK_CHECK(&F, 313u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9805qtonbsag gm_l6;
    uint8_t gm_l7;
    void * gm_l8;
    uint8_t gm_l9;
    gm_t9805qtonbsag gm_l10;
    {
        {
            void * t10 = gm_l0;
            void * t11 = gm_l2;
            gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t11) + 80));
            gm_t88rcucg1b7uk t13 = gm_l3;
            gm_t9805qtonbsag t14 = gm_f_const_id_2mlh0og(t10, GM_CONV(gm_cseahvg8v7p0vs, t12), GM_CONV(gm_csguankko4lmhd, t13));
            gm_l6 = t14;
            uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
            if (!t15) {
                goto gm_lb2;
            }
            uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
            gm_l4 = t16;
            void * t17 = gm_l0;
            void * t18 = GM_LD(void *, (((uint8_t *)t17) + 2280));
            uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 2280) + 8));
            uint32_t t20 = gm_l4;
            if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srcstmd1b5da98l, 329, 14);
            memmove(((uint8_t *)&F.l5), (((uint8_t *)t18) + (uintptr_t)t20 * 88), 88);
            gm_t9qkh0rsooc8d t21 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l5) + 72));
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&t21) + 0));
            uint8_t t23 = (uint8_t)((t22 == ((uint8_t)0ULL)));
            gm_t9qkh0rsooc8d t24;
            GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)0ULL));
            if (t23) {
                void * t25 = gm_l0;
                void * t26 = gm_l2;
                gm_tl874t2atnlh3 t27 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t26) + 80));
                gm_t88rcucg1b7uk t28 = gm_l3;
                void * t29 = gm_f_const_value_fr4coi4_sso7d0d((void *)NULL, cx, NULL, t25, t27, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t29;
                {
                    {
                        uint8_t t30 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                        if (t30) {
                            goto gm_lb4;
                        }
                        gm_l7 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l7 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 330, 43);
                }
gm_lb3:;
                uint8_t t31 = gm_l7;
                F.ret = t31;
                goto gm_fret;
            }
            gm_t9qkh0rsooc8d t32 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l5) + 72));
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&t32) + 0));
            uint8_t t34 = (uint8_t)((t33 == ((uint8_t)1ULL)));
            gm_t9qkh0rsooc8d t35;
            GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)1ULL));
            if (t34) {
                void * t36 = gm_l0;
                void * t37 = gm_l2;
                gm_tl874t2atnlh3 t38 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t37) + 80));
                gm_b16_8 t39;
                GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sp5mk8jqu8dn0));
                GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(69));
                gm_b0_1 t40 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t36, t38, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            gm_t9qkh0rsooc8d t41 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l5) + 72));
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&t41) + 0));
            uint8_t t43 = (uint8_t)((t42 == ((uint8_t)2ULL)));
            gm_t9qkh0rsooc8d t44;
            GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)2ULL));
            F.ret = t43;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t45 = gm_l0;
    uint64_t t46 = gm_l1;
    void * t47 = gm_l2;
    gm_t88rcucg1b7uk t48 = gm_l3;
    gm_tkn42u7na3t81 t49;
    GM_ST(uint8_t, (uint8_t *)&t49 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t49 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t49), t48);
    ((uint8_t *)&t49)[4] = 1;
    gm_b16_8 t50;
    GM_ST(void *, (uint8_t *)&t50, (void *)(gm_sna4vk4o059d0));
    GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(9));
    void * t51 = gm_l2;
    gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t51) + 80));
    gm_t9805qtonbsag t53 = gm_f_const_hook_2qtf05o_sso7d0d((void *)NULL, cx, NULL, t45, t46, t47, t49, t50, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t53;
    {
        {
            uint8_t t54 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
            if (t54) {
                goto gm_lb7;
            }
            gm_l9 = ((uint8_t)0);
            goto gm_lb6;
        }
gm_lb7:;
        {
            gm_l9 = ((uint8_t)1);
            goto gm_lb6;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 337, 5);
    }
gm_lb6:;
    uint8_t t55 = gm_l9;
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
extern __attribute__((aligned(4))) uint8_t gm_f_depends_on_params_khui57h(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_escapes_0j96sk5(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_escapes_0j96sk5 F;
    gm_tkaapcii86udk gm_l1; /* pl */
    gm_to6glrduves6o gm_l2; /* sl */
    void * gm_l3; /* a */
    uint8_t gm_l4; /* found */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    void * gm_l8; /* p */
    void * gm_l9; /* p */
    void * gm_l10; /* p */
    void * gm_l11; /* payload */
    void * gm_l12; /* p */
    GM_STACK_CHECK(&F, 319u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    uint8_t gm_l13;
    uint8_t gm_l14;
    {
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)4ULL));
            if (!t21) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l1), (((uint8_t *)&F.l0) + 16), 24);
            void * t22 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t22) + 48));
            uint8_t t24 = (uint8_t)!t23;
            gm_l13 = t24;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)5ULL));
            if (!t26) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&gm_l2), (((uint8_t *)&F.l0) + 16), 32);
            void * t27 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t27) + 48));
            uint8_t t29 = (uint8_t)!t28;
            gm_l13 = t29;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)3ULL));
            if (!t31) {
                goto gm_lb4;
            }
            void * t32 = GM_LD(void *, (((uint8_t *)&F.l0) + 16));
            gm_l3 = t32;
            gm_l4 = ((uint8_t)0);
            void * t33 = gm_l3;
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)t33));
            gm_l5 = t34;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t35 = gm_l6;
                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t37 = (t35 < t36);
                    if (!t37) {
                        goto gm_lb5;
                    }
                    {
                        void * t38 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t40 = gm_l6;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l7), (((uint8_t *)t38) + (uintptr_t)t40 * 48), 48);
                                }
                                {
                                    uint8_t t41 = gm_f_escapes_0j96sk5(&(*(gm_t6evimt84lndq *)((uint8_t *)&F.l7)));
                                    if (t41) {
                                        gm_l4 = ((uint8_t)1);
                                        goto gm_lb5;
                                    }
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 258, 9);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t42 = gm_l6;
                    uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t43;
                }
            }
gm_lb5:;
            uint8_t t44 = gm_l4;
            gm_l13 = t44;
            goto gm_lb1;
        }
gm_lb4:;
        {
            {
                {
                    uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
                    uint8_t t46 = (uint8_t)(t45 == ((uint8_t)7ULL));
                    if (!t46) {
                        goto gm_lb12;
                    }
                    void * t47 = GM_LD(void *, (((uint8_t *)&F.l0) + 16));
                    gm_l8 = t47;
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
                    uint8_t t49 = (uint8_t)(t48 == ((uint8_t)8ULL));
                    if (!t49) {
                        goto gm_lb13;
                    }
                    void * t50 = GM_LD(void *, (((uint8_t *)&F.l0) + 16));
                    gm_l8 = t50;
                    goto gm_lb11;
                }
gm_lb13:;
                {
                    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)9ULL));
                    if (!t52) {
                        goto gm_lb14;
                    }
                    void * t53 = GM_LD(void *, (((uint8_t *)&F.l0) + 16));
                    gm_l8 = t53;
                    goto gm_lb11;
                }
gm_lb14:;
                goto gm_lb10;
            }
gm_lb11:;
            void * t54 = gm_l8;
            uint8_t t55 = gm_f_escapes_0j96sk5(&(*(gm_t6evimt84lndq *)((uint8_t *)t54)));
            gm_l13 = t55;
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)10ULL));
            if (!t57) {
                goto gm_lb15;
            }
            void * t58 = GM_LD(void *, ((((uint8_t *)&F.l0) + 16) + 8));
            gm_l11 = t58;
            {
                {
                    uint8_t t59 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l11)) != 0);
                    if (!t59) {
                        goto gm_lb17;
                    }
                    void * t60 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    gm_l12 = t60;
                    void * t61 = gm_l12;
                    uint8_t t62 = gm_f_escapes_0j96sk5(&(*(gm_t6evimt84lndq *)((uint8_t *)t61)));
                    gm_l14 = t62;
                    goto gm_lb16;
                }
gm_lb17:;
                gm_l14 = ((uint8_t)0);
            }
gm_lb16:;
            uint8_t t63 = gm_l14;
            gm_l13 = t63;
            goto gm_lb1;
        }
gm_lb15:;
        {
            gm_l13 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb18:;
        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 253, 36);
    }
gm_lb1:;
    uint8_t t64 = gm_l13;
    F.ret = t64;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_escapes_0j96sk5_c(gm_t6evimt84lndq a0) { return gm_f_escapes_0j96sk5(&a0); }
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_eval_computed_bk58m2t(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_eval_computed_bk58m2t F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* id */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_b16_8 gm_l3; /* args */
    gm_t88rcucg1b7uk gm_l4; /* known */
    gm_tkaapcii86udk gm_l5; /* rec */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint32_t gm_l10; /* p */
    void * gm_l13; /* v */
    gm_t88rcucg1b7uk gm_l14; /* result */
    gm_t428ue2u3hf5g gm_l16; /* key */
    void * gm_l17; /* t */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* i */
    uint32_t gm_l22; /* p */
    gm_tl874t2atnlh3 gm_l23; /* span */
    gm_b16_8 gm_l24; /* what */
    GM_STACK_CHECK(&F, 2142u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tkn42u7na3t81 gm_l26;
    gm_tn68el8d14vku gm_l27;
    gm_tr7bagvonfqmg gm_l28;
    gm_trgmlgt2gmmjs gm_l29;
    gm_tn68el8d14vku gm_l30;
    {
        {
            void * t23 = gm_l0;
            void * t24 = (void *)(((uint8_t *)t23) + 2744);
            uint32_t t25 = gm_l1;
            gm_b16_8 t26 = gm_l3;
            gm_tiilmfd16v3fc t27;
            GM_ST(uint32_t, (uint8_t *)&t27 + 4, 0);
            GM_ST(uint32_t, ((uint8_t *)&t27 + 0), t25);
            GM_ST(gm_b16_8, ((uint8_t *)&t27 + 8), t26);
            gm_tkn42u7na3t81 t28 = gm_f_get_2r4ruu5(t24, &t27);
            gm_l26 = t28;
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l26))[4] != 0);
            if (!t29) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l26));
            gm_l4 = t30;
            gm_t88rcucg1b7uk t31 = gm_l4;
            F.ret = t31;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t32 = gm_l0;
        void * t33 = GM_LD(void *, (((uint8_t *)t32) + 2640));
        uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t32) + 2640) + 8));
        uint32_t t35 = gm_l1;
        if ((uintptr_t)t35 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t35, t34, gm_srcstmd1b5da98l, 69, 12);
        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t33) + (uintptr_t)t35 * 24), 24);
    }
    {
        gm_trqfvmjtt4sij t36;
        gm_f_list_oalq03d((void *)&t36, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t36;
    }
    gm_b16_8 t37 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
    gm_l7 = t37;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t38 = gm_l8;
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb3;
            }
            {
                uint64_t t41 = gm_l8;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t44 = gm_l8;
                uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)t42) + (uintptr_t)t44 * 4));
                gm_tn68el8d14vku t46;
                GM_ST(uint32_t, (uint8_t *)&t46 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t46 + 0), t41);
                GM_ST(uint32_t, ((uint8_t *)&t46 + 8), t45);
                gm_l27 = t46;
                {
                    {
                        uint64_t t47 = GM_LD(uint64_t, ((uint8_t *)&gm_l27));
                        gm_l9 = t47;
                        uint32_t t48 = GM_LD(uint32_t, (((uint8_t *)&gm_l27) + 8));
                        gm_l10 = t48;
                        uint64_t t49 = gm_l9;
                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint8_t t51 = (t49 < t50);
                        if (t51) {
                            void * t52 = (void *)((uint8_t *)&F.l6);
                            uint32_t t53 = gm_l10;
                            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t56 = gm_l9;
                            gm_t88rcucg1b7uk t57 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t54) + (uintptr_t)t56 * 4));
                            gm_tplpbqf3duvn3 t58;
                            GM_ST(uint32_t, ((uint8_t *)&t58 + 0), t53);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t58 + 4), t57);
                            gm_b0_1 t59 = gm_f_push_h69n5fi((void *)NULL, cx, NULL, t52, t58);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 71, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t60 = gm_l8;
            uint64_t t61 = (uint64_t)((uint64_t)t60 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t61;
        }
    }
gm_lb3:;
    {
        gm_trqfvmjtt4sij t62;
        gm_f_list_p9s2t99((void *)&t62, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t62;
    }
    {
        gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
        void * t65 = GM_LD(void *, ((uint8_t *)&gm_l5));
        gm_tl874t2atnlh3 t66 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t65) + 72));
        void * t67 = (void *)((uint8_t *)&F.l11);
        gm_tblkd491pk4cr t68;
        gm_f_mono_cx_msi2ev2((void *)&t68, (void *)NULL, cx, NULL, t64, t66, t67, ((void *)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t68;
    }
    void * t69 = GM_LD(void *, ((uint8_t *)&gm_l5));
    void * t70 = gm_f_clone_expr_af0u1qc((void *)NULL, cx, NULL, t69);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t70;
    void * t71 = gm_l0;
    void * t72 = (void *)((uint8_t *)&F.l12);
    void * t73 = gm_l13;
    gm_b0_1 t74 = gm_f_mono_expr_p8qb7fe((void *)NULL, cx, NULL, t71, t72, t73);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t75 = gm_l0;
    void * t76 = (void *)(((uint8_t *)t75) + 8);
    gm_t88rcucg1b7uk t77 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t76);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t77;
    {
        {
            void * t78 = gm_l0;
            void * t79 = (void *)(((uint8_t *)t78) + 8);
            void * t80 = gm_l13;
            gm_t88rcucg1b7uk t81 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t80));
            uint8_t t82 = gm_f_mentions_error_37knu7r(t79, GM_CONV(gm_csguankko4lmhd, t81));
            uint8_t t83 = (uint8_t)!t82;
            if (!t83) {
                goto gm_lb9;
            }
            void * t84 = gm_l0;
            void * t85 = gm_l13;
            uint8_t t86 = gm_f_prepare_0r9bic7((void *)NULL, cx, NULL, t84, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t86) {
                goto gm_lb9;
            }
            void * t87 = gm_l0;
            void * t88 = gm_l13;
            void * t89 = gm_l0;
            uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)t89) + 3096));
            gm_f_run_rq2eqmk((void *)&gm_l28, (void *)NULL, cx, NULL, t87, t88, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t92 = (uint8_t)(t91 == ((uint8_t)0ULL));
                    if (!t92) {
                        goto gm_lb11;
                    }
                    {
                        memmove(((uint8_t *)&F.l15), (((uint8_t *)&gm_l28) + 16), 48);
                    }
                    {
                        uint8_t t93 = gm_f_escapes_0j96sk5(&(*(gm_t6evimt84lndq *)((uint8_t *)&F.l15)));
                        if (t93) {
                            void * t94 = gm_l0;
                            void * t95 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            gm_tl874t2atnlh3 t96 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t95) + 72));
                            gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)gm_csd3p6j3fi7));
                            gm_tnpifv20irnph t98;
                            GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t97);
                            gm_b16_8 t99 = gm_f_format_uthdi26((void *)NULL, cx, NULL, t98);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
                            gm_b0_1 t101 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t94, t96, t100);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            {
                                {
                                    {
                                        void * t102 = gm_l0;
                                        gm_t88rcucg1b7uk t103 = gm_l2;
                                        void * t104 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        gm_tl874t2atnlh3 t105 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t104) + 72));
                                        gm_t6evimt84lndq t106 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l15));
                                        gm_f_value_key_vki574i((void *)&gm_l29, (void *)NULL, cx, NULL, t102, &t106, t103, t105);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t107 = (uint8_t)((((uint8_t *)&gm_l29))[32] != 0);
                                    if (!t107) {
                                        goto gm_lb13;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l16), ((uint8_t *)&gm_l29), 32);
                                    }
                                    {
                                        void * t108 = gm_l0;
                                        void * t109 = (void *)(((uint8_t *)t108) + 8);
                                        gm_t428ue2u3hf5g t110 = GM_LD(gm_t428ue2u3hf5g, ((uint8_t *)&gm_l16));
                                        gm_tlehlk3mrhb8h t111;
                                        GM_ST(uint8_t, (uint8_t *)&t111 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t111 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t111 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t111 + 40, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t111 + 48, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)21ULL));
                                        GM_ST(gm_t428ue2u3hf5g, ((uint8_t *)&t111 + 8), t110);
                                        gm_t88rcucg1b7uk t112 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t109, &t111);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l14 = t112;
                                    }
                                    goto gm_lb12;
                                }
gm_lb13:;
                            }
gm_lb12:;
                        }
                    }
                    goto gm_lb10;
                }
gm_lb11:;
                {
                    uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t114 = (uint8_t)(t113 == ((uint8_t)1ULL));
                    if (!t114) {
                        goto gm_lb14;
                    }
                    void * t115 = GM_LD(void *, (((uint8_t *)&gm_l28) + 16));
                    gm_l17 = t115;
                    {
                        gm_trqfvmjtt4sij t116;
                        gm_f_list_epvducg((void *)&t116, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l18 = t116;
                    }
                    gm_b16_8 t117 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                    gm_l19 = t117;
                    gm_l20 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t118 = gm_l20;
                            uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                            uint8_t t120 = (t118 < t119);
                            if (!t120) {
                                goto gm_lb15;
                            }
                            {
                                uint64_t t121 = gm_l20;
                                void * t122 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                uint64_t t124 = gm_l20;
                                uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)t122) + (uintptr_t)t124 * 4));
                                gm_tn68el8d14vku t126;
                                GM_ST(uint32_t, (uint8_t *)&t126 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t126 + 0), t121);
                                GM_ST(uint32_t, ((uint8_t *)&t126 + 8), t125);
                                gm_l30 = t126;
                                {
                                    {
                                        uint64_t t127 = GM_LD(uint64_t, ((uint8_t *)&gm_l30));
                                        gm_l21 = t127;
                                        uint32_t t128 = GM_LD(uint32_t, (((uint8_t *)&gm_l30) + 8));
                                        gm_l22 = t128;
                                        uint64_t t129 = gm_l21;
                                        uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        uint8_t t131 = (t129 < t130);
                                        if (t131) {
                                            void * t132 = (void *)((uint8_t *)&F.l18);
                                            void * t133 = gm_l0;
                                            void * t134 = (void *)(((uint8_t *)t133) + 8);
                                            uint32_t t135 = gm_l22;
                                            gm_b16_8 t136 = gm_f_param_name_rbnop5l(t134, t135);
                                            void * t137 = gm_l0;
                                            void * t138 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                            uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                            uint64_t t140 = gm_l21;
                                            gm_t88rcucg1b7uk t141 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t138) + (uintptr_t)t140 * 4));
                                            gm_b16_8 t142 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t137, t141);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_t6j6smj7qoctu t143;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t143 + 0), t136);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t143 + 16), t142);
                                            gm_b16_8 t144 = gm_f_format_vom8db6((void *)NULL, cx, NULL, &t143);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t145 = GM_LD(gm_b16_8, ((uint8_t *)&t144));
                                            gm_b0_1 t146 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t132, t145);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb18;
                                    }
gm_lb19:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 90, 17);
                                }
gm_lb18:;
                            }
gm_lb17:;
                            uint64_t t147 = gm_l20;
                            uint64_t t148 = (uint64_t)((uint64_t)t147 + (uint64_t)((uint64_t)1ULL));
                            gm_l20 = t148;
                        }
                    }
gm_lb15:;
                    {
                        void * t149 = gm_l0;
                        void * t150 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        gm_tl874t2atnlh3 t151 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t150) + 72));
                        void * t152 = gm_l0;
                        void * t153 = (void *)(((uint8_t *)t152) + 8);
                        uint32_t t154 = gm_l1;
                        gm_b16_8 t155 = gm_f_computed_text_cgahd4q(t153, t154);
                        gm_b16_8 t156 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                        gm_b16_8 t157 = GM_LD(gm_b16_8, ((uint8_t *)&t156));
                        gm_b16_8 t158;
                        GM_ST(void *, (uint8_t *)&t158, (void *)(gm_sg5gdnrith2i6));
                        GM_ST(uintptr_t, (uint8_t *)&t158 + 8, (uintptr_t)(2));
                        gm_b16_8 t159 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t157, t158);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t160 = gm_l17;
                        gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)t160));
                        gm_tfeab279c16rr t162;
                        GM_ST(gm_b16_8, ((uint8_t *)&t162 + 0), t155);
                        GM_ST(gm_b16_8, ((uint8_t *)&t162 + 16), t159);
                        GM_ST(gm_b16_8, ((uint8_t *)&t162 + 32), t161);
                        gm_b16_8 t163 = gm_f_format_smsifvs((void *)NULL, cx, NULL, &t162);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t164 = GM_LD(gm_b16_8, ((uint8_t *)&t163));
                        gm_b0_1 t165 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t149, t151, t164);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb10;
                }
gm_lb14:;
                {
                    uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t167 = (uint8_t)(t166 == ((uint8_t)2ULL));
                    if (!t167) {
                        goto gm_lb20;
                    }
                    gm_tl874t2atnlh3 t168 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l28) + 16));
                    gm_l23 = t168;
                    gm_b16_8 t169 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l28) + 16) + 16));
                    gm_l24 = t169;
                    void * t170 = gm_l0;
                    gm_tl874t2atnlh3 t171 = gm_l23;
                    gm_b16_8 t172 = gm_l24;
                    gm_b0_1 t173 = gm_f_unsupported_t7lgvp9((void *)NULL, cx, NULL, t170, t171, t172);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb10;
                }
gm_lb20:;
                {
                    uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t175 = (uint8_t)(t174 == ((uint8_t)3ULL));
                    if (!t175) {
                        goto gm_lb21;
                    }
                    goto gm_lb10;
                }
gm_lb21:;
                gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 80, 9);
            }
gm_lb10:;
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    {
        gm_trqfvmjtt4sij t176;
        gm_f_list_nof7vfj((void *)&t176, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l25 = t176;
    }
    void * t177 = (void *)((uint8_t *)&F.l25);
    gm_b16_8 t178 = gm_l3;
    gm_b0_1 t179 = gm_f_extend_lfqasgq((void *)NULL, cx, NULL, t177, t178);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t180 = gm_l0;
        void * t181 = (void *)(((uint8_t *)t180) + 2744);
        uint32_t t182 = gm_l1;
        gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
        gm_b16_8 t184 = GM_LD(gm_b16_8, ((uint8_t *)&t183));
        gm_tiilmfd16v3fc t185;
        GM_ST(uint32_t, (uint8_t *)&t185 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t185 + 0), t182);
        GM_ST(gm_b16_8, ((uint8_t *)&t185 + 8), t184);
        gm_t88rcucg1b7uk t186 = gm_l14;
        gm_b0_1 t187 = gm_f_put_84l3tjc((void *)NULL, cx, NULL, t181, &t185, t186);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t88rcucg1b7uk t188 = gm_l14;
    F.ret = t188;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_eval_typed_m82ie8p(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_eval_typed_m82ie8p F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    void * gm_l4; /* ex */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l5;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    void * t4 = gm_l2;
    gm_t88rcucg1b7uk t5 = gm_l3;
    gm_tkn42u7na3t81 t6;
    GM_ST(uint8_t, (uint8_t *)&t6 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t6 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t6), t5);
    ((uint8_t *)&t6)[4] = 1;
    void * t7 = gm_f_check_const_expr_2ot4q9v((void *)NULL, cx, NULL, t2, t3, t4, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t7;
    uint8_t t8 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
    if (t8) {
        void * t9 = GM_LD(void *, ((uint8_t *)&gm_l5));
        gm_l4 = t9;
    } else {
        memset(&(*(gm_tjoi8o798ne9k *)gm_out), 0, sizeof (*(gm_tjoi8o798ne9k *)gm_out));
        goto gm_fdone;
    }
    void * t10 = gm_l0;
    void * t11 = gm_l4;
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 3096));
    gm_f_evaluate_ukvgal2((void *)&(*(gm_tjoi8o798ne9k *)gm_out), (void *)NULL, cx, NULL, t10, t11, t13);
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
inline __attribute__((aligned(4))) void gm_f_eval_typed_m82ie8p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_eval_typed_m82ie8p F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    void * gm_l4; /* ex */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l5;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    void * t4 = gm_l2;
    gm_t88rcucg1b7uk t5 = gm_l3;
    gm_tkn42u7na3t81 t6;
    GM_ST(uint8_t, (uint8_t *)&t6 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t6 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t6), t5);
    ((uint8_t *)&t6)[4] = 1;
    void * t7 = gm_f_check_const_expr_2ot4q9v_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t7;
    uint8_t t8 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
    if (t8) {
        void * t9 = GM_LD(void *, ((uint8_t *)&gm_l5));
        gm_l4 = t9;
    } else {
        memset(&(*(gm_tjoi8o798ne9k *)gm_out), 0, sizeof (*(gm_tjoi8o798ne9k *)gm_out));
        goto gm_fdone;
    }
    void * t10 = gm_l0;
    void * t11 = gm_l4;
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 3096));
    gm_f_evaluate_ukvgal2_sso7d0d((void *)&(*(gm_tjoi8o798ne9k *)gm_out), (void *)NULL, cx, NULL, t10, t11, t13);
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
inline __attribute__((aligned(4))) void gm_f_evaluate_ukvgal2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2) {
    struct gm_fr_evaluate_ukvgal2 F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    uint64_t gm_l2; /* budget */
    void * gm_l4; /* t */
    gm_tl874t2atnlh3 gm_l5; /* span */
    gm_b16_8 gm_l6; /* what */
    GM_STACK_CHECK(&F, 443u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l7;
    gm_tr7bagvonfqmg gm_l8;
    void * t7 = gm_l0;
    void * t8 = (void *)(((uint8_t *)t7) + 8);
    void * t9 = gm_l1;
    gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t9));
    uint8_t t11 = gm_f_mentions_error_37knu7r(t8, GM_CONV(gm_csguankko4lmhd, t10));
    if (t11) {
        gm_l7 = ((uint8_t)1);
    } else {
        void * t12 = gm_l0;
        void * t13 = gm_l1;
        uint8_t t14 = gm_f_prepare_0r9bic7((void *)NULL, cx, NULL, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t15 = (uint8_t)!t14;
        gm_l7 = t15;
    }
    uint8_t t16 = gm_l7;
    if (t16) {
        memset(&(*(gm_tjoi8o798ne9k *)gm_out), 0, sizeof (*(gm_tjoi8o798ne9k *)gm_out));
        goto gm_fdone;
    }
    {
        void * t17 = gm_l0;
        void * t18 = gm_l1;
        uint64_t t19 = gm_l2;
        gm_f_run_rq2eqmk((void *)&gm_l8, (void *)NULL, cx, NULL, t17, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
            if (!t21) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l8) + 16), 48);
            }
            {
                uint8_t t22 = gm_f_escapes_0j96sk5(&(*(gm_t6evimt84lndq *)((uint8_t *)&F.l3)));
                uint8_t t23 = (uint8_t)!t22;
                if (t23) {
                    gm_t6evimt84lndq t24 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l3));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 49, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 50, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 52, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 56, 0);
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out)), t24);
                    ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out))[48] = 1;
                    goto gm_fdone;
                }
            }
            void * t25 = gm_l0;
            void * t26 = gm_l1;
            gm_tl874t2atnlh3 t27 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t26) + 72));
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)gm_csd3p6j3fi7));
            gm_tnpifv20irnph t29;
            GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t28);
            gm_b16_8 t30 = gm_f_format_uthdi26((void *)NULL, cx, NULL, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
            gm_b0_1 t32 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t25, t27, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)1ULL));
            if (!t34) {
                goto gm_lb3;
            }
            void * t35 = GM_LD(void *, (((uint8_t *)&gm_l8) + 16));
            gm_l4 = t35;
            void * t36 = gm_l0;
            void * t37 = gm_l1;
            void * t38 = gm_l4;
            gm_b0_1 t39 = gm_f_report_trap_1kollts((void *)NULL, cx, NULL, t36, t37, t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)2ULL));
            if (!t41) {
                goto gm_lb4;
            }
            gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 16));
            gm_l5 = t42;
            gm_b16_8 t43 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l8) + 16) + 16));
            gm_l6 = t43;
            void * t44 = gm_l0;
            gm_tl874t2atnlh3 t45 = gm_l5;
            gm_b16_8 t46 = gm_l6;
            gm_b0_1 t47 = gm_f_unsupported_t7lgvp9((void *)NULL, cx, NULL, t44, t45, t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)3ULL));
            if (!t49) {
                goto gm_lb5;
            }
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 276, 5);
    }
gm_lb1:;
    {
        memset(&(*(gm_tjoi8o798ne9k *)gm_out), 0, sizeof (*(gm_tjoi8o798ne9k *)gm_out));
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
inline __attribute__((aligned(4))) void gm_f_evaluate_ukvgal2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2) {
    struct gm_fr_evaluate_ukvgal2 F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    uint64_t gm_l2; /* budget */
    void * gm_l4; /* t */
    gm_tl874t2atnlh3 gm_l5; /* span */
    gm_b16_8 gm_l6; /* what */
    GM_STACK_CHECK(&F, 443u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l7;
    gm_tr7bagvonfqmg gm_l8;
    void * t7 = gm_l0;
    void * t8 = (void *)(((uint8_t *)t7) + 8);
    void * t9 = gm_l1;
    gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t9));
    uint8_t t11 = gm_f_mentions_error_37knu7r(t8, GM_CONV(gm_csguankko4lmhd, t10));
    if (t11) {
        gm_l7 = ((uint8_t)1);
    } else {
        void * t12 = gm_l0;
        void * t13 = gm_l1;
        uint8_t t14 = gm_f_prepare_0r9bic7_sso7d0d((void *)NULL, cx, NULL, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t15 = (uint8_t)!t14;
        gm_l7 = t15;
    }
    uint8_t t16 = gm_l7;
    if (t16) {
        memset(&(*(gm_tjoi8o798ne9k *)gm_out), 0, sizeof (*(gm_tjoi8o798ne9k *)gm_out));
        goto gm_fdone;
    }
    {
        void * t17 = gm_l0;
        void * t18 = gm_l1;
        uint64_t t19 = gm_l2;
        gm_f_run_rq2eqmk_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t17, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
            if (!t21) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l8) + 16), 48);
            }
            {
                uint8_t t22 = gm_f_escapes_0j96sk5(&(*(gm_t6evimt84lndq *)((uint8_t *)&F.l3)));
                uint8_t t23 = (uint8_t)!t22;
                if (t23) {
                    gm_t6evimt84lndq t24 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l3));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 49, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 50, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 52, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 56, 0);
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out)), t24);
                    ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out))[48] = 1;
                    goto gm_fdone;
                }
            }
            void * t25 = gm_l0;
            void * t26 = gm_l1;
            gm_tl874t2atnlh3 t27 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t26) + 72));
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)gm_csd3p6j3fi7));
            gm_tnpifv20irnph t29;
            GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t28);
            gm_b16_8 t30 = gm_f_format_uthdi26_sso7d0d((void *)NULL, cx, NULL, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
            gm_b0_1 t32 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t25, t27, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)1ULL));
            if (!t34) {
                goto gm_lb3;
            }
            void * t35 = GM_LD(void *, (((uint8_t *)&gm_l8) + 16));
            gm_l4 = t35;
            void * t36 = gm_l0;
            void * t37 = gm_l1;
            void * t38 = gm_l4;
            gm_b0_1 t39 = gm_f_report_trap_1kollts_sso7d0d((void *)NULL, cx, NULL, t36, t37, t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)2ULL));
            if (!t41) {
                goto gm_lb4;
            }
            gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 16));
            gm_l5 = t42;
            gm_b16_8 t43 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l8) + 16) + 16));
            gm_l6 = t43;
            void * t44 = gm_l0;
            gm_tl874t2atnlh3 t45 = gm_l5;
            gm_b16_8 t46 = gm_l6;
            gm_b0_1 t47 = gm_f_unsupported_t7lgvp9_sso7d0d((void *)NULL, cx, NULL, t44, t45, t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)3ULL));
            if (!t49) {
                goto gm_lb5;
            }
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 276, 5);
    }
gm_lb1:;
    {
        memset(&(*(gm_tjoi8o798ne9k *)gm_out), 0, sizeof (*(gm_tjoi8o798ne9k *)gm_out));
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
inline __attribute__((aligned(4))) uint8_t gm_f_finish_const_tk4l20a(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_finish_const_tk4l20a F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* id */
    void * gm_l3; /* ex */
    gm_t9qkh0rsooc8d gm_l4; /* state */
    GM_STACK_CHECK(&F, 361u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tjoi8o798ne9k gm_l6;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 2280));
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t4) + 2280) + 8));
    uint32_t t7 = gm_l1;
    if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srcstmd1b5da98l, 240, 10);
    memmove(((uint8_t *)&F.l2), (((uint8_t *)t5) + (uintptr_t)t7 * 88), 88);
    uint8_t t8 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 64)) != 0);
    if (t8) {
        void * t9 = GM_LD(void *, (((uint8_t *)&F.l2) + 64));
        gm_l3 = t9;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t10 = gm_l0;
    void * t11 = GM_LD(void *, (((uint8_t *)t10) + 2280));
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 2280) + 8));
    uint32_t t13 = gm_l1;
    if ((uintptr_t)t13 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t13, t12, gm_srcstmd1b5da98l, 242, 5);
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)1ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t11) + (uintptr_t)t13 * 88) + 72), t14);
    gm_t9qkh0rsooc8d t15;
    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)3ULL));
    gm_l4 = t15;
    {
        {
            {
                void * t16 = gm_l0;
                void * t17 = gm_l3;
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 56));
                gm_f_evaluate_ukvgal2((void *)&gm_l6, (void *)NULL, cx, NULL, t16, t17, t18);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l6))[48] != 0);
            if (!t19) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l5), ((uint8_t *)&gm_l6), 48);
            }
            {
                void * t20 = gm_l0;
                void * t21 = GM_LD(void *, (((uint8_t *)t20) + 2280));
                uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 2280) + 8));
                uint32_t t23 = gm_l1;
                if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcstmd1b5da98l, 245, 9);
                gm_t6evimt84lndq t24 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l5));
                gm_tjoi8o798ne9k t25;
                GM_ST(uint8_t, (uint8_t *)&t25 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&t25 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&t25 + 52, 0);
                GM_ST(uint64_t, (uint8_t *)&t25 + 56, 0);
                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&t25 + 0), t24);
                GM_ST(uint8_t, ((uint8_t *)&t25 + 48), ((uint8_t)1));
                void * t26 = gm_f_new_15vqrvd((void *)NULL, cx, NULL, &t25, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kt5h0kaajkp)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(void *, ((((uint8_t *)t21) + (uintptr_t)t23 * 88) + 80), t26);
            }
            gm_t9qkh0rsooc8d t27;
            GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)2ULL));
            gm_l4 = t27;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t28 = gm_l0;
    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 2280));
    uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 2280) + 8));
    uint32_t t31 = gm_l1;
    if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_srcstmd1b5da98l, 248, 5);
    gm_t9qkh0rsooc8d t32 = gm_l4;
    GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t29) + (uintptr_t)t31 * 88) + 72), t32);
    gm_t9qkh0rsooc8d t33 = gm_l4;
    uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&t33) + 0));
    uint8_t t35 = (uint8_t)((t34 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t36;
    GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)2ULL));
    F.ret = t35;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_finish_const_tk4l20a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_finish_const_tk4l20a F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* id */
    void * gm_l3; /* ex */
    gm_t9qkh0rsooc8d gm_l4; /* state */
    GM_STACK_CHECK(&F, 361u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tjoi8o798ne9k gm_l6;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 2280));
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t4) + 2280) + 8));
    uint32_t t7 = gm_l1;
    if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srcstmd1b5da98l, 240, 10);
    memmove(((uint8_t *)&F.l2), (((uint8_t *)t5) + (uintptr_t)t7 * 88), 88);
    uint8_t t8 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 64)) != 0);
    if (t8) {
        void * t9 = GM_LD(void *, (((uint8_t *)&F.l2) + 64));
        gm_l3 = t9;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t10 = gm_l0;
    void * t11 = GM_LD(void *, (((uint8_t *)t10) + 2280));
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 2280) + 8));
    uint32_t t13 = gm_l1;
    if ((uintptr_t)t13 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t13, t12, gm_srcstmd1b5da98l, 242, 5);
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)1ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t11) + (uintptr_t)t13 * 88) + 72), t14);
    gm_t9qkh0rsooc8d t15;
    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)3ULL));
    gm_l4 = t15;
    {
        {
            {
                void * t16 = gm_l0;
                void * t17 = gm_l3;
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 56));
                gm_f_evaluate_ukvgal2_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t16, t17, t18);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l6))[48] != 0);
            if (!t19) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l5), ((uint8_t *)&gm_l6), 48);
            }
            {
                void * t20 = gm_l0;
                void * t21 = GM_LD(void *, (((uint8_t *)t20) + 2280));
                uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 2280) + 8));
                uint32_t t23 = gm_l1;
                if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcstmd1b5da98l, 245, 9);
                gm_t6evimt84lndq t24 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l5));
                gm_tjoi8o798ne9k t25;
                GM_ST(uint8_t, (uint8_t *)&t25 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&t25 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&t25 + 52, 0);
                GM_ST(uint64_t, (uint8_t *)&t25 + 56, 0);
                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&t25 + 0), t24);
                GM_ST(uint8_t, ((uint8_t *)&t25 + 48), ((uint8_t)1));
                void * t26 = gm_f_new_15vqrvd_sso7d0d((void *)NULL, cx, NULL, &t25, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kt5h0kaajkp)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(void *, ((((uint8_t *)t21) + (uintptr_t)t23 * 88) + 80), t26);
            }
            gm_t9qkh0rsooc8d t27;
            GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)2ULL));
            gm_l4 = t27;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t28 = gm_l0;
    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 2280));
    uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 2280) + 8));
    uint32_t t31 = gm_l1;
    if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_srcstmd1b5da98l, 248, 5);
    gm_t9qkh0rsooc8d t32 = gm_l4;
    GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t29) + (uintptr_t)t31 * 88) + 72), t32);
    gm_t9qkh0rsooc8d t33 = gm_l4;
    uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&t33) + 0));
    uint8_t t35 = (uint8_t)((t34 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t36;
    GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)2ULL));
    F.ret = t35;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_da11bji(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_da11bji F;
    void * gm_l0; /* x */
    gm_t88rcucg1b7uk gm_l1; /* of */
    gm_t88rcucg1b7uk gm_l2; /* of */
    uint32_t gm_l3; /* f */
    uint32_t gm_l4; /* f */
    GM_STACK_CHECK_SHALLOW(&F, 199u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    uint8_t gm_l6;
    void * t16 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_depends_on_params_khui57h *)((&F.h)->up))->l0));
    void * t17 = (void *)(((uint8_t *)t16) + 8);
    void * t18 = gm_l0;
    gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t18));
    uint8_t t20 = gm_f_has_param_u9t0efs(t17, GM_CONV(gm_csguankko4lmhd, t19));
    if (t20) {
        gm_l5 = ((uint8_t)1);
    } else {
        void * t21 = gm_l0;
        {
            {
                uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
                uint8_t t23 = (uint8_t)(t22 == ((uint8_t)8ULL));
                if (!t23) {
                    goto gm_lb2;
                }
                gm_l6 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
                uint8_t t25 = (uint8_t)(t24 == ((uint8_t)12ULL));
                if (!t25) {
                    goto gm_lb3;
                }
                gm_l6 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
                uint8_t t27 = (uint8_t)(t26 == ((uint8_t)13ULL));
                if (!t27) {
                    goto gm_lb4;
                }
                gm_l6 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb4:;
            {
                uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
                uint8_t t29 = (uint8_t)(t28 == ((uint8_t)11ULL));
                if (!t29) {
                    goto gm_lb5;
                }
                gm_l6 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb5:;
            {
                gm_l6 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 559, 37);
        }
gm_lb1:;
        uint8_t t30 = gm_l6;
        gm_l5 = t30;
    }
    uint8_t t31 = gm_l5;
    if (t31) {
        GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_depends_on_params_khui57h *)((&F.h)->up))->l2), ((uint8_t)1));
    }
    {
        {
            void * t32 = gm_l0;
            uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t32) + 8) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)9ULL));
            if (!t34) {
                goto gm_lb8;
            }
            gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t32) + 8) + 8));
            gm_l1 = t35;
            void * t36 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_depends_on_params_khui57h *)((&F.h)->up))->l0));
            void * t37 = (void *)(((uint8_t *)t36) + 8);
            gm_t88rcucg1b7uk t38 = gm_l1;
            uint8_t t39 = gm_f_has_param_u9t0efs(t37, GM_CONV(gm_csguankko4lmhd, t38));
            if (!t39) {
                goto gm_lb8;
            }
            GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_depends_on_params_khui57h *)((&F.h)->up))->l2), ((uint8_t)1));
            goto gm_lb7;
        }
gm_lb8:;
    }
gm_lb7:;
    {
        {
            void * t40 = gm_l0;
            uint8_t t41 = GM_LD(uint8_t, ((((uint8_t *)t40) + 8) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)10ULL));
            if (!t42) {
                goto gm_lb10;
            }
            gm_t88rcucg1b7uk t43 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t40) + 8) + 8));
            gm_l2 = t43;
            void * t44 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_depends_on_params_khui57h *)((&F.h)->up))->l0));
            void * t45 = (void *)(((uint8_t *)t44) + 8);
            gm_t88rcucg1b7uk t46 = gm_l2;
            uint8_t t47 = gm_f_has_param_u9t0efs(t45, GM_CONV(gm_csguankko4lmhd, t46));
            if (!t47) {
                goto gm_lb10;
            }
            GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_depends_on_params_khui57h *)((&F.h)->up))->l2), ((uint8_t)1));
            goto gm_lb9;
        }
gm_lb10:;
    }
gm_lb9:;
    {
        {
            void * t48 = gm_l0;
            uint8_t t49 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
            uint8_t t50 = (uint8_t)(t49 == ((uint8_t)35ULL));
            if (!t50) {
                goto gm_lb12;
            }
            uint8_t t51 = GM_LD(uint8_t, (((((uint8_t *)t48) + 8) + 8) + 0));
            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)0ULL));
            if (!t52) {
                goto gm_lb12;
            }
            uint32_t t53 = GM_LD(uint32_t, (((((uint8_t *)t48) + 8) + 8) + 8));
            gm_l3 = t53;
            void * t54 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_depends_on_params_khui57h *)((&F.h)->up))->l0));
            uint32_t t55 = gm_l3;
            uint8_t t56 = gm_f_open_instance_nj3k7la(t54, t55);
            if (!t56) {
                goto gm_lb12;
            }
            GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_depends_on_params_khui57h *)((&F.h)->up))->l2), ((uint8_t)1));
            goto gm_lb11;
        }
gm_lb12:;
    }
gm_lb11:;
    {
        {
            void * t57 = gm_l0;
            uint8_t t58 = GM_LD(uint8_t, ((((uint8_t *)t57) + 8) + 0));
            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)27ULL));
            if (!t59) {
                goto gm_lb14;
            }
            uint32_t t60 = GM_LD(uint32_t, ((((uint8_t *)t57) + 8) + 8));
            gm_l4 = t60;
            void * t61 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_depends_on_params_khui57h *)((&F.h)->up))->l0));
            uint32_t t62 = gm_l4;
            uint8_t t63 = gm_f_open_instance_nj3k7la(t61, t62);
            if (!t63) {
                goto gm_lb14;
            }
            GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_depends_on_params_khui57h *)((&F.h)->up))->l2), ((uint8_t)1));
            goto gm_lb13;
        }
gm_lb14:;
    }
gm_lb13:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_mt9tuaa(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_mt9tuaa F;
    void * gm_l0; /* n */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    void * t14 = gm_l0;
    {
        {
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)8ULL));
            if (!t16) {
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
        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 136, 12);
    }
gm_lb1:;
    uint8_t t17 = gm_l2;
    if (t17) {
        GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_array_length_f852tll *)((&F.h)->up))->l6), ((uint8_t)1));
    }
    {
        {
            void * t18 = gm_l0;
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)35ULL));
            if (!t20) {
                goto gm_lb5;
            }
            uint8_t t21 = GM_LD(uint8_t, (((((uint8_t *)t18) + 8) + 8) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
            if (!t22) {
                goto gm_lb5;
            }
            uint32_t t23 = GM_LD(uint32_t, (((((uint8_t *)t18) + 8) + 8) + 8));
            gm_l1 = t23;
            void * t24 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_array_length_f852tll *)((&F.h)->up))->l0));
            uint32_t t25 = gm_l1;
            uint8_t t26 = gm_f_open_instance_nj3k7la(t24, t25);
            if (!t26) {
                goto gm_lb5;
            }
            GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_array_length_f852tll *)((&F.h)->up))->l6), ((uint8_t)1));
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    void * t27 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_array_length_f852tll *)((&F.h)->up))->l0));
    void * t28 = (void *)(((uint8_t *)t27) + 8);
    void * t29 = gm_l0;
    gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t29));
    uint8_t t31 = gm_f_has_param_u9t0efs(t28, GM_CONV(gm_csguankko4lmhd, t30));
    if (t31) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t32 = gm_l0;
        {
            {
                uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t32) + 8) + 0));
                uint8_t t34 = (uint8_t)(t33 == ((uint8_t)9ULL));
                if (!t34) {
                    goto gm_lb7;
                }
                gm_l4 = ((uint8_t)1);
                goto gm_lb6;
            }
gm_lb7:;
            {
                uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t32) + 8) + 0));
                uint8_t t36 = (uint8_t)(t35 == ((uint8_t)10ULL));
                if (!t36) {
                    goto gm_lb8;
                }
                gm_l4 = ((uint8_t)1);
                goto gm_lb6;
            }
gm_lb8:;
            {
                uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)t32) + 8) + 0));
                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)11ULL));
                if (!t38) {
                    goto gm_lb9;
                }
                gm_l4 = ((uint8_t)1);
                goto gm_lb6;
            }
gm_lb9:;
            {
                uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)t32) + 8) + 0));
                uint8_t t40 = (uint8_t)(t39 == ((uint8_t)12ULL));
                if (!t40) {
                    goto gm_lb10;
                }
                gm_l4 = ((uint8_t)1);
                goto gm_lb6;
            }
gm_lb10:;
            {
                uint8_t t41 = GM_LD(uint8_t, ((((uint8_t *)t32) + 8) + 0));
                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)13ULL));
                if (!t42) {
                    goto gm_lb11;
                }
                gm_l4 = ((uint8_t)1);
                goto gm_lb6;
            }
gm_lb11:;
            {
                gm_l4 = ((uint8_t)0);
                goto gm_lb6;
            }
gm_lb12:;
            gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 138, 37);
        }
gm_lb6:;
        uint8_t t43 = gm_l4;
        gm_l3 = t43;
    }
    uint8_t t44 = gm_l3;
    if (t44) {
        GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_array_length_f852tll *)((&F.h)->up))->l7), ((uint8_t)1));
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_generic_arg_c40ue9u(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_generic_arg_c40ue9u F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* e */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    uint64_t gm_l4; /* errors */
    void * gm_l5; /* ex */
    uint32_t gm_l6; /* id */
    void * gm_l7; /* cell */
    gm_t428ue2u3hf5g gm_l8; /* key */
    GM_STACK_CHECK(&F, 749u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l9;
    uint8_t gm_l10;
    gm_t9805qtonbsag gm_l11;
    gm_trgmlgt2gmmjs gm_l12;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    uint64_t t5 = gm_f_error_count_omtt6qd(t4);
    gm_l4 = t5;
    void * t6 = gm_l0;
    uint64_t t7 = gm_l1;
    void * t8 = gm_l2;
    gm_t88rcucg1b7uk t9 = gm_l3;
    gm_tkn42u7na3t81 t10;
    GM_ST(uint8_t, (uint8_t *)&t10 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t10), t9);
    ((uint8_t *)&t10)[4] = 1;
    void * t11 = gm_f_check_const_expr_2ot4q9v((void *)NULL, cx, NULL, t6, t7, t8, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t11;
    uint8_t t12 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l9)) != 0);
    if (t12) {
        void * t13 = GM_LD(void *, ((uint8_t *)&gm_l9));
        gm_l5 = t13;
    } else {
        gm_tkn42u7na3t81 t14;
        memset(&t14, 0, sizeof t14);
        F.ret = t14;
        goto gm_fret;
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 8));
    uint64_t t18 = gm_f_error_count_omtt6qd(t17);
    uint64_t t19 = gm_l4;
    uint8_t t20 = (!(t18 == t19));
    if (t20) {
        gm_l10 = ((uint8_t)1);
    } else {
        void * t21 = gm_l0;
        void * t22 = (void *)(((uint8_t *)t21) + 8);
        void * t23 = gm_l5;
        gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t23));
        uint8_t t25 = gm_f_is_error_8k27gd1(t22, GM_CONV(gm_csguankko4lmhd, t24));
        gm_l10 = t25;
    }
    uint8_t t26 = gm_l10;
    if (t26) {
        gm_tkn42u7na3t81 t27;
        memset(&t27, 0, sizeof t27);
        F.ret = t27;
        goto gm_fret;
    }
    void * t28 = gm_l0;
    void * t29 = gm_l5;
    uint8_t t30 = gm_f_names_params_oiufeim(t28, t29);
    if (t30) {
        void * t31 = gm_l0;
        uint64_t t32 = gm_l1;
        void * t33 = gm_l2;
        void * t34 = gm_l5;
        gm_t88rcucg1b7uk t35 = gm_l3;
        gm_t88rcucg1b7uk t36 = gm_f_computed_arg_8ochfmp((void *)NULL, cx, NULL, t31, t32, t33, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tkn42u7na3t81 t37;
        GM_ST(uint8_t, (uint8_t *)&t37 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t37 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t37), t36);
        ((uint8_t *)&t37)[4] = 1;
        F.ret = t37;
        goto gm_fret;
    }
    void * t38 = gm_l0;
    uint64_t t39 = gm_l1;
    void * t40 = gm_l2;
    gm_t88rcucg1b7uk t41 = gm_l3;
    gm_tkn42u7na3t81 t42;
    GM_ST(uint8_t, (uint8_t *)&t42 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t42 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t42), t41);
    ((uint8_t *)&t42)[4] = 1;
    gm_b16_8 t43;
    GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s33hvuvcdjs1b));
    GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(10));
    void * t44 = gm_l2;
    gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t44) + 80));
    gm_t9805qtonbsag t46 = gm_f_const_hook_2qtf05o((void *)NULL, cx, NULL, t38, t39, t40, t42, t43, t45);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t46;
    uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l11))[4] != 0);
    if (t47) {
        uint32_t t48 = GM_LD(uint32_t, ((uint8_t *)&gm_l11));
        gm_l6 = t48;
    } else {
        gm_tkn42u7na3t81 t49;
        memset(&t49, 0, sizeof t49);
        F.ret = t49;
        goto gm_fret;
    }
    void * t50 = gm_l0;
    void * t51 = GM_LD(void *, (((uint8_t *)t50) + 2280));
    uint64_t t52 = GM_LD(uint64_t, ((((uint8_t *)t50) + 2280) + 8));
    uint32_t t53 = gm_l6;
    if ((uintptr_t)t53 >= (uintptr_t)(t52)) gm_trap_index((uintptr_t)t53, t52, gm_srcstmd1b5da98l, 30, 13);
    uint8_t t54 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t51) + (uintptr_t)t53 * 88) + 80)) != 0);
    if (t54) {
        void * t55 = GM_LD(void *, ((((uint8_t *)t51) + (uintptr_t)t53 * 88) + 80));
        gm_l7 = t55;
    } else {
        gm_tkn42u7na3t81 t56;
        memset(&t56, 0, sizeof t56);
        F.ret = t56;
        goto gm_fret;
    }
    {
        void * t57 = gm_l0;
        void * t58 = gm_l7;
        gm_t88rcucg1b7uk t59 = gm_l3;
        void * t60 = gm_l2;
        gm_tl874t2atnlh3 t61 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t60) + 80));
        gm_t6evimt84lndq t62 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t58));
        gm_f_value_key_vki574i((void *)&gm_l12, (void *)NULL, cx, NULL, t57, &t62, t59, t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l12))[32] != 0);
    if (t63) {
        memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l12), 32);
    } else {
        gm_tkn42u7na3t81 t64;
        memset(&t64, 0, sizeof t64);
        F.ret = t64;
        goto gm_fret;
    }
    {
        void * t65 = gm_l0;
        void * t66 = (void *)(((uint8_t *)t65) + 8);
        gm_t428ue2u3hf5g t67 = GM_LD(gm_t428ue2u3hf5g, ((uint8_t *)&gm_l8));
        gm_tlehlk3mrhb8h t68;
        GM_ST(uint8_t, (uint8_t *)&t68 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t68 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t68 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t68 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t68 + 48, 0);
        GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)21ULL));
        GM_ST(gm_t428ue2u3hf5g, ((uint8_t *)&t68 + 8), t67);
        gm_t88rcucg1b7uk t69 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t66, &t68);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tkn42u7na3t81 t70;
        GM_ST(uint8_t, (uint8_t *)&t70 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t70 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t70), t69);
        ((uint8_t *)&t70)[4] = 1;
        F.ret = t70;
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
inline __attribute__((aligned(4))) void * gm_f_generic_default_q9pl1b6(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, void * a3, gm_t88rcucg1b7uk a4) {
    struct gm_fr_generic_default_q9pl1b6 F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* adt */
    uint64_t gm_l2; /* module */
    void * gm_l3; /* d */
    gm_t88rcucg1b7uk gm_l4; /* ty */
    void * gm_l5; /* known */
    gm_t66j1im9ip128 gm_l6; /* scope */
    void * gm_l7; /* ex */
    void * gm_l8; /* result */
    void * gm_l9; /* e */
    GM_STACK_CHECK(&F, 439u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tsplfr33dsvji gm_l10;
    uint8_t gm_l11;
    {
        {
            void * t11 = gm_l0;
            void * t12 = (void *)(((uint8_t *)t11) + 2888);
            void * t13 = gm_l3;
            gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t13) + 80));
            gm_tsplfr33dsvji t15 = gm_f_get_3m6kqv9(t12, GM_CONV(gm_cseahvg8v7p0vs, t14));
            gm_l10 = t15;
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
            if (!t16) {
                goto gm_lb2;
            }
            void * t17 = GM_LD(void *, ((uint8_t *)&gm_l10));
            gm_l5 = t17;
            void * t18 = gm_l5;
            F.ret = t18;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t19 = gm_l0;
    void * t20 = (void *)(((uint8_t *)t19) + 2888);
    void * t21 = gm_l3;
    gm_tl874t2atnlh3 t22 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t21) + 80));
    gm_b0_1 t23 = gm_f_put_jlravlt((void *)NULL, cx, NULL, t20, t22, ((void *)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t24 = gm_l0;
        uint32_t t25 = gm_l1;
        gm_f_scope_adt_params_goha1a6((void *)&gm_l6, (void *)NULL, cx, NULL, t24, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t26 = gm_l0;
    uint64_t t27 = gm_l2;
    void * t28 = gm_l3;
    gm_t88rcucg1b7uk t29 = gm_l4;
    gm_tkn42u7na3t81 t30;
    GM_ST(uint8_t, (uint8_t *)&t30 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t30 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t30), t29);
    ((uint8_t *)&t30)[4] = 1;
    void * t31 = gm_f_check_const_expr_2ot4q9v((void *)NULL, cx, NULL, t26, t27, t28, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t31;
    {
        void * t32 = gm_l0;
        gm_f_unscope_type_params_bofhhep(t32, &(*(gm_t66j1im9ip128 *)((uint8_t *)&gm_l6)));
    }
    void * t33 = gm_l7;
    gm_l8 = t33;
    {
        {
            uint8_t t34 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l7)) != 0);
            if (!t34) {
                goto gm_lb4;
            }
            void * t35 = GM_LD(void *, ((uint8_t *)&gm_l7));
            gm_l9 = t35;
            {
                {
                    {
                        {
                            uint8_t t36 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                            if (t36) {
                                goto gm_lb8;
                            }
                            gm_l11 = ((uint8_t)0);
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            gm_l11 = ((uint8_t)1);
                            goto gm_lb7;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 379, 12);
                    }
gm_lb7:;
                    uint8_t t37 = gm_l11;
                    if (!t37) {
                        goto gm_lb6;
                    }
                    void * t38 = gm_l0;
                    void * t39 = gm_l9;
                    uint8_t t40 = gm_f_names_params_oiufeim(t38, t39);
                    uint8_t t41 = (uint8_t)!t40;
                    if (!t41) {
                        goto gm_lb6;
                    }
                    void * t42 = gm_l0;
                    void * t43 = (void *)(((uint8_t *)t42) + 8);
                    gm_t88rcucg1b7uk t44 = gm_l4;
                    uint8_t t45 = gm_f_has_param_u9t0efs(t43, GM_CONV(gm_csguankko4lmhd, t44));
                    uint8_t t46 = (uint8_t)!t45;
                    if (!t46) {
                        goto gm_lb6;
                    }
                    void * t47 = gm_l0;
                    uint64_t t48 = gm_l2;
                    void * t49 = gm_l3;
                    gm_t88rcucg1b7uk t50 = gm_l4;
                    uint8_t t51 = gm_f_default_const_k60bpu4((void *)NULL, cx, NULL, t47, t48, t49, t50);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t52 = (uint8_t)!t51;
                    if (!t52) {
                        goto gm_lb6;
                    }
                    gm_l8 = ((void *)0);
                    goto gm_lb5;
                }
gm_lb6:;
            }
gm_lb5:;
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t53 = gm_l0;
    void * t54 = (void *)(((uint8_t *)t53) + 2888);
    void * t55 = gm_l3;
    gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 80));
    void * t57 = gm_l8;
    gm_b0_1 t58 = gm_f_put_jlravlt((void *)NULL, cx, NULL, t54, t56, t57);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t59 = gm_l8;
    F.ret = t59;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_generic_default_q9pl1b6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, void * a3, gm_t88rcucg1b7uk a4) {
    struct gm_fr_generic_default_q9pl1b6 F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* adt */
    uint64_t gm_l2; /* module */
    void * gm_l3; /* d */
    gm_t88rcucg1b7uk gm_l4; /* ty */
    void * gm_l5; /* known */
    gm_t66j1im9ip128 gm_l6; /* scope */
    void * gm_l7; /* ex */
    void * gm_l8; /* result */
    void * gm_l9; /* e */
    GM_STACK_CHECK(&F, 439u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tsplfr33dsvji gm_l10;
    uint8_t gm_l11;
    {
        {
            void * t11 = gm_l0;
            void * t12 = (void *)(((uint8_t *)t11) + 2888);
            void * t13 = gm_l3;
            gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t13) + 80));
            gm_tsplfr33dsvji t15 = gm_f_get_3m6kqv9(t12, GM_CONV(gm_cseahvg8v7p0vs, t14));
            gm_l10 = t15;
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
            if (!t16) {
                goto gm_lb2;
            }
            void * t17 = GM_LD(void *, ((uint8_t *)&gm_l10));
            gm_l5 = t17;
            void * t18 = gm_l5;
            F.ret = t18;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t19 = gm_l0;
    void * t20 = (void *)(((uint8_t *)t19) + 2888);
    void * t21 = gm_l3;
    gm_tl874t2atnlh3 t22 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t21) + 80));
    gm_b0_1 t23 = gm_f_put_jlravlt_sso7d0d((void *)NULL, cx, NULL, t20, t22, ((void *)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t24 = gm_l0;
        uint32_t t25 = gm_l1;
        gm_f_scope_adt_params_goha1a6_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t24, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t26 = gm_l0;
    uint64_t t27 = gm_l2;
    void * t28 = gm_l3;
    gm_t88rcucg1b7uk t29 = gm_l4;
    gm_tkn42u7na3t81 t30;
    GM_ST(uint8_t, (uint8_t *)&t30 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t30 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t30), t29);
    ((uint8_t *)&t30)[4] = 1;
    void * t31 = gm_f_check_const_expr_2ot4q9v_sso7d0d((void *)NULL, cx, NULL, t26, t27, t28, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t31;
    {
        void * t32 = gm_l0;
        gm_f_unscope_type_params_bofhhep(t32, &(*(gm_t66j1im9ip128 *)((uint8_t *)&gm_l6)));
    }
    void * t33 = gm_l7;
    gm_l8 = t33;
    {
        {
            uint8_t t34 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l7)) != 0);
            if (!t34) {
                goto gm_lb4;
            }
            void * t35 = GM_LD(void *, ((uint8_t *)&gm_l7));
            gm_l9 = t35;
            {
                {
                    {
                        {
                            uint8_t t36 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                            if (t36) {
                                goto gm_lb8;
                            }
                            gm_l11 = ((uint8_t)0);
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            gm_l11 = ((uint8_t)1);
                            goto gm_lb7;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 379, 12);
                    }
gm_lb7:;
                    uint8_t t37 = gm_l11;
                    if (!t37) {
                        goto gm_lb6;
                    }
                    void * t38 = gm_l0;
                    void * t39 = gm_l9;
                    uint8_t t40 = gm_f_names_params_oiufeim(t38, t39);
                    uint8_t t41 = (uint8_t)!t40;
                    if (!t41) {
                        goto gm_lb6;
                    }
                    void * t42 = gm_l0;
                    void * t43 = (void *)(((uint8_t *)t42) + 8);
                    gm_t88rcucg1b7uk t44 = gm_l4;
                    uint8_t t45 = gm_f_has_param_u9t0efs(t43, GM_CONV(gm_csguankko4lmhd, t44));
                    uint8_t t46 = (uint8_t)!t45;
                    if (!t46) {
                        goto gm_lb6;
                    }
                    void * t47 = gm_l0;
                    uint64_t t48 = gm_l2;
                    void * t49 = gm_l3;
                    gm_t88rcucg1b7uk t50 = gm_l4;
                    uint8_t t51 = gm_f_default_const_k60bpu4_sso7d0d((void *)NULL, cx, NULL, t47, t48, t49, t50);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t52 = (uint8_t)!t51;
                    if (!t52) {
                        goto gm_lb6;
                    }
                    gm_l8 = ((void *)0);
                    goto gm_lb5;
                }
gm_lb6:;
            }
gm_lb5:;
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t53 = gm_l0;
    void * t54 = (void *)(((uint8_t *)t53) + 2888);
    void * t55 = gm_l3;
    gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 80));
    void * t57 = gm_l8;
    gm_b0_1 t58 = gm_f_put_jlravlt_sso7d0d((void *)NULL, cx, NULL, t54, t56, t57);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t59 = gm_l8;
    F.ret = t59;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_install_db2gf1l(void * a0);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_len_ty_nkbf2gl(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_len_ty_nkbf2gl F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    uint32_t gm_l2; /* p */
    uint64_t gm_l4; /* n */
    void * gm_l5; /* x */
    gm_ts6oqppjh0ba3 gm_l6; /* op */
    void * gm_l7; /* lhs */
    void * gm_l8; /* rhs */
    gm_t9qkh0rsooc8d gm_l9; /* lop */
    gm_t88rcucg1b7uk gm_l10; /* a */
    gm_t88rcucg1b7uk gm_l11; /* b */
    GM_STACK_CHECK(&F, 772u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tkn42u7na3t81 gm_l12;
    gm_tf5srh4mp4b3i gm_l13;
    gm_tkn42u7na3t81 gm_l14;
    gm_tkn42u7na3t81 gm_l15;
    gm_tkn42u7na3t81 gm_l16;
    void * t20 = gm_l1;
    {
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t20) + 8) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)8ULL));
            if (!t22) {
                goto gm_lb2;
            }
            uint32_t t23 = GM_LD(uint32_t, ((((uint8_t *)t20) + 8) + 8));
            gm_l2 = t23;
            void * t24 = gm_l0;
            void * t25 = (void *)(((uint8_t *)t24) + 8);
            uint32_t t26 = gm_l2;
            gm_t88rcucg1b7uk t27 = gm_f_param_n8kgsdm((void *)NULL, cx, NULL, t25, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tkn42u7na3t81 t28;
            GM_ST(uint8_t, (uint8_t *)&t28 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t28 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t28), t27);
            ((uint8_t *)&t28)[4] = 1;
            gm_l12 = t28;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t20) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)0ULL));
            if (!t30) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)t20) + 8) + 8), 48);
            }
            {
                gm_tf5srh4mp4b3i t31 = gm_f_to_u64_m01t1da(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l3)));
                gm_l13 = t31;
            }
            uint8_t t32 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
            if (t32) {
                uint64_t t33 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                gm_l4 = t33;
            } else {
                gm_tkn42u7na3t81 t34;
                memset(&t34, 0, sizeof t34);
                F.ret = t34;
                goto gm_fret;
            }
            {
                void * t35 = gm_l0;
                void * t36 = (void *)(((uint8_t *)t35) + 8);
                void * t37 = gm_l0;
                void * t38 = (void *)(((uint8_t *)t37) + 8);
                uint64_t t39 = gm_l4;
                gm_t428ue2u3hf5g t40;
                gm_f_usize_key_rs1gk1r((void *)&t40, (void *)NULL, cx, NULL, t38, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tlehlk3mrhb8h t41;
                GM_ST(uint8_t, (uint8_t *)&t41 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t41 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t41 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t41 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)21ULL));
                GM_ST(gm_t428ue2u3hf5g, ((uint8_t *)&t41 + 8), t40);
                gm_t88rcucg1b7uk t42 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t36, &t41);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tkn42u7na3t81 t43;
                GM_ST(uint8_t, (uint8_t *)&t43 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t43 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t43), t42);
                ((uint8_t *)&t43)[4] = 1;
                gm_l12 = t43;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t20) + 8) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)33ULL));
            if (!t45) {
                goto gm_lb4;
            }
            uint8_t t46 = GM_LD(uint8_t, (((((uint8_t *)t20) + 8) + 8) + 0));
            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)0ULL));
            if (!t47) {
                goto gm_lb4;
            }
            void * t48 = GM_LD(void *, (((((uint8_t *)t20) + 8) + 8) + 8));
            gm_l5 = t48;
            void * t49 = gm_l0;
            void * t50 = (void *)(((uint8_t *)t49) + 8);
            void * t51 = gm_l5;
            gm_t88rcucg1b7uk t52 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t51));
            uint8_t t53 = gm_f_is_signed_integer_s66djm7(t50, GM_CONV(gm_csguankko4lmhd, t52));
            if (t53) {
                gm_tkn42u7na3t81 t54;
                memset(&t54, 0, sizeof t54);
                gm_l14 = t54;
            } else {
                void * t55 = gm_l0;
                void * t56 = gm_l5;
                gm_tkn42u7na3t81 t57 = gm_f_len_ty_nkbf2gl((void *)NULL, cx, NULL, t55, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l14 = t57;
            }
            gm_tkn42u7na3t81 t58 = gm_l14;
            gm_l12 = t58;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t59 = GM_LD(uint8_t, ((((uint8_t *)t20) + 8) + 0));
            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)31ULL));
            if (!t60) {
                goto gm_lb5;
            }
            gm_ts6oqppjh0ba3 t61 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t20) + 8) + 8));
            gm_l6 = t61;
            void * t62 = GM_LD(void *, (((((uint8_t *)t20) + 8) + 8) + 8));
            gm_l7 = t62;
            void * t63 = GM_LD(void *, (((((uint8_t *)t20) + 8) + 8) + 16));
            gm_l8 = t63;
            {
                void * t64 = gm_l0;
                void * t65 = (void *)(((uint8_t *)t64) + 8);
                void * t66 = gm_l1;
                gm_t88rcucg1b7uk t67 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t66));
                gm_tlehlk3mrhb8h t68;
                gm_f_kind_jcnt4hm((void *)&t68, t65, GM_CONV(gm_csguankko4lmhd, t67));
                uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&t68) + 0));
                uint8_t t70 = (uint8_t)(!(t69 == ((uint8_t)1ULL)));
                gm_tlehlk3mrhb8h t71;
                memset(&t71, 0, sizeof t71);
                GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)1ULL));
                if (t70) {
                    gm_tkn42u7na3t81 t72;
                    memset(&t72, 0, sizeof t72);
                    F.ret = t72;
                    goto gm_fret;
                }
            }
            {
                {
                    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)0ULL));
                    if (!t74) {
                        goto gm_lb7;
                    }
                    uint8_t t75 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 1) + 0));
                    uint8_t t76 = (uint8_t)(t75 == ((uint8_t)0ULL));
                    if (!t76) {
                        goto gm_lb7;
                    }
                    gm_t9qkh0rsooc8d t77;
                    GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)0ULL));
                    gm_l9 = t77;
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t79 = (uint8_t)(t78 == ((uint8_t)1ULL));
                    if (!t79) {
                        goto gm_lb8;
                    }
                    uint8_t t80 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 1) + 0));
                    uint8_t t81 = (uint8_t)(t80 == ((uint8_t)0ULL));
                    if (!t81) {
                        goto gm_lb8;
                    }
                    gm_t9qkh0rsooc8d t82;
                    GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)1ULL));
                    gm_l9 = t82;
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t84 = (uint8_t)(t83 == ((uint8_t)2ULL));
                    if (!t84) {
                        goto gm_lb9;
                    }
                    uint8_t t85 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 1) + 0));
                    uint8_t t86 = (uint8_t)(t85 == ((uint8_t)0ULL));
                    if (!t86) {
                        goto gm_lb9;
                    }
                    gm_t9qkh0rsooc8d t87;
                    GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)2ULL));
                    gm_l9 = t87;
                    goto gm_lb6;
                }
gm_lb9:;
                {
                    uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t89 = (uint8_t)(t88 == ((uint8_t)3ULL));
                    if (!t89) {
                        goto gm_lb10;
                    }
                    uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 1) + 0));
                    uint8_t t91 = (uint8_t)(t90 == ((uint8_t)0ULL));
                    if (!t91) {
                        goto gm_lb10;
                    }
                    gm_t9qkh0rsooc8d t92;
                    GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)5ULL));
                    gm_l9 = t92;
                    goto gm_lb6;
                }
gm_lb10:;
                {
                    uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t94 = (uint8_t)(t93 == ((uint8_t)4ULL));
                    if (!t94) {
                        goto gm_lb11;
                    }
                    gm_t9qkh0rsooc8d t95;
                    GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)3ULL));
                    gm_l9 = t95;
                    goto gm_lb6;
                }
gm_lb11:;
                {
                    uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t97 = (uint8_t)(t96 == ((uint8_t)5ULL));
                    if (!t97) {
                        goto gm_lb12;
                    }
                    gm_t9qkh0rsooc8d t98;
                    GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)4ULL));
                    gm_l9 = t98;
                    goto gm_lb6;
                }
gm_lb12:;
                {
                    uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t100 = (uint8_t)(t99 == ((uint8_t)6ULL));
                    if (!t100) {
                        goto gm_lb13;
                    }
                    gm_t9qkh0rsooc8d t101;
                    GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)6ULL));
                    gm_l9 = t101;
                    goto gm_lb6;
                }
gm_lb13:;
                {
                    uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t103 = (uint8_t)(t102 == ((uint8_t)7ULL));
                    if (!t103) {
                        goto gm_lb14;
                    }
                    gm_t9qkh0rsooc8d t104;
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)7ULL));
                    gm_l9 = t104;
                    goto gm_lb6;
                }
gm_lb14:;
                {
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)8ULL));
                    if (!t106) {
                        goto gm_lb15;
                    }
                    gm_t9qkh0rsooc8d t107;
                    GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)8ULL));
                    gm_l9 = t107;
                    goto gm_lb6;
                }
gm_lb15:;
                {
                    uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t109 = (uint8_t)(t108 == ((uint8_t)9ULL));
                    if (!t109) {
                        goto gm_lb16;
                    }
                    gm_t9qkh0rsooc8d t110;
                    GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)9ULL));
                    gm_l9 = t110;
                    goto gm_lb6;
                }
gm_lb16:;
                {
                    gm_tkn42u7na3t81 t111;
                    memset(&t111, 0, sizeof t111);
                    F.ret = t111;
                    goto gm_fret;
                }
gm_lb17:;
                gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 180, 28);
            }
gm_lb6:;
            void * t112 = gm_l0;
            void * t113 = gm_l7;
            gm_tkn42u7na3t81 t114 = gm_f_len_ty_nkbf2gl((void *)NULL, cx, NULL, t112, t113);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l15 = t114;
            uint8_t t115 = (uint8_t)((((uint8_t *)&gm_l15))[4] != 0);
            if (t115) {
                gm_t88rcucg1b7uk t116 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l15));
                gm_l10 = t116;
            } else {
                gm_tkn42u7na3t81 t117;
                memset(&t117, 0, sizeof t117);
                F.ret = t117;
                goto gm_fret;
            }
            void * t118 = gm_l0;
            void * t119 = gm_l8;
            gm_tkn42u7na3t81 t120 = gm_f_len_ty_nkbf2gl((void *)NULL, cx, NULL, t118, t119);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t120;
            uint8_t t121 = (uint8_t)((((uint8_t *)&gm_l16))[4] != 0);
            if (t121) {
                gm_t88rcucg1b7uk t122 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l16));
                gm_l11 = t122;
            } else {
                gm_tkn42u7na3t81 t123;
                memset(&t123, 0, sizeof t123);
                F.ret = t123;
                goto gm_fret;
            }
            void * t124 = gm_l0;
            void * t125 = (void *)(((uint8_t *)t124) + 8);
            gm_t9qkh0rsooc8d t126 = gm_l9;
            gm_t88rcucg1b7uk t127 = gm_l10;
            gm_t88rcucg1b7uk t128 = gm_l11;
            gm_t88rcucg1b7uk t129 = gm_f_len_expr_i134fvg((void *)NULL, cx, NULL, t125, t126, t127, t128);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tkn42u7na3t81 t130;
            GM_ST(uint8_t, (uint8_t *)&t130 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t130 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t130), t129);
            ((uint8_t *)&t130)[4] = 1;
            gm_l12 = t130;
            goto gm_lb1;
        }
gm_lb5:;
        {
            gm_tkn42u7na3t81 t131;
            memset(&t131, 0, sizeof t131);
            gm_l12 = t131;
            goto gm_lb1;
        }
gm_lb18:;
        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 171, 62);
    }
gm_lb1:;
    gm_tkn42u7na3t81 t132 = gm_l12;
    F.ret = t132;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_local_const_b6dhg2g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tkn42u7na3t81 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_local_const_b6dhg2g F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* init */
    gm_tkn42u7na3t81 gm_l3; /* annot */
    gm_b16_8 gm_l4; /* name */
    gm_tl874t2atnlh3 gm_l5; /* span */
    gm_t2lqu8jsj511d gm_l6; /* m */
    void * gm_l7; /* checked */
    uint8_t gm_l8; /* ok */
    void * gm_l9; /* ex */
    gm_t2lqu8jsj511d gm_l10; /* m2 */
    void * gm_l13; /* t */
    gm_tl874t2atnlh3 gm_l14; /* at */
    gm_b16_8 gm_l15; /* what */
    uint32_t gm_l16; /* id */
    GM_STACK_CHECK(&F, 1380u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    gm_tkn42u7na3t81 gm_l20;
    gm_tr7bagvonfqmg gm_l21;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 8));
    gm_t2lqu8jsj511d t15 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_vedqs3l(t14));
    gm_l6 = t15;
    void * t16 = gm_l0;
    uint64_t t17 = gm_l1;
    void * t18 = gm_l2;
    gm_tkn42u7na3t81 t19 = gm_l3;
    void * t20 = gm_f_check_const_expr_2ot4q9v((void *)NULL, cx, NULL, t16, t17, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t20;
    void * t21 = gm_l0;
    void * t22 = GM_LD(void *, ((uint8_t *)t21));
    void * t23 = GM_LD(void *, (((uint8_t *)t22) + 8));
    gm_t2lqu8jsj511d t24 = gm_l6;
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3t36dlh4g5));
    uint8_t t26 = gm_f_any_since_o1kpm84(t23, GM_CONV(gm_csc7lc6jlkqkuq, t24), t25);
    if (t26) {
        gm_t9805qtonbsag t27;
        memset(&t27, 0, sizeof t27);
        F.ret = t27;
        goto gm_fret;
    }
    void * t28 = gm_l0;
    void * t29 = GM_LD(void *, ((uint8_t *)t28));
    void * t30 = GM_LD(void *, (((uint8_t *)t29) + 8));
    uint64_t t31 = gm_f_error_count_omtt6qd(t30);
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint8_t t33 = ((t31 == t32));
    gm_l8 = t33;
    void * t34 = gm_l0;
    void * t35 = GM_LD(void *, ((uint8_t *)t34));
    void * t36 = GM_LD(void *, (((uint8_t *)t35) + 8));
    gm_t2lqu8jsj511d t37 = gm_l6;
    gm_f_reset_dg0kphe(t36, GM_CONV(gm_csc7lc6jlkqkuq, t37));
    uint8_t t38 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l7)) != 0);
    if (t38) {
        void * t39 = GM_LD(void *, ((uint8_t *)&gm_l7));
        gm_l9 = t39;
    } else {
        gm_t9805qtonbsag t40;
        memset(&t40, 0, sizeof t40);
        F.ret = t40;
        goto gm_fret;
    }
    uint8_t t41 = gm_l8;
    uint8_t t42 = (uint8_t)!t41;
    if (t42) {
        gm_l18 = ((uint8_t)1);
    } else {
        void * t43 = gm_l0;
        void * t44 = (void *)(((uint8_t *)t43) + 8);
        void * t45 = gm_l9;
        gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t45));
        uint8_t t47 = gm_f_is_error_8k27gd1(t44, GM_CONV(gm_csguankko4lmhd, t46));
        gm_l18 = t47;
    }
    uint8_t t48 = gm_l18;
    if (t48) {
        gm_l17 = ((uint8_t)1);
    } else {
        void * t49 = gm_l0;
        void * t50 = gm_l9;
        gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t50));
        gm_tkn42u7na3t81 t52 = gm_f_non_constant_part_itk7b0v(t49, GM_CONV(gm_csguankko4lmhd, t51));
        gm_l20 = t52;
        {
            {
                uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l20))[4] != 0);
                if (t53) {
                    goto gm_lb2;
                }
                gm_l19 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l19 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 436, 43);
        }
gm_lb1:;
        uint8_t t54 = gm_l19;
        gm_l17 = t54;
    }
    uint8_t t55 = gm_l17;
    if (t55) {
        gm_t9805qtonbsag t56;
        memset(&t56, 0, sizeof t56);
        F.ret = t56;
        goto gm_fret;
    }
    void * t57 = gm_l0;
    void * t58 = GM_LD(void *, ((uint8_t *)t57));
    void * t59 = GM_LD(void *, (((uint8_t *)t58) + 8));
    gm_t2lqu8jsj511d t60 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_vedqs3l(t59));
    gm_l10 = t60;
    void * t61 = gm_l0;
    void * t62 = gm_l9;
    uint8_t t63 = gm_f_prepare_0r9bic7((void *)NULL, cx, NULL, t61, t62);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t64 = (uint8_t)!t63;
    if (t64) {
        void * t65 = gm_l0;
        void * t66 = GM_LD(void *, ((uint8_t *)t65));
        void * t67 = GM_LD(void *, (((uint8_t *)t66) + 8));
        gm_t2lqu8jsj511d t68 = gm_l10;
        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3t36dlh4g5));
        uint8_t t70 = gm_f_any_since_o1kpm84(t67, GM_CONV(gm_csc7lc6jlkqkuq, t68), t69);
        uint8_t t71 = (uint8_t)!t70;
        if (t71) {
            void * t72 = gm_l0;
            void * t73 = GM_LD(void *, ((uint8_t *)t72));
            void * t74 = GM_LD(void *, (((uint8_t *)t73) + 8));
            gm_t2lqu8jsj511d t75 = gm_l10;
            gm_f_reset_dg0kphe(t74, GM_CONV(gm_csc7lc6jlkqkuq, t75));
        }
        gm_t9805qtonbsag t76;
        memset(&t76, 0, sizeof t76);
        F.ret = t76;
        goto gm_fret;
    }
    {
        memset(&F.l11, 0, sizeof F.l11);
        GM_ST(uint8_t, ((uint8_t *)&F.l11 + 0), ((uint8_t)6ULL));
    }
    {
        void * t77 = gm_l0;
        void * t78 = gm_l9;
        void * t79 = gm_l0;
        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t79) + 3096));
        gm_f_run_rq2eqmk((void *)&gm_l21, (void *)NULL, cx, NULL, t77, t78, t80);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
            uint8_t t82 = (uint8_t)(t81 == ((uint8_t)0ULL));
            if (!t82) {
                goto gm_lb5;
            }
            {
                memmove(((uint8_t *)&F.l12), (((uint8_t *)&gm_l21) + 16), 48);
            }
            {
                uint8_t t83 = gm_f_escapes_0j96sk5(&(*(gm_t6evimt84lndq *)((uint8_t *)&F.l12)));
                if (t83) {
                    void * t84 = gm_l0;
                    void * t85 = gm_l9;
                    gm_tl874t2atnlh3 t86 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t85) + 72));
                    gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)gm_csd3p6j3fi7));
                    gm_tnpifv20irnph t88;
                    GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t87);
                    gm_b16_8 t89 = gm_f_format_uthdi26((void *)NULL, cx, NULL, t88);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
                    gm_b0_1 t91 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t84, t86, t90);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t9805qtonbsag t92;
                    memset(&t92, 0, sizeof t92);
                    F.ret = t92;
                    goto gm_fret;
                }
            }
            {
                memmove(((uint8_t *)&F.l11), ((uint8_t *)&F.l12), 48);
            }
            goto gm_lb4;
        }
gm_lb5:;
        {
            uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
            uint8_t t94 = (uint8_t)(t93 == ((uint8_t)1ULL));
            if (!t94) {
                goto gm_lb6;
            }
            void * t95 = GM_LD(void *, (((uint8_t *)&gm_l21) + 16));
            gm_l13 = t95;
            {
                {
                    void * t96 = gm_l13;
                    uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)t96) + 72));
                    uint8_t t98 = (uint8_t)!t97;
                    if (!t98) {
                        goto gm_lb8;
                    }
                    void * t99 = gm_l13;
                    gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)t99));
                    gm_b16_8 t101;
                    GM_ST(void *, (uint8_t *)&t101, (void *)(gm_s8ta4feq24fk9));
                    GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(11));
                    uint8_t t102 = gm_f_contains_gkki4kq(t100, t101);
                    uint8_t t103 = (uint8_t)!t102;
                    if (!t103) {
                        goto gm_lb8;
                    }
                    void * t104 = gm_l0;
                    void * t105 = gm_l9;
                    void * t106 = gm_l13;
                    gm_b0_1 t107 = gm_f_report_trap_1kollts((void *)NULL, cx, NULL, t104, t105, t106);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb7;
                }
gm_lb8:;
            }
gm_lb7:;
            gm_t9805qtonbsag t108;
            memset(&t108, 0, sizeof t108);
            F.ret = t108;
            goto gm_fret;
        }
gm_lb6:;
        {
            uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)2ULL));
            if (!t110) {
                goto gm_lb9;
            }
            gm_tl874t2atnlh3 t111 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l21) + 16));
            gm_l14 = t111;
            gm_b16_8 t112 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l21) + 16) + 16));
            gm_l15 = t112;
            void * t113 = gm_l0;
            gm_tl874t2atnlh3 t114 = gm_l14;
            gm_b16_8 t115 = gm_l15;
            gm_b0_1 t116 = gm_f_unsupported_t7lgvp9((void *)NULL, cx, NULL, t113, t114, t115);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t117;
            memset(&t117, 0, sizeof t117);
            F.ret = t117;
            goto gm_fret;
        }
gm_lb9:;
        {
            uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
            uint8_t t119 = (uint8_t)(t118 == ((uint8_t)3ULL));
            if (!t119) {
                goto gm_lb10;
            }
            gm_t9805qtonbsag t120;
            memset(&t120, 0, sizeof t120);
            F.ret = t120;
            goto gm_fret;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 444, 5);
    }
gm_lb4:;
    {
        void * t121 = gm_l0;
        gm_b16_8 t122 = gm_l4;
        gm_tl874t2atnlh3 t123 = gm_l5;
        void * t124 = gm_l9;
        gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t124));
        uint64_t t126 = gm_l1;
        void * t127 = gm_l2;
        gm_tkn42u7na3t81 t128 = gm_l3;
        void * t129 = gm_l0;
        uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)t129) + 3096));
        void * t131 = gm_l9;
        gm_t9qkh0rsooc8d t132;
        GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)2ULL));
        gm_tjcptv9sagfq8 t133;
        GM_ST(uint8_t, (uint8_t *)&t133 + 73, 0);
        GM_ST(uint16_t, (uint8_t *)&t133 + 74, 0);
        GM_ST(uint32_t, (uint8_t *)&t133 + 76, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t133 + 0), t122);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t133 + 16), t123);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t133 + 28), t125);
        GM_ST(uint64_t, ((uint8_t *)&t133 + 32), t126);
        GM_ST(void *, ((uint8_t *)&t133 + 40), t127);
        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t133 + 48), t128);
        GM_ST(uint64_t, ((uint8_t *)&t133 + 56), t130);
        GM_ST(void *, ((uint8_t *)&t133 + 64), t131);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t133 + 72), t132);
        GM_ST(void *, ((uint8_t *)&t133 + 80), ((void *)0));
        uint32_t t134 = gm_f_add_const_8u8b1ja((void *)NULL, cx, NULL, t121, &t133);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t134;
    }
    {
        void * t135 = gm_l0;
        void * t136 = GM_LD(void *, (((uint8_t *)t135) + 2280));
        uint64_t t137 = GM_LD(uint64_t, ((((uint8_t *)t135) + 2280) + 8));
        uint32_t t138 = gm_l16;
        if ((uintptr_t)t138 >= (uintptr_t)(t137)) gm_trap_index((uintptr_t)t138, t137, gm_srcstmd1b5da98l, 463, 5);
        gm_t6evimt84lndq t139 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l11));
        gm_tjoi8o798ne9k t140;
        GM_ST(uint8_t, (uint8_t *)&t140 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t140 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t140 + 52, 0);
        GM_ST(uint64_t, (uint8_t *)&t140 + 56, 0);
        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&t140 + 0), t139);
        GM_ST(uint8_t, ((uint8_t *)&t140 + 48), ((uint8_t)1));
        void * t141 = gm_f_new_15vqrvd((void *)NULL, cx, NULL, &t140, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k3g87bhjcmn)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(void *, ((((uint8_t *)t136) + (uintptr_t)t138 * 88) + 80), t141);
    }
    uint32_t t142 = gm_l16;
    gm_t9805qtonbsag t143;
    GM_ST(uint8_t, (uint8_t *)&t143 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t143 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t143), t142);
    ((uint8_t *)&t143)[4] = 1;
    F.ret = t143;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_local_const_b6dhg2g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tkn42u7na3t81 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_local_const_b6dhg2g F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* init */
    gm_tkn42u7na3t81 gm_l3; /* annot */
    gm_b16_8 gm_l4; /* name */
    gm_tl874t2atnlh3 gm_l5; /* span */
    gm_t2lqu8jsj511d gm_l6; /* m */
    void * gm_l7; /* checked */
    uint8_t gm_l8; /* ok */
    void * gm_l9; /* ex */
    gm_t2lqu8jsj511d gm_l10; /* m2 */
    void * gm_l13; /* t */
    gm_tl874t2atnlh3 gm_l14; /* at */
    gm_b16_8 gm_l15; /* what */
    uint32_t gm_l16; /* id */
    GM_STACK_CHECK(&F, 1380u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    gm_tkn42u7na3t81 gm_l20;
    gm_tr7bagvonfqmg gm_l21;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 8));
    gm_t2lqu8jsj511d t15 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_vedqs3l(t14));
    gm_l6 = t15;
    void * t16 = gm_l0;
    uint64_t t17 = gm_l1;
    void * t18 = gm_l2;
    gm_tkn42u7na3t81 t19 = gm_l3;
    void * t20 = gm_f_check_const_expr_2ot4q9v_sso7d0d((void *)NULL, cx, NULL, t16, t17, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t20;
    void * t21 = gm_l0;
    void * t22 = GM_LD(void *, ((uint8_t *)t21));
    void * t23 = GM_LD(void *, (((uint8_t *)t22) + 8));
    gm_t2lqu8jsj511d t24 = gm_l6;
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3t36dlh4g5));
    uint8_t t26 = gm_f_any_since_o1kpm84(t23, GM_CONV(gm_csc7lc6jlkqkuq, t24), t25);
    if (t26) {
        gm_t9805qtonbsag t27;
        memset(&t27, 0, sizeof t27);
        F.ret = t27;
        goto gm_fret;
    }
    void * t28 = gm_l0;
    void * t29 = GM_LD(void *, ((uint8_t *)t28));
    void * t30 = GM_LD(void *, (((uint8_t *)t29) + 8));
    uint64_t t31 = gm_f_error_count_omtt6qd(t30);
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint8_t t33 = ((t31 == t32));
    gm_l8 = t33;
    void * t34 = gm_l0;
    void * t35 = GM_LD(void *, ((uint8_t *)t34));
    void * t36 = GM_LD(void *, (((uint8_t *)t35) + 8));
    gm_t2lqu8jsj511d t37 = gm_l6;
    gm_f_reset_dg0kphe(t36, GM_CONV(gm_csc7lc6jlkqkuq, t37));
    uint8_t t38 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l7)) != 0);
    if (t38) {
        void * t39 = GM_LD(void *, ((uint8_t *)&gm_l7));
        gm_l9 = t39;
    } else {
        gm_t9805qtonbsag t40;
        memset(&t40, 0, sizeof t40);
        F.ret = t40;
        goto gm_fret;
    }
    uint8_t t41 = gm_l8;
    uint8_t t42 = (uint8_t)!t41;
    if (t42) {
        gm_l18 = ((uint8_t)1);
    } else {
        void * t43 = gm_l0;
        void * t44 = (void *)(((uint8_t *)t43) + 8);
        void * t45 = gm_l9;
        gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t45));
        uint8_t t47 = gm_f_is_error_8k27gd1(t44, GM_CONV(gm_csguankko4lmhd, t46));
        gm_l18 = t47;
    }
    uint8_t t48 = gm_l18;
    if (t48) {
        gm_l17 = ((uint8_t)1);
    } else {
        void * t49 = gm_l0;
        void * t50 = gm_l9;
        gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t50));
        gm_tkn42u7na3t81 t52 = gm_f_non_constant_part_itk7b0v(t49, GM_CONV(gm_csguankko4lmhd, t51));
        gm_l20 = t52;
        {
            {
                uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l20))[4] != 0);
                if (t53) {
                    goto gm_lb2;
                }
                gm_l19 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l19 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 436, 43);
        }
gm_lb1:;
        uint8_t t54 = gm_l19;
        gm_l17 = t54;
    }
    uint8_t t55 = gm_l17;
    if (t55) {
        gm_t9805qtonbsag t56;
        memset(&t56, 0, sizeof t56);
        F.ret = t56;
        goto gm_fret;
    }
    void * t57 = gm_l0;
    void * t58 = GM_LD(void *, ((uint8_t *)t57));
    void * t59 = GM_LD(void *, (((uint8_t *)t58) + 8));
    gm_t2lqu8jsj511d t60 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_vedqs3l(t59));
    gm_l10 = t60;
    void * t61 = gm_l0;
    void * t62 = gm_l9;
    uint8_t t63 = gm_f_prepare_0r9bic7_sso7d0d((void *)NULL, cx, NULL, t61, t62);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t64 = (uint8_t)!t63;
    if (t64) {
        void * t65 = gm_l0;
        void * t66 = GM_LD(void *, ((uint8_t *)t65));
        void * t67 = GM_LD(void *, (((uint8_t *)t66) + 8));
        gm_t2lqu8jsj511d t68 = gm_l10;
        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3t36dlh4g5));
        uint8_t t70 = gm_f_any_since_o1kpm84(t67, GM_CONV(gm_csc7lc6jlkqkuq, t68), t69);
        uint8_t t71 = (uint8_t)!t70;
        if (t71) {
            void * t72 = gm_l0;
            void * t73 = GM_LD(void *, ((uint8_t *)t72));
            void * t74 = GM_LD(void *, (((uint8_t *)t73) + 8));
            gm_t2lqu8jsj511d t75 = gm_l10;
            gm_f_reset_dg0kphe(t74, GM_CONV(gm_csc7lc6jlkqkuq, t75));
        }
        gm_t9805qtonbsag t76;
        memset(&t76, 0, sizeof t76);
        F.ret = t76;
        goto gm_fret;
    }
    {
        memset(&F.l11, 0, sizeof F.l11);
        GM_ST(uint8_t, ((uint8_t *)&F.l11 + 0), ((uint8_t)6ULL));
    }
    {
        void * t77 = gm_l0;
        void * t78 = gm_l9;
        void * t79 = gm_l0;
        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t79) + 3096));
        gm_f_run_rq2eqmk_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t77, t78, t80);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
            uint8_t t82 = (uint8_t)(t81 == ((uint8_t)0ULL));
            if (!t82) {
                goto gm_lb5;
            }
            {
                memmove(((uint8_t *)&F.l12), (((uint8_t *)&gm_l21) + 16), 48);
            }
            {
                uint8_t t83 = gm_f_escapes_0j96sk5(&(*(gm_t6evimt84lndq *)((uint8_t *)&F.l12)));
                if (t83) {
                    void * t84 = gm_l0;
                    void * t85 = gm_l9;
                    gm_tl874t2atnlh3 t86 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t85) + 72));
                    gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)gm_csd3p6j3fi7));
                    gm_tnpifv20irnph t88;
                    GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t87);
                    gm_b16_8 t89 = gm_f_format_uthdi26_sso7d0d((void *)NULL, cx, NULL, t88);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
                    gm_b0_1 t91 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t84, t86, t90);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t9805qtonbsag t92;
                    memset(&t92, 0, sizeof t92);
                    F.ret = t92;
                    goto gm_fret;
                }
            }
            {
                memmove(((uint8_t *)&F.l11), ((uint8_t *)&F.l12), 48);
            }
            goto gm_lb4;
        }
gm_lb5:;
        {
            uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
            uint8_t t94 = (uint8_t)(t93 == ((uint8_t)1ULL));
            if (!t94) {
                goto gm_lb6;
            }
            void * t95 = GM_LD(void *, (((uint8_t *)&gm_l21) + 16));
            gm_l13 = t95;
            {
                {
                    void * t96 = gm_l13;
                    uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)t96) + 72));
                    uint8_t t98 = (uint8_t)!t97;
                    if (!t98) {
                        goto gm_lb8;
                    }
                    void * t99 = gm_l13;
                    gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)t99));
                    gm_b16_8 t101;
                    GM_ST(void *, (uint8_t *)&t101, (void *)(gm_s8ta4feq24fk9));
                    GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(11));
                    uint8_t t102 = gm_f_contains_gkki4kq(t100, t101);
                    uint8_t t103 = (uint8_t)!t102;
                    if (!t103) {
                        goto gm_lb8;
                    }
                    void * t104 = gm_l0;
                    void * t105 = gm_l9;
                    void * t106 = gm_l13;
                    gm_b0_1 t107 = gm_f_report_trap_1kollts_sso7d0d((void *)NULL, cx, NULL, t104, t105, t106);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb7;
                }
gm_lb8:;
            }
gm_lb7:;
            gm_t9805qtonbsag t108;
            memset(&t108, 0, sizeof t108);
            F.ret = t108;
            goto gm_fret;
        }
gm_lb6:;
        {
            uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)2ULL));
            if (!t110) {
                goto gm_lb9;
            }
            gm_tl874t2atnlh3 t111 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l21) + 16));
            gm_l14 = t111;
            gm_b16_8 t112 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l21) + 16) + 16));
            gm_l15 = t112;
            void * t113 = gm_l0;
            gm_tl874t2atnlh3 t114 = gm_l14;
            gm_b16_8 t115 = gm_l15;
            gm_b0_1 t116 = gm_f_unsupported_t7lgvp9_sso7d0d((void *)NULL, cx, NULL, t113, t114, t115);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t117;
            memset(&t117, 0, sizeof t117);
            F.ret = t117;
            goto gm_fret;
        }
gm_lb9:;
        {
            uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
            uint8_t t119 = (uint8_t)(t118 == ((uint8_t)3ULL));
            if (!t119) {
                goto gm_lb10;
            }
            gm_t9805qtonbsag t120;
            memset(&t120, 0, sizeof t120);
            F.ret = t120;
            goto gm_fret;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 444, 5);
    }
gm_lb4:;
    {
        void * t121 = gm_l0;
        gm_b16_8 t122 = gm_l4;
        gm_tl874t2atnlh3 t123 = gm_l5;
        void * t124 = gm_l9;
        gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t124));
        uint64_t t126 = gm_l1;
        void * t127 = gm_l2;
        gm_tkn42u7na3t81 t128 = gm_l3;
        void * t129 = gm_l0;
        uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)t129) + 3096));
        void * t131 = gm_l9;
        gm_t9qkh0rsooc8d t132;
        GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)2ULL));
        gm_tjcptv9sagfq8 t133;
        GM_ST(uint8_t, (uint8_t *)&t133 + 73, 0);
        GM_ST(uint16_t, (uint8_t *)&t133 + 74, 0);
        GM_ST(uint32_t, (uint8_t *)&t133 + 76, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t133 + 0), t122);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t133 + 16), t123);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t133 + 28), t125);
        GM_ST(uint64_t, ((uint8_t *)&t133 + 32), t126);
        GM_ST(void *, ((uint8_t *)&t133 + 40), t127);
        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t133 + 48), t128);
        GM_ST(uint64_t, ((uint8_t *)&t133 + 56), t130);
        GM_ST(void *, ((uint8_t *)&t133 + 64), t131);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t133 + 72), t132);
        GM_ST(void *, ((uint8_t *)&t133 + 80), ((void *)0));
        uint32_t t134 = gm_f_add_const_8u8b1ja_sso7d0d((void *)NULL, cx, NULL, t121, &t133);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t134;
    }
    {
        void * t135 = gm_l0;
        void * t136 = GM_LD(void *, (((uint8_t *)t135) + 2280));
        uint64_t t137 = GM_LD(uint64_t, ((((uint8_t *)t135) + 2280) + 8));
        uint32_t t138 = gm_l16;
        if ((uintptr_t)t138 >= (uintptr_t)(t137)) gm_trap_index((uintptr_t)t138, t137, gm_srcstmd1b5da98l, 463, 5);
        gm_t6evimt84lndq t139 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l11));
        gm_tjoi8o798ne9k t140;
        GM_ST(uint8_t, (uint8_t *)&t140 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t140 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t140 + 52, 0);
        GM_ST(uint64_t, (uint8_t *)&t140 + 56, 0);
        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&t140 + 0), t139);
        GM_ST(uint8_t, ((uint8_t *)&t140 + 48), ((uint8_t)1));
        void * t141 = gm_f_new_15vqrvd_sso7d0d((void *)NULL, cx, NULL, &t140, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k3g87bhjcmn)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(void *, ((((uint8_t *)t136) + (uintptr_t)t138 * 88) + 80), t141);
    }
    uint32_t t142 = gm_l16;
    gm_t9805qtonbsag t143;
    GM_ST(uint8_t, (uint8_t *)&t143 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t143 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t143), t142);
    ((uint8_t *)&t143)[4] = 1;
    F.ret = t143;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_names_params_oiufeim(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_names_params_oiufeim F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    uint32_t gm_l2; /* f */
    gm_b16_8 gm_l3; /* args */
    void * gm_l4; /* b */
    GM_STACK_CHECK(&F, 311u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tdgfduqjheqdm gm_l5;
    void * gm_l6;
    void * t6 = gm_l0;
    void * t7 = gm_l1;
    uint8_t t8 = gm_f_depends_on_params_khui57h(t6, t7);
    if (t8) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    {
        {
            void * t9 = gm_l1;
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)35ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint8_t t12 = GM_LD(uint8_t, (((((uint8_t *)t9) + 8) + 8) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)0ULL));
            if (!t13) {
                goto gm_lb2;
            }
            uint32_t t14 = GM_LD(uint32_t, (((((uint8_t *)t9) + 8) + 8) + 8));
            gm_l2 = t14;
            gm_b16_8 t15 = GM_LD(gm_b16_8, (((((uint8_t *)t9) + 8) + 8) + 40));
            gm_l3 = t15;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t17 = ((t16 == ((uint64_t)0ULL)));
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, (((uint8_t *)t18) + 456));
            uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t18) + 456) + 8));
            uint32_t t21 = gm_l2;
            if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_srcstmd1b5da98l, 390, 59);
            gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t19) + (uintptr_t)t21 * 200));
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s88n2j7klshfh));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(10));
            uint8_t t24 = (gm_eq0iqiubfm7e(((uint8_t *)&t22), ((uint8_t *)&t23)));
            if (!t24) {
                goto gm_lb2;
            }
            {
                {
                    void * t25 = gm_l0;
                    uint32_t t26 = gm_l2;
                    gm_f_def_of_m512sbu((void *)&gm_l5, t25, t26);
                    void * t27 = GM_LD(void *, (((uint8_t *)&gm_l5) + 40));
                    gm_l6 = t27;
                    uint8_t t28 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l6)) != 0);
                    if (!t28) {
                        goto gm_lb4;
                    }
                    void * t29 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    gm_l4 = t29;
                    void * t30 = gm_l0;
                    void * t31 = gm_l4;
                    uint8_t t32 = gm_f_depends_on_params_khui57h(t30, t31);
                    if (!t32) {
                        goto gm_lb4;
                    }
                    void * t33 = gm_l0;
                    void * t34 = GM_LD(void *, (((uint8_t *)t33) + 496));
                    uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 496) + 8));
                    uint32_t t36 = gm_l2;
                    if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srcstmd1b5da98l, 392, 13);
                    GM_ST(uint8_t, ((((uint8_t *)t34) + (uintptr_t)t36 * 64) + 56), ((uint8_t)1));
                    F.ret = ((uint8_t)1);
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_open_instance_nj3k7la(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_open_instance_nj3k7la F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    gm_tiilmfd16v3fc gm_l2; /* inst */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_t88rcucg1b7uk gm_l5; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 193u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 456));
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t7) + 456) + 8));
    uint32_t t10 = gm_l1;
    if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcstmd1b5da98l, 548, 13);
    uint8_t t11 = (uint8_t)((((((uint8_t *)t8) + (uintptr_t)t10 * 200) + 96))[24] != 0);
    if (t11) {
        memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t8) + (uintptr_t)t10 * 200) + 96), 24);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 8));
    gm_l3 = t12;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l4;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t18 = gm_l4;
                {
                    {
                        gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
                        gm_l5 = t19;
                        void * t20 = gm_l0;
                        void * t21 = (void *)(((uint8_t *)t20) + 8);
                        gm_t88rcucg1b7uk t22 = gm_l5;
                        uint8_t t23 = gm_f_has_param_u9t0efs(t21, GM_CONV(gm_csguankko4lmhd, t22));
                        if (t23) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 549, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l4;
            uint64_t t25 = (uint64_t)((uint64_t)t24 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t25;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_report_trap_1kollts(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_report_trap_1kollts F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    void * gm_l2; /* t */
    uint64_t gm_l4; /* shown */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t9d4sf0vqn7dt gm_l7; /* c */
    gm_b16_8 gm_l8; /* name */
    gm_b16_8 gm_l9; /* what */
    GM_STACK_CHECK(&F, 1057u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l10;
    gm_th2lqbo77pvsc gm_l11;
    {
        void * t11 = gm_l1;
        gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t11) + 72));
        void * t13 = gm_l2;
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)t13));
        gm_tnpifv20irnph t15;
        GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t14);
        gm_b16_8 t16 = gm_f_format_uthdi26((void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
        gm_t4gut2c9fj1kt t18;
        gm_f_error_s6hn871((void *)&t18, (void *)NULL, cx, NULL, t12, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t18;
    }
    {
        {
            void * t19 = gm_l2;
            gm_tl874t2atnlh3 t20 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t19) + 16));
            gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
            uint8_t t22 = (!gm_eqff85ac10o3(((uint8_t *)&t20), ((uint8_t *)&t21)));
            if (!t22) {
                goto gm_lb2;
            }
            void * t23 = gm_l2;
            gm_tl874t2atnlh3 t24 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t23) + 16));
            void * t25 = gm_l1;
            gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t25) + 72));
            uint8_t t27 = (!gm_eqff85ac10o3(((uint8_t *)&t24), ((uint8_t *)&t26)));
            if (!t27) {
                goto gm_lb2;
            }
            void * t28 = (void *)((uint8_t *)&F.l3);
            void * t29 = gm_l2;
            gm_tl874t2atnlh3 t30 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t29) + 16));
            gm_b16_8 t31;
            GM_ST(void *, (uint8_t *)&t31, (void *)(gm_ss75kiikq7m3h));
            GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(27));
            gm_b0_1 t32 = gm_f_add_label_50fj7vv((void *)NULL, cx, NULL, t28, t30, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_l4 = ((uint64_t)12ULL);
    void * t33 = gm_l2;
    void * t34 = GM_LD(void *, (((uint8_t *)t33) + 32));
    uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 32) + 8));
    void * t36 = gm_l2;
    uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t36) + 32) + 8));
    uint64_t t38 = gm_l4;
    uint64_t t39 = (t37 < t38 ? t37 : t38);
    uint64_t t40 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t41 = (uintptr_t)t39;
    if (t40 > t41 || t41 > (uintptr_t)t35) gm_trap_slice(t40, t41, t35, gm_srcstmd1b5da98l, 294, 14);
    uint64_t t42 = ((uintptr_t)t39) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t43;
    GM_ST(void *, (uint8_t *)&t43, (void *)(((uint8_t *)t34 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(t42));
    gm_l5 = t43;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t44 = gm_l6;
            uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t46 = (t44 < t45);
            if (!t46) {
                goto gm_lb3;
            }
            {
                void * t47 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t49 = gm_l6;
                {
                    {
                        gm_t9d4sf0vqn7dt t50 = GM_LD(gm_t9d4sf0vqn7dt, (((uint8_t *)t47) + (uintptr_t)t49 * 16));
                        gm_l7 = t50;
                        gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 4));
                        gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        uint8_t t53 = (gm_eqff85ac10o3(((uint8_t *)&t51), ((uint8_t *)&t52)));
                        if (t53) {
                            gm_l10 = ((uint8_t)1);
                        } else {
                            gm_tl874t2atnlh3 t54 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 4));
                            void * t55 = gm_l1;
                            gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 72));
                            uint8_t t57 = (gm_eqff85ac10o3(((uint8_t *)&t54), ((uint8_t *)&t56)));
                            gm_l10 = t57;
                        }
                        uint8_t t58 = gm_l10;
                        if (t58) {
                            goto gm_lb5;
                        }
                        {
                            {
                                void * t59 = gm_l0;
                                uint32_t t60 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
                                gm_f_backtrace_name_of_aa66v2g((void *)&gm_l11, (void *)NULL, cx, NULL, t59, t60);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
                                if (!t61) {
                                    goto gm_lb9;
                                }
                                gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
                                gm_l8 = t62;
                                gm_b16_8 t63 = gm_l8;
                                gm_tnpifv20irnph t64;
                                GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t63);
                                gm_b16_8 t65 = gm_f_format_h4jcodi((void *)NULL, cx, NULL, t64);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
                                gm_l9 = t66;
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_b16_8 t67;
                            GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sblodmj4vs4nd));
                            GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(23));
                            gm_l9 = t67;
                        }
gm_lb8:;
                        void * t68 = (void *)((uint8_t *)&F.l3);
                        gm_tl874t2atnlh3 t69 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 4));
                        gm_b16_8 t70 = gm_l9;
                        gm_tnpifv20irnph t71;
                        GM_ST(gm_b16_8, ((uint8_t *)&t71 + 0), t70);
                        gm_b16_8 t72 = gm_f_format_80i8qff((void *)NULL, cx, NULL, t71);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                        gm_b0_1 t74 = gm_f_add_label_50fj7vv((void *)NULL, cx, NULL, t68, t69, t73);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 294, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t75 = gm_l6;
            uint64_t t76 = (uint64_t)((uint64_t)t75 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t76;
        }
    }
gm_lb3:;
    void * t77 = gm_l2;
    uint64_t t78 = GM_LD(uint64_t, ((((uint8_t *)t77) + 32) + 8));
    uint64_t t79 = gm_l4;
    uint8_t t80 = (t78 > t79);
    if (t80) {
        void * t81 = (void *)((uint8_t *)&F.l3);
        void * t82 = gm_l2;
        uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)t82) + 32) + 8));
        uint64_t t84 = gm_l4;
        uint64_t x87 = t83;
        uint64_t r85 = (uint64_t)(x87 - t84); bool o86 = r85 > x87;
        if (o86) gm_trap("integer overflow in `-`", gm_srcstmd1b5da98l, 299, 83);
        uint64_t t88 = r85;
        gm_t4ce0jd3tdro4 t89;
        GM_ST(uint64_t, ((uint8_t *)&t89 + 0), t88);
        gm_b16_8 t90 = gm_f_format_06lg16a((void *)NULL, cx, NULL, t89);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
        gm_b0_1 t92 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t81, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t93 = gm_l0;
        gm_b0_1 t94 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t93, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l3)));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_report_trap_1kollts_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_report_trap_1kollts F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    void * gm_l2; /* t */
    uint64_t gm_l4; /* shown */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t9d4sf0vqn7dt gm_l7; /* c */
    gm_b16_8 gm_l8; /* name */
    gm_b16_8 gm_l9; /* what */
    GM_STACK_CHECK(&F, 1057u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l10;
    gm_th2lqbo77pvsc gm_l11;
    {
        void * t11 = gm_l1;
        gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t11) + 72));
        void * t13 = gm_l2;
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)t13));
        gm_tnpifv20irnph t15;
        GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t14);
        gm_b16_8 t16 = gm_f_format_uthdi26_sso7d0d((void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
        gm_t4gut2c9fj1kt t18;
        gm_f_error_s6hn871_sso7d0d((void *)&t18, (void *)NULL, cx, NULL, t12, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t18;
    }
    {
        {
            void * t19 = gm_l2;
            gm_tl874t2atnlh3 t20 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t19) + 16));
            gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
            uint8_t t22 = (!gm_eqff85ac10o3(((uint8_t *)&t20), ((uint8_t *)&t21)));
            if (!t22) {
                goto gm_lb2;
            }
            void * t23 = gm_l2;
            gm_tl874t2atnlh3 t24 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t23) + 16));
            void * t25 = gm_l1;
            gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t25) + 72));
            uint8_t t27 = (!gm_eqff85ac10o3(((uint8_t *)&t24), ((uint8_t *)&t26)));
            if (!t27) {
                goto gm_lb2;
            }
            void * t28 = (void *)((uint8_t *)&F.l3);
            void * t29 = gm_l2;
            gm_tl874t2atnlh3 t30 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t29) + 16));
            gm_b16_8 t31;
            GM_ST(void *, (uint8_t *)&t31, (void *)(gm_ss75kiikq7m3h));
            GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(27));
            gm_b0_1 t32 = gm_f_add_label_50fj7vv_sso7d0d((void *)NULL, cx, NULL, t28, t30, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_l4 = ((uint64_t)12ULL);
    void * t33 = gm_l2;
    void * t34 = GM_LD(void *, (((uint8_t *)t33) + 32));
    uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 32) + 8));
    void * t36 = gm_l2;
    uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t36) + 32) + 8));
    uint64_t t38 = gm_l4;
    uint64_t t39 = (t37 < t38 ? t37 : t38);
    uint64_t t40 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t41 = (uintptr_t)t39;
    if (t40 > t41 || t41 > (uintptr_t)t35) gm_trap_slice(t40, t41, t35, gm_srcstmd1b5da98l, 294, 14);
    uint64_t t42 = ((uintptr_t)t39) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t43;
    GM_ST(void *, (uint8_t *)&t43, (void *)(((uint8_t *)t34 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(t42));
    gm_l5 = t43;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t44 = gm_l6;
            uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t46 = (t44 < t45);
            if (!t46) {
                goto gm_lb3;
            }
            {
                void * t47 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t49 = gm_l6;
                {
                    {
                        gm_t9d4sf0vqn7dt t50 = GM_LD(gm_t9d4sf0vqn7dt, (((uint8_t *)t47) + (uintptr_t)t49 * 16));
                        gm_l7 = t50;
                        gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 4));
                        gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        uint8_t t53 = (gm_eqff85ac10o3(((uint8_t *)&t51), ((uint8_t *)&t52)));
                        if (t53) {
                            gm_l10 = ((uint8_t)1);
                        } else {
                            gm_tl874t2atnlh3 t54 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 4));
                            void * t55 = gm_l1;
                            gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 72));
                            uint8_t t57 = (gm_eqff85ac10o3(((uint8_t *)&t54), ((uint8_t *)&t56)));
                            gm_l10 = t57;
                        }
                        uint8_t t58 = gm_l10;
                        if (t58) {
                            goto gm_lb5;
                        }
                        {
                            {
                                void * t59 = gm_l0;
                                uint32_t t60 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
                                gm_f_backtrace_name_of_aa66v2g_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t59, t60);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
                                if (!t61) {
                                    goto gm_lb9;
                                }
                                gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
                                gm_l8 = t62;
                                gm_b16_8 t63 = gm_l8;
                                gm_tnpifv20irnph t64;
                                GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t63);
                                gm_b16_8 t65 = gm_f_format_h4jcodi_sso7d0d((void *)NULL, cx, NULL, t64);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
                                gm_l9 = t66;
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_b16_8 t67;
                            GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sblodmj4vs4nd));
                            GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(23));
                            gm_l9 = t67;
                        }
gm_lb8:;
                        void * t68 = (void *)((uint8_t *)&F.l3);
                        gm_tl874t2atnlh3 t69 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 4));
                        gm_b16_8 t70 = gm_l9;
                        gm_tnpifv20irnph t71;
                        GM_ST(gm_b16_8, ((uint8_t *)&t71 + 0), t70);
                        gm_b16_8 t72 = gm_f_format_80i8qff_sso7d0d((void *)NULL, cx, NULL, t71);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                        gm_b0_1 t74 = gm_f_add_label_50fj7vv_sso7d0d((void *)NULL, cx, NULL, t68, t69, t73);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcstmd1b5da98l, 294, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t75 = gm_l6;
            uint64_t t76 = (uint64_t)((uint64_t)t75 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t76;
        }
    }
gm_lb3:;
    void * t77 = gm_l2;
    uint64_t t78 = GM_LD(uint64_t, ((((uint8_t *)t77) + 32) + 8));
    uint64_t t79 = gm_l4;
    uint8_t t80 = (t78 > t79);
    if (t80) {
        void * t81 = (void *)((uint8_t *)&F.l3);
        void * t82 = gm_l2;
        uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)t82) + 32) + 8));
        uint64_t t84 = gm_l4;
        uint64_t x87 = t83;
        uint64_t r85 = (uint64_t)(x87 - t84); bool o86 = r85 > x87;
        if (o86) gm_trap("integer overflow in `-`", gm_srcstmd1b5da98l, 299, 83);
        uint64_t t88 = r85;
        gm_t4ce0jd3tdro4 t89;
        GM_ST(uint64_t, ((uint8_t *)&t89 + 0), t88);
        gm_b16_8 t90 = gm_f_format_06lg16a_sso7d0d((void *)NULL, cx, NULL, t89);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
        gm_b0_1 t92 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t81, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t93 = gm_l0;
        gm_b0_1 t94 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t93, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l3)));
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
inline __attribute__((aligned(4))) void * gm_f_static_assert_k8dt551(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_static_assert_k8dt551 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l7; /* ex */
    gm_th2lqbo77pvsc gm_l8; /* msg */
    uint32_t gm_l10; /* id */
    GM_STACK_CHECK(&F, 657u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l11;
    {
        memset(&F.l4, 0, sizeof F.l4);
    }
    {
        {
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t7 = (t6 > ((uint64_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            {
                void * t8 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t8) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
                if (!t11) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l5), ((((uint8_t *)t8) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
            }
            {
                gm_t5si4verbkncp t12 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l5));
                GM_ST(uint8_t, (uint8_t *)&F.l4 + 97, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l4 + 98, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l4 + 100, 0);
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l4), t12);
                ((uint8_t *)&F.l4)[96] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    uint8_t t13 = (uint8_t)((((uint8_t *)&F.l4))[96] != 0);
    if (t13) {
        memmove(((uint8_t *)&F.l6), ((uint8_t *)&F.l4), 96);
    } else {
        void * t14 = gm_l0;
        gm_tl874t2atnlh3 t15 = gm_l3;
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(gm_so0m8vf92uemo));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(65));
        gm_b0_1 t17 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t14, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t18 = gm_l0;
    uint64_t t19 = gm_l1;
    void * t20 = (void *)((uint8_t *)&F.l6);
    void * t21 = gm_l0;
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_t88rcucg1b7uk t23 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tkn42u7na3t81 t24;
    GM_ST(uint8_t, (uint8_t *)&t24 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t24 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t24), t23);
    ((uint8_t *)&t24)[4] = 1;
    void * t25 = gm_f_check_const_expr_2ot4q9v((void *)NULL, cx, NULL, t18, t19, t20, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t25;
    uint8_t t26 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l11)) != 0);
    if (t26) {
        void * t27 = GM_LD(void *, ((uint8_t *)&gm_l11));
        gm_l7 = t27;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        memset(&gm_l8, 0, sizeof gm_l8);
    }
    {
        {
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t29 = (t28 > ((uint64_t)1ULL));
            if (!t29) {
                goto gm_lb4;
            }
            {
                void * t30 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t30) + (uintptr_t)((uint64_t)1ULL) * 152) + 0));
                uint8_t t33 = (uint8_t)(t32 == ((uint8_t)0ULL));
                if (!t33) {
                    goto gm_lb4;
                }
                memmove(((uint8_t *)&F.l9), ((((uint8_t *)t30) + (uintptr_t)((uint64_t)1ULL) * 152) + 8), 96);
            }
            {
                void * t34 = gm_l0;
                uint64_t t35 = gm_l1;
                void * t36 = (void *)((uint8_t *)&F.l9);
                gm_f_const_string_jdjj62s((void *)&gm_l8, (void *)NULL, cx, NULL, t34, t35, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t37 = gm_l0;
    void * t38 = gm_l7;
    uint8_t t39 = gm_f_depends_on_params_khui57h(t37, t38);
    if (t39) {
        void * t40 = gm_l0;
        uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t40) + 2848) + 8));
        if (!((uint64_t)(t41) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcstmd1b5da98l, 495, 15);
        uint32_t t42 = (uint32_t)t41;
        gm_l10 = t42;
        {
            void * t43 = gm_l0;
            void * t44 = (void *)(((uint8_t *)t43) + 2848);
            gm_b0_1 t45 = gm_f_push_0rapspb((void *)NULL, cx, NULL, t44, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t46 = gm_l0;
            void * t47 = (void *)(((uint8_t *)t46) + 8);
            gm_t88rcucg1b7uk t48 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t49 = gm_l10;
            void * t50 = gm_l7;
            gm_t15hmfia7l7vj t51;
            GM_ST(uint8_t, (uint8_t *)&t51 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t51 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t51 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)88ULL));
            GM_ST(uint32_t, ((uint8_t *)&t51 + 4), t49);
            gm_b16_8 t52 = gm_f_one_expr_q6kn0hn((void *)NULL, cx, NULL, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tljc3t68rn7vt t53;
            GM_ST(uint32_t, (uint8_t *)&t53 + 12, 0);
            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t53 + 0), t51);
            GM_ST(gm_b16_8, ((uint8_t *)&t53 + 16), t52);
            gm_tl874t2atnlh3 t54 = gm_l3;
            gm_t2utdmquh0c0o t55;
            GM_ST(uint8_t, (uint8_t *)&t55 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t55 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t55 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t55 + 40, 0);
            GM_ST(uint64_t, (uint8_t *)&t55 + 48, 0);
            GM_ST(uint64_t, (uint8_t *)&t55 + 56, 0);
            GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)34ULL));
            GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t55 + 8), t53);
            void * t56 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t48, &t55, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t56;
            goto gm_fret;
        }
    }
    {
        void * t57 = gm_l0;
        void * t58 = gm_l7;
        gm_tl874t2atnlh3 t59 = gm_l3;
        gm_toceffb697p0u t60;
        memset(&t60, 0, sizeof t60);
        gm_b0_1 t61 = gm_f_check_static_assert_s4f7i6i((void *)NULL, cx, NULL, t57, t58, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l8)), t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    F.ret = ((void *)0);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_static_assert_k8dt551_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_static_assert_k8dt551 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l7; /* ex */
    gm_th2lqbo77pvsc gm_l8; /* msg */
    uint32_t gm_l10; /* id */
    GM_STACK_CHECK(&F, 657u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l11;
    {
        memset(&F.l4, 0, sizeof F.l4);
    }
    {
        {
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t7 = (t6 > ((uint64_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            {
                void * t8 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t8) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
                if (!t11) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l5), ((((uint8_t *)t8) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
            }
            {
                gm_t5si4verbkncp t12 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l5));
                GM_ST(uint8_t, (uint8_t *)&F.l4 + 97, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l4 + 98, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l4 + 100, 0);
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l4), t12);
                ((uint8_t *)&F.l4)[96] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    uint8_t t13 = (uint8_t)((((uint8_t *)&F.l4))[96] != 0);
    if (t13) {
        memmove(((uint8_t *)&F.l6), ((uint8_t *)&F.l4), 96);
    } else {
        void * t14 = gm_l0;
        gm_tl874t2atnlh3 t15 = gm_l3;
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(gm_so0m8vf92uemo));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(65));
        gm_b0_1 t17 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t14, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t18 = gm_l0;
    uint64_t t19 = gm_l1;
    void * t20 = (void *)((uint8_t *)&F.l6);
    void * t21 = gm_l0;
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_t88rcucg1b7uk t23 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tkn42u7na3t81 t24;
    GM_ST(uint8_t, (uint8_t *)&t24 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t24 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t24), t23);
    ((uint8_t *)&t24)[4] = 1;
    void * t25 = gm_f_check_const_expr_2ot4q9v_sso7d0d((void *)NULL, cx, NULL, t18, t19, t20, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t25;
    uint8_t t26 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l11)) != 0);
    if (t26) {
        void * t27 = GM_LD(void *, ((uint8_t *)&gm_l11));
        gm_l7 = t27;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        memset(&gm_l8, 0, sizeof gm_l8);
    }
    {
        {
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t29 = (t28 > ((uint64_t)1ULL));
            if (!t29) {
                goto gm_lb4;
            }
            {
                void * t30 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t30) + (uintptr_t)((uint64_t)1ULL) * 152) + 0));
                uint8_t t33 = (uint8_t)(t32 == ((uint8_t)0ULL));
                if (!t33) {
                    goto gm_lb4;
                }
                memmove(((uint8_t *)&F.l9), ((((uint8_t *)t30) + (uintptr_t)((uint64_t)1ULL) * 152) + 8), 96);
            }
            {
                void * t34 = gm_l0;
                uint64_t t35 = gm_l1;
                void * t36 = (void *)((uint8_t *)&F.l9);
                gm_f_const_string_jdjj62s_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t34, t35, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t37 = gm_l0;
    void * t38 = gm_l7;
    uint8_t t39 = gm_f_depends_on_params_khui57h(t37, t38);
    if (t39) {
        void * t40 = gm_l0;
        uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t40) + 2848) + 8));
        if (!((uint64_t)(t41) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcstmd1b5da98l, 495, 15);
        uint32_t t42 = (uint32_t)t41;
        gm_l10 = t42;
        {
            void * t43 = gm_l0;
            void * t44 = (void *)(((uint8_t *)t43) + 2848);
            gm_b0_1 t45 = gm_f_push_0rapspb_sso7d0d((void *)NULL, cx, NULL, t44, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t46 = gm_l0;
            void * t47 = (void *)(((uint8_t *)t46) + 8);
            gm_t88rcucg1b7uk t48 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t49 = gm_l10;
            void * t50 = gm_l7;
            gm_t15hmfia7l7vj t51;
            GM_ST(uint8_t, (uint8_t *)&t51 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t51 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t51 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)88ULL));
            GM_ST(uint32_t, ((uint8_t *)&t51 + 4), t49);
            gm_b16_8 t52 = gm_f_one_expr_q6kn0hn_sso7d0d((void *)NULL, cx, NULL, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tljc3t68rn7vt t53;
            GM_ST(uint32_t, (uint8_t *)&t53 + 12, 0);
            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t53 + 0), t51);
            GM_ST(gm_b16_8, ((uint8_t *)&t53 + 16), t52);
            gm_tl874t2atnlh3 t54 = gm_l3;
            gm_t2utdmquh0c0o t55;
            GM_ST(uint8_t, (uint8_t *)&t55 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t55 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t55 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t55 + 40, 0);
            GM_ST(uint64_t, (uint8_t *)&t55 + 48, 0);
            GM_ST(uint64_t, (uint8_t *)&t55 + 56, 0);
            GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)34ULL));
            GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t55 + 8), t53);
            void * t56 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t48, &t55, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t56;
            goto gm_fret;
        }
    }
    {
        void * t57 = gm_l0;
        void * t58 = gm_l7;
        gm_tl874t2atnlh3 t59 = gm_l3;
        gm_toceffb697p0u t60;
        memset(&t60, 0, sizeof t60);
        gm_b0_1 t61 = gm_f_check_static_assert_s4f7i6i_sso7d0d((void *)NULL, cx, NULL, t57, t58, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l8)), t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    F.ret = ((void *)0);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_type_of_expr_l8qm9vv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
