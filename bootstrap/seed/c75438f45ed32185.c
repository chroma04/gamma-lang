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
typedef struct { uint8_t a[8]; } gm_t2doi72kmmlil;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { int64_t f0; uint8_t f1; uint8_t pe[7]; } gm_t913bb735pvt5;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
_Static_assert(sizeof(gm_t2doi72kmmlil) == 8 && _Alignof(gm_t2doi72kmmlil) == 1 && offsetof(gm_t2doi72kmmlil, a) == 0, "layout of `[8]u8`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; gm_tn68el8d14vku v1; gm_tf5srh4mp4b3i v2; uint8_t v3; void * v4; uint32_t v5; } f1; } gm_t76123gfet73g;
_Static_assert(sizeof(gm_t913bb735pvt5) == 16 && _Alignof(gm_t913bb735pvt5) == 8 && offsetof(gm_t913bb735pvt5, f0) == 0 && offsetof(gm_t913bb735pvt5, f1) == 8, "layout of `?i64`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { void * f0; void * f1; void * f2; gm_b16_8 f3; void * f4; uint32_t f5; uint32_t f6; uint64_t f7; uint32_t f8; uint32_t f9; gm_t2doi72kmmlil f10; gm_t2lqu8jsj511d f11; uint64_t f12; uint64_t f13; } gm_tu2eo475r22vk;
_Static_assert(sizeof(gm_t76123gfet73g) == 24 && _Alignof(gm_t76123gfet73g) == 8 && offsetof(gm_t76123gfet73g, f0) == 0 && offsetof(gm_t76123gfet73g, f1) == 8, "layout of `Flow`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; uint64_t v1; } f1; } gm_t833u93mr4iob;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; } f1; } gm_tcfa6l7reoosn;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; void * v1; } f1; } gm_tqheog0s00pcc;
_Static_assert(sizeof(gm_tu2eo475r22vk) == 112 && _Alignof(gm_tu2eo475r22vk) == 8 && offsetof(gm_tu2eo475r22vk, f0) == 0 && offsetof(gm_tu2eo475r22vk, f1) == 8 && offsetof(gm_tu2eo475r22vk, f2) == 16 && offsetof(gm_tu2eo475r22vk, f3) == 24 && offsetof(gm_tu2eo475r22vk, f4) == 40 && offsetof(gm_tu2eo475r22vk, f5) == 48 && offsetof(gm_tu2eo475r22vk, f6) == 52 && offsetof(gm_tu2eo475r22vk, f7) == 56 && offsetof(gm_tu2eo475r22vk, f8) == 64 && offsetof(gm_tu2eo475r22vk, f9) == 68 && offsetof(gm_tu2eo475r22vk, f10) == 72 && offsetof(gm_tu2eo475r22vk, f11) == 80 && offsetof(gm_tu2eo475r22vk, f12) == 96 && offsetof(gm_tu2eo475r22vk, f13) == 104, "layout of `CallRec`");
_Static_assert(sizeof(gm_t833u93mr4iob) == 32 && _Alignof(gm_t833u93mr4iob) == 8 && offsetof(gm_t833u93mr4iob, f0) == 0 && offsetof(gm_t833u93mr4iob, f1) == 8, "layout of `Flow!u64`");
_Static_assert(sizeof(gm_tcfa6l7reoosn) == 32 && _Alignof(gm_tcfa6l7reoosn) == 8 && offsetof(gm_tcfa6l7reoosn, f0) == 0 && offsetof(gm_tcfa6l7reoosn, f1) == 8, "layout of `Flow!()`");
_Static_assert(sizeof(gm_tqheog0s00pcc) == 32 && _Alignof(gm_tqheog0s00pcc) == 8 && offsetof(gm_tqheog0s00pcc, f0) == 0 && offsetof(gm_tqheog0s00pcc, f1) == 8, "layout of `Flow!^CallRec`");
struct gm_fr_arith32_nhlqegp {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_bc_at_91tc4br {
    gm_frame h;
    void * ret;
};
struct gm_fr_bc_pc_vubo137 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_copy_from_f7j6p05 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fat_pnqciib {
    gm_frame h;
    void * ret;
};
struct gm_fr_fill_abmf5g5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_int_to_f64_apv3sst {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ld1_adb1ani {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ld2_gce8h7a {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ld4_lj8nmpt {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ld8_ecs41ho {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ldn_94iknnm {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_lo64_91giin8 {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_mask64_vvoc1f6 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_sext_g6f00aa {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_st1_aqrj474 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_st2_lkdmkcq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_st4_38u38jn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_st8_6aops52 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_stn_cbrtno6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_view_qalkbv1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_vm_consts_1rkbh9t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_vm_pop_3snfhib {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_vm_run_j1mlbuk {
    gm_frame h;
    void * l0; /* m */
    gm_tbl8il92l97ut l1; /* a */
    void * l2; /* body */
    gm_b16_8 l3; /* ret */
    gm_tu2eo475r22vk l4; /* base */
    void * l5; /* cur */
    void * l6; /* regs */
    void * l7; /* bc */
    uint64_t l8; /* pc */
    void * l9; /* ip */
    void * l10; /* e */
    uint8_t l11; /* done */
    void * l12; /* i */
    int64_t l13; /* v */
    int64_t l14; /* v */
    int64_t l15; /* v */
    void * l16; /* <tmp> */
    void * l17; /* p */
    void * l18; /* p */
    void * l19; /* p */
    void * l20; /* p */
    void * l21; /* p */
    void * l22; /* p */
    void * l23; /* p */
    void * l24; /* p */
    uint64_t l25; /* k */
    void * l26; /* p */
    uint64_t l27; /* k */
    void * l28; /* p */
    uint64_t l29; /* q */
    uint64_t l30; /* q */
    uint64_t l31; /* q */
    uint64_t l32; /* q */
    uint64_t l33; /* p */
    uint64_t l34; /* low */
    uint64_t l35; /* q */
    uint64_t l36; /* q */
    int64_t l37; /* x */
    int64_t l38; /* y */
    int64_t l39; /* x */
    int64_t l40; /* y */
    void * l41; /* up */
    uint64_t l42; /* l */
    void * l43; /* up */
    uint64_t l44; /* l */
    uint64_t l45; /* v */
    uint64_t l46; /* lo */
    uint64_t l47; /* hi */
    uint8_t l48; /* pb */
    uint64_t l49; /* hi */
    void * l50; /* p */
    void * l51; /* p */
    uint64_t l52; /* k */
    uint64_t l53; /* v */
    void * l54; /* p */
    uint64_t l55; /* next */
    void * l56; /* fr */
    gm_tbl8il92l97ut l57; /* act */
    gm_t833u93mr4iob l58; /* res */
    gm_t76123gfet73g l59; /* f */
    gm_t76123gfet73g l60; /* f */
    uint64_t l61;
    gm_t913bb735pvt5 l62;
    gm_t913bb735pvt5 l63;
    gm_t913bb735pvt5 l64;
    uint64_t l65;
    gm_tf5srh4mp4b3i l66;
    uint64_t l67;
    gm_tf5srh4mp4b3i l68;
    uint64_t l69;
    gm_tf5srh4mp4b3i l70;
    uint64_t l71;
    gm_tf5srh4mp4b3i l72;
    uint64_t l73;
    gm_tf5srh4mp4b3i l74;
    uint64_t l75;
    gm_tf5srh4mp4b3i l76;
    uint64_t l77;
    gm_tf5srh4mp4b3i l78;
    uint64_t l79;
    gm_tf5srh4mp4b3i l80;
    uint64_t l81;
    gm_tf5srh4mp4b3i l82;
    uint64_t l83;
    uint64_t l84;
    uint64_t l85;
    uint64_t l86;
    uint64_t l87;
    uint64_t l88;
    uint64_t l89;
    uint64_t l90;
    uint64_t l91;
    uint64_t l92;
    uint64_t l93;
    void * l94;
    void * l95;
    void * l96;
    void * l97;
    void * l98;
    void * l99;
    void * l100;
    void * l101;
    void * l102;
    void * l103;
    uint8_t l104;
    uint8_t l105;
    uint8_t l106;
    uint8_t l107;
    void * l108;
    uint8_t l109;
    void * l110;
    uint8_t l111;
    uint8_t l112;
    uint8_t l113;
    uint8_t l114;
    uint8_t l115;
    void * l116;
    void * l117;
    void * l118;
    void * l119;
    uint8_t l120;
    gm_tqheog0s00pcc l121;
    uint8_t l122;
    gm_tqheog0s00pcc l123;
    uint64_t l124;
    gm_tqheog0s00pcc l125;
    uint64_t l126;
    gm_t833u93mr4iob l127;
    gm_tqheog0s00pcc l128;
    uint8_t l129;
    gm_tqheog0s00pcc l130;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_vm_tick_fast_qq2fddh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_vm_view_fo2var1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_wr_word_npte9fs {
    gm_frame h;
    gm_b0_1 ret;
};
GM_NOINLINE int gm_c_vm_run_j1mlbuk_2288(struct gm_fr_vm_run_j1mlbuk *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_arith32_nhlqegp(uint8_t a0, uint8_t a1, uint8_t a2, uint32_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_bc_at_91tc4br(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_bc_pc_vubo137(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_fat_pnqciib(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_int_to_f64_apv3sst(uint8_t a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld1_adb1ani(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld2_gce8h7a(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld4_lj8nmpt(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld8_ecs41ho(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ldn_94iknnm(void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline int64_t gm_f_lo64_91giin8(uint32_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_mask64_vvoc1f6(uint32_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline int64_t gm_f_sext_g6f00aa(uint64_t a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st1_aqrj474(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st2_lkdmkcq(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st4_38u38jn(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st8_6aops52(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_stn_cbrtno6(void * a0, uint8_t a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_trap_qh84l9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_vm_consts_1rkbh9t(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((noinline)) gm_b0_1 gm_f_vm_drop_locals_63aeq2c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_vm_framed_2rvc146(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, uint64_t a4);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_vm_free_3sul3fv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3, uint64_t a4, gm_b16_8 a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_vm_pop_3snfhib(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((noinline)) void * gm_f_vm_push_2g99aig(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint32_t a3);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_vm_raise_ukgt13n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_vm_ret_ng182f0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_vm_return_qeo1dqj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, uint32_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_vm_run_j1mlbuk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_vm_tick_fast_qq2fddh(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_vm_view_fo2var1(void * a0, uint64_t a1, uint64_t a2, uint64_t a3, uint8_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_wr_word_npte9fs(void * a0, gm_b16_8 a1, uint64_t a2);
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const uint8_t gm_s588gr73ph5f5[45];
extern const uint8_t gm_sqofr58g480ri[39];
extern const char gm_src6unagr666v56[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcgc0h5so8ul3j[];
extern const char gm_srch12rfrebvus5[];
extern const char gm_srcnqtpfma6qe4a[];
extern const char gm_srcortc7ha7mjs2[];
extern const char gm_srcq7ohh8h77bn7[];
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_arith32_nhlqegp(uint8_t a0, uint8_t a1, uint8_t a2, uint32_t a3, uint64_t a4, uint64_t a5) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_arith32_nhlqegp F;
    uint8_t gm_l0; /* op */
    uint8_t gm_l1; /* signed */
    uint8_t gm_l2; /* wrap */
    uint32_t gm_l3; /* bits */
    uint64_t gm_l4; /* p */
    uint64_t gm_l5; /* q */
    uint64_t gm_l6; /* mask */
    int64_t gm_l7; /* x */
    int64_t gm_l8; /* y */
    int64_t gm_l9; /* v */
    uint64_t gm_l10; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 531u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    int64_t gm_l11;
    uint64_t gm_l12;
    uint8_t gm_l13;
    uint32_t t6 = gm_l3;
    uint64_t t7 = gm_f_mask64_vvoc1f6(t6);
    gm_l6 = t7;
    uint8_t t8 = gm_l1;
    if (t8) {
        uint64_t t9 = gm_l4;
        uint32_t t10 = gm_l3;
        int64_t t11 = gm_f_sext_g6f00aa(t9, t10);
        gm_l7 = t11;
        uint64_t t12 = gm_l5;
        uint32_t t13 = gm_l3;
        int64_t t14 = gm_f_sext_g6f00aa(t12, t13);
        gm_l8 = t14;
        uint8_t t15 = gm_l0;
        uint8_t t16 = ((t15 == ((uint8_t)0ULL)));
        if (t16) {
            int64_t t17 = gm_l7;
            int64_t t18 = gm_l8;
            int64_t t19 = (int64_t)((uint64_t)t17 + (uint64_t)t18);
            gm_l9 = t19;
        } else {
            uint8_t t20 = gm_l0;
            uint8_t t21 = ((t20 == ((uint8_t)1ULL)));
            if (t21) {
                int64_t t22 = gm_l7;
                int64_t t23 = gm_l8;
                int64_t t24 = (int64_t)((uint64_t)t22 - (uint64_t)t23);
                gm_l11 = t24;
            } else {
                int64_t t25 = gm_l7;
                int64_t t26 = gm_l8;
                int64_t t27 = (int64_t)((uint64_t)t25 * (uint64_t)t26);
                gm_l11 = t27;
            }
            int64_t t28 = gm_l11;
            gm_l9 = t28;
        }
        {
            {
                uint8_t t29 = gm_l2;
                uint8_t t30 = (uint8_t)!t29;
                if (!t30) {
                    goto gm_lb2;
                }
                int64_t t31 = gm_l9;
                uint64_t t32;
                memset(&t32, 0, sizeof t32); memcpy(&t32, ((uint8_t *)&t31), sizeof t32 < 8 ? sizeof t32 : 8);
                uint32_t t33 = gm_l3;
                int64_t t34 = gm_f_sext_g6f00aa(t32, t33);
                int64_t t35 = gm_l9;
                uint8_t t36 = (!(t34 == t35));
                if (!t36) {
                    goto gm_lb2;
                }
                gm_tf5srh4mp4b3i t37;
                memset(&t37, 0, sizeof t37);
                F.ret = t37;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        int64_t t38 = gm_l9;
        uint64_t t39;
        memset(&t39, 0, sizeof t39); memcpy(&t39, ((uint8_t *)&t38), sizeof t39 < 8 ? sizeof t39 : 8);
        uint64_t t40 = gm_l6;
        uint64_t t41 = (uint64_t)(t39 & t40);
        gm_tf5srh4mp4b3i t42;
        GM_ST(uint8_t, (uint8_t *)&t42 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t42 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t42 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t42), t41);
        ((uint8_t *)&t42)[8] = 1;
        F.ret = t42;
        goto gm_fret;
    }
    uint8_t t43 = gm_l0;
    uint8_t t44 = ((t43 == ((uint8_t)0ULL)));
    if (t44) {
        uint64_t t45 = gm_l4;
        uint64_t t46 = gm_l5;
        uint64_t t47 = (uint64_t)((uint64_t)t45 + (uint64_t)t46);
        gm_l10 = t47;
    } else {
        uint8_t t48 = gm_l0;
        uint8_t t49 = ((t48 == ((uint8_t)1ULL)));
        if (t49) {
            uint64_t t50 = gm_l4;
            uint64_t t51 = gm_l5;
            uint64_t t52 = (uint64_t)((uint64_t)t50 - (uint64_t)t51);
            gm_l12 = t52;
        } else {
            uint64_t t53 = gm_l4;
            uint64_t t54 = gm_l5;
            uint64_t t55 = (uint64_t)((uint64_t)t53 * (uint64_t)t54);
            gm_l12 = t55;
        }
        uint64_t t56 = gm_l12;
        gm_l10 = t56;
    }
    {
        {
            uint8_t t57 = gm_l2;
            uint8_t t58 = (uint8_t)!t57;
            if (!t58) {
                goto gm_lb4;
            }
            uint8_t t59 = gm_l0;
            uint8_t t60 = ((t59 == ((uint8_t)1ULL)));
            if (t60) {
                uint64_t t61 = gm_l4;
                uint64_t t62 = gm_l5;
                uint8_t t63 = (t61 < t62);
                gm_l13 = t63;
            } else {
                uint64_t t64 = gm_l10;
                uint64_t t65 = gm_l6;
                uint8_t t66 = (t64 > t65);
                gm_l13 = t66;
            }
            uint8_t t67 = gm_l13;
            if (!t67) {
                goto gm_lb4;
            }
            gm_tf5srh4mp4b3i t68;
            memset(&t68, 0, sizeof t68);
            F.ret = t68;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    uint64_t t69 = gm_l10;
    uint64_t t70 = gm_l6;
    uint64_t t71 = (uint64_t)(t69 & t70);
    gm_tf5srh4mp4b3i t72;
    GM_ST(uint8_t, (uint8_t *)&t72 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t72 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t72 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t72), t71);
    ((uint8_t *)&t72)[8] = 1;
    F.ret = t72;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_bc_at_91tc4br(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bc_at_91tc4br F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* k */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    void * t4 = (void *)(((uint8_t *)t2) + (uintptr_t)t3 * 16);
    void * t5 = t4;
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_bc_pc_vubo137(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bc_pc_vubo137 F;
    void * gm_l0; /* start */
    void * gm_l1; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l1;
    uint64_t t3 = (uintptr_t)t2;
    void * t4 = gm_l0;
    uint64_t t5 = (uintptr_t)t4;
    uint64_t x8 = t3;
    uint64_t r6 = (uint64_t)(x8 - t5); bool o7 = r6 > x8;
    if (o7) gm_trap("integer overflow in `-`", gm_src6unagr666v56, 603, 50);
    uint64_t t9 = r6;
    if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_src6unagr666v56, 603, 49);
    uint64_t t10 = (uint64_t)(t9 / ((uint64_t)16ULL));
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_fat_pnqciib(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fat_pnqciib F;
    void * gm_l0; /* regs */
    uint64_t gm_l1; /* o */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = t2;
    uint64_t t4 = gm_l1;
    void * t5 = (void *)(((uint8_t *)t3) + (uintptr_t)t4 * 1);
    void * t6 = t5;
    F.ret = t6;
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
inline __attribute__((aligned(4))) uint64_t gm_f_int_to_f64_apv3sst(uint8_t a0, uint32_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_int_to_f64_apv3sst F;
    uint8_t gm_l0; /* signed */
    uint32_t gm_l1; /* bits */
    uint64_t gm_l2; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 106u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t gm_l3;
    uint8_t t2 = gm_l0;
    if (t2) {
        uint64_t t3 = gm_l2;
        uint32_t t4 = gm_l1;
        int64_t t5 = gm_f_sext_g6f00aa(t3, t4);
        double t6 = (double)(t5);
        uint64_t t7;
        memset(&t7, 0, sizeof t7); memcpy(&t7, ((uint8_t *)&t6), sizeof t7 < 8 ? sizeof t7 : 8);
        gm_l3 = t7;
    } else {
        uint64_t t8 = gm_l2;
        double t9 = (double)(t8);
        uint64_t t10;
        memset(&t10, 0, sizeof t10); memcpy(&t10, ((uint8_t *)&t9), sizeof t10 < 8 ? sizeof t10 : 8);
        gm_l3 = t10;
    }
    uint64_t t11 = gm_l3;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld1_adb1ani(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ld1_adb1ani F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint64_t t4 = (uint64_t)t3;
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld2_gce8h7a(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ld2_gce8h7a F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint64_t t4 = (uint64_t)t3;
    void * t5 = gm_l0;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1));
    uint64_t t7 = (uint64_t)t6;
    unsigned __int128 n8 = (unsigned __int128)((uint64_t)8ULL);
    if (n8 >= 64) gm_trap_shift((uint64_t)n8, "u64", gm_src6unagr666v56, 270, 50);
    uint64_t r9 = (uint64_t)((uint64_t)t7 << (int)n8);
    bool o10 = (uint64_t)(r9 >> (int)n8) != t7;
    if (o10) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 270, 50);
    uint64_t t11 = r9;
    uint64_t t12 = (uint64_t)(t4 | t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld4_lj8nmpt(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ld4_lj8nmpt F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint64_t t4 = (uint64_t)t3;
    void * t5 = gm_l0;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1));
    uint64_t t7 = (uint64_t)t6;
    unsigned __int128 n8 = (unsigned __int128)((uint64_t)8ULL);
    if (n8 >= 64) gm_trap_shift((uint64_t)n8, "u64", gm_src6unagr666v56, 273, 50);
    uint64_t r9 = (uint64_t)((uint64_t)t7 << (int)n8);
    bool o10 = (uint64_t)(r9 >> (int)n8) != t7;
    if (o10) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 273, 50);
    uint64_t t11 = r9;
    uint64_t t12 = (uint64_t)(t4 | t11);
    void * t13 = gm_l0;
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)((uint64_t)2ULL) * 1));
    uint64_t t15 = (uint64_t)t14;
    unsigned __int128 n16 = (unsigned __int128)((uint64_t)16ULL);
    if (n16 >= 64) gm_trap_shift((uint64_t)n16, "u64", gm_src6unagr666v56, 273, 69);
    uint64_t r17 = (uint64_t)((uint64_t)t15 << (int)n16);
    bool o18 = (uint64_t)(r17 >> (int)n16) != t15;
    if (o18) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 273, 69);
    uint64_t t19 = r17;
    uint64_t t20 = (uint64_t)(t12 | t19);
    void * t21 = gm_l0;
    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)((uint64_t)3ULL) * 1));
    uint64_t t23 = (uint64_t)t22;
    unsigned __int128 n24 = (unsigned __int128)((uint64_t)24ULL);
    if (n24 >= 64) gm_trap_shift((uint64_t)n24, "u64", gm_src6unagr666v56, 273, 89);
    uint64_t r25 = (uint64_t)((uint64_t)t23 << (int)n24);
    bool o26 = (uint64_t)(r25 >> (int)n24) != t23;
    if (o26) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 273, 89);
    uint64_t t27 = r25;
    uint64_t t28 = (uint64_t)(t20 | t27);
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld8_ecs41ho(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ld8_ecs41ho F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint64_t t4 = (uint64_t)t3;
    void * t5 = gm_l0;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1));
    uint64_t t7 = (uint64_t)t6;
    unsigned __int128 n8 = (unsigned __int128)((uint64_t)8ULL);
    if (n8 >= 64) gm_trap_shift((uint64_t)n8, "u64", gm_src6unagr666v56, 276, 50);
    uint64_t r9 = (uint64_t)((uint64_t)t7 << (int)n8);
    bool o10 = (uint64_t)(r9 >> (int)n8) != t7;
    if (o10) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 50);
    uint64_t t11 = r9;
    uint64_t t12 = (uint64_t)(t4 | t11);
    void * t13 = gm_l0;
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)((uint64_t)2ULL) * 1));
    uint64_t t15 = (uint64_t)t14;
    unsigned __int128 n16 = (unsigned __int128)((uint64_t)16ULL);
    if (n16 >= 64) gm_trap_shift((uint64_t)n16, "u64", gm_src6unagr666v56, 276, 69);
    uint64_t r17 = (uint64_t)((uint64_t)t15 << (int)n16);
    bool o18 = (uint64_t)(r17 >> (int)n16) != t15;
    if (o18) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 69);
    uint64_t t19 = r17;
    uint64_t t20 = (uint64_t)(t12 | t19);
    void * t21 = gm_l0;
    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)((uint64_t)3ULL) * 1));
    uint64_t t23 = (uint64_t)t22;
    unsigned __int128 n24 = (unsigned __int128)((uint64_t)24ULL);
    if (n24 >= 64) gm_trap_shift((uint64_t)n24, "u64", gm_src6unagr666v56, 276, 89);
    uint64_t r25 = (uint64_t)((uint64_t)t23 << (int)n24);
    bool o26 = (uint64_t)(r25 >> (int)n24) != t23;
    if (o26) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 89);
    uint64_t t27 = r25;
    uint64_t t28 = (uint64_t)(t20 | t27);
    void * t29 = gm_l0;
    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t29) + (uintptr_t)((uint64_t)4ULL) * 1));
    uint64_t t31 = (uint64_t)t30;
    unsigned __int128 n32 = (unsigned __int128)((uint64_t)32ULL);
    if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_src6unagr666v56, 276, 109);
    uint64_t r33 = (uint64_t)((uint64_t)t31 << (int)n32);
    bool o34 = (uint64_t)(r33 >> (int)n32) != t31;
    if (o34) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 109);
    uint64_t t35 = r33;
    uint64_t t36 = (uint64_t)(t28 | t35);
    void * t37 = gm_l0;
    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)t37) + (uintptr_t)((uint64_t)5ULL) * 1));
    uint64_t t39 = (uint64_t)t38;
    unsigned __int128 n40 = (unsigned __int128)((uint64_t)40ULL);
    if (n40 >= 64) gm_trap_shift((uint64_t)n40, "u64", gm_src6unagr666v56, 276, 129);
    uint64_t r41 = (uint64_t)((uint64_t)t39 << (int)n40);
    bool o42 = (uint64_t)(r41 >> (int)n40) != t39;
    if (o42) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 129);
    uint64_t t43 = r41;
    uint64_t t44 = (uint64_t)(t36 | t43);
    void * t45 = gm_l0;
    uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)t45) + (uintptr_t)((uint64_t)6ULL) * 1));
    uint64_t t47 = (uint64_t)t46;
    unsigned __int128 n48 = (unsigned __int128)((uint64_t)48ULL);
    if (n48 >= 64) gm_trap_shift((uint64_t)n48, "u64", gm_src6unagr666v56, 276, 149);
    uint64_t r49 = (uint64_t)((uint64_t)t47 << (int)n48);
    bool o50 = (uint64_t)(r49 >> (int)n48) != t47;
    if (o50) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 149);
    uint64_t t51 = r49;
    uint64_t t52 = (uint64_t)(t44 | t51);
    void * t53 = gm_l0;
    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)t53) + (uintptr_t)((uint64_t)7ULL) * 1));
    uint64_t t55 = (uint64_t)t54;
    unsigned __int128 n56 = (unsigned __int128)((uint64_t)56ULL);
    if (n56 >= 64) gm_trap_shift((uint64_t)n56, "u64", gm_src6unagr666v56, 276, 169);
    uint64_t r57 = (uint64_t)((uint64_t)t55 << (int)n56);
    bool o58 = (uint64_t)(r57 >> (int)n56) != t55;
    if (o58) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 169);
    uint64_t t59 = r57;
    uint64_t t60 = (uint64_t)(t52 | t59);
    F.ret = t60;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ldn_94iknnm(void * a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ldn_94iknnm F;
    void * gm_l0; /* p */
    uint8_t gm_l1; /* size */
    GM_STACK_CHECK_SHALLOW(&F, 143u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    uint64_t gm_l3;
    uint64_t gm_l4;
    uint8_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint8_t)8ULL)));
    if (t3) {
        void * t4 = gm_l0;
        uint64_t t5 = gm_f_ld8_ecs41ho(t4);
        gm_l2 = t5;
    } else {
        uint8_t t6 = gm_l1;
        uint8_t t7 = ((t6 == ((uint8_t)4ULL)));
        if (t7) {
            void * t8 = gm_l0;
            uint64_t t9 = gm_f_ld4_lj8nmpt(t8);
            gm_l3 = t9;
        } else {
            uint8_t t10 = gm_l1;
            uint8_t t11 = ((t10 == ((uint8_t)1ULL)));
            if (t11) {
                void * t12 = gm_l0;
                uint64_t t13 = gm_f_ld1_adb1ani(t12);
                gm_l4 = t13;
            } else {
                void * t14 = gm_l0;
                uint64_t t15 = gm_f_ld2_gce8h7a(t14);
                gm_l4 = t15;
            }
            uint64_t t16 = gm_l4;
            gm_l3 = t16;
        }
        uint64_t t17 = gm_l3;
        gm_l2 = t17;
    }
    uint64_t t18 = gm_l2;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline int64_t gm_f_lo64_91giin8(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lo64_91giin8 F;
    uint32_t gm_l0; /* bits */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t gm_l1;
    uint32_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint32_t)64ULL));
    if (t3) {
        gm_l1 = ((int64_t)(-9223372036854775807LL - 1));
    } else {
        uint64_t t4 = (uint64_t)~((uint64_t)0ULL);
        uint32_t t5 = gm_l0;
        uint32_t t6 = (uint32_t)((uint32_t)t5 - (uint32_t)((uint32_t)1ULL));
        uint64_t t7 = (uint64_t)t6;
        unsigned __int128 n8 = (unsigned __int128)t7;
        if (n8 >= 64) gm_trap_shift((uint64_t)n8, "u64", gm_srch12rfrebvus5, 23, 72);
        uint64_t t9 = (uint64_t)((uint64_t)t4 << (int)n8);
        int64_t t10;
        memset(&t10, 0, sizeof t10); memcpy(&t10, ((uint8_t *)&t9), sizeof t10 < 8 ? sizeof t10 : 8);
        gm_l1 = t10;
    }
    int64_t t11 = gm_l1;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_mask64_vvoc1f6(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mask64_vvoc1f6 F;
    uint32_t gm_l0; /* bits */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l1;
    uint32_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint32_t)64ULL));
    if (t3) {
        uint64_t t4 = (uint64_t)~((uint64_t)0ULL);
        gm_l1 = t4;
    } else {
        uint32_t t5 = gm_l0;
        uint64_t t6 = (uint64_t)t5;
        unsigned __int128 n7 = (unsigned __int128)t6;
        if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_srch12rfrebvus5, 7, 66);
        uint64_t t8 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n7);
        uint64_t t9 = (uint64_t)((uint64_t)t8 - (uint64_t)((uint64_t)1ULL));
        gm_l1 = t9;
    }
    uint64_t t10 = gm_l1;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline int64_t gm_f_sext_g6f00aa(uint64_t a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sext_g6f00aa F;
    uint64_t gm_l0; /* v */
    uint32_t gm_l1; /* bits */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t gm_l2;
    {
        {
            uint32_t t7 = gm_l1;
            uint8_t t8 = ((t7 == ((uint32_t)8ULL)));
            if (!t8) {
                goto gm_lb2;
            }
            uint64_t t9 = gm_l0;
            uint8_t t10 = (uint8_t)t9;
            int8_t t11;
            memset(&t11, 0, sizeof t11); memcpy(&t11, ((uint8_t *)&t10), sizeof t11 < 1 ? sizeof t11 : 1);
            int64_t t12 = (int64_t)t11;
            gm_l2 = t12;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint32_t t13 = gm_l1;
            uint8_t t14 = ((t13 == ((uint32_t)16ULL)));
            if (!t14) {
                goto gm_lb3;
            }
            uint64_t t15 = gm_l0;
            uint16_t t16 = (uint16_t)t15;
            int16_t t17;
            memset(&t17, 0, sizeof t17); memcpy(&t17, ((uint8_t *)&t16), sizeof t17 < 2 ? sizeof t17 : 2);
            int64_t t18 = (int64_t)t17;
            gm_l2 = t18;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint32_t t19 = gm_l1;
            uint8_t t20 = ((t19 == ((uint32_t)32ULL)));
            if (!t20) {
                goto gm_lb4;
            }
            uint64_t t21 = gm_l0;
            uint32_t t22 = (uint32_t)t21;
            int32_t t23;
            memset(&t23, 0, sizeof t23); memcpy(&t23, ((uint8_t *)&t22), sizeof t23 < 4 ? sizeof t23 : 4);
            int64_t t24 = (int64_t)t23;
            gm_l2 = t24;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint64_t t25 = gm_l0;
            int64_t t26;
            memset(&t26, 0, sizeof t26); memcpy(&t26, ((uint8_t *)&t25), sizeof t26 < 8 ? sizeof t26 : 8);
            gm_l2 = t26;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srch12rfrebvus5, 14, 41);
    }
gm_lb1:;
    int64_t t27 = gm_l2;
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st1_aqrj474(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st1_aqrj474 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    if (!((uint64_t)(t3) <= 255ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 279, 38);
    uint8_t t4 = (uint8_t)t3;
    GM_ST(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1), t4);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st2_lkdmkcq(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st2_lkdmkcq F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint8_t t4 = (uint8_t)t3;
    GM_ST(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1), t4);
    void * t5 = gm_l0;
    uint64_t t6 = gm_l1;
    unsigned __int128 n7 = (unsigned __int128)((uint64_t)8ULL);
    if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_src6unagr666v56, 284, 13);
    uint64_t t8 = (uint64_t)(t6 >> (int)n7);
    uint8_t t9 = (uint8_t)t8;
    GM_ST(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st4_38u38jn(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st4_38u38jn F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint8_t t4 = (uint8_t)t3;
    GM_ST(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1), t4);
    void * t5 = gm_l0;
    uint64_t t6 = gm_l1;
    unsigned __int128 n7 = (unsigned __int128)((uint64_t)8ULL);
    if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_src6unagr666v56, 290, 13);
    uint64_t t8 = (uint64_t)(t6 >> (int)n7);
    uint8_t t9 = (uint8_t)t8;
    GM_ST(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1), t9);
    void * t10 = gm_l0;
    uint64_t t11 = gm_l1;
    unsigned __int128 n12 = (unsigned __int128)((uint64_t)16ULL);
    if (n12 >= 64) gm_trap_shift((uint64_t)n12, "u64", gm_src6unagr666v56, 291, 13);
    uint64_t t13 = (uint64_t)(t11 >> (int)n12);
    uint8_t t14 = (uint8_t)t13;
    GM_ST(uint8_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)2ULL) * 1), t14);
    void * t15 = gm_l0;
    uint64_t t16 = gm_l1;
    unsigned __int128 n17 = (unsigned __int128)((uint64_t)24ULL);
    if (n17 >= 64) gm_trap_shift((uint64_t)n17, "u64", gm_src6unagr666v56, 292, 13);
    uint64_t t18 = (uint64_t)(t16 >> (int)n17);
    uint8_t t19 = (uint8_t)t18;
    GM_ST(uint8_t, (((uint8_t *)t15) + (uintptr_t)((uint64_t)3ULL) * 1), t19);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st8_6aops52(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st8_6aops52 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint8_t t4 = (uint8_t)t3;
    GM_ST(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1), t4);
    void * t5 = gm_l0;
    uint64_t t6 = gm_l1;
    unsigned __int128 n7 = (unsigned __int128)((uint64_t)8ULL);
    if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_src6unagr666v56, 298, 13);
    uint64_t t8 = (uint64_t)(t6 >> (int)n7);
    uint8_t t9 = (uint8_t)t8;
    GM_ST(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1), t9);
    void * t10 = gm_l0;
    uint64_t t11 = gm_l1;
    unsigned __int128 n12 = (unsigned __int128)((uint64_t)16ULL);
    if (n12 >= 64) gm_trap_shift((uint64_t)n12, "u64", gm_src6unagr666v56, 299, 13);
    uint64_t t13 = (uint64_t)(t11 >> (int)n12);
    uint8_t t14 = (uint8_t)t13;
    GM_ST(uint8_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)2ULL) * 1), t14);
    void * t15 = gm_l0;
    uint64_t t16 = gm_l1;
    unsigned __int128 n17 = (unsigned __int128)((uint64_t)24ULL);
    if (n17 >= 64) gm_trap_shift((uint64_t)n17, "u64", gm_src6unagr666v56, 300, 13);
    uint64_t t18 = (uint64_t)(t16 >> (int)n17);
    uint8_t t19 = (uint8_t)t18;
    GM_ST(uint8_t, (((uint8_t *)t15) + (uintptr_t)((uint64_t)3ULL) * 1), t19);
    void * t20 = gm_l0;
    uint64_t t21 = gm_l1;
    unsigned __int128 n22 = (unsigned __int128)((uint64_t)32ULL);
    if (n22 >= 64) gm_trap_shift((uint64_t)n22, "u64", gm_src6unagr666v56, 301, 13);
    uint64_t t23 = (uint64_t)(t21 >> (int)n22);
    uint8_t t24 = (uint8_t)t23;
    GM_ST(uint8_t, (((uint8_t *)t20) + (uintptr_t)((uint64_t)4ULL) * 1), t24);
    void * t25 = gm_l0;
    uint64_t t26 = gm_l1;
    unsigned __int128 n27 = (unsigned __int128)((uint64_t)40ULL);
    if (n27 >= 64) gm_trap_shift((uint64_t)n27, "u64", gm_src6unagr666v56, 302, 13);
    uint64_t t28 = (uint64_t)(t26 >> (int)n27);
    uint8_t t29 = (uint8_t)t28;
    GM_ST(uint8_t, (((uint8_t *)t25) + (uintptr_t)((uint64_t)5ULL) * 1), t29);
    void * t30 = gm_l0;
    uint64_t t31 = gm_l1;
    unsigned __int128 n32 = (unsigned __int128)((uint64_t)48ULL);
    if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_src6unagr666v56, 303, 13);
    uint64_t t33 = (uint64_t)(t31 >> (int)n32);
    uint8_t t34 = (uint8_t)t33;
    GM_ST(uint8_t, (((uint8_t *)t30) + (uintptr_t)((uint64_t)6ULL) * 1), t34);
    void * t35 = gm_l0;
    uint64_t t36 = gm_l1;
    unsigned __int128 n37 = (unsigned __int128)((uint64_t)56ULL);
    if (n37 >= 64) gm_trap_shift((uint64_t)n37, "u64", gm_src6unagr666v56, 304, 13);
    uint64_t t38 = (uint64_t)(t36 >> (int)n37);
    uint8_t t39 = (uint8_t)t38;
    GM_ST(uint8_t, (((uint8_t *)t35) + (uintptr_t)((uint64_t)7ULL) * 1), t39);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_stn_cbrtno6(void * a0, uint8_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stn_cbrtno6 F;
    void * gm_l0; /* p */
    uint8_t gm_l1; /* size */
    uint64_t gm_l2; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 87u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint8_t)8ULL)));
    if (t3) {
        void * t4 = gm_l0;
        uint64_t t5 = gm_l2;
        gm_f_st8_6aops52(t4, t5);
    } else {
        uint8_t t6 = gm_l1;
        uint8_t t7 = ((t6 == ((uint8_t)4ULL)));
        if (t7) {
            void * t8 = gm_l0;
            uint64_t t9 = gm_l2;
            gm_f_st4_38u38jn(t8, t9);
        } else {
            uint8_t t10 = gm_l1;
            uint8_t t11 = ((t10 == ((uint8_t)1ULL)));
            if (t11) {
                void * t12 = gm_l0;
                uint64_t t13 = gm_l2;
                gm_f_st1_aqrj474(t12, t13);
            } else {
                void * t14 = gm_l0;
                uint64_t t15 = gm_l2;
                gm_f_st2_lkdmkcq(t14, t15);
            }
        }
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_view_qalkbv1 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint8_t gm_l3; /* write */
    uint64_t gm_l4; /* p */
    void * gm_l5; /* pg */
    void * gm_l6; /* ss */
    uint64_t gm_l7; /* rel */
    uint64_t gm_l8; /* i */
    void * gm_l9; /* s */
    uint64_t gm_l10; /* off */
    GM_STACK_CHECK_SHALLOW(&F, 514u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 40));
    uint64_t t5 = (uint64_t)((uint64_t)t2 - (uint64_t)t4);
    unsigned __int128 n6 = (unsigned __int128)((uint64_t)12ULL);
    if (n6 >= 64) gm_trap_shift((uint64_t)n6, "u64", gm_srcq7ohh8h77bn7, 209, 10);
    uint64_t t7 = (uint64_t)(t5 >> (int)n6);
    gm_l4 = t7;
    uint64_t t8 = gm_l4;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
    uint64_t t11 = (uint64_t)t10;
    uint8_t t12 = (t8 >= t11);
    if (t12) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    uint64_t t15 = gm_l4;
    uint64_t t16 = gm_f_us_cuv01fp(t15);
    void * t17 = (void *)(((uint8_t *)t14) + (uintptr_t)t16 * 32);
    gm_l5 = t17;
    void * t18 = gm_l5;
    uint8_t t19 = (uint8_t)(GM_LD(void *, ((uint8_t *)t18)) != 0);
    if (t19) {
        void * t20 = GM_LD(void *, ((uint8_t *)t18));
        gm_l6 = t20;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    void * t22 = gm_l5;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 8));
    uint64_t x26 = t21;
    uint64_t r24 = (uint64_t)(x26 - t23); bool o25 = r24 > x26;
    if (o25) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 213, 12);
    uint64_t t27 = r24;
    gm_l7 = t27;
    uint64_t t28 = gm_l7;
    void * t29 = gm_l5;
    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 16));
    unsigned __int128 n31 = (unsigned __int128)t30;
    if (n31 >= 64) gm_trap_shift((uint64_t)n31, "u64", gm_srcq7ohh8h77bn7, 214, 10);
    uint64_t t32 = (uint64_t)(t28 >> (int)n31);
    gm_l8 = t32;
    void * t33 = gm_l6;
    uint64_t t34 = gm_l8;
    uint64_t t35 = gm_f_us_cuv01fp(t34);
    void * t36 = (void *)(((uint8_t *)t33) + (uintptr_t)t35 * 24);
    gm_l9 = t36;
    uint64_t t37 = gm_l7;
    uint64_t t38 = gm_l8;
    void * t39 = gm_l5;
    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 16));
    unsigned __int128 n41 = (unsigned __int128)t40;
    if (n41 >= 64) gm_trap_shift((uint64_t)n41, "u64", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t r42 = (uint64_t)((uint64_t)t38 << (int)n41);
    bool o43 = (uint64_t)(r42 >> (int)n41) != t38;
    if (o43) gm_trap("integer overflow in `<<`", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t t44 = r42;
    uint64_t x47 = t37;
    uint64_t r45 = (uint64_t)(x47 - t44); bool o46 = r45 > x47;
    if (o46) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 216, 12);
    uint64_t t48 = r45;
    gm_l10 = t48;
    void * t49 = gm_l9;
    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t49) + 17));
    uint8_t t51 = (uint8_t)!t50;
    if (t51) {
        gm_l13 = ((uint8_t)1);
    } else {
        uint64_t t52 = gm_l2;
        void * t53 = gm_l9;
        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 8));
        uint8_t t55 = (t52 > t54);
        gm_l13 = t55;
    }
    uint8_t t56 = gm_l13;
    if (t56) {
        gm_l12 = ((uint8_t)1);
    } else {
        uint64_t t57 = gm_l10;
        void * t58 = gm_l9;
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t58) + 8));
        uint64_t t60 = gm_l2;
        uint64_t x63 = t59;
        uint64_t r61 = (uint64_t)(x63 - t60); bool o62 = r61 > x63;
        if (o62) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 217, 44);
        uint64_t t64 = r61;
        uint8_t t65 = (t57 > t64);
        gm_l12 = t65;
    }
    uint8_t t66 = gm_l12;
    if (t66) {
        gm_l11 = ((uint8_t)1);
    } else {
        uint8_t t67 = gm_l3;
        if (t67) {
            void * t68 = gm_l9;
            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t68) + 18));
            uint8_t t70 = (uint8_t)!t69;
            gm_l14 = t70;
        } else {
            gm_l14 = ((uint8_t)0);
        }
        uint8_t t71 = gm_l14;
        gm_l11 = t71;
    }
    uint8_t t72 = gm_l11;
    if (t72) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t73 = gm_l9;
    void * t74 = GM_LD(void *, ((uint8_t *)t73));
    uint64_t t75 = gm_l10;
    uint64_t t76 = gm_f_us_cuv01fp(t75);
    void * t77 = (void *)(((uint8_t *)t74) + (uintptr_t)t76 * 1);
    void * t78 = t77;
    F.ret = t78;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_vm_consts_1rkbh9t(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_vm_consts_1rkbh9t F;
    void * gm_l0; /* code */
    void * gm_l1; /* regs */
    uint64_t gm_l2; /* cr */
    void * gm_l3; /* cs */
    uint64_t gm_l4; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 202u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 112) + 8));
    uint8_t t7 = (t6 > ((uint64_t)0ULL));
    if (t7) {
        void * t8 = gm_l0;
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 96));
        if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcortc7ha7mjs2, 84, 18);
        uint64_t t10 = (uint64_t)(t9 / ((uint64_t)8ULL));
        uint64_t t11 = gm_f_us_cuv01fp(t10);
        gm_l2 = t11;
        void * t12 = gm_l0;
        void * t13 = GM_LD(void *, (((uint8_t *)t12) + 112));
        gm_l3 = t13;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t14 = gm_l4;
                void * t15 = gm_l0;
                uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 112) + 8));
                uint8_t t17 = (t14 < t16);
                if (!t17) {
                    goto gm_lb1;
                }
                {
                    void * t18 = gm_l1;
                    uint64_t t19 = gm_l2;
                    uint64_t t20 = gm_l4;
                    uint64_t r21; bool o22 = __builtin_add_overflow(t19, t20, &r21);
                    if (o22) gm_trap("integer overflow in `+`", gm_srcortc7ha7mjs2, 88, 18);
                    uint64_t t23 = r21;
                    void * t24 = gm_l3;
                    uint64_t t25 = gm_l4;
                    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t24) + (uintptr_t)t25 * 8));
                    GM_ST(uint64_t, (((uint8_t *)t18) + (uintptr_t)t23 * 8), t26);
                    uint64_t t27 = gm_l4;
                    uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
                    if (o29) gm_trap("integer overflow in `+`", gm_srcortc7ha7mjs2, 89, 13);
                    uint64_t t30 = r28;
                    gm_l4 = t30;
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_vm_pop_3snfhib(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_vm_pop_3snfhib F;
    void * gm_l0; /* m */
    void * gm_l1; /* r */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 80));
    GM_ST(uint64_t, ((((uint8_t *)t2) + 288) + 40), t4);
    void * t5 = gm_l0;
    void * t6 = gm_l1;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 80) + 8));
    GM_ST(uint64_t, ((((uint8_t *)t5) + 288) + 48), t7);
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 1224));
    void * t11 = gm_l1;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t11) + 96));
    uint64_t t13 = (uint64_t)((uint64_t)t10 + (uint64_t)t12);
    GM_ST(uint64_t, (((uint8_t *)t8) + 1224), t13);
    void * t14 = gm_l0;
    void * t15 = gm_l0;
    uint32_t t16 = GM_LD(uint32_t, (((uint8_t *)t15) + 672));
    uint32_t t17 = (uint32_t)((uint32_t)t16 - (uint32_t)((uint32_t)1ULL));
    GM_ST(uint32_t, (((uint8_t *)t14) + 672), t17);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_vm_tick_fast_qq2fddh(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_vm_tick_fast_qq2fddh F;
    void * gm_l0; /* m */
    void * gm_l1; /* th */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 1680);
    gm_l1 = t3;
    void * t4 = gm_l1;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 8));
    uint8_t t6 = ((t5 == ((uint64_t)1ULL)));
    if (t6) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    void * t7 = gm_l1;
    uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)t7) + 44));
    uint32_t r9; bool o10 = __builtin_add_overflow(t8, ((uint32_t)1ULL), &r9);
    if (o10) gm_trap("integer overflow in `+`", gm_srcortc7ha7mjs2, 536, 8);
    uint32_t t11 = r9;
    void * t12 = gm_l1;
    uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)t12) + 48));
    uint8_t t14 = (t11 >= t13);
    if (t14) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t15 = gm_l1;
    void * t16 = gm_l1;
    uint32_t t17 = GM_LD(uint32_t, (((uint8_t *)t16) + 44));
    uint32_t r18; bool o19 = __builtin_add_overflow(t17, ((uint32_t)1ULL), &r18);
    if (o19) gm_trap("integer overflow in `+`", gm_srcortc7ha7mjs2, 537, 5);
    uint32_t t20 = r18;
    GM_ST(uint32_t, (((uint8_t *)t15) + 44), t20);
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_vm_view_fo2var1(void * a0, uint64_t a1, uint64_t a2, uint64_t a3, uint8_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_vm_view_fo2var1 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* size */
    uint64_t gm_l3; /* align */
    uint8_t gm_l4; /* write */
    GM_STACK_CHECK_SHALLOW(&F, 123u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l3;
    uint64_t x6 = t3;
    uint64_t r4 = (uint64_t)(x6 - ((uint64_t)1ULL)); bool o5 = r4 > x6;
    if (o5) gm_trap("integer overflow in `-`", gm_src6unagr666v56, 321, 16);
    uint64_t t7 = r4;
    uint64_t t8 = (uint64_t)(t2 & t7);
    uint8_t t9 = (!(t8 == ((uint64_t)0ULL)));
    if (t9) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t10 = gm_l0;
    void * t11 = (void *)(((uint8_t *)t10) + 112);
    uint64_t t12 = gm_l1;
    uint64_t t13 = gm_l2;
    uint8_t t14 = gm_l4;
    void * t15 = gm_f_view_qalkbv1(t11, t12, t13, t14);
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_wr_word_npte9fs(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_wr_word_npte9fs F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    uint64_t gm_l3; /* x */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    uint64_t gm_l7; /* x */
    uint64_t gm_l8; /* i */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 17));
    if (t11) {
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t13 = ((t12 == ((uint64_t)8ULL)));
        if (t13) {
            void * t14 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t15, gm_srcnqtpfma6qe4a, 336, 13);
            uint64_t t16 = gm_l2;
            uint8_t t17 = (uint8_t)t16;
            GM_ST(uint8_t, (((uint8_t *)t14) + (uintptr_t)((uint64_t)0ULL) * 1), t17);
            void * t18 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t19, gm_srcnqtpfma6qe4a, 337, 13);
            uint64_t t20 = gm_l2;
            unsigned __int128 n21 = (unsigned __int128)((uint64_t)8ULL);
            if (n21 >= 64) gm_trap_shift((uint64_t)n21, "u64", gm_srcnqtpfma6qe4a, 337, 21);
            uint64_t t22 = (uint64_t)(t20 >> (int)n21);
            uint8_t t23 = (uint8_t)t22;
            GM_ST(uint8_t, (((uint8_t *)t18) + (uintptr_t)((uint64_t)1ULL) * 1), t23);
            void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t25, gm_srcnqtpfma6qe4a, 338, 13);
            uint64_t t26 = gm_l2;
            unsigned __int128 n27 = (unsigned __int128)((uint64_t)16ULL);
            if (n27 >= 64) gm_trap_shift((uint64_t)n27, "u64", gm_srcnqtpfma6qe4a, 338, 21);
            uint64_t t28 = (uint64_t)(t26 >> (int)n27);
            uint8_t t29 = (uint8_t)t28;
            GM_ST(uint8_t, (((uint8_t *)t24) + (uintptr_t)((uint64_t)2ULL) * 1), t29);
            void * t30 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t31, gm_srcnqtpfma6qe4a, 339, 13);
            uint64_t t32 = gm_l2;
            unsigned __int128 n33 = (unsigned __int128)((uint64_t)24ULL);
            if (n33 >= 64) gm_trap_shift((uint64_t)n33, "u64", gm_srcnqtpfma6qe4a, 339, 21);
            uint64_t t34 = (uint64_t)(t32 >> (int)n33);
            uint8_t t35 = (uint8_t)t34;
            GM_ST(uint8_t, (((uint8_t *)t30) + (uintptr_t)((uint64_t)3ULL) * 1), t35);
            void * t36 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t37, gm_srcnqtpfma6qe4a, 340, 13);
            uint64_t t38 = gm_l2;
            unsigned __int128 n39 = (unsigned __int128)((uint64_t)32ULL);
            if (n39 >= 64) gm_trap_shift((uint64_t)n39, "u64", gm_srcnqtpfma6qe4a, 340, 21);
            uint64_t t40 = (uint64_t)(t38 >> (int)n39);
            uint8_t t41 = (uint8_t)t40;
            GM_ST(uint8_t, (((uint8_t *)t36) + (uintptr_t)((uint64_t)4ULL) * 1), t41);
            void * t42 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t43, gm_srcnqtpfma6qe4a, 341, 13);
            uint64_t t44 = gm_l2;
            unsigned __int128 n45 = (unsigned __int128)((uint64_t)40ULL);
            if (n45 >= 64) gm_trap_shift((uint64_t)n45, "u64", gm_srcnqtpfma6qe4a, 341, 21);
            uint64_t t46 = (uint64_t)(t44 >> (int)n45);
            uint8_t t47 = (uint8_t)t46;
            GM_ST(uint8_t, (((uint8_t *)t42) + (uintptr_t)((uint64_t)5ULL) * 1), t47);
            void * t48 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)6ULL) >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)((uint64_t)6ULL), t49, gm_srcnqtpfma6qe4a, 342, 13);
            uint64_t t50 = gm_l2;
            unsigned __int128 n51 = (unsigned __int128)((uint64_t)48ULL);
            if (n51 >= 64) gm_trap_shift((uint64_t)n51, "u64", gm_srcnqtpfma6qe4a, 342, 21);
            uint64_t t52 = (uint64_t)(t50 >> (int)n51);
            uint8_t t53 = (uint8_t)t52;
            GM_ST(uint8_t, (((uint8_t *)t48) + (uintptr_t)((uint64_t)6ULL) * 1), t53);
            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)7ULL) >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)((uint64_t)7ULL), t55, gm_srcnqtpfma6qe4a, 343, 13);
            uint64_t t56 = gm_l2;
            unsigned __int128 n57 = (unsigned __int128)((uint64_t)56ULL);
            if (n57 >= 64) gm_trap_shift((uint64_t)n57, "u64", gm_srcnqtpfma6qe4a, 343, 21);
            uint64_t t58 = (uint64_t)(t56 >> (int)n57);
            uint8_t t59 = (uint8_t)t58;
            GM_ST(uint8_t, (((uint8_t *)t54) + (uintptr_t)((uint64_t)7ULL) * 1), t59);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t61 = ((t60 == ((uint64_t)1ULL)));
        if (t61) {
            void * t62 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t63, gm_srcnqtpfma6qe4a, 347, 13);
            uint64_t t64 = gm_l2;
            uint8_t t65 = (uint8_t)t64;
            GM_ST(uint8_t, (((uint8_t *)t62) + (uintptr_t)((uint64_t)0ULL) * 1), t65);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t67 = ((t66 == ((uint64_t)4ULL)));
        if (t67) {
            void * t68 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t69)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t69, gm_srcnqtpfma6qe4a, 351, 13);
            uint64_t t70 = gm_l2;
            uint8_t t71 = (uint8_t)t70;
            GM_ST(uint8_t, (((uint8_t *)t68) + (uintptr_t)((uint64_t)0ULL) * 1), t71);
            void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t73, gm_srcnqtpfma6qe4a, 352, 13);
            uint64_t t74 = gm_l2;
            unsigned __int128 n75 = (unsigned __int128)((uint64_t)8ULL);
            if (n75 >= 64) gm_trap_shift((uint64_t)n75, "u64", gm_srcnqtpfma6qe4a, 352, 21);
            uint64_t t76 = (uint64_t)(t74 >> (int)n75);
            uint8_t t77 = (uint8_t)t76;
            GM_ST(uint8_t, (((uint8_t *)t72) + (uintptr_t)((uint64_t)1ULL) * 1), t77);
            void * t78 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t79)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t79, gm_srcnqtpfma6qe4a, 353, 13);
            uint64_t t80 = gm_l2;
            unsigned __int128 n81 = (unsigned __int128)((uint64_t)16ULL);
            if (n81 >= 64) gm_trap_shift((uint64_t)n81, "u64", gm_srcnqtpfma6qe4a, 353, 21);
            uint64_t t82 = (uint64_t)(t80 >> (int)n81);
            uint8_t t83 = (uint8_t)t82;
            GM_ST(uint8_t, (((uint8_t *)t78) + (uintptr_t)((uint64_t)2ULL) * 1), t83);
            void * t84 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t85, gm_srcnqtpfma6qe4a, 354, 13);
            uint64_t t86 = gm_l2;
            unsigned __int128 n87 = (unsigned __int128)((uint64_t)24ULL);
            if (n87 >= 64) gm_trap_shift((uint64_t)n87, "u64", gm_srcnqtpfma6qe4a, 354, 21);
            uint64_t t88 = (uint64_t)(t86 >> (int)n87);
            uint8_t t89 = (uint8_t)t88;
            GM_ST(uint8_t, (((uint8_t *)t84) + (uintptr_t)((uint64_t)3ULL) * 1), t89);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t91 = ((t90 == ((uint64_t)2ULL)));
        if (t91) {
            void * t92 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t93, gm_srcnqtpfma6qe4a, 358, 13);
            uint64_t t94 = gm_l2;
            uint8_t t95 = (uint8_t)t94;
            GM_ST(uint8_t, (((uint8_t *)t92) + (uintptr_t)((uint64_t)0ULL) * 1), t95);
            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t97, gm_srcnqtpfma6qe4a, 359, 13);
            uint64_t t98 = gm_l2;
            unsigned __int128 n99 = (unsigned __int128)((uint64_t)8ULL);
            if (n99 >= 64) gm_trap_shift((uint64_t)n99, "u64", gm_srcnqtpfma6qe4a, 359, 21);
            uint64_t t100 = (uint64_t)(t98 >> (int)n99);
            uint8_t t101 = (uint8_t)t100;
            GM_ST(uint8_t, (((uint8_t *)t96) + (uintptr_t)((uint64_t)1ULL) * 1), t101);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t102 = gm_l2;
        gm_l3 = t102;
        gm_l5 = ((uint64_t)0ULL);
        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l4 = t103;
        {
            for (;;) {
                uint64_t t104 = gm_l5;
                uint64_t t105 = gm_l4;
                uint8_t t106 = (t104 < t105);
                if (!t106) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t107 = gm_l5;
                            gm_l6 = t107;
                            void * t108 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t110 = gm_l6;
                            uint64_t t111 = gm_l3;
                            uint8_t t112 = (uint8_t)t111;
                            GM_ST(uint8_t, (((uint8_t *)t108) + (uintptr_t)t110 * 1), t112);
                            uint64_t t113 = gm_l3;
                            unsigned __int128 n114 = (unsigned __int128)((uint64_t)8ULL);
                            if (n114 >= 64) gm_trap_shift((uint64_t)n114, "u64", gm_srcnqtpfma6qe4a, 365, 13);
                            uint64_t t115 = (uint64_t)(t113 >> (int)n114);
                            gm_l3 = t115;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcnqtpfma6qe4a, 363, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t116 = gm_l5;
                uint64_t t117 = (uint64_t)((uint64_t)t116 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t117;
            }
        }
gm_lb1:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t118 = gm_l2;
    gm_l7 = t118;
    uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l8 = t119;
    {
        for (;;) {
            uint64_t t120 = gm_l8;
            uint8_t t121 = (t120 > ((uint64_t)0ULL));
            if (!t121) {
                goto gm_lb6;
            }
            {
                uint64_t t122 = gm_l8;
                uint64_t x125 = t122;
                uint64_t r123 = (uint64_t)(x125 - ((uint64_t)1ULL)); bool o124 = r123 > x125;
                if (o124) gm_trap("integer overflow in `-`", gm_srcnqtpfma6qe4a, 372, 9);
                uint64_t t126 = r123;
                gm_l8 = t126;
                void * t127 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t129 = gm_l8;
                if ((uintptr_t)t129 >= (uintptr_t)(t128)) gm_trap_index((uintptr_t)t129, t128, gm_srcnqtpfma6qe4a, 373, 9);
                uint64_t t130 = gm_l7;
                uint8_t t131 = (uint8_t)t130;
                GM_ST(uint8_t, (((uint8_t *)t127) + (uintptr_t)t129 * 1), t131);
                uint64_t t132 = gm_l7;
                unsigned __int128 n133 = (unsigned __int128)((uint64_t)8ULL);
                if (n133 >= 64) gm_trap_shift((uint64_t)n133, "u64", gm_srcnqtpfma6qe4a, 374, 9);
                uint64_t t134 = (uint64_t)(t132 >> (int)n133);
                gm_l7 = t134;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
GM_NOINLINE int gm_c_vm_run_j1mlbuk_2288(struct gm_fr_vm_run_j1mlbuk *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    uint8_t t2289 = F.l11;
    if (t2289) {
        return 1;
    }
    void * t2290 = F.l7;
    void * t2291 = F.l9;
    uint64_t t2292 = gm_f_bc_pc_vubo137(t2290, t2291);
    F.l8 = t2292;
    F.l55 = ((uint64_t)0ULL);
    void * t2293 = F.l7;
    uint64_t t2294 = F.l8;
    gm_t9qkh0rsooc8d t2295 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t2293) + (uintptr_t)t2294 * 16));
    uint8_t t2296 = GM_LD(uint8_t, (((uint8_t *)&t2295) + 0));
    uint8_t t2297 = (uint8_t)((t2296 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t2298;
    GM_ST(uint8_t, ((uint8_t *)&t2298 + 0), ((uint8_t)1ULL));
    if (t2297) {
        void * t2299 = F.l5;
        uint8_t t2300 = (uint8_t)(GM_LD(void *, (((uint8_t *)t2299) + 40)) != 0);
        if (t2300) {
            void * t2301 = GM_LD(void *, (((uint8_t *)t2299) + 40));
            F.l56 = t2301;
        } else {
            void * t2302 = F.l0;
            gm_tl874t2atnlh3 t2303 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
            gm_b16_8 t2304;
            GM_ST(void *, (uint8_t *)&t2304, (void *)(gm_s588gr73ph5f5));
            GM_ST(uintptr_t, (uint8_t *)&t2304 + 8, (uintptr_t)(44));
            gm_t76123gfet73g t2305;
            gm_f_trap_qh84l9d((void *)&t2305, (void *)NULL, cx, NULL, t2302, t2303, t2304);
            if (gm_unw.kind) {
                return 2;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2305);
            return 3;
        }
        void * t2306 = F.l56;
        void * t2307 = F.l5;
        uint32_t t2308 = GM_LD(uint32_t, (((uint8_t *)t2307) + 48));
        gm_tbl8il92l97ut t2309;
        GM_ST(uint32_t, (uint8_t *)&t2309 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t2309 + 0), t2306);
        GM_ST(uint32_t, ((uint8_t *)&t2309 + 8), t2308);
        F.l57 = t2309;
        void * t2310 = F.l0;
        void * t2311 = (void *)((uint8_t *)&F.l57);
        void * t2312 = F.l5;
        void * t2313 = GM_LD(void *, (((uint8_t *)t2312) + 8));
        void * t2314 = F.l6;
        uint64_t t2315 = F.l8;
        gm_f_vm_framed_2rvc146((void *)&F.l58, (void *)NULL, cx, NULL, t2310, t2311, t2313, t2314, t2315);
        if (gm_unw.kind) {
            return 2;
        }
        void * t2316 = F.l5;
        uint32_t t2317 = GM_LD(uint32_t, (((uint8_t *)&F.l57) + 8));
        GM_ST(uint32_t, (((uint8_t *)t2316) + 48), t2317);
        uint8_t t2318 = (uint8_t)!((((uint8_t *)&F.l58))[0] != 0);
        if (t2318) {
            uint64_t t2319 = GM_LD(uint64_t, (((uint8_t *)&F.l58) + 8));
            F.l124 = t2319;
        } else {
            {
                memmove(((uint8_t *)&F.l59), (((uint8_t *)&F.l58) + 8), 24);
            }
            {
                void * t2320 = F.l0;
                void * t2321 = F.l5;
                gm_t76123gfet73g t2322 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&F.l59));
                gm_f_vm_raise_ukgt13n((void *)&F.l125, (void *)NULL, cx, NULL, t2320, t2321, &t2322);
                if (gm_unw.kind) {
                    return 2;
                }
            }
            uint8_t t2323 = (uint8_t)!((((uint8_t *)&F.l125))[0] != 0);
            if (t2323) {
            } else {
                gm_t76123gfet73g t2324 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l125) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2324);
                return 3;
            }
            void * t2325 = GM_LD(void *, (((uint8_t *)&F.l125) + 8));
            F.l5 = t2325;
            void * t2326 = F.l5;
            uint64_t t2327 = GM_LD(uint64_t, (((uint8_t *)t2326) + 56));
            F.l124 = t2327;
        }
        uint64_t t2328 = F.l124;
        F.l55 = t2328;
    } else {
        void * t2329 = F.l0;
        void * t2330 = F.l5;
        uint32_t t2331 = GM_LD(uint32_t, (((uint8_t *)t2330) + 48));
        void * t2332 = F.l5;
        void * t2333 = GM_LD(void *, (((uint8_t *)t2332) + 8));
        void * t2334 = F.l6;
        uint64_t t2335 = F.l8;
        void * t2336 = F.l5;
        gm_b16_8 t2337 = GM_LD(gm_b16_8, (((uint8_t *)t2336) + 24));
        gm_f_vm_free_3sul3fv((void *)&F.l127, (void *)NULL, cx, NULL, t2329, t2331, t2333, t2334, t2335, t2337);
        if (gm_unw.kind) {
            return 2;
        }
        uint8_t t2338 = (uint8_t)!((((uint8_t *)&F.l127))[0] != 0);
        if (t2338) {
            uint64_t t2339 = GM_LD(uint64_t, (((uint8_t *)&F.l127) + 8));
            F.l126 = t2339;
        } else {
            {
                memmove(((uint8_t *)&F.l60), (((uint8_t *)&F.l127) + 8), 24);
            }
            {
                void * t2340 = F.l0;
                void * t2341 = F.l5;
                gm_t76123gfet73g t2342 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&F.l60));
                gm_f_vm_raise_ukgt13n((void *)&F.l128, (void *)NULL, cx, NULL, t2340, t2341, &t2342);
                if (gm_unw.kind) {
                    return 2;
                }
            }
            uint8_t t2343 = (uint8_t)!((((uint8_t *)&F.l128))[0] != 0);
            if (t2343) {
            } else {
                gm_t76123gfet73g t2344 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l128) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2344);
                return 3;
            }
            void * t2345 = GM_LD(void *, (((uint8_t *)&F.l128) + 8));
            F.l5 = t2345;
            void * t2346 = F.l5;
            uint64_t t2347 = GM_LD(uint64_t, (((uint8_t *)t2346) + 56));
            F.l126 = t2347;
        }
        uint64_t t2348 = F.l126;
        F.l55 = t2348;
    }
    uint64_t t2349 = F.l55;
    uint8_t t2350 = ((t2349 == ((uint64_t)18446744073709551615ULL)));
    if (t2350) {
        void * t2351 = F.l5;
        {
            {
                uint8_t t2352 = (uint8_t)(GM_LD(void *, ((uint8_t *)t2351)) != 0);
                if (t2352) {
                    goto gm_lb135;
                }
                F.l129 = ((uint8_t)1);
                goto gm_lb134;
            }
gm_lb135:;
            {
                F.l129 = ((uint8_t)0);
                goto gm_lb134;
            }
gm_lb136:;
            gm_trap("no match arm matched the scrutinee", gm_srcgc0h5so8ul3j, 617, 16);
        }
gm_lb134:;
        uint8_t t2353 = F.l129;
        if (t2353) {
            return 1;
        }
        void * t2354 = F.l0;
        void * t2355 = F.l5;
        gm_f_vm_ret_ng182f0((void *)&F.l130, (void *)NULL, cx, NULL, t2354, t2355, ((uint8_t)0), ((uint64_t)0ULL));
        if (gm_unw.kind) {
            return 2;
        }
        uint8_t t2356 = (uint8_t)!((((uint8_t *)&F.l130))[0] != 0);
        if (t2356) {
        } else {
            gm_t76123gfet73g t2357 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l130) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2357);
            return 3;
        }
        void * t2358 = GM_LD(void *, (((uint8_t *)&F.l130) + 8));
        F.l5 = t2358;
        void * t2359 = F.l5;
        uint64_t t2360 = GM_LD(uint64_t, (((uint8_t *)t2359) + 56));
        F.l55 = t2360;
    }
    void * t2361 = F.l5;
    void * t2362 = GM_LD(void *, (((uint8_t *)t2361) + 16));
    F.l6 = t2362;
    void * t2363 = F.l5;
    void * t2364 = GM_LD(void *, (((uint8_t *)t2363) + 8));
    void * t2365 = GM_LD(void *, (((uint8_t *)t2364) + 16));
    F.l7 = t2365;
    void * t2366 = F.l7;
    uint64_t t2367 = F.l55;
    void * t2368 = gm_f_bc_at_91tc4br(t2366, t2367);
    F.l9 = t2368;
    return 0;
#undef F
}
__attribute__((aligned(4))) void gm_f_vm_run_j1mlbuk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_vm_run_j1mlbuk F;
    GM_STACK_CHECK(&F, 13866u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    F.l3 = a3;
    {
        void * t140 = F.l2;
        void * t141 = GM_LD(void *, ((uint8_t *)&F.l1));
        void * t142 = GM_LD(void *, (((uint8_t *)t141) + 48));
        if ((uintptr_t)t142 % 8 != 0) gm_trap_misaligned((uintptr_t)t142, 8, gm_srcgc0h5so8ul3j, 280, 51);
        void * t143 = t142;
        gm_b16_8 t144 = F.l3;
        void * t145 = GM_LD(void *, ((uint8_t *)&F.l1));
        uint32_t t146 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 8));
        uint32_t t147 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 8));
        gm_t2doi72kmmlil t148;
        for (size_t i149 = 0; i149 < 8; i149++) GM_ST(uint8_t, (uint8_t *)&t148 + i149 * 1, ((uint8_t)0ULL));
        gm_t2lqu8jsj511d t150;
        GM_ST(uint64_t, ((uint8_t *)&t150 + 0), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t150 + 8), ((uint64_t)0ULL));
        void * t151 = F.l2;
        uint8_t t152 = GM_LD(uint8_t, (((uint8_t *)t151) + 160));
        if (t152) {
            void * t153 = GM_LD(void *, ((uint8_t *)&F.l1));
            uint64_t t154 = GM_LD(uint64_t, ((((uint8_t *)t153) + 136) + 8));
            F.l61 = t154;
        } else {
            F.l61 = ((uint64_t)0ULL);
        }
        uint64_t t155 = F.l61;
        gm_tu2eo475r22vk t156;
        GM_ST(void *, ((uint8_t *)&t156 + 0), ((void *)0));
        GM_ST(void *, ((uint8_t *)&t156 + 8), t140);
        GM_ST(void *, ((uint8_t *)&t156 + 16), t143);
        GM_ST(gm_b16_8, ((uint8_t *)&t156 + 24), t144);
        GM_ST(void *, ((uint8_t *)&t156 + 40), t145);
        GM_ST(uint32_t, ((uint8_t *)&t156 + 48), t146);
        GM_ST(uint32_t, ((uint8_t *)&t156 + 52), t147);
        GM_ST(uint64_t, ((uint8_t *)&t156 + 56), ((uint64_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t156 + 64), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t156 + 68), ((uint32_t)4294967295ULL));
        GM_ST(gm_t2doi72kmmlil, ((uint8_t *)&t156 + 72), t148);
        GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t156 + 80), t150);
        GM_ST(uint64_t, ((uint8_t *)&t156 + 96), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t156 + 104), t155);
        F.l4 = t156;
        void * t157 = (void *)((uint8_t *)&F.l4);
        F.l5 = t157;
        void * t158 = F.l5;
        void * t159 = GM_LD(void *, (((uint8_t *)t158) + 16));
        F.l6 = t159;
        void * t160 = F.l2;
        void * t161 = GM_LD(void *, (((uint8_t *)t160) + 16));
        F.l7 = t161;
        F.l8 = ((uint64_t)0ULL);
        void * t162 = F.l7;
        F.l9 = t162;
        void * t163 = F.l2;
        void * t164 = F.l6;
        gm_f_vm_consts_1rkbh9t(t163, t164);
        void * t165 = F.l2;
        uint32_t t166 = GM_LD(uint32_t, (((uint8_t *)t165) + 88));
        uint8_t t167 = (!(t166 == ((uint32_t)4294967295ULL)));
        if (t167) {
            {
                {
                    void * t168 = GM_LD(void *, ((uint8_t *)&F.l1));
                    uint8_t t169 = (uint8_t)(GM_LD(void *, (((uint8_t *)t168) + 40)) != 0);
                    if (!t169) {
                        goto gm_lb2;
                    }
                    void * t170 = GM_LD(void *, (((uint8_t *)t168) + 40));
                    F.l10 = t170;
                    void * t171 = F.l6;
                    void * t172 = F.l2;
                    uint32_t t173 = GM_LD(uint32_t, (((uint8_t *)t172) + 88));
                    void * t174 = F.l10;
                    uint64_t t175 = (uintptr_t)t174;
                    uint64_t t176 = (uint64_t)t175;
                    GM_ST(uint64_t, (((uint8_t *)t171) + (uintptr_t)t173 * 8), t176);
                    goto gm_lb1;
                }
gm_lb2:;
            }
gm_lb1:;
        }
    }
    {
        {
            for (;;) {
                {
                    if (!((uint8_t)1)) {
                        goto gm_lb3;
                    }
                }
                {
                    {
                        {
                            F.l11 = ((uint8_t)0);
                        }
                        {
                            {
                                for (;;) {
                                    {
                                        if (!((uint8_t)1)) {
                                            goto gm_lb6;
                                        }
                                    }
                                    {
                                        {
                                            void * gm_h177;
                                            {
                                                void * t178 = F.l9;
                                                void * t179 = (void *)(((uint8_t *)t178) + (uintptr_t)((uint64_t)0ULL) * 16);
                                                F.l12 = t179;
                                                void * t180 = F.l12;
                                                gm_h177 = t180;
                                            }
                                            {
                                                {
                                                    {
                                                        {
                                                            uint8_t t181 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t182 = (uint8_t)(t181 == ((uint8_t)2ULL));
                                                            if (!t182) {
                                                                goto gm_lb10;
                                                            }
                                                            void * t183 = F.l6;
                                                            void * t184 = F.l12;
                                                            uint32_t t185 = GM_LD(uint32_t, (((uint8_t *)t184) + 4));
                                                            void * t186 = F.l6;
                                                            void * t187 = F.l12;
                                                            uint32_t t188 = GM_LD(uint32_t, (((uint8_t *)t187) + 8));
                                                            uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)t186) + (uintptr_t)t188 * 8));
                                                            GM_ST(uint64_t, (((uint8_t *)t183) + (uintptr_t)t185 * 8), t189);
                                                            goto gm_lb9;
                                                        }
gm_lb10:;
                                                        {
                                                            uint8_t t190 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t191 = (uint8_t)(t190 == ((uint8_t)3ULL));
                                                            if (!t191) {
                                                                goto gm_lb11;
                                                            }
                                                            void * t192 = F.l6;
                                                            void * t193 = F.l12;
                                                            uint32_t t194 = GM_LD(uint32_t, (((uint8_t *)t193) + 4));
                                                            void * t195 = F.l12;
                                                            uint32_t t196 = GM_LD(uint32_t, (((uint8_t *)t195) + 8));
                                                            uint64_t t197 = (uint64_t)t196;
                                                            void * t198 = F.l12;
                                                            uint32_t t199 = GM_LD(uint32_t, (((uint8_t *)t198) + 12));
                                                            uint64_t t200 = (uint64_t)t199;
                                                            unsigned __int128 n201 = (unsigned __int128)((uint64_t)32ULL);
                                                            if (n201 >= 64) gm_trap_shift((uint64_t)n201, "u64", gm_srcgc0h5so8ul3j, 296, 49);
                                                            uint64_t t202 = (uint64_t)((uint64_t)t200 << (int)n201);
                                                            uint64_t t203 = (uint64_t)(t197 | t202);
                                                            GM_ST(uint64_t, (((uint8_t *)t192) + (uintptr_t)t194 * 8), t203);
                                                            goto gm_lb9;
                                                        }
gm_lb11:;
                                                        {
                                                            uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t205 = (uint8_t)(t204 == ((uint8_t)4ULL));
                                                            if (!t205) {
                                                                goto gm_lb12;
                                                            }
                                                            void * t206 = F.l6;
                                                            void * t207 = F.l12;
                                                            uint32_t t208 = GM_LD(uint32_t, (((uint8_t *)t207) + 8));
                                                            uint64_t t209 = GM_LD(uint64_t, (((uint8_t *)t206) + (uintptr_t)t208 * 8));
                                                            int64_t t210;
                                                            memset(&t210, 0, sizeof t210); memcpy(&t210, ((uint8_t *)&t209), sizeof t210 < 8 ? sizeof t210 : 8);
                                                            void * t211 = F.l6;
                                                            void * t212 = F.l12;
                                                            uint32_t t213 = GM_LD(uint32_t, (((uint8_t *)t212) + 12));
                                                            uint64_t t214 = GM_LD(uint64_t, (((uint8_t *)t211) + (uintptr_t)t213 * 8));
                                                            int64_t t215;
                                                            memset(&t215, 0, sizeof t215); memcpy(&t215, ((uint8_t *)&t214), sizeof t215 < 8 ? sizeof t215 : 8);
                                                            int64_t r216; bool o217 = __builtin_add_overflow(t210, t215, &r216);
                                                            gm_t913bb735pvt5 t218;
                                                            if (o217) {
                                                            gm_t913bb735pvt5 t219;
                                                            memset(&t219, 0, sizeof t219);
                                                                t218 = t219;
                                                            } else {
                                                            int64_t t220 = r216;
                                                            gm_t913bb735pvt5 t221;
                                                            GM_ST(uint8_t, (uint8_t *)&t221 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t221 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t221 + 12, 0);
                                                            GM_ST(int64_t, ((uint8_t *)&t221), t220);
                                                            ((uint8_t *)&t221)[8] = 1;
                                                                t218 = t221;
                                                            }
                                                            F.l62 = t218;
                                                            uint8_t t222 = (uint8_t)((((uint8_t *)&F.l62))[8] != 0);
                                                            if (t222) {
                                                                int64_t t223 = GM_LD(int64_t, ((uint8_t *)&F.l62));
                                                                F.l13 = t223;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t224 = F.l6;
                                                            void * t225 = F.l12;
                                                            uint32_t t226 = GM_LD(uint32_t, (((uint8_t *)t225) + 4));
                                                            int64_t t227 = F.l13;
                                                            uint64_t t228;
                                                            memset(&t228, 0, sizeof t228); memcpy(&t228, ((uint8_t *)&t227), sizeof t228 < 8 ? sizeof t228 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t224) + (uintptr_t)t226 * 8), t228);
                                                            goto gm_lb9;
                                                        }
gm_lb12:;
                                                        {
                                                            uint8_t t229 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t230 = (uint8_t)(t229 == ((uint8_t)5ULL));
                                                            if (!t230) {
                                                                goto gm_lb13;
                                                            }
                                                            void * t231 = F.l6;
                                                            void * t232 = F.l12;
                                                            uint32_t t233 = GM_LD(uint32_t, (((uint8_t *)t232) + 8));
                                                            uint64_t t234 = GM_LD(uint64_t, (((uint8_t *)t231) + (uintptr_t)t233 * 8));
                                                            int64_t t235;
                                                            memset(&t235, 0, sizeof t235); memcpy(&t235, ((uint8_t *)&t234), sizeof t235 < 8 ? sizeof t235 : 8);
                                                            void * t236 = F.l6;
                                                            void * t237 = F.l12;
                                                            uint32_t t238 = GM_LD(uint32_t, (((uint8_t *)t237) + 12));
                                                            uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)t236) + (uintptr_t)t238 * 8));
                                                            int64_t t240;
                                                            memset(&t240, 0, sizeof t240); memcpy(&t240, ((uint8_t *)&t239), sizeof t240 < 8 ? sizeof t240 : 8);
                                                            int64_t r241; bool o242 = __builtin_sub_overflow(t235, t240, &r241);
                                                            gm_t913bb735pvt5 t243;
                                                            if (o242) {
                                                            gm_t913bb735pvt5 t244;
                                                            memset(&t244, 0, sizeof t244);
                                                                t243 = t244;
                                                            } else {
                                                            int64_t t245 = r241;
                                                            gm_t913bb735pvt5 t246;
                                                            GM_ST(uint8_t, (uint8_t *)&t246 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t246 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t246 + 12, 0);
                                                            GM_ST(int64_t, ((uint8_t *)&t246), t245);
                                                            ((uint8_t *)&t246)[8] = 1;
                                                                t243 = t246;
                                                            }
                                                            F.l63 = t243;
                                                            uint8_t t247 = (uint8_t)((((uint8_t *)&F.l63))[8] != 0);
                                                            if (t247) {
                                                                int64_t t248 = GM_LD(int64_t, ((uint8_t *)&F.l63));
                                                                F.l14 = t248;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t249 = F.l6;
                                                            void * t250 = F.l12;
                                                            uint32_t t251 = GM_LD(uint32_t, (((uint8_t *)t250) + 4));
                                                            int64_t t252 = F.l14;
                                                            uint64_t t253;
                                                            memset(&t253, 0, sizeof t253); memcpy(&t253, ((uint8_t *)&t252), sizeof t253 < 8 ? sizeof t253 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t249) + (uintptr_t)t251 * 8), t253);
                                                            goto gm_lb9;
                                                        }
gm_lb13:;
                                                        {
                                                            uint8_t t254 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t255 = (uint8_t)(t254 == ((uint8_t)6ULL));
                                                            if (!t255) {
                                                                goto gm_lb14;
                                                            }
                                                            void * t256 = F.l6;
                                                            void * t257 = F.l12;
                                                            uint32_t t258 = GM_LD(uint32_t, (((uint8_t *)t257) + 8));
                                                            uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)t256) + (uintptr_t)t258 * 8));
                                                            int64_t t260;
                                                            memset(&t260, 0, sizeof t260); memcpy(&t260, ((uint8_t *)&t259), sizeof t260 < 8 ? sizeof t260 : 8);
                                                            void * t261 = F.l6;
                                                            void * t262 = F.l12;
                                                            uint32_t t263 = GM_LD(uint32_t, (((uint8_t *)t262) + 12));
                                                            uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)t261) + (uintptr_t)t263 * 8));
                                                            int64_t t265;
                                                            memset(&t265, 0, sizeof t265); memcpy(&t265, ((uint8_t *)&t264), sizeof t265 < 8 ? sizeof t265 : 8);
                                                            int64_t r266; bool o267 = __builtin_mul_overflow(t260, t265, &r266);
                                                            gm_t913bb735pvt5 t268;
                                                            if (o267) {
                                                            gm_t913bb735pvt5 t269;
                                                            memset(&t269, 0, sizeof t269);
                                                                t268 = t269;
                                                            } else {
                                                            int64_t t270 = r266;
                                                            gm_t913bb735pvt5 t271;
                                                            GM_ST(uint8_t, (uint8_t *)&t271 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t271 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t271 + 12, 0);
                                                            GM_ST(int64_t, ((uint8_t *)&t271), t270);
                                                            ((uint8_t *)&t271)[8] = 1;
                                                                t268 = t271;
                                                            }
                                                            F.l64 = t268;
                                                            uint8_t t272 = (uint8_t)((((uint8_t *)&F.l64))[8] != 0);
                                                            if (t272) {
                                                                int64_t t273 = GM_LD(int64_t, ((uint8_t *)&F.l64));
                                                                F.l15 = t273;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t274 = F.l6;
                                                            void * t275 = F.l12;
                                                            uint32_t t276 = GM_LD(uint32_t, (((uint8_t *)t275) + 4));
                                                            int64_t t277 = F.l15;
                                                            uint64_t t278;
                                                            memset(&t278, 0, sizeof t278); memcpy(&t278, ((uint8_t *)&t277), sizeof t278 < 8 ? sizeof t278 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t274) + (uintptr_t)t276 * 8), t278);
                                                            goto gm_lb9;
                                                        }
gm_lb14:;
                                                        {
                                                            uint8_t t279 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t280 = (uint8_t)(t279 == ((uint8_t)7ULL));
                                                            if (!t280) {
                                                                goto gm_lb15;
                                                            }
                                                            void * t281 = F.l6;
                                                            void * t282 = F.l12;
                                                            uint32_t t283 = GM_LD(uint32_t, (((uint8_t *)t282) + 4));
                                                            void * t284 = F.l6;
                                                            void * t285 = F.l12;
                                                            uint32_t t286 = GM_LD(uint32_t, (((uint8_t *)t285) + 8));
                                                            uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)t284) + (uintptr_t)t286 * 8));
                                                            void * t288 = F.l6;
                                                            void * t289 = F.l12;
                                                            uint32_t t290 = GM_LD(uint32_t, (((uint8_t *)t289) + 12));
                                                            uint64_t t291 = GM_LD(uint64_t, (((uint8_t *)t288) + (uintptr_t)t290 * 8));
                                                            uint64_t r292; bool o293 = __builtin_add_overflow(t287, t291, &r292);
                                                            gm_tf5srh4mp4b3i t294;
                                                            if (o293) {
                                                            gm_tf5srh4mp4b3i t295;
                                                            memset(&t295, 0, sizeof t295);
                                                                t294 = t295;
                                                            } else {
                                                            uint64_t t296 = r292;
                                                            gm_tf5srh4mp4b3i t297;
                                                            GM_ST(uint8_t, (uint8_t *)&t297 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t297 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t297 + 12, 0);
                                                            GM_ST(uint64_t, ((uint8_t *)&t297), t296);
                                                            ((uint8_t *)&t297)[8] = 1;
                                                                t294 = t297;
                                                            }
                                                            F.l66 = t294;
                                                            uint8_t t298 = (uint8_t)((((uint8_t *)&F.l66))[8] != 0);
                                                            if (t298) {
                                                                uint64_t t299 = GM_LD(uint64_t, ((uint8_t *)&F.l66));
                                                                F.l65 = t299;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t300 = F.l65;
                                                            GM_ST(uint64_t, (((uint8_t *)t281) + (uintptr_t)t283 * 8), t300);
                                                            goto gm_lb9;
                                                        }
gm_lb15:;
                                                        {
                                                            uint8_t t301 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t302 = (uint8_t)(t301 == ((uint8_t)8ULL));
                                                            if (!t302) {
                                                                goto gm_lb16;
                                                            }
                                                            void * t303 = F.l6;
                                                            void * t304 = F.l12;
                                                            uint32_t t305 = GM_LD(uint32_t, (((uint8_t *)t304) + 4));
                                                            void * t306 = F.l6;
                                                            void * t307 = F.l12;
                                                            uint32_t t308 = GM_LD(uint32_t, (((uint8_t *)t307) + 8));
                                                            uint64_t t309 = GM_LD(uint64_t, (((uint8_t *)t306) + (uintptr_t)t308 * 8));
                                                            void * t310 = F.l6;
                                                            void * t311 = F.l12;
                                                            uint32_t t312 = GM_LD(uint32_t, (((uint8_t *)t311) + 12));
                                                            uint64_t t313 = GM_LD(uint64_t, (((uint8_t *)t310) + (uintptr_t)t312 * 8));
                                                            uint64_t x316 = t309;
                                                            uint64_t r314 = (uint64_t)(x316 - t313); bool o315 = r314 > x316;
                                                            gm_tf5srh4mp4b3i t317;
                                                            if (o315) {
                                                            gm_tf5srh4mp4b3i t318;
                                                            memset(&t318, 0, sizeof t318);
                                                                t317 = t318;
                                                            } else {
                                                            uint64_t t319 = r314;
                                                            gm_tf5srh4mp4b3i t320;
                                                            GM_ST(uint8_t, (uint8_t *)&t320 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t320 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t320 + 12, 0);
                                                            GM_ST(uint64_t, ((uint8_t *)&t320), t319);
                                                            ((uint8_t *)&t320)[8] = 1;
                                                                t317 = t320;
                                                            }
                                                            F.l68 = t317;
                                                            uint8_t t321 = (uint8_t)((((uint8_t *)&F.l68))[8] != 0);
                                                            if (t321) {
                                                                uint64_t t322 = GM_LD(uint64_t, ((uint8_t *)&F.l68));
                                                                F.l67 = t322;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t323 = F.l67;
                                                            GM_ST(uint64_t, (((uint8_t *)t303) + (uintptr_t)t305 * 8), t323);
                                                            goto gm_lb9;
                                                        }
gm_lb16:;
                                                        {
                                                            uint8_t t324 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t325 = (uint8_t)(t324 == ((uint8_t)9ULL));
                                                            if (!t325) {
                                                                goto gm_lb17;
                                                            }
                                                            void * t326 = F.l6;
                                                            void * t327 = F.l12;
                                                            uint32_t t328 = GM_LD(uint32_t, (((uint8_t *)t327) + 4));
                                                            void * t329 = F.l6;
                                                            void * t330 = F.l12;
                                                            uint32_t t331 = GM_LD(uint32_t, (((uint8_t *)t330) + 8));
                                                            uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)t329) + (uintptr_t)t331 * 8));
                                                            void * t333 = F.l6;
                                                            void * t334 = F.l12;
                                                            uint32_t t335 = GM_LD(uint32_t, (((uint8_t *)t334) + 12));
                                                            uint64_t t336 = GM_LD(uint64_t, (((uint8_t *)t333) + (uintptr_t)t335 * 8));
                                                            uint64_t r337; bool o338 = __builtin_mul_overflow(t332, t336, &r337);
                                                            gm_tf5srh4mp4b3i t339;
                                                            if (o338) {
                                                            gm_tf5srh4mp4b3i t340;
                                                            memset(&t340, 0, sizeof t340);
                                                                t339 = t340;
                                                            } else {
                                                            uint64_t t341 = r337;
                                                            gm_tf5srh4mp4b3i t342;
                                                            GM_ST(uint8_t, (uint8_t *)&t342 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t342 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t342 + 12, 0);
                                                            GM_ST(uint64_t, ((uint8_t *)&t342), t341);
                                                            ((uint8_t *)&t342)[8] = 1;
                                                                t339 = t342;
                                                            }
                                                            F.l70 = t339;
                                                            uint8_t t343 = (uint8_t)((((uint8_t *)&F.l70))[8] != 0);
                                                            if (t343) {
                                                                uint64_t t344 = GM_LD(uint64_t, ((uint8_t *)&F.l70));
                                                                F.l69 = t344;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t345 = F.l69;
                                                            GM_ST(uint64_t, (((uint8_t *)t326) + (uintptr_t)t328 * 8), t345);
                                                            goto gm_lb9;
                                                        }
gm_lb17:;
                                                        {
                                                            uint8_t t346 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t347 = (uint8_t)(t346 == ((uint8_t)10ULL));
                                                            if (!t347) {
                                                                goto gm_lb18;
                                                            }
                                                            void * t348 = F.l6;
                                                            void * t349 = F.l12;
                                                            uint32_t t350 = GM_LD(uint32_t, (((uint8_t *)t349) + 4));
                                                            void * t351 = F.l6;
                                                            void * t352 = F.l12;
                                                            uint32_t t353 = GM_LD(uint32_t, (((uint8_t *)t352) + 8));
                                                            uint64_t t354 = GM_LD(uint64_t, (((uint8_t *)t351) + (uintptr_t)t353 * 8));
                                                            void * t355 = F.l6;
                                                            void * t356 = F.l12;
                                                            uint32_t t357 = GM_LD(uint32_t, (((uint8_t *)t356) + 12));
                                                            uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)t355) + (uintptr_t)t357 * 8));
                                                            uint64_t t359 = (uint64_t)((uint64_t)t354 + (uint64_t)t358);
                                                            GM_ST(uint64_t, (((uint8_t *)t348) + (uintptr_t)t350 * 8), t359);
                                                            goto gm_lb9;
                                                        }
gm_lb18:;
                                                        {
                                                            uint8_t t360 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t361 = (uint8_t)(t360 == ((uint8_t)11ULL));
                                                            if (!t361) {
                                                                goto gm_lb19;
                                                            }
                                                            void * t362 = F.l6;
                                                            void * t363 = F.l12;
                                                            uint32_t t364 = GM_LD(uint32_t, (((uint8_t *)t363) + 4));
                                                            void * t365 = F.l6;
                                                            void * t366 = F.l12;
                                                            uint32_t t367 = GM_LD(uint32_t, (((uint8_t *)t366) + 8));
                                                            uint64_t t368 = GM_LD(uint64_t, (((uint8_t *)t365) + (uintptr_t)t367 * 8));
                                                            void * t369 = F.l6;
                                                            void * t370 = F.l12;
                                                            uint32_t t371 = GM_LD(uint32_t, (((uint8_t *)t370) + 12));
                                                            uint64_t t372 = GM_LD(uint64_t, (((uint8_t *)t369) + (uintptr_t)t371 * 8));
                                                            uint64_t t373 = (uint64_t)((uint64_t)t368 - (uint64_t)t372);
                                                            GM_ST(uint64_t, (((uint8_t *)t362) + (uintptr_t)t364 * 8), t373);
                                                            goto gm_lb9;
                                                        }
gm_lb19:;
                                                        {
                                                            uint8_t t374 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t375 = (uint8_t)(t374 == ((uint8_t)12ULL));
                                                            if (!t375) {
                                                                goto gm_lb20;
                                                            }
                                                            void * t376 = F.l6;
                                                            void * t377 = F.l12;
                                                            uint32_t t378 = GM_LD(uint32_t, (((uint8_t *)t377) + 4));
                                                            void * t379 = F.l6;
                                                            void * t380 = F.l12;
                                                            uint32_t t381 = GM_LD(uint32_t, (((uint8_t *)t380) + 8));
                                                            uint64_t t382 = GM_LD(uint64_t, (((uint8_t *)t379) + (uintptr_t)t381 * 8));
                                                            void * t383 = F.l6;
                                                            void * t384 = F.l12;
                                                            uint32_t t385 = GM_LD(uint32_t, (((uint8_t *)t384) + 12));
                                                            uint64_t t386 = GM_LD(uint64_t, (((uint8_t *)t383) + (uintptr_t)t385 * 8));
                                                            uint64_t t387 = (uint64_t)((uint64_t)t382 * (uint64_t)t386);
                                                            GM_ST(uint64_t, (((uint8_t *)t376) + (uintptr_t)t378 * 8), t387);
                                                            goto gm_lb9;
                                                        }
gm_lb20:;
                                                        {
                                                            uint8_t t388 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t389 = (uint8_t)(t388 == ((uint8_t)13ULL));
                                                            if (!t389) {
                                                                goto gm_lb21;
                                                            }
                                                            void * t390 = F.l6;
                                                            void * t391 = F.l12;
                                                            uint32_t t392 = GM_LD(uint32_t, (((uint8_t *)t391) + 4));
                                                            void * t393 = F.l12;
                                                            uint16_t t394 = GM_LD(uint16_t, (((uint8_t *)t393) + 2));
                                                            uint32_t t395 = (uint32_t)t394;
                                                            void * t396 = F.l6;
                                                            void * t397 = F.l12;
                                                            uint32_t t398 = GM_LD(uint32_t, (((uint8_t *)t397) + 8));
                                                            uint64_t t399 = GM_LD(uint64_t, (((uint8_t *)t396) + (uintptr_t)t398 * 8));
                                                            void * t400 = F.l6;
                                                            void * t401 = F.l12;
                                                            uint32_t t402 = GM_LD(uint32_t, (((uint8_t *)t401) + 12));
                                                            uint64_t t403 = GM_LD(uint64_t, (((uint8_t *)t400) + (uintptr_t)t402 * 8));
                                                            gm_tf5srh4mp4b3i t404 = gm_f_arith32_nhlqegp(((uint8_t)0ULL), ((uint8_t)1), ((uint8_t)0), t395, t399, t403);
                                                            F.l72 = t404;
                                                            uint8_t t405 = (uint8_t)((((uint8_t *)&F.l72))[8] != 0);
                                                            if (t405) {
                                                                uint64_t t406 = GM_LD(uint64_t, ((uint8_t *)&F.l72));
                                                                F.l71 = t406;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t407 = F.l71;
                                                            GM_ST(uint64_t, (((uint8_t *)t390) + (uintptr_t)t392 * 8), t407);
                                                            goto gm_lb9;
                                                        }
gm_lb21:;
                                                        {
                                                            uint8_t t408 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t409 = (uint8_t)(t408 == ((uint8_t)14ULL));
                                                            if (!t409) {
                                                                goto gm_lb22;
                                                            }
                                                            void * t410 = F.l6;
                                                            void * t411 = F.l12;
                                                            uint32_t t412 = GM_LD(uint32_t, (((uint8_t *)t411) + 4));
                                                            void * t413 = F.l12;
                                                            uint16_t t414 = GM_LD(uint16_t, (((uint8_t *)t413) + 2));
                                                            uint32_t t415 = (uint32_t)t414;
                                                            void * t416 = F.l6;
                                                            void * t417 = F.l12;
                                                            uint32_t t418 = GM_LD(uint32_t, (((uint8_t *)t417) + 8));
                                                            uint64_t t419 = GM_LD(uint64_t, (((uint8_t *)t416) + (uintptr_t)t418 * 8));
                                                            void * t420 = F.l6;
                                                            void * t421 = F.l12;
                                                            uint32_t t422 = GM_LD(uint32_t, (((uint8_t *)t421) + 12));
                                                            uint64_t t423 = GM_LD(uint64_t, (((uint8_t *)t420) + (uintptr_t)t422 * 8));
                                                            gm_tf5srh4mp4b3i t424 = gm_f_arith32_nhlqegp(((uint8_t)1ULL), ((uint8_t)1), ((uint8_t)0), t415, t419, t423);
                                                            F.l74 = t424;
                                                            uint8_t t425 = (uint8_t)((((uint8_t *)&F.l74))[8] != 0);
                                                            if (t425) {
                                                                uint64_t t426 = GM_LD(uint64_t, ((uint8_t *)&F.l74));
                                                                F.l73 = t426;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t427 = F.l73;
                                                            GM_ST(uint64_t, (((uint8_t *)t410) + (uintptr_t)t412 * 8), t427);
                                                            goto gm_lb9;
                                                        }
gm_lb22:;
                                                        {
                                                            uint8_t t428 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t429 = (uint8_t)(t428 == ((uint8_t)15ULL));
                                                            if (!t429) {
                                                                goto gm_lb23;
                                                            }
                                                            void * t430 = F.l6;
                                                            void * t431 = F.l12;
                                                            uint32_t t432 = GM_LD(uint32_t, (((uint8_t *)t431) + 4));
                                                            void * t433 = F.l12;
                                                            uint16_t t434 = GM_LD(uint16_t, (((uint8_t *)t433) + 2));
                                                            uint32_t t435 = (uint32_t)t434;
                                                            void * t436 = F.l6;
                                                            void * t437 = F.l12;
                                                            uint32_t t438 = GM_LD(uint32_t, (((uint8_t *)t437) + 8));
                                                            uint64_t t439 = GM_LD(uint64_t, (((uint8_t *)t436) + (uintptr_t)t438 * 8));
                                                            void * t440 = F.l6;
                                                            void * t441 = F.l12;
                                                            uint32_t t442 = GM_LD(uint32_t, (((uint8_t *)t441) + 12));
                                                            uint64_t t443 = GM_LD(uint64_t, (((uint8_t *)t440) + (uintptr_t)t442 * 8));
                                                            gm_tf5srh4mp4b3i t444 = gm_f_arith32_nhlqegp(((uint8_t)2ULL), ((uint8_t)1), ((uint8_t)0), t435, t439, t443);
                                                            F.l76 = t444;
                                                            uint8_t t445 = (uint8_t)((((uint8_t *)&F.l76))[8] != 0);
                                                            if (t445) {
                                                                uint64_t t446 = GM_LD(uint64_t, ((uint8_t *)&F.l76));
                                                                F.l75 = t446;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t447 = F.l75;
                                                            GM_ST(uint64_t, (((uint8_t *)t430) + (uintptr_t)t432 * 8), t447);
                                                            goto gm_lb9;
                                                        }
gm_lb23:;
                                                        {
                                                            uint8_t t448 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t449 = (uint8_t)(t448 == ((uint8_t)16ULL));
                                                            if (!t449) {
                                                                goto gm_lb24;
                                                            }
                                                            void * t450 = F.l6;
                                                            void * t451 = F.l12;
                                                            uint32_t t452 = GM_LD(uint32_t, (((uint8_t *)t451) + 4));
                                                            void * t453 = F.l12;
                                                            uint16_t t454 = GM_LD(uint16_t, (((uint8_t *)t453) + 2));
                                                            uint32_t t455 = (uint32_t)t454;
                                                            void * t456 = F.l6;
                                                            void * t457 = F.l12;
                                                            uint32_t t458 = GM_LD(uint32_t, (((uint8_t *)t457) + 8));
                                                            uint64_t t459 = GM_LD(uint64_t, (((uint8_t *)t456) + (uintptr_t)t458 * 8));
                                                            void * t460 = F.l6;
                                                            void * t461 = F.l12;
                                                            uint32_t t462 = GM_LD(uint32_t, (((uint8_t *)t461) + 12));
                                                            uint64_t t463 = GM_LD(uint64_t, (((uint8_t *)t460) + (uintptr_t)t462 * 8));
                                                            gm_tf5srh4mp4b3i t464 = gm_f_arith32_nhlqegp(((uint8_t)0ULL), ((uint8_t)0), ((uint8_t)0), t455, t459, t463);
                                                            F.l78 = t464;
                                                            uint8_t t465 = (uint8_t)((((uint8_t *)&F.l78))[8] != 0);
                                                            if (t465) {
                                                                uint64_t t466 = GM_LD(uint64_t, ((uint8_t *)&F.l78));
                                                                F.l77 = t466;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t467 = F.l77;
                                                            GM_ST(uint64_t, (((uint8_t *)t450) + (uintptr_t)t452 * 8), t467);
                                                            goto gm_lb9;
                                                        }
gm_lb24:;
                                                        {
                                                            uint8_t t468 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t469 = (uint8_t)(t468 == ((uint8_t)17ULL));
                                                            if (!t469) {
                                                                goto gm_lb25;
                                                            }
                                                            void * t470 = F.l6;
                                                            void * t471 = F.l12;
                                                            uint32_t t472 = GM_LD(uint32_t, (((uint8_t *)t471) + 4));
                                                            void * t473 = F.l12;
                                                            uint16_t t474 = GM_LD(uint16_t, (((uint8_t *)t473) + 2));
                                                            uint32_t t475 = (uint32_t)t474;
                                                            void * t476 = F.l6;
                                                            void * t477 = F.l12;
                                                            uint32_t t478 = GM_LD(uint32_t, (((uint8_t *)t477) + 8));
                                                            uint64_t t479 = GM_LD(uint64_t, (((uint8_t *)t476) + (uintptr_t)t478 * 8));
                                                            void * t480 = F.l6;
                                                            void * t481 = F.l12;
                                                            uint32_t t482 = GM_LD(uint32_t, (((uint8_t *)t481) + 12));
                                                            uint64_t t483 = GM_LD(uint64_t, (((uint8_t *)t480) + (uintptr_t)t482 * 8));
                                                            gm_tf5srh4mp4b3i t484 = gm_f_arith32_nhlqegp(((uint8_t)1ULL), ((uint8_t)0), ((uint8_t)0), t475, t479, t483);
                                                            F.l80 = t484;
                                                            uint8_t t485 = (uint8_t)((((uint8_t *)&F.l80))[8] != 0);
                                                            if (t485) {
                                                                uint64_t t486 = GM_LD(uint64_t, ((uint8_t *)&F.l80));
                                                                F.l79 = t486;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t487 = F.l79;
                                                            GM_ST(uint64_t, (((uint8_t *)t470) + (uintptr_t)t472 * 8), t487);
                                                            goto gm_lb9;
                                                        }
gm_lb25:;
                                                        {
                                                            uint8_t t488 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t489 = (uint8_t)(t488 == ((uint8_t)18ULL));
                                                            if (!t489) {
                                                                goto gm_lb26;
                                                            }
                                                            void * t490 = F.l6;
                                                            void * t491 = F.l12;
                                                            uint32_t t492 = GM_LD(uint32_t, (((uint8_t *)t491) + 4));
                                                            void * t493 = F.l12;
                                                            uint16_t t494 = GM_LD(uint16_t, (((uint8_t *)t493) + 2));
                                                            uint32_t t495 = (uint32_t)t494;
                                                            void * t496 = F.l6;
                                                            void * t497 = F.l12;
                                                            uint32_t t498 = GM_LD(uint32_t, (((uint8_t *)t497) + 8));
                                                            uint64_t t499 = GM_LD(uint64_t, (((uint8_t *)t496) + (uintptr_t)t498 * 8));
                                                            void * t500 = F.l6;
                                                            void * t501 = F.l12;
                                                            uint32_t t502 = GM_LD(uint32_t, (((uint8_t *)t501) + 12));
                                                            uint64_t t503 = GM_LD(uint64_t, (((uint8_t *)t500) + (uintptr_t)t502 * 8));
                                                            gm_tf5srh4mp4b3i t504 = gm_f_arith32_nhlqegp(((uint8_t)2ULL), ((uint8_t)0), ((uint8_t)0), t495, t499, t503);
                                                            F.l82 = t504;
                                                            uint8_t t505 = (uint8_t)((((uint8_t *)&F.l82))[8] != 0);
                                                            if (t505) {
                                                                uint64_t t506 = GM_LD(uint64_t, ((uint8_t *)&F.l82));
                                                                F.l81 = t506;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t507 = F.l81;
                                                            GM_ST(uint64_t, (((uint8_t *)t490) + (uintptr_t)t492 * 8), t507);
                                                            goto gm_lb9;
                                                        }
gm_lb26:;
                                                        {
                                                            uint8_t t508 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t509 = (uint8_t)(t508 == ((uint8_t)19ULL));
                                                            if (!t509) {
                                                                goto gm_lb27;
                                                            }
                                                            void * t510 = F.l6;
                                                            void * t511 = F.l12;
                                                            uint32_t t512 = GM_LD(uint32_t, (((uint8_t *)t511) + 4));
                                                            void * t513 = F.l6;
                                                            void * t514 = F.l12;
                                                            uint32_t t515 = GM_LD(uint32_t, (((uint8_t *)t514) + 8));
                                                            uint64_t t516 = GM_LD(uint64_t, (((uint8_t *)t513) + (uintptr_t)t515 * 8));
                                                            void * t517 = F.l6;
                                                            void * t518 = F.l12;
                                                            uint32_t t519 = GM_LD(uint32_t, (((uint8_t *)t518) + 12));
                                                            uint64_t t520 = GM_LD(uint64_t, (((uint8_t *)t517) + (uintptr_t)t519 * 8));
                                                            uint64_t t521 = (uint64_t)((uint64_t)t516 + (uint64_t)t520);
                                                            void * t522 = F.l12;
                                                            uint16_t t523 = GM_LD(uint16_t, (((uint8_t *)t522) + 2));
                                                            uint32_t t524 = (uint32_t)t523;
                                                            uint64_t t525 = gm_f_mask64_vvoc1f6(t524);
                                                            uint64_t t526 = (uint64_t)(t521 & t525);
                                                            GM_ST(uint64_t, (((uint8_t *)t510) + (uintptr_t)t512 * 8), t526);
                                                            goto gm_lb9;
                                                        }
gm_lb27:;
                                                        {
                                                            uint8_t t527 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t528 = (uint8_t)(t527 == ((uint8_t)20ULL));
                                                            if (!t528) {
                                                                goto gm_lb28;
                                                            }
                                                            void * t529 = F.l6;
                                                            void * t530 = F.l12;
                                                            uint32_t t531 = GM_LD(uint32_t, (((uint8_t *)t530) + 4));
                                                            void * t532 = F.l6;
                                                            void * t533 = F.l12;
                                                            uint32_t t534 = GM_LD(uint32_t, (((uint8_t *)t533) + 8));
                                                            uint64_t t535 = GM_LD(uint64_t, (((uint8_t *)t532) + (uintptr_t)t534 * 8));
                                                            void * t536 = F.l6;
                                                            void * t537 = F.l12;
                                                            uint32_t t538 = GM_LD(uint32_t, (((uint8_t *)t537) + 12));
                                                            uint64_t t539 = GM_LD(uint64_t, (((uint8_t *)t536) + (uintptr_t)t538 * 8));
                                                            uint64_t t540 = (uint64_t)((uint64_t)t535 - (uint64_t)t539);
                                                            void * t541 = F.l12;
                                                            uint16_t t542 = GM_LD(uint16_t, (((uint8_t *)t541) + 2));
                                                            uint32_t t543 = (uint32_t)t542;
                                                            uint64_t t544 = gm_f_mask64_vvoc1f6(t543);
                                                            uint64_t t545 = (uint64_t)(t540 & t544);
                                                            GM_ST(uint64_t, (((uint8_t *)t529) + (uintptr_t)t531 * 8), t545);
                                                            goto gm_lb9;
                                                        }
gm_lb28:;
                                                        {
                                                            uint8_t t546 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t547 = (uint8_t)(t546 == ((uint8_t)21ULL));
                                                            if (!t547) {
                                                                goto gm_lb29;
                                                            }
                                                            void * t548 = F.l6;
                                                            void * t549 = F.l12;
                                                            uint32_t t550 = GM_LD(uint32_t, (((uint8_t *)t549) + 4));
                                                            void * t551 = F.l6;
                                                            void * t552 = F.l12;
                                                            uint32_t t553 = GM_LD(uint32_t, (((uint8_t *)t552) + 8));
                                                            uint64_t t554 = GM_LD(uint64_t, (((uint8_t *)t551) + (uintptr_t)t553 * 8));
                                                            void * t555 = F.l6;
                                                            void * t556 = F.l12;
                                                            uint32_t t557 = GM_LD(uint32_t, (((uint8_t *)t556) + 12));
                                                            uint64_t t558 = GM_LD(uint64_t, (((uint8_t *)t555) + (uintptr_t)t557 * 8));
                                                            uint64_t t559 = (uint64_t)((uint64_t)t554 * (uint64_t)t558);
                                                            void * t560 = F.l12;
                                                            uint16_t t561 = GM_LD(uint16_t, (((uint8_t *)t560) + 2));
                                                            uint32_t t562 = (uint32_t)t561;
                                                            uint64_t t563 = gm_f_mask64_vvoc1f6(t562);
                                                            uint64_t t564 = (uint64_t)(t559 & t563);
                                                            GM_ST(uint64_t, (((uint8_t *)t548) + (uintptr_t)t550 * 8), t564);
                                                            goto gm_lb9;
                                                        }
gm_lb29:;
                                                        {
                                                            uint8_t t565 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t566 = (uint8_t)(t565 == ((uint8_t)22ULL));
                                                            if (!t566) {
                                                                goto gm_lb30;
                                                            }
                                                            void * t567 = F.l6;
                                                            void * t568 = F.l12;
                                                            uint32_t t569 = GM_LD(uint32_t, (((uint8_t *)t568) + 4));
                                                            void * t570 = F.l6;
                                                            void * t571 = F.l12;
                                                            uint32_t t572 = GM_LD(uint32_t, (((uint8_t *)t571) + 8));
                                                            uint64_t t573 = GM_LD(uint64_t, (((uint8_t *)t570) + (uintptr_t)t572 * 8));
                                                            double t574;
                                                            memset(&t574, 0, sizeof t574); memcpy(&t574, ((uint8_t *)&t573), sizeof t574 < 8 ? sizeof t574 : 8);
                                                            void * t575 = F.l6;
                                                            void * t576 = F.l12;
                                                            uint32_t t577 = GM_LD(uint32_t, (((uint8_t *)t576) + 12));
                                                            uint64_t t578 = GM_LD(uint64_t, (((uint8_t *)t575) + (uintptr_t)t577 * 8));
                                                            double t579;
                                                            memset(&t579, 0, sizeof t579); memcpy(&t579, ((uint8_t *)&t578), sizeof t579 < 8 ? sizeof t579 : 8);
                                                            double t580 = (t574 + t579);
                                                            uint64_t t581;
                                                            memset(&t581, 0, sizeof t581); memcpy(&t581, ((uint8_t *)&t580), sizeof t581 < 8 ? sizeof t581 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t567) + (uintptr_t)t569 * 8), t581);
                                                            goto gm_lb9;
                                                        }
gm_lb30:;
                                                        {
                                                            uint8_t t582 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t583 = (uint8_t)(t582 == ((uint8_t)23ULL));
                                                            if (!t583) {
                                                                goto gm_lb31;
                                                            }
                                                            void * t584 = F.l6;
                                                            void * t585 = F.l12;
                                                            uint32_t t586 = GM_LD(uint32_t, (((uint8_t *)t585) + 4));
                                                            void * t587 = F.l6;
                                                            void * t588 = F.l12;
                                                            uint32_t t589 = GM_LD(uint32_t, (((uint8_t *)t588) + 8));
                                                            uint64_t t590 = GM_LD(uint64_t, (((uint8_t *)t587) + (uintptr_t)t589 * 8));
                                                            double t591;
                                                            memset(&t591, 0, sizeof t591); memcpy(&t591, ((uint8_t *)&t590), sizeof t591 < 8 ? sizeof t591 : 8);
                                                            void * t592 = F.l6;
                                                            void * t593 = F.l12;
                                                            uint32_t t594 = GM_LD(uint32_t, (((uint8_t *)t593) + 12));
                                                            uint64_t t595 = GM_LD(uint64_t, (((uint8_t *)t592) + (uintptr_t)t594 * 8));
                                                            double t596;
                                                            memset(&t596, 0, sizeof t596); memcpy(&t596, ((uint8_t *)&t595), sizeof t596 < 8 ? sizeof t596 : 8);
                                                            double t597 = (t591 - t596);
                                                            uint64_t t598;
                                                            memset(&t598, 0, sizeof t598); memcpy(&t598, ((uint8_t *)&t597), sizeof t598 < 8 ? sizeof t598 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t584) + (uintptr_t)t586 * 8), t598);
                                                            goto gm_lb9;
                                                        }
gm_lb31:;
                                                        {
                                                            uint8_t t599 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t600 = (uint8_t)(t599 == ((uint8_t)24ULL));
                                                            if (!t600) {
                                                                goto gm_lb32;
                                                            }
                                                            void * t601 = F.l6;
                                                            void * t602 = F.l12;
                                                            uint32_t t603 = GM_LD(uint32_t, (((uint8_t *)t602) + 4));
                                                            void * t604 = F.l6;
                                                            void * t605 = F.l12;
                                                            uint32_t t606 = GM_LD(uint32_t, (((uint8_t *)t605) + 8));
                                                            uint64_t t607 = GM_LD(uint64_t, (((uint8_t *)t604) + (uintptr_t)t606 * 8));
                                                            double t608;
                                                            memset(&t608, 0, sizeof t608); memcpy(&t608, ((uint8_t *)&t607), sizeof t608 < 8 ? sizeof t608 : 8);
                                                            void * t609 = F.l6;
                                                            void * t610 = F.l12;
                                                            uint32_t t611 = GM_LD(uint32_t, (((uint8_t *)t610) + 12));
                                                            uint64_t t612 = GM_LD(uint64_t, (((uint8_t *)t609) + (uintptr_t)t611 * 8));
                                                            double t613;
                                                            memset(&t613, 0, sizeof t613); memcpy(&t613, ((uint8_t *)&t612), sizeof t613 < 8 ? sizeof t613 : 8);
                                                            double t614 = (t608 * t613);
                                                            uint64_t t615;
                                                            memset(&t615, 0, sizeof t615); memcpy(&t615, ((uint8_t *)&t614), sizeof t615 < 8 ? sizeof t615 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t601) + (uintptr_t)t603 * 8), t615);
                                                            goto gm_lb9;
                                                        }
gm_lb32:;
                                                        {
                                                            uint8_t t616 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t617 = (uint8_t)(t616 == ((uint8_t)25ULL));
                                                            if (!t617) {
                                                                goto gm_lb33;
                                                            }
                                                            void * t618 = F.l6;
                                                            void * t619 = F.l12;
                                                            uint32_t t620 = GM_LD(uint32_t, (((uint8_t *)t619) + 4));
                                                            void * t621 = F.l6;
                                                            void * t622 = F.l12;
                                                            uint32_t t623 = GM_LD(uint32_t, (((uint8_t *)t622) + 8));
                                                            uint64_t t624 = GM_LD(uint64_t, (((uint8_t *)t621) + (uintptr_t)t623 * 8));
                                                            double t625;
                                                            memset(&t625, 0, sizeof t625); memcpy(&t625, ((uint8_t *)&t624), sizeof t625 < 8 ? sizeof t625 : 8);
                                                            void * t626 = F.l6;
                                                            void * t627 = F.l12;
                                                            uint32_t t628 = GM_LD(uint32_t, (((uint8_t *)t627) + 12));
                                                            uint64_t t629 = GM_LD(uint64_t, (((uint8_t *)t626) + (uintptr_t)t628 * 8));
                                                            double t630;
                                                            memset(&t630, 0, sizeof t630); memcpy(&t630, ((uint8_t *)&t629), sizeof t630 < 8 ? sizeof t630 : 8);
                                                            double t631 = (t625 / t630);
                                                            uint64_t t632;
                                                            memset(&t632, 0, sizeof t632); memcpy(&t632, ((uint8_t *)&t631), sizeof t632 < 8 ? sizeof t632 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t618) + (uintptr_t)t620 * 8), t632);
                                                            goto gm_lb9;
                                                        }
gm_lb33:;
                                                        {
                                                            uint8_t t633 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t634 = (uint8_t)(t633 == ((uint8_t)26ULL));
                                                            if (!t634) {
                                                                goto gm_lb34;
                                                            }
                                                            void * t635 = F.l6;
                                                            void * t636 = F.l12;
                                                            uint32_t t637 = GM_LD(uint32_t, (((uint8_t *)t636) + 4));
                                                            void * t638 = F.l6;
                                                            void * t639 = F.l12;
                                                            uint32_t t640 = GM_LD(uint32_t, (((uint8_t *)t639) + 8));
                                                            uint64_t t641 = GM_LD(uint64_t, (((uint8_t *)t638) + (uintptr_t)t640 * 8));
                                                            void * t642 = F.l6;
                                                            void * t643 = F.l12;
                                                            uint32_t t644 = GM_LD(uint32_t, (((uint8_t *)t643) + 12));
                                                            uint64_t t645 = GM_LD(uint64_t, (((uint8_t *)t642) + (uintptr_t)t644 * 8));
                                                            uint64_t t646 = (uint64_t)(t641 & t645);
                                                            GM_ST(uint64_t, (((uint8_t *)t635) + (uintptr_t)t637 * 8), t646);
                                                            goto gm_lb9;
                                                        }
gm_lb34:;
                                                        {
                                                            uint8_t t647 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t648 = (uint8_t)(t647 == ((uint8_t)27ULL));
                                                            if (!t648) {
                                                                goto gm_lb35;
                                                            }
                                                            void * t649 = F.l6;
                                                            void * t650 = F.l12;
                                                            uint32_t t651 = GM_LD(uint32_t, (((uint8_t *)t650) + 4));
                                                            void * t652 = F.l6;
                                                            void * t653 = F.l12;
                                                            uint32_t t654 = GM_LD(uint32_t, (((uint8_t *)t653) + 8));
                                                            uint64_t t655 = GM_LD(uint64_t, (((uint8_t *)t652) + (uintptr_t)t654 * 8));
                                                            void * t656 = F.l6;
                                                            void * t657 = F.l12;
                                                            uint32_t t658 = GM_LD(uint32_t, (((uint8_t *)t657) + 12));
                                                            uint64_t t659 = GM_LD(uint64_t, (((uint8_t *)t656) + (uintptr_t)t658 * 8));
                                                            uint64_t t660 = (uint64_t)(t655 | t659);
                                                            GM_ST(uint64_t, (((uint8_t *)t649) + (uintptr_t)t651 * 8), t660);
                                                            goto gm_lb9;
                                                        }
gm_lb35:;
                                                        {
                                                            uint8_t t661 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t662 = (uint8_t)(t661 == ((uint8_t)28ULL));
                                                            if (!t662) {
                                                                goto gm_lb36;
                                                            }
                                                            void * t663 = F.l6;
                                                            void * t664 = F.l12;
                                                            uint32_t t665 = GM_LD(uint32_t, (((uint8_t *)t664) + 4));
                                                            void * t666 = F.l6;
                                                            void * t667 = F.l12;
                                                            uint32_t t668 = GM_LD(uint32_t, (((uint8_t *)t667) + 8));
                                                            uint64_t t669 = GM_LD(uint64_t, (((uint8_t *)t666) + (uintptr_t)t668 * 8));
                                                            void * t670 = F.l6;
                                                            void * t671 = F.l12;
                                                            uint32_t t672 = GM_LD(uint32_t, (((uint8_t *)t671) + 12));
                                                            uint64_t t673 = GM_LD(uint64_t, (((uint8_t *)t670) + (uintptr_t)t672 * 8));
                                                            uint64_t t674 = (uint64_t)(t669 ^ t673);
                                                            GM_ST(uint64_t, (((uint8_t *)t663) + (uintptr_t)t665 * 8), t674);
                                                            goto gm_lb9;
                                                        }
gm_lb36:;
                                                        {
                                                            uint8_t t675 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t676 = (uint8_t)(t675 == ((uint8_t)29ULL));
                                                            if (!t676) {
                                                                goto gm_lb37;
                                                            }
                                                            void * t677 = F.l6;
                                                            void * t678 = F.l12;
                                                            uint32_t t679 = GM_LD(uint32_t, (((uint8_t *)t678) + 4));
                                                            void * t680 = (void *)(((uint8_t *)t677) + (uintptr_t)t679 * 8);
                                                            F.l16 = t680;
                                                            void * t681 = F.l16;
                                                            void * t682 = F.l16;
                                                            uint64_t t683 = GM_LD(uint64_t, ((uint8_t *)t682));
                                                            void * t684 = F.l12;
                                                            uint32_t t685 = GM_LD(uint32_t, (((uint8_t *)t684) + 8));
                                                            uint64_t t686 = (uint64_t)t685;
                                                            void * t687 = F.l12;
                                                            uint32_t t688 = GM_LD(uint32_t, (((uint8_t *)t687) + 12));
                                                            uint64_t t689 = (uint64_t)t688;
                                                            unsigned __int128 n690 = (unsigned __int128)((uint64_t)32ULL);
                                                            if (n690 >= 64) gm_trap_shift((uint64_t)n690, "u64", gm_srcgc0h5so8ul3j, 331, 54);
                                                            uint64_t t691 = (uint64_t)((uint64_t)t689 << (int)n690);
                                                            uint64_t t692 = (uint64_t)(t686 | t691);
                                                            uint64_t t693 = (uint64_t)((uint64_t)t683 + (uint64_t)t692);
                                                            GM_ST(uint64_t, ((uint8_t *)t681), t693);
                                                            goto gm_lb9;
                                                        }
gm_lb37:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t694 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t695 = (uint8_t)(t694 == ((uint8_t)30ULL));
                                                            if (!t695) {
                                                                goto gm_lb38;
                                                            }
                                                            void * t696 = F.l6;
                                                            void * t697 = F.l12;
                                                            uint32_t t698 = GM_LD(uint32_t, (((uint8_t *)t697) + 4));
                                                            void * t699 = F.l6;
                                                            void * t700 = F.l12;
                                                            uint32_t t701 = GM_LD(uint32_t, (((uint8_t *)t700) + 8));
                                                            uint64_t t702 = GM_LD(uint64_t, (((uint8_t *)t699) + (uintptr_t)t701 * 8));
                                                            uint8_t t703 = ((t702 == ((uint64_t)0ULL)));
                                                            if (t703) {
                                                                F.l83 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l83 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t704 = F.l83;
                                                            GM_ST(uint64_t, (((uint8_t *)t696) + (uintptr_t)t698 * 8), t704);
                                                            goto gm_lb9;
                                                        }
gm_lb38:;
                                                        {
                                                            uint8_t t705 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t706 = (uint8_t)(t705 == ((uint8_t)31ULL));
                                                            if (!t706) {
                                                                goto gm_lb39;
                                                            }
                                                            void * t707 = F.l6;
                                                            void * t708 = F.l12;
                                                            uint32_t t709 = GM_LD(uint32_t, (((uint8_t *)t708) + 4));
                                                            void * t710 = F.l12;
                                                            uint16_t t711 = GM_LD(uint16_t, (((uint8_t *)t710) + 2));
                                                            uint8_t t712 = (!(t711 == ((uint16_t)0ULL)));
                                                            void * t713 = F.l12;
                                                            uint8_t t714 = GM_LD(uint8_t, (((uint8_t *)t713) + 1));
                                                            uint32_t t715 = (uint32_t)t714;
                                                            void * t716 = F.l6;
                                                            void * t717 = F.l12;
                                                            uint32_t t718 = GM_LD(uint32_t, (((uint8_t *)t717) + 8));
                                                            uint64_t t719 = GM_LD(uint64_t, (((uint8_t *)t716) + (uintptr_t)t718 * 8));
                                                            uint64_t t720 = gm_f_int_to_f64_apv3sst(t712, t715, t719);
                                                            GM_ST(uint64_t, (((uint8_t *)t707) + (uintptr_t)t709 * 8), t720);
                                                            goto gm_lb9;
                                                        }
gm_lb39:;
                                                        {
                                                            uint8_t t721 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t722 = (uint8_t)(t721 == ((uint8_t)32ULL));
                                                            if (!t722) {
                                                                goto gm_lb40;
                                                            }
                                                            void * t723 = F.l6;
                                                            void * t724 = F.l12;
                                                            uint32_t t725 = GM_LD(uint32_t, (((uint8_t *)t724) + 4));
                                                            void * t726 = F.l6;
                                                            void * t727 = F.l12;
                                                            uint32_t t728 = GM_LD(uint32_t, (((uint8_t *)t727) + 8));
                                                            uint64_t t729 = GM_LD(uint64_t, (((uint8_t *)t726) + (uintptr_t)t728 * 8));
                                                            void * t730 = F.l12;
                                                            uint16_t t731 = GM_LD(uint16_t, (((uint8_t *)t730) + 2));
                                                            uint32_t t732 = (uint32_t)t731;
                                                            uint64_t t733 = gm_f_mask64_vvoc1f6(t732);
                                                            uint64_t t734 = (uint64_t)(t729 & t733);
                                                            GM_ST(uint64_t, (((uint8_t *)t723) + (uintptr_t)t725 * 8), t734);
                                                            goto gm_lb9;
                                                        }
gm_lb40:;
                                                        {
                                                            uint8_t t735 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t736 = (uint8_t)(t735 == ((uint8_t)33ULL));
                                                            if (!t736) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t737 = F.l6;
                                                            void * t738 = F.l12;
                                                            uint32_t t739 = GM_LD(uint32_t, (((uint8_t *)t738) + 4));
                                                            void * t740 = F.l6;
                                                            void * t741 = F.l12;
                                                            uint32_t t742 = GM_LD(uint32_t, (((uint8_t *)t741) + 8));
                                                            uint64_t t743 = GM_LD(uint64_t, (((uint8_t *)t740) + (uintptr_t)t742 * 8));
                                                            void * t744 = F.l12;
                                                            uint8_t t745 = GM_LD(uint8_t, (((uint8_t *)t744) + 1));
                                                            uint32_t t746 = (uint32_t)t745;
                                                            int64_t t747 = gm_f_sext_g6f00aa(t743, t746);
                                                            uint64_t t748;
                                                            memset(&t748, 0, sizeof t748); memcpy(&t748, ((uint8_t *)&t747), sizeof t748 < 8 ? sizeof t748 : 8);
                                                            void * t749 = F.l12;
                                                            uint16_t t750 = GM_LD(uint16_t, (((uint8_t *)t749) + 2));
                                                            uint32_t t751 = (uint32_t)t750;
                                                            uint64_t t752 = gm_f_mask64_vvoc1f6(t751);
                                                            uint64_t t753 = (uint64_t)(t748 & t752);
                                                            GM_ST(uint64_t, (((uint8_t *)t737) + (uintptr_t)t739 * 8), t753);
                                                            goto gm_lb9;
                                                        }
gm_lb41:;
                                                        {
                                                            uint8_t t754 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t755 = (uint8_t)(t754 == ((uint8_t)34ULL));
                                                            if (!t755) {
                                                                goto gm_lb42;
                                                            }
                                                            void * t756 = F.l6;
                                                            void * t757 = F.l12;
                                                            uint32_t t758 = GM_LD(uint32_t, (((uint8_t *)t757) + 4));
                                                            void * t759 = F.l6;
                                                            void * t760 = F.l12;
                                                            uint32_t t761 = GM_LD(uint32_t, (((uint8_t *)t760) + 8));
                                                            uint64_t t762 = GM_LD(uint64_t, (((uint8_t *)t759) + (uintptr_t)t761 * 8));
                                                            void * t763 = F.l6;
                                                            void * t764 = F.l12;
                                                            uint32_t t765 = GM_LD(uint32_t, (((uint8_t *)t764) + 12));
                                                            uint64_t t766 = GM_LD(uint64_t, (((uint8_t *)t763) + (uintptr_t)t765 * 8));
                                                            uint8_t t767 = (t762 < t766);
                                                            if (t767) {
                                                                F.l84 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l84 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t768 = F.l84;
                                                            GM_ST(uint64_t, (((uint8_t *)t756) + (uintptr_t)t758 * 8), t768);
                                                            goto gm_lb9;
                                                        }
gm_lb42:;
                                                        {
                                                            uint8_t t769 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t770 = (uint8_t)(t769 == ((uint8_t)35ULL));
                                                            if (!t770) {
                                                                goto gm_lb43;
                                                            }
                                                            void * t771 = F.l6;
                                                            void * t772 = F.l12;
                                                            uint32_t t773 = GM_LD(uint32_t, (((uint8_t *)t772) + 4));
                                                            void * t774 = F.l6;
                                                            void * t775 = F.l12;
                                                            uint32_t t776 = GM_LD(uint32_t, (((uint8_t *)t775) + 8));
                                                            uint64_t t777 = GM_LD(uint64_t, (((uint8_t *)t774) + (uintptr_t)t776 * 8));
                                                            void * t778 = F.l6;
                                                            void * t779 = F.l12;
                                                            uint32_t t780 = GM_LD(uint32_t, (((uint8_t *)t779) + 12));
                                                            uint64_t t781 = GM_LD(uint64_t, (((uint8_t *)t778) + (uintptr_t)t780 * 8));
                                                            uint8_t t782 = (t777 <= t781);
                                                            if (t782) {
                                                                F.l85 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l85 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t783 = F.l85;
                                                            GM_ST(uint64_t, (((uint8_t *)t771) + (uintptr_t)t773 * 8), t783);
                                                            goto gm_lb9;
                                                        }
gm_lb43:;
                                                        {
                                                            uint8_t t784 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t785 = (uint8_t)(t784 == ((uint8_t)36ULL));
                                                            if (!t785) {
                                                                goto gm_lb44;
                                                            }
                                                            void * t786 = F.l6;
                                                            void * t787 = F.l12;
                                                            uint32_t t788 = GM_LD(uint32_t, (((uint8_t *)t787) + 4));
                                                            void * t789 = F.l6;
                                                            void * t790 = F.l12;
                                                            uint32_t t791 = GM_LD(uint32_t, (((uint8_t *)t790) + 8));
                                                            uint64_t t792 = GM_LD(uint64_t, (((uint8_t *)t789) + (uintptr_t)t791 * 8));
                                                            int64_t t793;
                                                            memset(&t793, 0, sizeof t793); memcpy(&t793, ((uint8_t *)&t792), sizeof t793 < 8 ? sizeof t793 : 8);
                                                            void * t794 = F.l6;
                                                            void * t795 = F.l12;
                                                            uint32_t t796 = GM_LD(uint32_t, (((uint8_t *)t795) + 12));
                                                            uint64_t t797 = GM_LD(uint64_t, (((uint8_t *)t794) + (uintptr_t)t796 * 8));
                                                            int64_t t798;
                                                            memset(&t798, 0, sizeof t798); memcpy(&t798, ((uint8_t *)&t797), sizeof t798 < 8 ? sizeof t798 : 8);
                                                            uint8_t t799 = (t793 < t798);
                                                            if (t799) {
                                                                F.l86 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l86 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t800 = F.l86;
                                                            GM_ST(uint64_t, (((uint8_t *)t786) + (uintptr_t)t788 * 8), t800);
                                                            goto gm_lb9;
                                                        }
gm_lb44:;
                                                        {
                                                            uint8_t t801 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t802 = (uint8_t)(t801 == ((uint8_t)37ULL));
                                                            if (!t802) {
                                                                goto gm_lb45;
                                                            }
                                                            void * t803 = F.l6;
                                                            void * t804 = F.l12;
                                                            uint32_t t805 = GM_LD(uint32_t, (((uint8_t *)t804) + 4));
                                                            void * t806 = F.l6;
                                                            void * t807 = F.l12;
                                                            uint32_t t808 = GM_LD(uint32_t, (((uint8_t *)t807) + 8));
                                                            uint64_t t809 = GM_LD(uint64_t, (((uint8_t *)t806) + (uintptr_t)t808 * 8));
                                                            int64_t t810;
                                                            memset(&t810, 0, sizeof t810); memcpy(&t810, ((uint8_t *)&t809), sizeof t810 < 8 ? sizeof t810 : 8);
                                                            void * t811 = F.l6;
                                                            void * t812 = F.l12;
                                                            uint32_t t813 = GM_LD(uint32_t, (((uint8_t *)t812) + 12));
                                                            uint64_t t814 = GM_LD(uint64_t, (((uint8_t *)t811) + (uintptr_t)t813 * 8));
                                                            int64_t t815;
                                                            memset(&t815, 0, sizeof t815); memcpy(&t815, ((uint8_t *)&t814), sizeof t815 < 8 ? sizeof t815 : 8);
                                                            uint8_t t816 = (t810 <= t815);
                                                            if (t816) {
                                                                F.l87 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l87 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t817 = F.l87;
                                                            GM_ST(uint64_t, (((uint8_t *)t803) + (uintptr_t)t805 * 8), t817);
                                                            goto gm_lb9;
                                                        }
gm_lb45:;
                                                        {
                                                            uint8_t t818 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t819 = (uint8_t)(t818 == ((uint8_t)38ULL));
                                                            if (!t819) {
                                                                goto gm_lb46;
                                                            }
                                                            void * t820 = F.l6;
                                                            void * t821 = F.l12;
                                                            uint32_t t822 = GM_LD(uint32_t, (((uint8_t *)t821) + 4));
                                                            void * t823 = F.l6;
                                                            void * t824 = F.l12;
                                                            uint32_t t825 = GM_LD(uint32_t, (((uint8_t *)t824) + 8));
                                                            uint64_t t826 = GM_LD(uint64_t, (((uint8_t *)t823) + (uintptr_t)t825 * 8));
                                                            void * t827 = F.l12;
                                                            uint16_t t828 = GM_LD(uint16_t, (((uint8_t *)t827) + 2));
                                                            uint32_t t829 = (uint32_t)t828;
                                                            int64_t t830 = gm_f_sext_g6f00aa(t826, t829);
                                                            void * t831 = F.l6;
                                                            void * t832 = F.l12;
                                                            uint32_t t833 = GM_LD(uint32_t, (((uint8_t *)t832) + 12));
                                                            uint64_t t834 = GM_LD(uint64_t, (((uint8_t *)t831) + (uintptr_t)t833 * 8));
                                                            void * t835 = F.l12;
                                                            uint16_t t836 = GM_LD(uint16_t, (((uint8_t *)t835) + 2));
                                                            uint32_t t837 = (uint32_t)t836;
                                                            int64_t t838 = gm_f_sext_g6f00aa(t834, t837);
                                                            uint8_t t839 = (t830 < t838);
                                                            if (t839) {
                                                                F.l88 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l88 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t840 = F.l88;
                                                            GM_ST(uint64_t, (((uint8_t *)t820) + (uintptr_t)t822 * 8), t840);
                                                            goto gm_lb9;
                                                        }
gm_lb46:;
                                                        {
                                                            uint8_t t841 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t842 = (uint8_t)(t841 == ((uint8_t)39ULL));
                                                            if (!t842) {
                                                                goto gm_lb47;
                                                            }
                                                            void * t843 = F.l6;
                                                            void * t844 = F.l12;
                                                            uint32_t t845 = GM_LD(uint32_t, (((uint8_t *)t844) + 4));
                                                            void * t846 = F.l6;
                                                            void * t847 = F.l12;
                                                            uint32_t t848 = GM_LD(uint32_t, (((uint8_t *)t847) + 8));
                                                            uint64_t t849 = GM_LD(uint64_t, (((uint8_t *)t846) + (uintptr_t)t848 * 8));
                                                            void * t850 = F.l12;
                                                            uint16_t t851 = GM_LD(uint16_t, (((uint8_t *)t850) + 2));
                                                            uint32_t t852 = (uint32_t)t851;
                                                            int64_t t853 = gm_f_sext_g6f00aa(t849, t852);
                                                            void * t854 = F.l6;
                                                            void * t855 = F.l12;
                                                            uint32_t t856 = GM_LD(uint32_t, (((uint8_t *)t855) + 12));
                                                            uint64_t t857 = GM_LD(uint64_t, (((uint8_t *)t854) + (uintptr_t)t856 * 8));
                                                            void * t858 = F.l12;
                                                            uint16_t t859 = GM_LD(uint16_t, (((uint8_t *)t858) + 2));
                                                            uint32_t t860 = (uint32_t)t859;
                                                            int64_t t861 = gm_f_sext_g6f00aa(t857, t860);
                                                            uint8_t t862 = (t853 <= t861);
                                                            if (t862) {
                                                                F.l89 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l89 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t863 = F.l89;
                                                            GM_ST(uint64_t, (((uint8_t *)t843) + (uintptr_t)t845 * 8), t863);
                                                            goto gm_lb9;
                                                        }
gm_lb47:;
                                                        {
                                                            uint8_t t864 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t865 = (uint8_t)(t864 == ((uint8_t)40ULL));
                                                            if (!t865) {
                                                                goto gm_lb48;
                                                            }
                                                            void * t866 = F.l6;
                                                            void * t867 = F.l12;
                                                            uint32_t t868 = GM_LD(uint32_t, (((uint8_t *)t867) + 4));
                                                            void * t869 = F.l6;
                                                            void * t870 = F.l12;
                                                            uint32_t t871 = GM_LD(uint32_t, (((uint8_t *)t870) + 8));
                                                            uint64_t t872 = GM_LD(uint64_t, (((uint8_t *)t869) + (uintptr_t)t871 * 8));
                                                            double t873;
                                                            memset(&t873, 0, sizeof t873); memcpy(&t873, ((uint8_t *)&t872), sizeof t873 < 8 ? sizeof t873 : 8);
                                                            void * t874 = F.l6;
                                                            void * t875 = F.l12;
                                                            uint32_t t876 = GM_LD(uint32_t, (((uint8_t *)t875) + 12));
                                                            uint64_t t877 = GM_LD(uint64_t, (((uint8_t *)t874) + (uintptr_t)t876 * 8));
                                                            double t878;
                                                            memset(&t878, 0, sizeof t878); memcpy(&t878, ((uint8_t *)&t877), sizeof t878 < 8 ? sizeof t878 : 8);
                                                            uint8_t t879 = (t873 < t878);
                                                            if (t879) {
                                                                F.l90 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l90 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t880 = F.l90;
                                                            GM_ST(uint64_t, (((uint8_t *)t866) + (uintptr_t)t868 * 8), t880);
                                                            goto gm_lb9;
                                                        }
gm_lb48:;
                                                        {
                                                            uint8_t t881 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t882 = (uint8_t)(t881 == ((uint8_t)41ULL));
                                                            if (!t882) {
                                                                goto gm_lb49;
                                                            }
                                                            void * t883 = F.l6;
                                                            void * t884 = F.l12;
                                                            uint32_t t885 = GM_LD(uint32_t, (((uint8_t *)t884) + 4));
                                                            void * t886 = F.l6;
                                                            void * t887 = F.l12;
                                                            uint32_t t888 = GM_LD(uint32_t, (((uint8_t *)t887) + 8));
                                                            uint64_t t889 = GM_LD(uint64_t, (((uint8_t *)t886) + (uintptr_t)t888 * 8));
                                                            double t890;
                                                            memset(&t890, 0, sizeof t890); memcpy(&t890, ((uint8_t *)&t889), sizeof t890 < 8 ? sizeof t890 : 8);
                                                            void * t891 = F.l6;
                                                            void * t892 = F.l12;
                                                            uint32_t t893 = GM_LD(uint32_t, (((uint8_t *)t892) + 12));
                                                            uint64_t t894 = GM_LD(uint64_t, (((uint8_t *)t891) + (uintptr_t)t893 * 8));
                                                            double t895;
                                                            memset(&t895, 0, sizeof t895); memcpy(&t895, ((uint8_t *)&t894), sizeof t895 < 8 ? sizeof t895 : 8);
                                                            uint8_t t896 = (t890 <= t895);
                                                            if (t896) {
                                                                F.l91 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l91 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t897 = F.l91;
                                                            GM_ST(uint64_t, (((uint8_t *)t883) + (uintptr_t)t885 * 8), t897);
                                                            goto gm_lb9;
                                                        }
gm_lb49:;
                                                        {
                                                            uint8_t t898 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t899 = (uint8_t)(t898 == ((uint8_t)42ULL));
                                                            if (!t899) {
                                                                goto gm_lb50;
                                                            }
                                                            void * t900 = F.l6;
                                                            void * t901 = F.l12;
                                                            uint32_t t902 = GM_LD(uint32_t, (((uint8_t *)t901) + 4));
                                                            void * t903 = F.l6;
                                                            void * t904 = F.l12;
                                                            uint32_t t905 = GM_LD(uint32_t, (((uint8_t *)t904) + 8));
                                                            uint64_t t906 = GM_LD(uint64_t, (((uint8_t *)t903) + (uintptr_t)t905 * 8));
                                                            void * t907 = F.l6;
                                                            void * t908 = F.l12;
                                                            uint32_t t909 = GM_LD(uint32_t, (((uint8_t *)t908) + 12));
                                                            uint64_t t910 = GM_LD(uint64_t, (((uint8_t *)t907) + (uintptr_t)t909 * 8));
                                                            uint8_t t911 = ((t906 == t910));
                                                            if (t911) {
                                                                F.l92 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l92 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t912 = F.l92;
                                                            GM_ST(uint64_t, (((uint8_t *)t900) + (uintptr_t)t902 * 8), t912);
                                                            goto gm_lb9;
                                                        }
gm_lb50:;
                                                        {
                                                            uint8_t t913 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t914 = (uint8_t)(t913 == ((uint8_t)43ULL));
                                                            if (!t914) {
                                                                goto gm_lb51;
                                                            }
                                                            void * t915 = F.l6;
                                                            void * t916 = F.l12;
                                                            uint32_t t917 = GM_LD(uint32_t, (((uint8_t *)t916) + 4));
                                                            void * t918 = F.l6;
                                                            void * t919 = F.l12;
                                                            uint32_t t920 = GM_LD(uint32_t, (((uint8_t *)t919) + 8));
                                                            uint64_t t921 = GM_LD(uint64_t, (((uint8_t *)t918) + (uintptr_t)t920 * 8));
                                                            void * t922 = F.l6;
                                                            void * t923 = F.l12;
                                                            uint32_t t924 = GM_LD(uint32_t, (((uint8_t *)t923) + 12));
                                                            uint64_t t925 = GM_LD(uint64_t, (((uint8_t *)t922) + (uintptr_t)t924 * 8));
                                                            uint8_t t926 = ((t921 == t925));
                                                            if (t926) {
                                                                F.l93 = ((uint64_t)0ULL);
                                                            } else {
                                                                F.l93 = ((uint64_t)1ULL);
                                                            }
                                                            uint64_t t927 = F.l93;
                                                            GM_ST(uint64_t, (((uint8_t *)t915) + (uintptr_t)t917 * 8), t927);
                                                            goto gm_lb9;
                                                        }
gm_lb51:;
                                                        {
                                                            uint8_t t928 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t929 = (uint8_t)(t928 == ((uint8_t)44ULL));
                                                            if (!t929) {
                                                                goto gm_lb52;
                                                            }
                                                            void * t930 = F.l6;
                                                            void * t931 = F.l12;
                                                            uint32_t t932 = GM_LD(uint32_t, (((uint8_t *)t931) + 4));
                                                            uint64_t t933 = GM_LD(uint64_t, (((uint8_t *)t930) + (uintptr_t)t932 * 8));
                                                            void * t934 = F.l6;
                                                            void * t935 = F.l12;
                                                            uint32_t t936 = GM_LD(uint32_t, (((uint8_t *)t935) + 8));
                                                            uint64_t t937 = GM_LD(uint64_t, (((uint8_t *)t934) + (uintptr_t)t936 * 8));
                                                            uint8_t t938 = (t933 < t937);
                                                            uint8_t t939 = (uint8_t)!t938;
                                                            if (t939) {
                                                                void * t940 = F.l7;
                                                                void * t941 = F.l12;
                                                                uint32_t t942 = GM_LD(uint32_t, (((uint8_t *)t941) + 12));
                                                                uint64_t t943 = (uint64_t)t942;
                                                                void * t944 = gm_f_bc_at_91tc4br(t940, t943);
                                                                F.l9 = t944;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb52:;
                                                        {
                                                            uint8_t t945 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t946 = (uint8_t)(t945 == ((uint8_t)45ULL));
                                                            if (!t946) {
                                                                goto gm_lb53;
                                                            }
                                                            void * t947 = F.l6;
                                                            void * t948 = F.l12;
                                                            uint32_t t949 = GM_LD(uint32_t, (((uint8_t *)t948) + 4));
                                                            uint64_t t950 = GM_LD(uint64_t, (((uint8_t *)t947) + (uintptr_t)t949 * 8));
                                                            void * t951 = F.l6;
                                                            void * t952 = F.l12;
                                                            uint32_t t953 = GM_LD(uint32_t, (((uint8_t *)t952) + 8));
                                                            uint64_t t954 = GM_LD(uint64_t, (((uint8_t *)t951) + (uintptr_t)t953 * 8));
                                                            uint8_t t955 = (t950 <= t954);
                                                            uint8_t t956 = (uint8_t)!t955;
                                                            if (t956) {
                                                                void * t957 = F.l7;
                                                                void * t958 = F.l12;
                                                                uint32_t t959 = GM_LD(uint32_t, (((uint8_t *)t958) + 12));
                                                                uint64_t t960 = (uint64_t)t959;
                                                                void * t961 = gm_f_bc_at_91tc4br(t957, t960);
                                                                F.l9 = t961;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb53:;
                                                        {
                                                            uint8_t t962 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t963 = (uint8_t)(t962 == ((uint8_t)46ULL));
                                                            if (!t963) {
                                                                goto gm_lb54;
                                                            }
                                                            void * t964 = F.l6;
                                                            void * t965 = F.l12;
                                                            uint32_t t966 = GM_LD(uint32_t, (((uint8_t *)t965) + 4));
                                                            uint64_t t967 = GM_LD(uint64_t, (((uint8_t *)t964) + (uintptr_t)t966 * 8));
                                                            int64_t t968;
                                                            memset(&t968, 0, sizeof t968); memcpy(&t968, ((uint8_t *)&t967), sizeof t968 < 8 ? sizeof t968 : 8);
                                                            void * t969 = F.l6;
                                                            void * t970 = F.l12;
                                                            uint32_t t971 = GM_LD(uint32_t, (((uint8_t *)t970) + 8));
                                                            uint64_t t972 = GM_LD(uint64_t, (((uint8_t *)t969) + (uintptr_t)t971 * 8));
                                                            int64_t t973;
                                                            memset(&t973, 0, sizeof t973); memcpy(&t973, ((uint8_t *)&t972), sizeof t973 < 8 ? sizeof t973 : 8);
                                                            uint8_t t974 = (t968 < t973);
                                                            uint8_t t975 = (uint8_t)!t974;
                                                            if (t975) {
                                                                void * t976 = F.l7;
                                                                void * t977 = F.l12;
                                                                uint32_t t978 = GM_LD(uint32_t, (((uint8_t *)t977) + 12));
                                                                uint64_t t979 = (uint64_t)t978;
                                                                void * t980 = gm_f_bc_at_91tc4br(t976, t979);
                                                                F.l9 = t980;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb54:;
                                                        {
                                                            uint8_t t981 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t982 = (uint8_t)(t981 == ((uint8_t)47ULL));
                                                            if (!t982) {
                                                                goto gm_lb55;
                                                            }
                                                            void * t983 = F.l6;
                                                            void * t984 = F.l12;
                                                            uint32_t t985 = GM_LD(uint32_t, (((uint8_t *)t984) + 4));
                                                            uint64_t t986 = GM_LD(uint64_t, (((uint8_t *)t983) + (uintptr_t)t985 * 8));
                                                            int64_t t987;
                                                            memset(&t987, 0, sizeof t987); memcpy(&t987, ((uint8_t *)&t986), sizeof t987 < 8 ? sizeof t987 : 8);
                                                            void * t988 = F.l6;
                                                            void * t989 = F.l12;
                                                            uint32_t t990 = GM_LD(uint32_t, (((uint8_t *)t989) + 8));
                                                            uint64_t t991 = GM_LD(uint64_t, (((uint8_t *)t988) + (uintptr_t)t990 * 8));
                                                            int64_t t992;
                                                            memset(&t992, 0, sizeof t992); memcpy(&t992, ((uint8_t *)&t991), sizeof t992 < 8 ? sizeof t992 : 8);
                                                            uint8_t t993 = (t987 <= t992);
                                                            uint8_t t994 = (uint8_t)!t993;
                                                            if (t994) {
                                                                void * t995 = F.l7;
                                                                void * t996 = F.l12;
                                                                uint32_t t997 = GM_LD(uint32_t, (((uint8_t *)t996) + 12));
                                                                uint64_t t998 = (uint64_t)t997;
                                                                void * t999 = gm_f_bc_at_91tc4br(t995, t998);
                                                                F.l9 = t999;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb55:;
                                                        {
                                                            uint8_t t1000 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1001 = (uint8_t)(t1000 == ((uint8_t)48ULL));
                                                            if (!t1001) {
                                                                goto gm_lb56;
                                                            }
                                                            void * t1002 = F.l6;
                                                            void * t1003 = F.l12;
                                                            uint32_t t1004 = GM_LD(uint32_t, (((uint8_t *)t1003) + 4));
                                                            uint64_t t1005 = GM_LD(uint64_t, (((uint8_t *)t1002) + (uintptr_t)t1004 * 8));
                                                            void * t1006 = F.l12;
                                                            uint16_t t1007 = GM_LD(uint16_t, (((uint8_t *)t1006) + 2));
                                                            uint32_t t1008 = (uint32_t)t1007;
                                                            int64_t t1009 = gm_f_sext_g6f00aa(t1005, t1008);
                                                            void * t1010 = F.l6;
                                                            void * t1011 = F.l12;
                                                            uint32_t t1012 = GM_LD(uint32_t, (((uint8_t *)t1011) + 8));
                                                            uint64_t t1013 = GM_LD(uint64_t, (((uint8_t *)t1010) + (uintptr_t)t1012 * 8));
                                                            void * t1014 = F.l12;
                                                            uint16_t t1015 = GM_LD(uint16_t, (((uint8_t *)t1014) + 2));
                                                            uint32_t t1016 = (uint32_t)t1015;
                                                            int64_t t1017 = gm_f_sext_g6f00aa(t1013, t1016);
                                                            uint8_t t1018 = (t1009 < t1017);
                                                            uint8_t t1019 = (uint8_t)!t1018;
                                                            if (t1019) {
                                                                void * t1020 = F.l7;
                                                                void * t1021 = F.l12;
                                                                uint32_t t1022 = GM_LD(uint32_t, (((uint8_t *)t1021) + 12));
                                                                uint64_t t1023 = (uint64_t)t1022;
                                                                void * t1024 = gm_f_bc_at_91tc4br(t1020, t1023);
                                                                F.l9 = t1024;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb56:;
                                                        {
                                                            uint8_t t1025 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1026 = (uint8_t)(t1025 == ((uint8_t)49ULL));
                                                            if (!t1026) {
                                                                goto gm_lb57;
                                                            }
                                                            void * t1027 = F.l6;
                                                            void * t1028 = F.l12;
                                                            uint32_t t1029 = GM_LD(uint32_t, (((uint8_t *)t1028) + 4));
                                                            uint64_t t1030 = GM_LD(uint64_t, (((uint8_t *)t1027) + (uintptr_t)t1029 * 8));
                                                            void * t1031 = F.l12;
                                                            uint16_t t1032 = GM_LD(uint16_t, (((uint8_t *)t1031) + 2));
                                                            uint32_t t1033 = (uint32_t)t1032;
                                                            int64_t t1034 = gm_f_sext_g6f00aa(t1030, t1033);
                                                            void * t1035 = F.l6;
                                                            void * t1036 = F.l12;
                                                            uint32_t t1037 = GM_LD(uint32_t, (((uint8_t *)t1036) + 8));
                                                            uint64_t t1038 = GM_LD(uint64_t, (((uint8_t *)t1035) + (uintptr_t)t1037 * 8));
                                                            void * t1039 = F.l12;
                                                            uint16_t t1040 = GM_LD(uint16_t, (((uint8_t *)t1039) + 2));
                                                            uint32_t t1041 = (uint32_t)t1040;
                                                            int64_t t1042 = gm_f_sext_g6f00aa(t1038, t1041);
                                                            uint8_t t1043 = (t1034 <= t1042);
                                                            uint8_t t1044 = (uint8_t)!t1043;
                                                            if (t1044) {
                                                                void * t1045 = F.l7;
                                                                void * t1046 = F.l12;
                                                                uint32_t t1047 = GM_LD(uint32_t, (((uint8_t *)t1046) + 12));
                                                                uint64_t t1048 = (uint64_t)t1047;
                                                                void * t1049 = gm_f_bc_at_91tc4br(t1045, t1048);
                                                                F.l9 = t1049;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb57:;
                                                        {
                                                            uint8_t t1050 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1051 = (uint8_t)(t1050 == ((uint8_t)50ULL));
                                                            if (!t1051) {
                                                                goto gm_lb58;
                                                            }
                                                            void * t1052 = F.l6;
                                                            void * t1053 = F.l12;
                                                            uint32_t t1054 = GM_LD(uint32_t, (((uint8_t *)t1053) + 4));
                                                            uint64_t t1055 = GM_LD(uint64_t, (((uint8_t *)t1052) + (uintptr_t)t1054 * 8));
                                                            double t1056;
                                                            memset(&t1056, 0, sizeof t1056); memcpy(&t1056, ((uint8_t *)&t1055), sizeof t1056 < 8 ? sizeof t1056 : 8);
                                                            void * t1057 = F.l6;
                                                            void * t1058 = F.l12;
                                                            uint32_t t1059 = GM_LD(uint32_t, (((uint8_t *)t1058) + 8));
                                                            uint64_t t1060 = GM_LD(uint64_t, (((uint8_t *)t1057) + (uintptr_t)t1059 * 8));
                                                            double t1061;
                                                            memset(&t1061, 0, sizeof t1061); memcpy(&t1061, ((uint8_t *)&t1060), sizeof t1061 < 8 ? sizeof t1061 : 8);
                                                            uint8_t t1062 = (t1056 < t1061);
                                                            uint8_t t1063 = (uint8_t)!t1062;
                                                            if (t1063) {
                                                                void * t1064 = F.l7;
                                                                void * t1065 = F.l12;
                                                                uint32_t t1066 = GM_LD(uint32_t, (((uint8_t *)t1065) + 12));
                                                                uint64_t t1067 = (uint64_t)t1066;
                                                                void * t1068 = gm_f_bc_at_91tc4br(t1064, t1067);
                                                                F.l9 = t1068;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb58:;
                                                        {
                                                            uint8_t t1069 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1070 = (uint8_t)(t1069 == ((uint8_t)51ULL));
                                                            if (!t1070) {
                                                                goto gm_lb59;
                                                            }
                                                            void * t1071 = F.l6;
                                                            void * t1072 = F.l12;
                                                            uint32_t t1073 = GM_LD(uint32_t, (((uint8_t *)t1072) + 4));
                                                            uint64_t t1074 = GM_LD(uint64_t, (((uint8_t *)t1071) + (uintptr_t)t1073 * 8));
                                                            double t1075;
                                                            memset(&t1075, 0, sizeof t1075); memcpy(&t1075, ((uint8_t *)&t1074), sizeof t1075 < 8 ? sizeof t1075 : 8);
                                                            void * t1076 = F.l6;
                                                            void * t1077 = F.l12;
                                                            uint32_t t1078 = GM_LD(uint32_t, (((uint8_t *)t1077) + 8));
                                                            uint64_t t1079 = GM_LD(uint64_t, (((uint8_t *)t1076) + (uintptr_t)t1078 * 8));
                                                            double t1080;
                                                            memset(&t1080, 0, sizeof t1080); memcpy(&t1080, ((uint8_t *)&t1079), sizeof t1080 < 8 ? sizeof t1080 : 8);
                                                            uint8_t t1081 = (t1075 <= t1080);
                                                            uint8_t t1082 = (uint8_t)!t1081;
                                                            if (t1082) {
                                                                void * t1083 = F.l7;
                                                                void * t1084 = F.l12;
                                                                uint32_t t1085 = GM_LD(uint32_t, (((uint8_t *)t1084) + 12));
                                                                uint64_t t1086 = (uint64_t)t1085;
                                                                void * t1087 = gm_f_bc_at_91tc4br(t1083, t1086);
                                                                F.l9 = t1087;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb59:;
                                                        {
                                                            uint8_t t1088 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1089 = (uint8_t)(t1088 == ((uint8_t)52ULL));
                                                            if (!t1089) {
                                                                goto gm_lb60;
                                                            }
                                                            void * t1090 = F.l6;
                                                            void * t1091 = F.l12;
                                                            uint32_t t1092 = GM_LD(uint32_t, (((uint8_t *)t1091) + 4));
                                                            uint64_t t1093 = GM_LD(uint64_t, (((uint8_t *)t1090) + (uintptr_t)t1092 * 8));
                                                            void * t1094 = F.l6;
                                                            void * t1095 = F.l12;
                                                            uint32_t t1096 = GM_LD(uint32_t, (((uint8_t *)t1095) + 8));
                                                            uint64_t t1097 = GM_LD(uint64_t, (((uint8_t *)t1094) + (uintptr_t)t1096 * 8));
                                                            uint8_t t1098 = ((t1093 == t1097));
                                                            if (t1098) {
                                                                void * t1099 = F.l7;
                                                                void * t1100 = F.l12;
                                                                uint32_t t1101 = GM_LD(uint32_t, (((uint8_t *)t1100) + 12));
                                                                uint64_t t1102 = (uint64_t)t1101;
                                                                void * t1103 = gm_f_bc_at_91tc4br(t1099, t1102);
                                                                F.l9 = t1103;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb60:;
                                                        {
                                                            uint8_t t1104 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1105 = (uint8_t)(t1104 == ((uint8_t)53ULL));
                                                            if (!t1105) {
                                                                goto gm_lb61;
                                                            }
                                                            void * t1106 = F.l6;
                                                            void * t1107 = F.l12;
                                                            uint32_t t1108 = GM_LD(uint32_t, (((uint8_t *)t1107) + 4));
                                                            uint64_t t1109 = GM_LD(uint64_t, (((uint8_t *)t1106) + (uintptr_t)t1108 * 8));
                                                            void * t1110 = F.l6;
                                                            void * t1111 = F.l12;
                                                            uint32_t t1112 = GM_LD(uint32_t, (((uint8_t *)t1111) + 8));
                                                            uint64_t t1113 = GM_LD(uint64_t, (((uint8_t *)t1110) + (uintptr_t)t1112 * 8));
                                                            uint8_t t1114 = (!(t1109 == t1113));
                                                            if (t1114) {
                                                                void * t1115 = F.l7;
                                                                void * t1116 = F.l12;
                                                                uint32_t t1117 = GM_LD(uint32_t, (((uint8_t *)t1116) + 12));
                                                                uint64_t t1118 = (uint64_t)t1117;
                                                                void * t1119 = gm_f_bc_at_91tc4br(t1115, t1118);
                                                                F.l9 = t1119;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb61:;
                                                        {
                                                            uint8_t t1120 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1121 = (uint8_t)(t1120 == ((uint8_t)54ULL));
                                                            if (!t1121) {
                                                                goto gm_lb62;
                                                            }
                                                            void * t1122 = F.l7;
                                                            void * t1123 = F.l12;
                                                            uint32_t t1124 = GM_LD(uint32_t, (((uint8_t *)t1123) + 4));
                                                            uint64_t t1125 = (uint64_t)t1124;
                                                            void * t1126 = gm_f_bc_at_91tc4br(t1122, t1125);
                                                            F.l9 = t1126;
                                                            goto gm_lb8;
                                                        }
gm_lb62:;
                                                        {
                                                            uint8_t t1127 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1128 = (uint8_t)(t1127 == ((uint8_t)55ULL));
                                                            if (!t1128) {
                                                                goto gm_lb63;
                                                            }
                                                            void * t1129 = F.l6;
                                                            void * t1130 = F.l12;
                                                            uint32_t t1131 = GM_LD(uint32_t, (((uint8_t *)t1130) + 4));
                                                            uint64_t t1132 = GM_LD(uint64_t, (((uint8_t *)t1129) + (uintptr_t)t1131 * 8));
                                                            uint8_t t1133 = ((t1132 == ((uint64_t)0ULL)));
                                                            if (t1133) {
                                                                void * t1134 = F.l7;
                                                                void * t1135 = F.l12;
                                                                uint32_t t1136 = GM_LD(uint32_t, (((uint8_t *)t1135) + 12));
                                                                uint64_t t1137 = (uint64_t)t1136;
                                                                void * t1138 = gm_f_bc_at_91tc4br(t1134, t1137);
                                                                F.l9 = t1138;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb63:;
                                                        {
                                                            uint8_t t1139 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1140 = (uint8_t)(t1139 == ((uint8_t)56ULL));
                                                            if (!t1140) {
                                                                goto gm_lb64;
                                                            }
                                                            void * t1141 = F.l6;
                                                            void * t1142 = F.l12;
                                                            uint32_t t1143 = GM_LD(uint32_t, (((uint8_t *)t1142) + 4));
                                                            uint64_t t1144 = GM_LD(uint64_t, (((uint8_t *)t1141) + (uintptr_t)t1143 * 8));
                                                            uint8_t t1145 = (!(t1144 == ((uint64_t)0ULL)));
                                                            if (t1145) {
                                                                void * t1146 = F.l7;
                                                                void * t1147 = F.l12;
                                                                uint32_t t1148 = GM_LD(uint32_t, (((uint8_t *)t1147) + 12));
                                                                uint64_t t1149 = (uint64_t)t1148;
                                                                void * t1150 = gm_f_bc_at_91tc4br(t1146, t1149);
                                                                F.l9 = t1150;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb64:;
                                                        {
                                                            uint8_t t1151 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1152 = (uint8_t)(t1151 == ((uint8_t)57ULL));
                                                            if (!t1152) {
                                                                goto gm_lb65;
                                                            }
                                                            void * t1153 = F.l0;
                                                            uint8_t t1154 = gm_f_vm_tick_fast_qq2fddh(t1153);
                                                            uint8_t t1155 = (uint8_t)!t1154;
                                                            if (t1155) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1156 = F.l7;
                                                            void * t1157 = F.l12;
                                                            uint32_t t1158 = GM_LD(uint32_t, (((uint8_t *)t1157) + 4));
                                                            uint64_t t1159 = (uint64_t)t1158;
                                                            void * t1160 = gm_f_bc_at_91tc4br(t1156, t1159);
                                                            F.l9 = t1160;
                                                            goto gm_lb8;
                                                        }
gm_lb65:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t1161 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1162 = (uint8_t)(t1161 == ((uint8_t)58ULL));
                                                            if (!t1162) {
                                                                goto gm_lb66;
                                                            }
                                                            void * t1163 = F.l6;
                                                            void * t1164 = F.l12;
                                                            uint32_t t1165 = GM_LD(uint32_t, (((uint8_t *)t1164) + 4));
                                                            void * t1166 = F.l6;
                                                            void * t1167 = F.l12;
                                                            uint32_t t1168 = GM_LD(uint32_t, (((uint8_t *)t1167) + 8));
                                                            uint64_t t1169 = (uint64_t)t1168;
                                                            void * t1170 = gm_f_fat_pnqciib(t1166, t1169);
                                                            uint64_t t1171 = gm_f_ld1_adb1ani(t1170);
                                                            GM_ST(uint64_t, (((uint8_t *)t1163) + (uintptr_t)t1165 * 8), t1171);
                                                            goto gm_lb9;
                                                        }
gm_lb66:;
                                                        {
                                                            uint8_t t1172 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1173 = (uint8_t)(t1172 == ((uint8_t)59ULL));
                                                            if (!t1173) {
                                                                goto gm_lb67;
                                                            }
                                                            void * t1174 = F.l6;
                                                            void * t1175 = F.l12;
                                                            uint32_t t1176 = GM_LD(uint32_t, (((uint8_t *)t1175) + 4));
                                                            void * t1177 = F.l6;
                                                            void * t1178 = F.l12;
                                                            uint32_t t1179 = GM_LD(uint32_t, (((uint8_t *)t1178) + 8));
                                                            uint64_t t1180 = (uint64_t)t1179;
                                                            void * t1181 = gm_f_fat_pnqciib(t1177, t1180);
                                                            uint64_t t1182 = gm_f_ld2_gce8h7a(t1181);
                                                            GM_ST(uint64_t, (((uint8_t *)t1174) + (uintptr_t)t1176 * 8), t1182);
                                                            goto gm_lb9;
                                                        }
gm_lb67:;
                                                        {
                                                            uint8_t t1183 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1184 = (uint8_t)(t1183 == ((uint8_t)60ULL));
                                                            if (!t1184) {
                                                                goto gm_lb68;
                                                            }
                                                            void * t1185 = F.l6;
                                                            void * t1186 = F.l12;
                                                            uint32_t t1187 = GM_LD(uint32_t, (((uint8_t *)t1186) + 4));
                                                            void * t1188 = F.l6;
                                                            void * t1189 = F.l12;
                                                            uint32_t t1190 = GM_LD(uint32_t, (((uint8_t *)t1189) + 8));
                                                            uint64_t t1191 = (uint64_t)t1190;
                                                            void * t1192 = gm_f_fat_pnqciib(t1188, t1191);
                                                            uint64_t t1193 = gm_f_ld4_lj8nmpt(t1192);
                                                            GM_ST(uint64_t, (((uint8_t *)t1185) + (uintptr_t)t1187 * 8), t1193);
                                                            goto gm_lb9;
                                                        }
gm_lb68:;
                                                        {
                                                            uint8_t t1194 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1195 = (uint8_t)(t1194 == ((uint8_t)61ULL));
                                                            if (!t1195) {
                                                                goto gm_lb69;
                                                            }
                                                            void * t1196 = F.l6;
                                                            void * t1197 = F.l12;
                                                            uint32_t t1198 = GM_LD(uint32_t, (((uint8_t *)t1197) + 4));
                                                            void * t1199 = F.l6;
                                                            void * t1200 = F.l12;
                                                            uint32_t t1201 = GM_LD(uint32_t, (((uint8_t *)t1200) + 8));
                                                            uint64_t t1202 = (uint64_t)t1201;
                                                            void * t1203 = gm_f_fat_pnqciib(t1199, t1202);
                                                            uint64_t t1204 = gm_f_ld8_ecs41ho(t1203);
                                                            GM_ST(uint64_t, (((uint8_t *)t1196) + (uintptr_t)t1198 * 8), t1204);
                                                            goto gm_lb9;
                                                        }
gm_lb69:;
                                                        {
                                                            uint8_t t1205 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1206 = (uint8_t)(t1205 == ((uint8_t)62ULL));
                                                            if (!t1206) {
                                                                goto gm_lb70;
                                                            }
                                                            void * t1207 = F.l6;
                                                            void * t1208 = F.l12;
                                                            uint32_t t1209 = GM_LD(uint32_t, (((uint8_t *)t1208) + 4));
                                                            uint64_t t1210 = (uint64_t)t1209;
                                                            void * t1211 = gm_f_fat_pnqciib(t1207, t1210);
                                                            void * t1212 = F.l6;
                                                            void * t1213 = F.l12;
                                                            uint32_t t1214 = GM_LD(uint32_t, (((uint8_t *)t1213) + 8));
                                                            uint64_t t1215 = GM_LD(uint64_t, (((uint8_t *)t1212) + (uintptr_t)t1214 * 8));
                                                            gm_f_st1_aqrj474(t1211, t1215);
                                                            goto gm_lb9;
                                                        }
gm_lb70:;
                                                        {
                                                            uint8_t t1216 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1217 = (uint8_t)(t1216 == ((uint8_t)63ULL));
                                                            if (!t1217) {
                                                                goto gm_lb71;
                                                            }
                                                            void * t1218 = F.l6;
                                                            void * t1219 = F.l12;
                                                            uint32_t t1220 = GM_LD(uint32_t, (((uint8_t *)t1219) + 4));
                                                            uint64_t t1221 = (uint64_t)t1220;
                                                            void * t1222 = gm_f_fat_pnqciib(t1218, t1221);
                                                            void * t1223 = F.l6;
                                                            void * t1224 = F.l12;
                                                            uint32_t t1225 = GM_LD(uint32_t, (((uint8_t *)t1224) + 8));
                                                            uint64_t t1226 = GM_LD(uint64_t, (((uint8_t *)t1223) + (uintptr_t)t1225 * 8));
                                                            gm_f_st2_lkdmkcq(t1222, t1226);
                                                            goto gm_lb9;
                                                        }
gm_lb71:;
                                                        {
                                                            uint8_t t1227 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1228 = (uint8_t)(t1227 == ((uint8_t)64ULL));
                                                            if (!t1228) {
                                                                goto gm_lb72;
                                                            }
                                                            void * t1229 = F.l6;
                                                            void * t1230 = F.l12;
                                                            uint32_t t1231 = GM_LD(uint32_t, (((uint8_t *)t1230) + 4));
                                                            uint64_t t1232 = (uint64_t)t1231;
                                                            void * t1233 = gm_f_fat_pnqciib(t1229, t1232);
                                                            void * t1234 = F.l6;
                                                            void * t1235 = F.l12;
                                                            uint32_t t1236 = GM_LD(uint32_t, (((uint8_t *)t1235) + 8));
                                                            uint64_t t1237 = GM_LD(uint64_t, (((uint8_t *)t1234) + (uintptr_t)t1236 * 8));
                                                            gm_f_st4_38u38jn(t1233, t1237);
                                                            goto gm_lb9;
                                                        }
gm_lb72:;
                                                        {
                                                            uint8_t t1238 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1239 = (uint8_t)(t1238 == ((uint8_t)65ULL));
                                                            if (!t1239) {
                                                                goto gm_lb73;
                                                            }
                                                            void * t1240 = F.l6;
                                                            void * t1241 = F.l12;
                                                            uint32_t t1242 = GM_LD(uint32_t, (((uint8_t *)t1241) + 4));
                                                            uint64_t t1243 = (uint64_t)t1242;
                                                            void * t1244 = gm_f_fat_pnqciib(t1240, t1243);
                                                            void * t1245 = F.l6;
                                                            void * t1246 = F.l12;
                                                            uint32_t t1247 = GM_LD(uint32_t, (((uint8_t *)t1246) + 8));
                                                            uint64_t t1248 = GM_LD(uint64_t, (((uint8_t *)t1245) + (uintptr_t)t1247 * 8));
                                                            gm_f_st8_6aops52(t1244, t1248);
                                                            goto gm_lb9;
                                                        }
gm_lb73:;
                                                        {
                                                            uint8_t t1249 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1250 = (uint8_t)(t1249 == ((uint8_t)66ULL));
                                                            if (!t1250) {
                                                                goto gm_lb74;
                                                            }
                                                            void * t1251 = F.l6;
                                                            void * t1252 = F.l12;
                                                            uint32_t t1253 = GM_LD(uint32_t, (((uint8_t *)t1252) + 4));
                                                            void * t1254 = F.l6;
                                                            void * t1255 = F.l12;
                                                            uint32_t t1256 = GM_LD(uint32_t, (((uint8_t *)t1255) + 8));
                                                            uint64_t t1257 = (uint64_t)t1256;
                                                            void * t1258 = F.l6;
                                                            void * t1259 = F.l12;
                                                            uint32_t t1260 = GM_LD(uint32_t, (((uint8_t *)t1259) + 12));
                                                            uint64_t t1261 = GM_LD(uint64_t, (((uint8_t *)t1258) + (uintptr_t)t1260 * 8));
                                                            uint64_t t1262 = gm_f_us_cuv01fp(t1261);
                                                            uint64_t r1263; bool o1264 = __builtin_add_overflow(t1257, t1262, &r1263);
                                                            if (o1264) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 412, 53);
                                                            uint64_t t1265 = r1263;
                                                            void * t1266 = gm_f_fat_pnqciib(t1254, t1265);
                                                            void * t1267 = F.l12;
                                                            uint8_t t1268 = GM_LD(uint8_t, (((uint8_t *)t1267) + 1));
                                                            uint64_t t1269 = gm_f_ldn_94iknnm(t1266, t1268);
                                                            GM_ST(uint64_t, (((uint8_t *)t1251) + (uintptr_t)t1253 * 8), t1269);
                                                            goto gm_lb9;
                                                        }
gm_lb74:;
                                                        {
                                                            uint8_t t1270 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1271 = (uint8_t)(t1270 == ((uint8_t)67ULL));
                                                            if (!t1271) {
                                                                goto gm_lb75;
                                                            }
                                                            void * t1272 = F.l6;
                                                            void * t1273 = F.l12;
                                                            uint32_t t1274 = GM_LD(uint32_t, (((uint8_t *)t1273) + 4));
                                                            uint64_t t1275 = (uint64_t)t1274;
                                                            void * t1276 = F.l6;
                                                            void * t1277 = F.l12;
                                                            uint32_t t1278 = GM_LD(uint32_t, (((uint8_t *)t1277) + 8));
                                                            uint64_t t1279 = GM_LD(uint64_t, (((uint8_t *)t1276) + (uintptr_t)t1278 * 8));
                                                            uint64_t t1280 = gm_f_us_cuv01fp(t1279);
                                                            uint64_t r1281; bool o1282 = __builtin_add_overflow(t1275, t1280, &r1281);
                                                            if (o1282) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 413, 42);
                                                            uint64_t t1283 = r1281;
                                                            void * t1284 = gm_f_fat_pnqciib(t1272, t1283);
                                                            void * t1285 = F.l12;
                                                            uint8_t t1286 = GM_LD(uint8_t, (((uint8_t *)t1285) + 1));
                                                            void * t1287 = F.l6;
                                                            void * t1288 = F.l12;
                                                            uint32_t t1289 = GM_LD(uint32_t, (((uint8_t *)t1288) + 12));
                                                            uint64_t t1290 = GM_LD(uint64_t, (((uint8_t *)t1287) + (uintptr_t)t1289 * 8));
                                                            gm_f_stn_cbrtno6(t1284, t1286, t1290);
                                                            goto gm_lb9;
                                                        }
gm_lb75:;
                                                        {
                                                            uint8_t t1291 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1292 = (uint8_t)(t1291 == ((uint8_t)68ULL));
                                                            if (!t1292) {
                                                                goto gm_lb76;
                                                            }
                                                            void * t1293 = F.l0;
                                                            void * t1294 = (void *)(((uint8_t *)t1293) + 112);
                                                            void * t1295 = F.l6;
                                                            void * t1296 = F.l12;
                                                            uint32_t t1297 = GM_LD(uint32_t, (((uint8_t *)t1296) + 8));
                                                            uint64_t t1298 = GM_LD(uint64_t, (((uint8_t *)t1295) + (uintptr_t)t1297 * 8));
                                                            void * t1299 = F.l12;
                                                            uint32_t t1300 = GM_LD(uint32_t, (((uint8_t *)t1299) + 12));
                                                            uint64_t t1301 = (uint64_t)t1300;
                                                            uint64_t t1302 = (uint64_t)((uint64_t)t1298 + (uint64_t)t1301);
                                                            void * t1303 = gm_f_view_qalkbv1(t1294, t1302, ((uint64_t)1ULL), ((uint8_t)0));
                                                            F.l94 = t1303;
                                                            uint8_t t1304 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l94)) != 0);
                                                            if (t1304) {
                                                                void * t1305 = GM_LD(void *, ((uint8_t *)&F.l94));
                                                                F.l17 = t1305;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1306 = F.l6;
                                                            void * t1307 = F.l12;
                                                            uint32_t t1308 = GM_LD(uint32_t, (((uint8_t *)t1307) + 4));
                                                            void * t1309 = F.l17;
                                                            uint64_t t1310 = gm_f_ld1_adb1ani(t1309);
                                                            GM_ST(uint64_t, (((uint8_t *)t1306) + (uintptr_t)t1308 * 8), t1310);
                                                            goto gm_lb9;
                                                        }
gm_lb76:;
                                                        {
                                                            uint8_t t1311 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1312 = (uint8_t)(t1311 == ((uint8_t)69ULL));
                                                            if (!t1312) {
                                                                goto gm_lb77;
                                                            }
                                                            void * t1313 = F.l0;
                                                            void * t1314 = F.l6;
                                                            void * t1315 = F.l12;
                                                            uint32_t t1316 = GM_LD(uint32_t, (((uint8_t *)t1315) + 8));
                                                            uint64_t t1317 = GM_LD(uint64_t, (((uint8_t *)t1314) + (uintptr_t)t1316 * 8));
                                                            void * t1318 = F.l12;
                                                            uint32_t t1319 = GM_LD(uint32_t, (((uint8_t *)t1318) + 12));
                                                            uint64_t t1320 = (uint64_t)t1319;
                                                            uint64_t t1321 = (uint64_t)((uint64_t)t1317 + (uint64_t)t1320);
                                                            void * t1322 = F.l12;
                                                            uint16_t t1323 = GM_LD(uint16_t, (((uint8_t *)t1322) + 2));
                                                            uint64_t t1324 = (uint64_t)t1323;
                                                            void * t1325 = gm_f_vm_view_fo2var1(t1313, t1321, ((uint64_t)2ULL), t1324, ((uint8_t)0));
                                                            F.l95 = t1325;
                                                            uint8_t t1326 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l95)) != 0);
                                                            if (t1326) {
                                                                void * t1327 = GM_LD(void *, ((uint8_t *)&F.l95));
                                                                F.l18 = t1327;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1328 = F.l6;
                                                            void * t1329 = F.l12;
                                                            uint32_t t1330 = GM_LD(uint32_t, (((uint8_t *)t1329) + 4));
                                                            void * t1331 = F.l18;
                                                            uint64_t t1332 = gm_f_ld2_gce8h7a(t1331);
                                                            GM_ST(uint64_t, (((uint8_t *)t1328) + (uintptr_t)t1330 * 8), t1332);
                                                            goto gm_lb9;
                                                        }
gm_lb77:;
                                                        {
                                                            uint8_t t1333 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1334 = (uint8_t)(t1333 == ((uint8_t)70ULL));
                                                            if (!t1334) {
                                                                goto gm_lb78;
                                                            }
                                                            void * t1335 = F.l0;
                                                            void * t1336 = F.l6;
                                                            void * t1337 = F.l12;
                                                            uint32_t t1338 = GM_LD(uint32_t, (((uint8_t *)t1337) + 8));
                                                            uint64_t t1339 = GM_LD(uint64_t, (((uint8_t *)t1336) + (uintptr_t)t1338 * 8));
                                                            void * t1340 = F.l12;
                                                            uint32_t t1341 = GM_LD(uint32_t, (((uint8_t *)t1340) + 12));
                                                            uint64_t t1342 = (uint64_t)t1341;
                                                            uint64_t t1343 = (uint64_t)((uint64_t)t1339 + (uint64_t)t1342);
                                                            void * t1344 = F.l12;
                                                            uint16_t t1345 = GM_LD(uint16_t, (((uint8_t *)t1344) + 2));
                                                            uint64_t t1346 = (uint64_t)t1345;
                                                            void * t1347 = gm_f_vm_view_fo2var1(t1335, t1343, ((uint64_t)4ULL), t1346, ((uint8_t)0));
                                                            F.l96 = t1347;
                                                            uint8_t t1348 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l96)) != 0);
                                                            if (t1348) {
                                                                void * t1349 = GM_LD(void *, ((uint8_t *)&F.l96));
                                                                F.l19 = t1349;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1350 = F.l6;
                                                            void * t1351 = F.l12;
                                                            uint32_t t1352 = GM_LD(uint32_t, (((uint8_t *)t1351) + 4));
                                                            void * t1353 = F.l19;
                                                            uint64_t t1354 = gm_f_ld4_lj8nmpt(t1353);
                                                            GM_ST(uint64_t, (((uint8_t *)t1350) + (uintptr_t)t1352 * 8), t1354);
                                                            goto gm_lb9;
                                                        }
gm_lb78:;
                                                        {
                                                            uint8_t t1355 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1356 = (uint8_t)(t1355 == ((uint8_t)71ULL));
                                                            if (!t1356) {
                                                                goto gm_lb79;
                                                            }
                                                            void * t1357 = F.l0;
                                                            void * t1358 = F.l6;
                                                            void * t1359 = F.l12;
                                                            uint32_t t1360 = GM_LD(uint32_t, (((uint8_t *)t1359) + 8));
                                                            uint64_t t1361 = GM_LD(uint64_t, (((uint8_t *)t1358) + (uintptr_t)t1360 * 8));
                                                            void * t1362 = F.l12;
                                                            uint32_t t1363 = GM_LD(uint32_t, (((uint8_t *)t1362) + 12));
                                                            uint64_t t1364 = (uint64_t)t1363;
                                                            uint64_t t1365 = (uint64_t)((uint64_t)t1361 + (uint64_t)t1364);
                                                            void * t1366 = F.l12;
                                                            uint16_t t1367 = GM_LD(uint16_t, (((uint8_t *)t1366) + 2));
                                                            uint64_t t1368 = (uint64_t)t1367;
                                                            void * t1369 = gm_f_vm_view_fo2var1(t1357, t1365, ((uint64_t)8ULL), t1368, ((uint8_t)0));
                                                            F.l97 = t1369;
                                                            uint8_t t1370 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l97)) != 0);
                                                            if (t1370) {
                                                                void * t1371 = GM_LD(void *, ((uint8_t *)&F.l97));
                                                                F.l20 = t1371;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1372 = F.l6;
                                                            void * t1373 = F.l12;
                                                            uint32_t t1374 = GM_LD(uint32_t, (((uint8_t *)t1373) + 4));
                                                            void * t1375 = F.l20;
                                                            uint64_t t1376 = gm_f_ld8_ecs41ho(t1375);
                                                            GM_ST(uint64_t, (((uint8_t *)t1372) + (uintptr_t)t1374 * 8), t1376);
                                                            goto gm_lb9;
                                                        }
gm_lb79:;
                                                        {
                                                            uint8_t t1377 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1378 = (uint8_t)(t1377 == ((uint8_t)72ULL));
                                                            if (!t1378) {
                                                                goto gm_lb80;
                                                            }
                                                            void * t1379 = F.l0;
                                                            void * t1380 = (void *)(((uint8_t *)t1379) + 112);
                                                            void * t1381 = F.l6;
                                                            void * t1382 = F.l12;
                                                            uint32_t t1383 = GM_LD(uint32_t, (((uint8_t *)t1382) + 4));
                                                            uint64_t t1384 = GM_LD(uint64_t, (((uint8_t *)t1381) + (uintptr_t)t1383 * 8));
                                                            void * t1385 = F.l12;
                                                            uint32_t t1386 = GM_LD(uint32_t, (((uint8_t *)t1385) + 12));
                                                            uint64_t t1387 = (uint64_t)t1386;
                                                            uint64_t t1388 = (uint64_t)((uint64_t)t1384 + (uint64_t)t1387);
                                                            void * t1389 = gm_f_view_qalkbv1(t1380, t1388, ((uint64_t)1ULL), ((uint8_t)1));
                                                            F.l98 = t1389;
                                                            uint8_t t1390 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l98)) != 0);
                                                            if (t1390) {
                                                                void * t1391 = GM_LD(void *, ((uint8_t *)&F.l98));
                                                                F.l21 = t1391;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1392 = F.l21;
                                                            void * t1393 = F.l6;
                                                            void * t1394 = F.l12;
                                                            uint32_t t1395 = GM_LD(uint32_t, (((uint8_t *)t1394) + 8));
                                                            uint64_t t1396 = GM_LD(uint64_t, (((uint8_t *)t1393) + (uintptr_t)t1395 * 8));
                                                            gm_f_st1_aqrj474(t1392, t1396);
                                                            goto gm_lb9;
                                                        }
gm_lb80:;
                                                        {
                                                            uint8_t t1397 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1398 = (uint8_t)(t1397 == ((uint8_t)73ULL));
                                                            if (!t1398) {
                                                                goto gm_lb81;
                                                            }
                                                            void * t1399 = F.l0;
                                                            void * t1400 = F.l6;
                                                            void * t1401 = F.l12;
                                                            uint32_t t1402 = GM_LD(uint32_t, (((uint8_t *)t1401) + 4));
                                                            uint64_t t1403 = GM_LD(uint64_t, (((uint8_t *)t1400) + (uintptr_t)t1402 * 8));
                                                            void * t1404 = F.l12;
                                                            uint32_t t1405 = GM_LD(uint32_t, (((uint8_t *)t1404) + 12));
                                                            uint64_t t1406 = (uint64_t)t1405;
                                                            uint64_t t1407 = (uint64_t)((uint64_t)t1403 + (uint64_t)t1406);
                                                            void * t1408 = F.l12;
                                                            uint16_t t1409 = GM_LD(uint16_t, (((uint8_t *)t1408) + 2));
                                                            uint64_t t1410 = (uint64_t)t1409;
                                                            void * t1411 = gm_f_vm_view_fo2var1(t1399, t1407, ((uint64_t)2ULL), t1410, ((uint8_t)1));
                                                            F.l99 = t1411;
                                                            uint8_t t1412 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l99)) != 0);
                                                            if (t1412) {
                                                                void * t1413 = GM_LD(void *, ((uint8_t *)&F.l99));
                                                                F.l22 = t1413;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1414 = F.l22;
                                                            void * t1415 = F.l6;
                                                            void * t1416 = F.l12;
                                                            uint32_t t1417 = GM_LD(uint32_t, (((uint8_t *)t1416) + 8));
                                                            uint64_t t1418 = GM_LD(uint64_t, (((uint8_t *)t1415) + (uintptr_t)t1417 * 8));
                                                            gm_f_st2_lkdmkcq(t1414, t1418);
                                                            goto gm_lb9;
                                                        }
gm_lb81:;
                                                        {
                                                            uint8_t t1419 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1420 = (uint8_t)(t1419 == ((uint8_t)74ULL));
                                                            if (!t1420) {
                                                                goto gm_lb82;
                                                            }
                                                            void * t1421 = F.l0;
                                                            void * t1422 = F.l6;
                                                            void * t1423 = F.l12;
                                                            uint32_t t1424 = GM_LD(uint32_t, (((uint8_t *)t1423) + 4));
                                                            uint64_t t1425 = GM_LD(uint64_t, (((uint8_t *)t1422) + (uintptr_t)t1424 * 8));
                                                            void * t1426 = F.l12;
                                                            uint32_t t1427 = GM_LD(uint32_t, (((uint8_t *)t1426) + 12));
                                                            uint64_t t1428 = (uint64_t)t1427;
                                                            uint64_t t1429 = (uint64_t)((uint64_t)t1425 + (uint64_t)t1428);
                                                            void * t1430 = F.l12;
                                                            uint16_t t1431 = GM_LD(uint16_t, (((uint8_t *)t1430) + 2));
                                                            uint64_t t1432 = (uint64_t)t1431;
                                                            void * t1433 = gm_f_vm_view_fo2var1(t1421, t1429, ((uint64_t)4ULL), t1432, ((uint8_t)1));
                                                            F.l100 = t1433;
                                                            uint8_t t1434 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l100)) != 0);
                                                            if (t1434) {
                                                                void * t1435 = GM_LD(void *, ((uint8_t *)&F.l100));
                                                                F.l23 = t1435;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1436 = F.l23;
                                                            void * t1437 = F.l6;
                                                            void * t1438 = F.l12;
                                                            uint32_t t1439 = GM_LD(uint32_t, (((uint8_t *)t1438) + 8));
                                                            uint64_t t1440 = GM_LD(uint64_t, (((uint8_t *)t1437) + (uintptr_t)t1439 * 8));
                                                            gm_f_st4_38u38jn(t1436, t1440);
                                                            goto gm_lb9;
                                                        }
gm_lb82:;
                                                        {
                                                            uint8_t t1441 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1442 = (uint8_t)(t1441 == ((uint8_t)75ULL));
                                                            if (!t1442) {
                                                                goto gm_lb83;
                                                            }
                                                            void * t1443 = F.l0;
                                                            void * t1444 = F.l6;
                                                            void * t1445 = F.l12;
                                                            uint32_t t1446 = GM_LD(uint32_t, (((uint8_t *)t1445) + 4));
                                                            uint64_t t1447 = GM_LD(uint64_t, (((uint8_t *)t1444) + (uintptr_t)t1446 * 8));
                                                            void * t1448 = F.l12;
                                                            uint32_t t1449 = GM_LD(uint32_t, (((uint8_t *)t1448) + 12));
                                                            uint64_t t1450 = (uint64_t)t1449;
                                                            uint64_t t1451 = (uint64_t)((uint64_t)t1447 + (uint64_t)t1450);
                                                            void * t1452 = F.l12;
                                                            uint16_t t1453 = GM_LD(uint16_t, (((uint8_t *)t1452) + 2));
                                                            uint64_t t1454 = (uint64_t)t1453;
                                                            void * t1455 = gm_f_vm_view_fo2var1(t1443, t1451, ((uint64_t)8ULL), t1454, ((uint8_t)1));
                                                            F.l101 = t1455;
                                                            uint8_t t1456 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l101)) != 0);
                                                            if (t1456) {
                                                                void * t1457 = GM_LD(void *, ((uint8_t *)&F.l101));
                                                                F.l24 = t1457;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1458 = F.l24;
                                                            void * t1459 = F.l6;
                                                            void * t1460 = F.l12;
                                                            uint32_t t1461 = GM_LD(uint32_t, (((uint8_t *)t1460) + 8));
                                                            uint64_t t1462 = GM_LD(uint64_t, (((uint8_t *)t1459) + (uintptr_t)t1461 * 8));
                                                            gm_f_st8_6aops52(t1458, t1462);
                                                            goto gm_lb9;
                                                        }
gm_lb83:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t1463 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                                    uint8_t t1464 = (uint8_t)(t1463 == ((uint8_t)76ULL));
                                                                    if (!t1464) {
                                                                        goto gm_lb86;
                                                                    }
                                                                    goto gm_lb85;
                                                                }
gm_lb86:;
                                                                {
                                                                    uint8_t t1465 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                                    uint8_t t1466 = (uint8_t)(t1465 == ((uint8_t)78ULL));
                                                                    if (!t1466) {
                                                                        goto gm_lb87;
                                                                    }
                                                                    goto gm_lb85;
                                                                }
gm_lb87:;
                                                                goto gm_lb84;
                                                            }
gm_lb85:;
                                                            void * t1467 = F.l6;
                                                            void * t1468 = F.l12;
                                                            uint32_t t1469 = GM_LD(uint32_t, (((uint8_t *)t1468) + 12));
                                                            uint64_t t1470 = GM_LD(uint64_t, (((uint8_t *)t1467) + (uintptr_t)t1469 * 8));
                                                            F.l25 = t1470;
                                                            {
                                                                {
                                                                    void * t1471 = F.l12;
                                                                    gm_t9qkh0rsooc8d t1472 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t1471));
                                                                    uint8_t t1473 = GM_LD(uint8_t, (((uint8_t *)&t1472) + 0));
                                                                    uint8_t t1474 = (uint8_t)((t1473 == ((uint8_t)76ULL)));
                                                                    if (!t1474) {
                                                                        goto gm_lb89;
                                                                    }
                                                                    uint64_t t1475 = F.l25;
                                                                    void * t1476 = F.l6;
                                                                    void * t1477 = F.l12;
                                                                    uint32_t t1478 = GM_LD(uint32_t, (((uint8_t *)t1477) + 8));
                                                                    uint64_t t1479 = (uint64_t)t1478;
                                                                    uint64_t r1480; bool o1481 = __builtin_add_overflow(t1479, ((uint64_t)1ULL), &r1480);
                                                                    if (o1481) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 448, 55);
                                                                    uint64_t t1482 = r1480;
                                                                    uint64_t t1483 = GM_LD(uint64_t, (((uint8_t *)t1476) + (uintptr_t)t1482 * 8));
                                                                    uint8_t t1484 = (t1475 >= t1483);
                                                                    if (!t1484) {
                                                                        goto gm_lb89;
                                                                    }
                                                                    goto gm_lb6;
                                                                }
gm_lb89:;
                                                            }
gm_lb88:;
                                                            void * t1485 = F.l0;
                                                            void * t1486 = F.l6;
                                                            void * t1487 = F.l12;
                                                            uint32_t t1488 = GM_LD(uint32_t, (((uint8_t *)t1487) + 8));
                                                            uint64_t t1489 = GM_LD(uint64_t, (((uint8_t *)t1486) + (uintptr_t)t1488 * 8));
                                                            uint64_t t1490 = F.l25;
                                                            void * t1491 = F.l12;
                                                            uint16_t t1492 = GM_LD(uint16_t, (((uint8_t *)t1491) + 2));
                                                            uint64_t t1493 = (uint64_t)t1492;
                                                            uint64_t t1494 = (uint64_t)((uint64_t)t1490 * (uint64_t)t1493);
                                                            uint64_t t1495 = (uint64_t)((uint64_t)t1489 + (uint64_t)t1494);
                                                            void * t1496 = F.l12;
                                                            uint8_t t1497 = GM_LD(uint8_t, (((uint8_t *)t1496) + 1));
                                                            uint64_t t1498 = (uint64_t)t1497;
                                                            void * t1499 = F.l12;
                                                            uint8_t t1500 = GM_LD(uint8_t, (((uint8_t *)t1499) + 1));
                                                            uint64_t t1501 = (uint64_t)t1500;
                                                            void * t1502 = gm_f_vm_view_fo2var1(t1485, t1495, t1498, t1501, ((uint8_t)0));
                                                            F.l102 = t1502;
                                                            uint8_t t1503 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l102)) != 0);
                                                            if (t1503) {
                                                                void * t1504 = GM_LD(void *, ((uint8_t *)&F.l102));
                                                                F.l26 = t1504;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1505 = F.l6;
                                                            void * t1506 = F.l12;
                                                            uint32_t t1507 = GM_LD(uint32_t, (((uint8_t *)t1506) + 4));
                                                            void * t1508 = F.l26;
                                                            void * t1509 = F.l12;
                                                            uint8_t t1510 = GM_LD(uint8_t, (((uint8_t *)t1509) + 1));
                                                            uint64_t t1511 = gm_f_ldn_94iknnm(t1508, t1510);
                                                            GM_ST(uint64_t, (((uint8_t *)t1505) + (uintptr_t)t1507 * 8), t1511);
                                                            goto gm_lb9;
                                                        }
gm_lb84:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t1512 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                                    uint8_t t1513 = (uint8_t)(t1512 == ((uint8_t)77ULL));
                                                                    if (!t1513) {
                                                                        goto gm_lb92;
                                                                    }
                                                                    goto gm_lb91;
                                                                }
gm_lb92:;
                                                                {
                                                                    uint8_t t1514 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                                    uint8_t t1515 = (uint8_t)(t1514 == ((uint8_t)79ULL));
                                                                    if (!t1515) {
                                                                        goto gm_lb93;
                                                                    }
                                                                    goto gm_lb91;
                                                                }
gm_lb93:;
                                                                goto gm_lb90;
                                                            }
gm_lb91:;
                                                            void * t1516 = F.l6;
                                                            void * t1517 = F.l12;
                                                            uint32_t t1518 = GM_LD(uint32_t, (((uint8_t *)t1517) + 12));
                                                            uint64_t t1519 = GM_LD(uint64_t, (((uint8_t *)t1516) + (uintptr_t)t1518 * 8));
                                                            F.l27 = t1519;
                                                            {
                                                                {
                                                                    void * t1520 = F.l12;
                                                                    gm_t9qkh0rsooc8d t1521 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t1520));
                                                                    uint8_t t1522 = GM_LD(uint8_t, (((uint8_t *)&t1521) + 0));
                                                                    uint8_t t1523 = (uint8_t)((t1522 == ((uint8_t)77ULL)));
                                                                    if (!t1523) {
                                                                        goto gm_lb95;
                                                                    }
                                                                    uint64_t t1524 = F.l27;
                                                                    void * t1525 = F.l6;
                                                                    void * t1526 = F.l12;
                                                                    uint32_t t1527 = GM_LD(uint32_t, (((uint8_t *)t1526) + 4));
                                                                    uint64_t t1528 = (uint64_t)t1527;
                                                                    uint64_t r1529; bool o1530 = __builtin_add_overflow(t1528, ((uint64_t)1ULL), &r1529);
                                                                    if (o1530) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 454, 55);
                                                                    uint64_t t1531 = r1529;
                                                                    uint64_t t1532 = GM_LD(uint64_t, (((uint8_t *)t1525) + (uintptr_t)t1531 * 8));
                                                                    uint8_t t1533 = (t1524 >= t1532);
                                                                    if (!t1533) {
                                                                        goto gm_lb95;
                                                                    }
                                                                    goto gm_lb6;
                                                                }
gm_lb95:;
                                                            }
gm_lb94:;
                                                            void * t1534 = F.l0;
                                                            void * t1535 = F.l6;
                                                            void * t1536 = F.l12;
                                                            uint32_t t1537 = GM_LD(uint32_t, (((uint8_t *)t1536) + 4));
                                                            uint64_t t1538 = GM_LD(uint64_t, (((uint8_t *)t1535) + (uintptr_t)t1537 * 8));
                                                            uint64_t t1539 = F.l27;
                                                            void * t1540 = F.l12;
                                                            uint16_t t1541 = GM_LD(uint16_t, (((uint8_t *)t1540) + 2));
                                                            uint64_t t1542 = (uint64_t)t1541;
                                                            uint64_t t1543 = (uint64_t)((uint64_t)t1539 * (uint64_t)t1542);
                                                            uint64_t t1544 = (uint64_t)((uint64_t)t1538 + (uint64_t)t1543);
                                                            void * t1545 = F.l12;
                                                            uint8_t t1546 = GM_LD(uint8_t, (((uint8_t *)t1545) + 1));
                                                            uint64_t t1547 = (uint64_t)t1546;
                                                            void * t1548 = F.l12;
                                                            uint8_t t1549 = GM_LD(uint8_t, (((uint8_t *)t1548) + 1));
                                                            uint64_t t1550 = (uint64_t)t1549;
                                                            void * t1551 = gm_f_vm_view_fo2var1(t1534, t1544, t1547, t1550, ((uint8_t)1));
                                                            F.l103 = t1551;
                                                            uint8_t t1552 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l103)) != 0);
                                                            if (t1552) {
                                                                void * t1553 = GM_LD(void *, ((uint8_t *)&F.l103));
                                                                F.l28 = t1553;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1554 = F.l28;
                                                            void * t1555 = F.l12;
                                                            uint8_t t1556 = GM_LD(uint8_t, (((uint8_t *)t1555) + 1));
                                                            void * t1557 = F.l6;
                                                            void * t1558 = F.l12;
                                                            uint32_t t1559 = GM_LD(uint32_t, (((uint8_t *)t1558) + 8));
                                                            uint64_t t1560 = GM_LD(uint64_t, (((uint8_t *)t1557) + (uintptr_t)t1559 * 8));
                                                            gm_f_stn_cbrtno6(t1554, t1556, t1560);
                                                            goto gm_lb9;
                                                        }
gm_lb90:;
                                                        {
                                                            uint8_t t1561 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1562 = (uint8_t)(t1561 == ((uint8_t)80ULL));
                                                            if (!t1562) {
                                                                goto gm_lb96;
                                                            }
                                                            void * t1563 = F.l6;
                                                            void * t1564 = F.l12;
                                                            uint32_t t1565 = GM_LD(uint32_t, (((uint8_t *)t1564) + 4));
                                                            void * t1566 = F.l6;
                                                            void * t1567 = F.l12;
                                                            uint32_t t1568 = GM_LD(uint32_t, (((uint8_t *)t1567) + 4));
                                                            uint64_t t1569 = GM_LD(uint64_t, (((uint8_t *)t1566) + (uintptr_t)t1568 * 8));
                                                            void * t1570 = F.l6;
                                                            void * t1571 = F.l12;
                                                            uint32_t t1572 = GM_LD(uint32_t, (((uint8_t *)t1571) + 8));
                                                            uint64_t t1573 = GM_LD(uint64_t, (((uint8_t *)t1570) + (uintptr_t)t1572 * 8));
                                                            void * t1574 = F.l12;
                                                            uint32_t t1575 = GM_LD(uint32_t, (((uint8_t *)t1574) + 12));
                                                            uint64_t t1576 = (uint64_t)t1575;
                                                            uint64_t t1577 = (uint64_t)((uint64_t)t1573 * (uint64_t)t1576);
                                                            uint64_t t1578 = (uint64_t)((uint64_t)t1569 + (uint64_t)t1577);
                                                            GM_ST(uint64_t, (((uint8_t *)t1563) + (uintptr_t)t1565 * 8), t1578);
                                                            goto gm_lb9;
                                                        }
gm_lb96:;
                                                        {
                                                            uint8_t t1579 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1580 = (uint8_t)(t1579 == ((uint8_t)81ULL));
                                                            if (!t1580) {
                                                                goto gm_lb97;
                                                            }
                                                            void * t1581 = F.l6;
                                                            void * t1582 = F.l12;
                                                            uint32_t t1583 = GM_LD(uint32_t, (((uint8_t *)t1582) + 12));
                                                            uint64_t t1584 = GM_LD(uint64_t, (((uint8_t *)t1581) + (uintptr_t)t1583 * 8));
                                                            F.l29 = t1584;
                                                            uint64_t t1585 = F.l29;
                                                            void * t1586 = F.l12;
                                                            uint16_t t1587 = GM_LD(uint16_t, (((uint8_t *)t1586) + 2));
                                                            uint64_t t1588 = (uint64_t)t1587;
                                                            uint8_t t1589 = (t1585 >= t1588);
                                                            if (t1589) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1590 = F.l6;
                                                            void * t1591 = F.l12;
                                                            uint32_t t1592 = GM_LD(uint32_t, (((uint8_t *)t1591) + 4));
                                                            void * t1593 = F.l6;
                                                            void * t1594 = F.l12;
                                                            uint32_t t1595 = GM_LD(uint32_t, (((uint8_t *)t1594) + 8));
                                                            uint64_t t1596 = GM_LD(uint64_t, (((uint8_t *)t1593) + (uintptr_t)t1595 * 8));
                                                            uint64_t t1597 = F.l29;
                                                            unsigned __int128 n1598 = (unsigned __int128)t1597;
                                                            if (n1598 >= 64) gm_trap_shift((uint64_t)n1598, "u64", gm_srcgc0h5so8ul3j, 462, 33);
                                                            uint64_t t1599 = (uint64_t)(t1596 >> (int)n1598);
                                                            GM_ST(uint64_t, (((uint8_t *)t1590) + (uintptr_t)t1592 * 8), t1599);
                                                            goto gm_lb9;
                                                        }
gm_lb97:;
                                                        {
                                                            uint8_t t1600 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1601 = (uint8_t)(t1600 == ((uint8_t)82ULL));
                                                            if (!t1601) {
                                                                goto gm_lb98;
                                                            }
                                                            void * t1602 = F.l6;
                                                            void * t1603 = F.l12;
                                                            uint32_t t1604 = GM_LD(uint32_t, (((uint8_t *)t1603) + 12));
                                                            uint64_t t1605 = GM_LD(uint64_t, (((uint8_t *)t1602) + (uintptr_t)t1604 * 8));
                                                            F.l30 = t1605;
                                                            uint64_t t1606 = F.l30;
                                                            void * t1607 = F.l12;
                                                            uint16_t t1608 = GM_LD(uint16_t, (((uint8_t *)t1607) + 2));
                                                            uint64_t t1609 = (uint64_t)t1608;
                                                            uint8_t t1610 = (t1606 >= t1609);
                                                            if (t1610) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1611 = F.l6;
                                                            void * t1612 = F.l12;
                                                            uint32_t t1613 = GM_LD(uint32_t, (((uint8_t *)t1612) + 4));
                                                            void * t1614 = F.l6;
                                                            void * t1615 = F.l12;
                                                            uint32_t t1616 = GM_LD(uint32_t, (((uint8_t *)t1615) + 8));
                                                            uint64_t t1617 = GM_LD(uint64_t, (((uint8_t *)t1614) + (uintptr_t)t1616 * 8));
                                                            void * t1618 = F.l12;
                                                            uint16_t t1619 = GM_LD(uint16_t, (((uint8_t *)t1618) + 2));
                                                            uint32_t t1620 = (uint32_t)t1619;
                                                            int64_t t1621 = gm_f_sext_g6f00aa(t1617, t1620);
                                                            uint64_t t1622 = F.l30;
                                                            uint32_t t1623 = (uint32_t)t1622;
                                                            unsigned __int128 n1624 = (unsigned __int128)t1623;
                                                            if (n1624 >= 64) gm_trap_shift((uint64_t)n1624, "i64", gm_srcgc0h5so8ul3j, 467, 34);
                                                            int64_t t1625 = (int64_t)(t1621 >> (int)n1624);
                                                            uint64_t t1626;
                                                            memset(&t1626, 0, sizeof t1626); memcpy(&t1626, ((uint8_t *)&t1625), sizeof t1626 < 8 ? sizeof t1626 : 8);
                                                            void * t1627 = F.l12;
                                                            uint16_t t1628 = GM_LD(uint16_t, (((uint8_t *)t1627) + 2));
                                                            uint32_t t1629 = (uint32_t)t1628;
                                                            uint64_t t1630 = gm_f_mask64_vvoc1f6(t1629);
                                                            uint64_t t1631 = (uint64_t)(t1626 & t1630);
                                                            GM_ST(uint64_t, (((uint8_t *)t1611) + (uintptr_t)t1613 * 8), t1631);
                                                            goto gm_lb9;
                                                        }
gm_lb98:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t1632 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1633 = (uint8_t)(t1632 == ((uint8_t)83ULL));
                                                            if (!t1633) {
                                                                goto gm_lb99;
                                                            }
                                                            void * t1634 = F.l6;
                                                            void * t1635 = F.l12;
                                                            uint32_t t1636 = GM_LD(uint32_t, (((uint8_t *)t1635) + 12));
                                                            uint64_t t1637 = GM_LD(uint64_t, (((uint8_t *)t1634) + (uintptr_t)t1636 * 8));
                                                            F.l31 = t1637;
                                                            uint64_t t1638 = F.l31;
                                                            void * t1639 = F.l12;
                                                            uint16_t t1640 = GM_LD(uint16_t, (((uint8_t *)t1639) + 2));
                                                            uint64_t t1641 = (uint64_t)t1640;
                                                            uint8_t t1642 = (t1638 >= t1641);
                                                            if (t1642) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1643 = F.l6;
                                                            void * t1644 = F.l12;
                                                            uint32_t t1645 = GM_LD(uint32_t, (((uint8_t *)t1644) + 4));
                                                            void * t1646 = F.l6;
                                                            void * t1647 = F.l12;
                                                            uint32_t t1648 = GM_LD(uint32_t, (((uint8_t *)t1647) + 8));
                                                            uint64_t t1649 = GM_LD(uint64_t, (((uint8_t *)t1646) + (uintptr_t)t1648 * 8));
                                                            uint64_t t1650 = F.l31;
                                                            unsigned __int128 n1651 = (unsigned __int128)t1650;
                                                            if (n1651 >= 64) gm_trap_shift((uint64_t)n1651, "u64", gm_srcgc0h5so8ul3j, 472, 34);
                                                            uint64_t t1652 = (uint64_t)((uint64_t)t1649 << (int)n1651);
                                                            void * t1653 = F.l12;
                                                            uint16_t t1654 = GM_LD(uint16_t, (((uint8_t *)t1653) + 2));
                                                            uint32_t t1655 = (uint32_t)t1654;
                                                            uint64_t t1656 = gm_f_mask64_vvoc1f6(t1655);
                                                            uint64_t t1657 = (uint64_t)(t1652 & t1656);
                                                            GM_ST(uint64_t, (((uint8_t *)t1643) + (uintptr_t)t1645 * 8), t1657);
                                                            goto gm_lb9;
                                                        }
gm_lb99:;
                                                        {
                                                            uint8_t t1658 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1659 = (uint8_t)(t1658 == ((uint8_t)84ULL));
                                                            if (!t1659) {
                                                                goto gm_lb100;
                                                            }
                                                            void * t1660 = F.l6;
                                                            void * t1661 = F.l12;
                                                            uint32_t t1662 = GM_LD(uint32_t, (((uint8_t *)t1661) + 12));
                                                            uint64_t t1663 = GM_LD(uint64_t, (((uint8_t *)t1660) + (uintptr_t)t1662 * 8));
                                                            F.l32 = t1663;
                                                            uint64_t t1664 = F.l32;
                                                            void * t1665 = F.l12;
                                                            uint16_t t1666 = GM_LD(uint16_t, (((uint8_t *)t1665) + 2));
                                                            uint64_t t1667 = (uint64_t)t1666;
                                                            uint8_t t1668 = (t1664 >= t1667);
                                                            if (t1668) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1669 = F.l6;
                                                            void * t1670 = F.l12;
                                                            uint32_t t1671 = GM_LD(uint32_t, (((uint8_t *)t1670) + 8));
                                                            uint64_t t1672 = GM_LD(uint64_t, (((uint8_t *)t1669) + (uintptr_t)t1671 * 8));
                                                            F.l33 = t1672;
                                                            uint64_t t1673 = F.l33;
                                                            uint64_t t1674 = F.l32;
                                                            unsigned __int128 n1675 = (unsigned __int128)t1674;
                                                            if (n1675 >= 64) gm_trap_shift((uint64_t)n1675, "u64", gm_srcgc0h5so8ul3j, 478, 29);
                                                            uint64_t t1676 = (uint64_t)((uint64_t)t1673 << (int)n1675);
                                                            void * t1677 = F.l12;
                                                            uint16_t t1678 = GM_LD(uint16_t, (((uint8_t *)t1677) + 2));
                                                            uint32_t t1679 = (uint32_t)t1678;
                                                            uint64_t t1680 = gm_f_mask64_vvoc1f6(t1679);
                                                            uint64_t t1681 = (uint64_t)(t1676 & t1680);
                                                            F.l34 = t1681;
                                                            uint64_t t1682 = F.l34;
                                                            uint64_t t1683 = F.l32;
                                                            unsigned __int128 n1684 = (unsigned __int128)t1683;
                                                            if (n1684 >= 64) gm_trap_shift((uint64_t)n1684, "u64", gm_srcgc0h5so8ul3j, 479, 25);
                                                            uint64_t t1685 = (uint64_t)(t1682 >> (int)n1684);
                                                            uint64_t t1686 = F.l33;
                                                            uint8_t t1687 = (!(t1685 == t1686));
                                                            if (t1687) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1688 = F.l6;
                                                            void * t1689 = F.l12;
                                                            uint32_t t1690 = GM_LD(uint32_t, (((uint8_t *)t1689) + 4));
                                                            uint64_t t1691 = F.l34;
                                                            GM_ST(uint64_t, (((uint8_t *)t1688) + (uintptr_t)t1690 * 8), t1691);
                                                            goto gm_lb9;
                                                        }
gm_lb100:;
                                                        {
                                                            uint8_t t1692 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1693 = (uint8_t)(t1692 == ((uint8_t)85ULL));
                                                            if (!t1693) {
                                                                goto gm_lb101;
                                                            }
                                                            void * t1694 = F.l6;
                                                            void * t1695 = F.l12;
                                                            uint32_t t1696 = GM_LD(uint32_t, (((uint8_t *)t1695) + 12));
                                                            uint64_t t1697 = GM_LD(uint64_t, (((uint8_t *)t1694) + (uintptr_t)t1696 * 8));
                                                            F.l35 = t1697;
                                                            uint64_t t1698 = F.l35;
                                                            uint8_t t1699 = ((t1698 == ((uint64_t)0ULL)));
                                                            if (t1699) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1700 = F.l6;
                                                            void * t1701 = F.l12;
                                                            uint32_t t1702 = GM_LD(uint32_t, (((uint8_t *)t1701) + 4));
                                                            void * t1703 = F.l6;
                                                            void * t1704 = F.l12;
                                                            uint32_t t1705 = GM_LD(uint32_t, (((uint8_t *)t1704) + 8));
                                                            uint64_t t1706 = GM_LD(uint64_t, (((uint8_t *)t1703) + (uintptr_t)t1705 * 8));
                                                            uint64_t t1707 = F.l35;
                                                            if (t1707 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 485, 33);
                                                            uint64_t t1708 = (uint64_t)(t1706 / t1707);
                                                            GM_ST(uint64_t, (((uint8_t *)t1700) + (uintptr_t)t1702 * 8), t1708);
                                                            goto gm_lb9;
                                                        }
gm_lb101:;
                                                        {
                                                            uint8_t t1709 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1710 = (uint8_t)(t1709 == ((uint8_t)86ULL));
                                                            if (!t1710) {
                                                                goto gm_lb102;
                                                            }
                                                            void * t1711 = F.l6;
                                                            void * t1712 = F.l12;
                                                            uint32_t t1713 = GM_LD(uint32_t, (((uint8_t *)t1712) + 12));
                                                            uint64_t t1714 = GM_LD(uint64_t, (((uint8_t *)t1711) + (uintptr_t)t1713 * 8));
                                                            F.l36 = t1714;
                                                            uint64_t t1715 = F.l36;
                                                            uint8_t t1716 = ((t1715 == ((uint64_t)0ULL)));
                                                            if (t1716) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1717 = F.l6;
                                                            void * t1718 = F.l12;
                                                            uint32_t t1719 = GM_LD(uint32_t, (((uint8_t *)t1718) + 4));
                                                            void * t1720 = F.l6;
                                                            void * t1721 = F.l12;
                                                            uint32_t t1722 = GM_LD(uint32_t, (((uint8_t *)t1721) + 8));
                                                            uint64_t t1723 = GM_LD(uint64_t, (((uint8_t *)t1720) + (uintptr_t)t1722 * 8));
                                                            uint64_t t1724 = F.l36;
                                                            if (t1724 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 490, 33);
                                                            uint64_t t1725 = (uint64_t)(t1723 % t1724);
                                                            GM_ST(uint64_t, (((uint8_t *)t1717) + (uintptr_t)t1719 * 8), t1725);
                                                            goto gm_lb9;
                                                        }
gm_lb102:;
                                                        {
                                                            uint8_t t1726 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1727 = (uint8_t)(t1726 == ((uint8_t)87ULL));
                                                            if (!t1727) {
                                                                goto gm_lb103;
                                                            }
                                                            void * t1728 = F.l6;
                                                            void * t1729 = F.l12;
                                                            uint32_t t1730 = GM_LD(uint32_t, (((uint8_t *)t1729) + 8));
                                                            uint64_t t1731 = GM_LD(uint64_t, (((uint8_t *)t1728) + (uintptr_t)t1730 * 8));
                                                            void * t1732 = F.l12;
                                                            uint16_t t1733 = GM_LD(uint16_t, (((uint8_t *)t1732) + 2));
                                                            uint32_t t1734 = (uint32_t)t1733;
                                                            int64_t t1735 = gm_f_sext_g6f00aa(t1731, t1734);
                                                            F.l37 = t1735;
                                                            void * t1736 = F.l6;
                                                            void * t1737 = F.l12;
                                                            uint32_t t1738 = GM_LD(uint32_t, (((uint8_t *)t1737) + 12));
                                                            uint64_t t1739 = GM_LD(uint64_t, (((uint8_t *)t1736) + (uintptr_t)t1738 * 8));
                                                            void * t1740 = F.l12;
                                                            uint16_t t1741 = GM_LD(uint16_t, (((uint8_t *)t1740) + 2));
                                                            uint32_t t1742 = (uint32_t)t1741;
                                                            int64_t t1743 = gm_f_sext_g6f00aa(t1739, t1742);
                                                            F.l38 = t1743;
                                                            int64_t t1744 = F.l38;
                                                            uint8_t t1745 = ((t1744 == ((int64_t)0LL)));
                                                            if (t1745) {
                                                                F.l104 = ((uint8_t)1);
                                                            } else {
                                                                int64_t t1746 = F.l38;
                                                                uint8_t t1747 = ((t1746 == ((int64_t)-1LL)));
                                                                if (t1747) {
                                                                    int64_t t1748 = F.l37;
                                                                    void * t1749 = F.l12;
                                                                    uint16_t t1750 = GM_LD(uint16_t, (((uint8_t *)t1749) + 2));
                                                                    uint32_t t1751 = (uint32_t)t1750;
                                                                    int64_t t1752 = gm_f_lo64_91giin8(t1751);
                                                                    uint8_t t1753 = ((t1748 == t1752));
                                                                    F.l105 = t1753;
                                                                } else {
                                                                    F.l105 = ((uint8_t)0);
                                                                }
                                                                uint8_t t1754 = F.l105;
                                                                F.l104 = t1754;
                                                            }
                                                            uint8_t t1755 = F.l104;
                                                            if (t1755) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1756 = F.l6;
                                                            void * t1757 = F.l12;
                                                            uint32_t t1758 = GM_LD(uint32_t, (((uint8_t *)t1757) + 4));
                                                            int64_t t1759 = F.l37;
                                                            int64_t t1760 = F.l38;
                                                            if (t1760 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 496, 34);
                                                            if (t1759 == ((int64_t)(-9223372036854775807LL - 1)) && t1760 == (int64_t)-1) gm_trap("integer overflow in `/`", gm_srcgc0h5so8ul3j, 496, 34);
                                                            int64_t t1761 = (int64_t)(t1759 / t1760);
                                                            uint64_t t1762;
                                                            memset(&t1762, 0, sizeof t1762); memcpy(&t1762, ((uint8_t *)&t1761), sizeof t1762 < 8 ? sizeof t1762 : 8);
                                                            void * t1763 = F.l12;
                                                            uint16_t t1764 = GM_LD(uint16_t, (((uint8_t *)t1763) + 2));
                                                            uint32_t t1765 = (uint32_t)t1764;
                                                            uint64_t t1766 = gm_f_mask64_vvoc1f6(t1765);
                                                            uint64_t t1767 = (uint64_t)(t1762 & t1766);
                                                            GM_ST(uint64_t, (((uint8_t *)t1756) + (uintptr_t)t1758 * 8), t1767);
                                                            goto gm_lb9;
                                                        }
gm_lb103:;
                                                        {
                                                            uint8_t t1768 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1769 = (uint8_t)(t1768 == ((uint8_t)88ULL));
                                                            if (!t1769) {
                                                                goto gm_lb104;
                                                            }
                                                            void * t1770 = F.l6;
                                                            void * t1771 = F.l12;
                                                            uint32_t t1772 = GM_LD(uint32_t, (((uint8_t *)t1771) + 8));
                                                            uint64_t t1773 = GM_LD(uint64_t, (((uint8_t *)t1770) + (uintptr_t)t1772 * 8));
                                                            void * t1774 = F.l12;
                                                            uint16_t t1775 = GM_LD(uint16_t, (((uint8_t *)t1774) + 2));
                                                            uint32_t t1776 = (uint32_t)t1775;
                                                            int64_t t1777 = gm_f_sext_g6f00aa(t1773, t1776);
                                                            F.l39 = t1777;
                                                            void * t1778 = F.l6;
                                                            void * t1779 = F.l12;
                                                            uint32_t t1780 = GM_LD(uint32_t, (((uint8_t *)t1779) + 12));
                                                            uint64_t t1781 = GM_LD(uint64_t, (((uint8_t *)t1778) + (uintptr_t)t1780 * 8));
                                                            void * t1782 = F.l12;
                                                            uint16_t t1783 = GM_LD(uint16_t, (((uint8_t *)t1782) + 2));
                                                            uint32_t t1784 = (uint32_t)t1783;
                                                            int64_t t1785 = gm_f_sext_g6f00aa(t1781, t1784);
                                                            F.l40 = t1785;
                                                            int64_t t1786 = F.l40;
                                                            uint8_t t1787 = ((t1786 == ((int64_t)0LL)));
                                                            if (t1787) {
                                                                F.l106 = ((uint8_t)1);
                                                            } else {
                                                                int64_t t1788 = F.l40;
                                                                uint8_t t1789 = ((t1788 == ((int64_t)-1LL)));
                                                                if (t1789) {
                                                                    int64_t t1790 = F.l39;
                                                                    void * t1791 = F.l12;
                                                                    uint16_t t1792 = GM_LD(uint16_t, (((uint8_t *)t1791) + 2));
                                                                    uint32_t t1793 = (uint32_t)t1792;
                                                                    int64_t t1794 = gm_f_lo64_91giin8(t1793);
                                                                    uint8_t t1795 = ((t1790 == t1794));
                                                                    F.l107 = t1795;
                                                                } else {
                                                                    F.l107 = ((uint8_t)0);
                                                                }
                                                                uint8_t t1796 = F.l107;
                                                                F.l106 = t1796;
                                                            }
                                                            uint8_t t1797 = F.l106;
                                                            if (t1797) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1798 = F.l6;
                                                            void * t1799 = F.l12;
                                                            uint32_t t1800 = GM_LD(uint32_t, (((uint8_t *)t1799) + 4));
                                                            int64_t t1801 = F.l39;
                                                            int64_t t1802 = F.l40;
                                                            if (t1802 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 502, 34);
                                                            if (t1801 == ((int64_t)(-9223372036854775807LL - 1)) && t1802 == (int64_t)-1) gm_trap("integer overflow in `%`", gm_srcgc0h5so8ul3j, 502, 34);
                                                            int64_t t1803 = (int64_t)(t1801 % t1802);
                                                            uint64_t t1804;
                                                            memset(&t1804, 0, sizeof t1804); memcpy(&t1804, ((uint8_t *)&t1803), sizeof t1804 < 8 ? sizeof t1804 : 8);
                                                            void * t1805 = F.l12;
                                                            uint16_t t1806 = GM_LD(uint16_t, (((uint8_t *)t1805) + 2));
                                                            uint32_t t1807 = (uint32_t)t1806;
                                                            uint64_t t1808 = gm_f_mask64_vvoc1f6(t1807);
                                                            uint64_t t1809 = (uint64_t)(t1804 & t1808);
                                                            GM_ST(uint64_t, (((uint8_t *)t1798) + (uintptr_t)t1800 * 8), t1809);
                                                            goto gm_lb9;
                                                        }
gm_lb104:;
                                                        {
                                                            uint8_t t1810 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1811 = (uint8_t)(t1810 == ((uint8_t)89ULL));
                                                            if (!t1811) {
                                                                goto gm_lb105;
                                                            }
                                                            void * t1812 = F.l6;
                                                            void * t1813 = F.l5;
                                                            void * t1814 = GM_LD(void *, (((uint8_t *)t1813) + 8));
                                                            uint32_t t1815 = GM_LD(uint32_t, (((uint8_t *)t1814) + 88));
                                                            uint64_t t1816 = GM_LD(uint64_t, (((uint8_t *)t1812) + (uintptr_t)t1815 * 8));
                                                            uint64_t t1817 = gm_f_us_cuv01fp(t1816);
                                                            void * t1818 = GM_INT_TO_PTR(t1817);
                                                            F.l108 = t1818;
                                                            uint8_t t1819 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l108)) != 0);
                                                            if (t1819) {
                                                                void * t1820 = GM_LD(void *, ((uint8_t *)&F.l108));
                                                                F.l41 = t1820;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1821 = F.l12;
                                                            uint32_t t1822 = GM_LD(uint32_t, (((uint8_t *)t1821) + 8));
                                                            uint64_t t1823 = (uint64_t)t1822;
                                                            F.l42 = t1823;
                                                            void * t1824 = F.l41;
                                                            void * t1825 = GM_LD(void *, (((uint8_t *)t1824) + 64));
                                                            uint64_t t1826 = F.l42;
                                                            uint64_t t1827 = GM_LD(uint64_t, (((uint8_t *)t1825) + (uintptr_t)t1826 * 8));
                                                            uint8_t t1828 = (!(t1827 == ((uint64_t)0ULL)));
                                                            if (t1828) {
                                                                F.l109 = ((uint8_t)1);
                                                            } else {
                                                                void * t1829 = F.l41;
                                                                void * t1830 = GM_LD(void *, (((uint8_t *)t1829) + 16));
                                                                void * t1831 = GM_LD(void *, (((uint8_t *)t1830) + 112));
                                                                uint64_t t1832 = F.l42;
                                                                uint8_t t1833 = GM_LD(uint8_t, (((uint8_t *)t1831) + (uintptr_t)t1832 * 1));
                                                                F.l109 = t1833;
                                                            }
                                                            uint8_t t1834 = F.l109;
                                                            if (t1834) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1835 = F.l6;
                                                            void * t1836 = F.l12;
                                                            uint32_t t1837 = GM_LD(uint32_t, (((uint8_t *)t1836) + 4));
                                                            void * t1838 = F.l41;
                                                            void * t1839 = GM_LD(void *, (((uint8_t *)t1838) + 48));
                                                            void * t1840 = F.l41;
                                                            void * t1841 = GM_LD(void *, (((uint8_t *)t1840) + 16));
                                                            void * t1842 = GM_LD(void *, (((uint8_t *)t1841) + 64));
                                                            uint64_t t1843 = F.l42;
                                                            uint64_t t1844 = GM_LD(uint64_t, (((uint8_t *)t1842) + (uintptr_t)t1843 * 8));
                                                            uint64_t t1845 = gm_f_us_cuv01fp(t1844);
                                                            void * t1846 = F.l12;
                                                            uint32_t t1847 = GM_LD(uint32_t, (((uint8_t *)t1846) + 12));
                                                            uint64_t t1848 = (uint64_t)t1847;
                                                            uint64_t r1849; bool o1850 = __builtin_add_overflow(t1845, t1848, &r1849);
                                                            if (o1850) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 508, 52);
                                                            uint64_t t1851 = r1849;
                                                            void * t1852 = (void *)(((uint8_t *)t1839) + (uintptr_t)t1851 * 1);
                                                            void * t1853 = t1852;
                                                            void * t1854 = F.l12;
                                                            uint8_t t1855 = GM_LD(uint8_t, (((uint8_t *)t1854) + 1));
                                                            uint64_t t1856 = gm_f_ldn_94iknnm(t1853, t1855);
                                                            GM_ST(uint64_t, (((uint8_t *)t1835) + (uintptr_t)t1837 * 8), t1856);
                                                            goto gm_lb9;
                                                        }
gm_lb105:;
                                                        {
                                                            uint8_t t1857 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1858 = (uint8_t)(t1857 == ((uint8_t)90ULL));
                                                            if (!t1858) {
                                                                goto gm_lb106;
                                                            }
                                                            void * t1859 = F.l6;
                                                            void * t1860 = F.l5;
                                                            void * t1861 = GM_LD(void *, (((uint8_t *)t1860) + 8));
                                                            uint32_t t1862 = GM_LD(uint32_t, (((uint8_t *)t1861) + 88));
                                                            uint64_t t1863 = GM_LD(uint64_t, (((uint8_t *)t1859) + (uintptr_t)t1862 * 8));
                                                            uint64_t t1864 = gm_f_us_cuv01fp(t1863);
                                                            void * t1865 = GM_INT_TO_PTR(t1864);
                                                            F.l110 = t1865;
                                                            uint8_t t1866 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l110)) != 0);
                                                            if (t1866) {
                                                                void * t1867 = GM_LD(void *, ((uint8_t *)&F.l110));
                                                                F.l43 = t1867;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1868 = F.l12;
                                                            uint32_t t1869 = GM_LD(uint32_t, (((uint8_t *)t1868) + 4));
                                                            uint64_t t1870 = (uint64_t)t1869;
                                                            F.l44 = t1870;
                                                            void * t1871 = F.l43;
                                                            void * t1872 = GM_LD(void *, (((uint8_t *)t1871) + 64));
                                                            uint64_t t1873 = F.l44;
                                                            uint64_t t1874 = GM_LD(uint64_t, (((uint8_t *)t1872) + (uintptr_t)t1873 * 8));
                                                            uint8_t t1875 = (!(t1874 == ((uint64_t)0ULL)));
                                                            if (t1875) {
                                                                F.l111 = ((uint8_t)1);
                                                            } else {
                                                                void * t1876 = F.l43;
                                                                void * t1877 = GM_LD(void *, (((uint8_t *)t1876) + 16));
                                                                void * t1878 = GM_LD(void *, (((uint8_t *)t1877) + 112));
                                                                uint64_t t1879 = F.l44;
                                                                uint8_t t1880 = GM_LD(uint8_t, (((uint8_t *)t1878) + (uintptr_t)t1879 * 1));
                                                                F.l111 = t1880;
                                                            }
                                                            uint8_t t1881 = F.l111;
                                                            if (t1881) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1882 = F.l43;
                                                            void * t1883 = GM_LD(void *, (((uint8_t *)t1882) + 48));
                                                            void * t1884 = F.l43;
                                                            void * t1885 = GM_LD(void *, (((uint8_t *)t1884) + 16));
                                                            void * t1886 = GM_LD(void *, (((uint8_t *)t1885) + 64));
                                                            uint64_t t1887 = F.l44;
                                                            uint64_t t1888 = GM_LD(uint64_t, (((uint8_t *)t1886) + (uintptr_t)t1887 * 8));
                                                            uint64_t t1889 = gm_f_us_cuv01fp(t1888);
                                                            void * t1890 = F.l12;
                                                            uint32_t t1891 = GM_LD(uint32_t, (((uint8_t *)t1890) + 12));
                                                            uint64_t t1892 = (uint64_t)t1891;
                                                            uint64_t r1893; bool o1894 = __builtin_add_overflow(t1889, t1892, &r1893);
                                                            if (o1894) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 514, 40);
                                                            uint64_t t1895 = r1893;
                                                            void * t1896 = (void *)(((uint8_t *)t1883) + (uintptr_t)t1895 * 1);
                                                            void * t1897 = t1896;
                                                            void * t1898 = F.l12;
                                                            uint8_t t1899 = GM_LD(uint8_t, (((uint8_t *)t1898) + 1));
                                                            void * t1900 = F.l6;
                                                            void * t1901 = F.l12;
                                                            uint32_t t1902 = GM_LD(uint32_t, (((uint8_t *)t1901) + 8));
                                                            uint64_t t1903 = GM_LD(uint64_t, (((uint8_t *)t1900) + (uintptr_t)t1902 * 8));
                                                            gm_f_stn_cbrtno6(t1897, t1899, t1903);
                                                            goto gm_lb9;
                                                        }
gm_lb106:;
                                                        {
                                                            uint8_t t1904 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1905 = (uint8_t)(t1904 == ((uint8_t)91ULL));
                                                            if (!t1905) {
                                                                goto gm_lb107;
                                                            }
                                                            void * t1906 = F.l6;
                                                            void * t1907 = F.l12;
                                                            uint32_t t1908 = GM_LD(uint32_t, (((uint8_t *)t1907) + 12));
                                                            uint64_t t1909 = GM_LD(uint64_t, (((uint8_t *)t1906) + (uintptr_t)t1908 * 8));
                                                            F.l45 = t1909;
                                                            uint64_t t1910 = F.l45;
                                                            uint8_t t1911 = ((t1910 == ((uint64_t)0ULL)));
                                                            if (t1911) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1912 = F.l6;
                                                            void * t1913 = F.l12;
                                                            uint32_t t1914 = GM_LD(uint32_t, (((uint8_t *)t1913) + 4));
                                                            uint64_t t1915 = F.l45;
                                                            GM_ST(uint64_t, (((uint8_t *)t1912) + (uintptr_t)t1914 * 8), t1915);
                                                            goto gm_lb9;
                                                        }
gm_lb107:;
                                                        {
                                                            uint8_t t1916 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1917 = (uint8_t)(t1916 == ((uint8_t)92ULL));
                                                            if (!t1917) {
                                                                goto gm_lb108;
                                                            }
                                                            void * t1918 = F.l6;
                                                            void * t1919 = F.l12;
                                                            uint32_t t1920 = GM_LD(uint32_t, (((uint8_t *)t1919) + 12));
                                                            uint32_t t1921 = (uint32_t)(t1920 & ((uint32_t)65535ULL));
                                                            uint64_t t1922 = GM_LD(uint64_t, (((uint8_t *)t1918) + (uintptr_t)t1921 * 8));
                                                            F.l46 = t1922;
                                                            void * t1923 = F.l6;
                                                            void * t1924 = F.l12;
                                                            uint32_t t1925 = GM_LD(uint32_t, (((uint8_t *)t1924) + 12));
                                                            unsigned __int128 n1926 = (unsigned __int128)((uint64_t)16ULL);
                                                            if (n1926 >= 32) gm_trap_shift((uint64_t)n1926, "u32", gm_srcgc0h5so8ul3j, 523, 32);
                                                            uint32_t t1927 = (uint32_t)(t1925 >> (int)n1926);
                                                            uint64_t t1928 = GM_LD(uint64_t, (((uint8_t *)t1923) + (uintptr_t)t1927 * 8));
                                                            F.l47 = t1928;
                                                            void * t1929 = F.l12;
                                                            uint8_t t1930 = GM_LD(uint8_t, (((uint8_t *)t1929) + 1));
                                                            uint8_t t1931 = (uint8_t)(t1930 & ((uint8_t)2ULL));
                                                            uint8_t t1932 = (!(t1931 == ((uint8_t)0ULL)));
                                                            if (t1932) {
                                                                uint64_t t1933 = F.l47;
                                                                uint64_t r1934; bool o1935 = __builtin_add_overflow(t1933, ((uint64_t)1ULL), &r1934);
                                                                uint64_t t1936 = o1935 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r1934;
                                                                F.l47 = t1936;
                                                            }
                                                            uint64_t t1937 = F.l46;
                                                            uint64_t t1938 = F.l47;
                                                            uint8_t t1939 = (t1937 > t1938);
                                                            if (t1939) {
                                                                F.l112 = ((uint8_t)1);
                                                            } else {
                                                                void * t1940 = F.l12;
                                                                uint8_t t1941 = GM_LD(uint8_t, (((uint8_t *)t1940) + 1));
                                                                uint8_t t1942 = (uint8_t)(t1941 & ((uint8_t)1ULL));
                                                                uint8_t t1943 = (!(t1942 == ((uint8_t)0ULL)));
                                                                if (t1943) {
                                                                    uint64_t t1944 = F.l47;
                                                                    void * t1945 = F.l6;
                                                                    void * t1946 = F.l12;
                                                                    uint32_t t1947 = GM_LD(uint32_t, (((uint8_t *)t1946) + 8));
                                                                    uint64_t t1948 = (uint64_t)t1947;
                                                                    uint64_t r1949; bool o1950 = __builtin_add_overflow(t1948, ((uint64_t)1ULL), &r1949);
                                                                    if (o1950) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 525, 67);
                                                                    uint64_t t1951 = r1949;
                                                                    uint64_t t1952 = GM_LD(uint64_t, (((uint8_t *)t1945) + (uintptr_t)t1951 * 8));
                                                                    uint8_t t1953 = (t1944 > t1952);
                                                                    F.l113 = t1953;
                                                                } else {
                                                                    F.l113 = ((uint8_t)0);
                                                                }
                                                                uint8_t t1954 = F.l113;
                                                                F.l112 = t1954;
                                                            }
                                                            uint8_t t1955 = F.l112;
                                                            if (t1955) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1956 = F.l0;
                                                            uint64_t t1957 = GM_LD(uint64_t, (((uint8_t *)t1956) + 104));
                                                            if (!((uint64_t)(t1957) <= 255ULL)) gm_trap("integer conversion out of range", gm_srcgc0h5so8ul3j, 526, 27);
                                                            uint8_t t1958 = (uint8_t)t1957;
                                                            F.l48 = t1958;
                                                            void * t1959 = F.l6;
                                                            void * t1960 = F.l12;
                                                            uint32_t t1961 = GM_LD(uint32_t, (((uint8_t *)t1960) + 4));
                                                            uint64_t t1962 = (uint64_t)t1961;
                                                            void * t1963 = gm_f_fat_pnqciib(t1959, t1962);
                                                            uint8_t t1964 = F.l48;
                                                            void * t1965 = F.l6;
                                                            void * t1966 = F.l12;
                                                            uint32_t t1967 = GM_LD(uint32_t, (((uint8_t *)t1966) + 8));
                                                            uint64_t t1968 = GM_LD(uint64_t, (((uint8_t *)t1965) + (uintptr_t)t1967 * 8));
                                                            uint64_t t1969 = F.l46;
                                                            void * t1970 = F.l12;
                                                            uint16_t t1971 = GM_LD(uint16_t, (((uint8_t *)t1970) + 2));
                                                            uint64_t t1972 = (uint64_t)t1971;
                                                            uint64_t t1973 = (uint64_t)((uint64_t)t1969 * (uint64_t)t1972);
                                                            uint64_t t1974 = (uint64_t)((uint64_t)t1968 + (uint64_t)t1973);
                                                            gm_f_stn_cbrtno6(t1963, t1964, t1974);
                                                            void * t1975 = F.l6;
                                                            void * t1976 = F.l12;
                                                            uint32_t t1977 = GM_LD(uint32_t, (((uint8_t *)t1976) + 4));
                                                            uint64_t t1978 = (uint64_t)t1977;
                                                            uint8_t t1979 = F.l48;
                                                            uint64_t t1980 = (uint64_t)t1979;
                                                            uint64_t r1981; bool o1982 = __builtin_add_overflow(t1978, t1980, &r1981);
                                                            if (o1982) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 528, 35);
                                                            uint64_t t1983 = r1981;
                                                            void * t1984 = gm_f_fat_pnqciib(t1975, t1983);
                                                            uint8_t t1985 = F.l48;
                                                            uint64_t t1986 = F.l47;
                                                            uint64_t t1987 = F.l46;
                                                            uint64_t x1990 = t1986;
                                                            uint64_t r1988 = (uint64_t)(x1990 - t1987); bool o1989 = r1988 > x1990;
                                                            if (o1989) gm_trap("integer overflow in `-`", gm_srcgc0h5so8ul3j, 528, 64);
                                                            uint64_t t1991 = r1988;
                                                            gm_f_stn_cbrtno6(t1984, t1985, t1991);
                                                            goto gm_lb9;
                                                        }
gm_lb108:;
                                                        {
                                                            uint8_t t1992 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t1993 = (uint8_t)(t1992 == ((uint8_t)93ULL));
                                                            if (!t1993) {
                                                                goto gm_lb109;
                                                            }
                                                            void * t1994 = F.l6;
                                                            void * t1995 = F.l12;
                                                            uint32_t t1996 = GM_LD(uint32_t, (((uint8_t *)t1995) + 4));
                                                            uint64_t t1997 = GM_LD(uint64_t, (((uint8_t *)t1994) + (uintptr_t)t1996 * 8));
                                                            void * t1998 = F.l12;
                                                            uint32_t t1999 = GM_LD(uint32_t, (((uint8_t *)t1998) + 8));
                                                            uint64_t t2000 = (uint64_t)t1999;
                                                            uint64_t t2001 = (uint64_t)(t1997 & t2000);
                                                            uint8_t t2002 = (!(t2001 == ((uint64_t)0ULL)));
                                                            if (t2002) {
                                                                goto gm_lb6;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb109:;
                                                        {
                                                            uint8_t t2003 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t2004 = (uint8_t)(t2003 == ((uint8_t)94ULL));
                                                            if (!t2004) {
                                                                goto gm_lb110;
                                                            }
                                                            void * t2005 = F.l6;
                                                            void * t2006 = F.l12;
                                                            uint32_t t2007 = GM_LD(uint32_t, (((uint8_t *)t2006) + 4));
                                                            uint64_t t2008 = GM_LD(uint64_t, (((uint8_t *)t2005) + (uintptr_t)t2007 * 8));
                                                            void * t2009 = F.l6;
                                                            void * t2010 = F.l12;
                                                            uint32_t t2011 = GM_LD(uint32_t, (((uint8_t *)t2010) + 8));
                                                            uint64_t t2012 = GM_LD(uint64_t, (((uint8_t *)t2009) + (uintptr_t)t2011 * 8));
                                                            uint8_t t2013 = (t2008 >= t2012);
                                                            if (t2013) {
                                                                goto gm_lb6;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb110:;
                                                        {
                                                            uint8_t t2014 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t2015 = (uint8_t)(t2014 == ((uint8_t)95ULL));
                                                            if (!t2015) {
                                                                goto gm_lb111;
                                                            }
                                                            void * t2016 = F.l6;
                                                            void * t2017 = F.l12;
                                                            uint32_t t2018 = GM_LD(uint32_t, (((uint8_t *)t2017) + 8));
                                                            uint64_t t2019 = GM_LD(uint64_t, (((uint8_t *)t2016) + (uintptr_t)t2018 * 8));
                                                            F.l49 = t2019;
                                                            void * t2020 = F.l12;
                                                            uint8_t t2021 = GM_LD(uint8_t, (((uint8_t *)t2020) + 1));
                                                            uint8_t t2022 = (uint8_t)(t2021 & ((uint8_t)2ULL));
                                                            uint8_t t2023 = (!(t2022 == ((uint8_t)0ULL)));
                                                            if (t2023) {
                                                                uint64_t t2024 = F.l49;
                                                                uint64_t r2025; bool o2026 = __builtin_add_overflow(t2024, ((uint64_t)1ULL), &r2025);
                                                                uint64_t t2027 = o2026 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r2025;
                                                                F.l49 = t2027;
                                                            }
                                                            void * t2028 = F.l6;
                                                            void * t2029 = F.l12;
                                                            uint32_t t2030 = GM_LD(uint32_t, (((uint8_t *)t2029) + 4));
                                                            uint64_t t2031 = GM_LD(uint64_t, (((uint8_t *)t2028) + (uintptr_t)t2030 * 8));
                                                            uint64_t t2032 = F.l49;
                                                            uint8_t t2033 = (t2031 > t2032);
                                                            if (t2033) {
                                                                F.l114 = ((uint8_t)1);
                                                            } else {
                                                                void * t2034 = F.l12;
                                                                uint8_t t2035 = GM_LD(uint8_t, (((uint8_t *)t2034) + 1));
                                                                uint8_t t2036 = (uint8_t)(t2035 & ((uint8_t)1ULL));
                                                                uint8_t t2037 = (!(t2036 == ((uint8_t)0ULL)));
                                                                if (t2037) {
                                                                    uint64_t t2038 = F.l49;
                                                                    void * t2039 = F.l6;
                                                                    void * t2040 = F.l12;
                                                                    uint32_t t2041 = GM_LD(uint32_t, (((uint8_t *)t2040) + 12));
                                                                    uint64_t t2042 = GM_LD(uint64_t, (((uint8_t *)t2039) + (uintptr_t)t2041 * 8));
                                                                    uint8_t t2043 = (t2038 > t2042);
                                                                    F.l115 = t2043;
                                                                } else {
                                                                    F.l115 = ((uint8_t)0);
                                                                }
                                                                uint8_t t2044 = F.l115;
                                                                F.l114 = t2044;
                                                            }
                                                            uint8_t t2045 = F.l114;
                                                            if (t2045) {
                                                                goto gm_lb6;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb111:;
                                                        {
                                                            uint8_t t2046 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t2047 = (uint8_t)(t2046 == ((uint8_t)96ULL));
                                                            if (!t2047) {
                                                                goto gm_lb112;
                                                            }
                                                            void * t2048 = F.l0;
                                                            void * t2049 = F.l6;
                                                            void * t2050 = F.l12;
                                                            uint32_t t2051 = GM_LD(uint32_t, (((uint8_t *)t2050) + 8));
                                                            uint64_t t2052 = GM_LD(uint64_t, (((uint8_t *)t2049) + (uintptr_t)t2051 * 8));
                                                            void * t2053 = F.l12;
                                                            uint32_t t2054 = GM_LD(uint32_t, (((uint8_t *)t2053) + 12));
                                                            uint64_t t2055 = (uint64_t)t2054;
                                                            uint64_t t2056 = (uint64_t)((uint64_t)t2052 + (uint64_t)t2055);
                                                            void * t2057 = F.l12;
                                                            uint16_t t2058 = GM_LD(uint16_t, (((uint8_t *)t2057) + 2));
                                                            uint64_t t2059 = (uint64_t)t2058;
                                                            void * t2060 = F.l12;
                                                            uint8_t t2061 = GM_LD(uint8_t, (((uint8_t *)t2060) + 1));
                                                            uint64_t t2062 = (uint64_t)t2061;
                                                            unsigned __int128 n2063 = (unsigned __int128)t2062;
                                                            if (n2063 >= 64) gm_trap_shift((uint64_t)n2063, "u64", gm_srcgc0h5so8ul3j, 538, 69);
                                                            uint64_t r2064 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n2063);
                                                            bool o2065 = (uint64_t)(r2064 >> (int)n2063) != ((uint64_t)1ULL);
                                                            if (o2065) gm_trap("integer overflow in `<<`", gm_srcgc0h5so8ul3j, 538, 69);
                                                            uint64_t t2066 = r2064;
                                                            void * t2067 = gm_f_vm_view_fo2var1(t2048, t2056, t2059, t2066, ((uint8_t)0));
                                                            F.l116 = t2067;
                                                            uint8_t t2068 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l116)) != 0);
                                                            if (t2068) {
                                                                void * t2069 = GM_LD(void *, ((uint8_t *)&F.l116));
                                                                F.l50 = t2069;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t2070 = F.l6;
                                                            void * t2071 = F.l12;
                                                            uint32_t t2072 = GM_LD(uint32_t, (((uint8_t *)t2071) + 4));
                                                            uint64_t t2073 = (uint64_t)t2072;
                                                            void * t2074 = gm_f_fat_pnqciib(t2070, t2073);
                                                            void * t2075 = F.l12;
                                                            uint16_t t2076 = GM_LD(uint16_t, (((uint8_t *)t2075) + 2));
                                                            uint64_t t2077 = ((uintptr_t)t2076) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2078;
                                                            GM_ST(void *, (uint8_t *)&t2078, (void *)(((uint8_t *)t2074 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2078 + 8, (uintptr_t)(t2077));
                                                            void * t2079 = F.l50;
                                                            void * t2080 = F.l12;
                                                            uint16_t t2081 = GM_LD(uint16_t, (((uint8_t *)t2080) + 2));
                                                            uint64_t t2082 = ((uintptr_t)t2081) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2083;
                                                            GM_ST(void *, (uint8_t *)&t2083, (void *)(((uint8_t *)t2079 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2083 + 8, (uintptr_t)(t2082));
                                                            gm_b16_8 t2084 = GM_LD(gm_b16_8, ((uint8_t *)&t2083));
                                                            gm_f_copy_from_f7j6p05(t2078, t2084);
                                                            goto gm_lb9;
                                                        }
gm_lb112:;
                                                        {
                                                            uint8_t t2085 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t2086 = (uint8_t)(t2085 == ((uint8_t)97ULL));
                                                            if (!t2086) {
                                                                goto gm_lb113;
                                                            }
                                                            void * t2087 = F.l0;
                                                            void * t2088 = F.l6;
                                                            void * t2089 = F.l12;
                                                            uint32_t t2090 = GM_LD(uint32_t, (((uint8_t *)t2089) + 4));
                                                            uint64_t t2091 = GM_LD(uint64_t, (((uint8_t *)t2088) + (uintptr_t)t2090 * 8));
                                                            void * t2092 = F.l12;
                                                            uint32_t t2093 = GM_LD(uint32_t, (((uint8_t *)t2092) + 12));
                                                            uint64_t t2094 = (uint64_t)t2093;
                                                            uint64_t t2095 = (uint64_t)((uint64_t)t2091 + (uint64_t)t2094);
                                                            void * t2096 = F.l12;
                                                            uint16_t t2097 = GM_LD(uint16_t, (((uint8_t *)t2096) + 2));
                                                            uint64_t t2098 = (uint64_t)t2097;
                                                            void * t2099 = F.l12;
                                                            uint8_t t2100 = GM_LD(uint8_t, (((uint8_t *)t2099) + 1));
                                                            uint64_t t2101 = (uint64_t)t2100;
                                                            unsigned __int128 n2102 = (unsigned __int128)t2101;
                                                            if (n2102 >= 64) gm_trap_shift((uint64_t)n2102, "u64", gm_srcgc0h5so8ul3j, 542, 69);
                                                            uint64_t r2103 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n2102);
                                                            bool o2104 = (uint64_t)(r2103 >> (int)n2102) != ((uint64_t)1ULL);
                                                            if (o2104) gm_trap("integer overflow in `<<`", gm_srcgc0h5so8ul3j, 542, 69);
                                                            uint64_t t2105 = r2103;
                                                            void * t2106 = gm_f_vm_view_fo2var1(t2087, t2095, t2098, t2105, ((uint8_t)1));
                                                            F.l117 = t2106;
                                                            uint8_t t2107 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l117)) != 0);
                                                            if (t2107) {
                                                                void * t2108 = GM_LD(void *, ((uint8_t *)&F.l117));
                                                                F.l51 = t2108;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t2109 = F.l51;
                                                            void * t2110 = F.l12;
                                                            uint16_t t2111 = GM_LD(uint16_t, (((uint8_t *)t2110) + 2));
                                                            uint64_t t2112 = ((uintptr_t)t2111) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2113;
                                                            GM_ST(void *, (uint8_t *)&t2113, (void *)(((uint8_t *)t2109 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2113 + 8, (uintptr_t)(t2112));
                                                            void * t2114 = F.l6;
                                                            void * t2115 = F.l12;
                                                            uint32_t t2116 = GM_LD(uint32_t, (((uint8_t *)t2115) + 8));
                                                            uint64_t t2117 = (uint64_t)t2116;
                                                            void * t2118 = gm_f_fat_pnqciib(t2114, t2117);
                                                            void * t2119 = F.l12;
                                                            uint16_t t2120 = GM_LD(uint16_t, (((uint8_t *)t2119) + 2));
                                                            uint64_t t2121 = ((uintptr_t)t2120) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2122;
                                                            GM_ST(void *, (uint8_t *)&t2122, (void *)(((uint8_t *)t2118 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2122 + 8, (uintptr_t)(t2121));
                                                            gm_b16_8 t2123 = GM_LD(gm_b16_8, ((uint8_t *)&t2122));
                                                            gm_f_copy_from_f7j6p05(t2113, t2123);
                                                            goto gm_lb9;
                                                        }
gm_lb113:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t2124 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t2125 = (uint8_t)(t2124 == ((uint8_t)98ULL));
                                                            if (!t2125) {
                                                                goto gm_lb114;
                                                            }
                                                            void * t2126 = F.l12;
                                                            uint32_t t2127 = GM_LD(uint32_t, (((uint8_t *)t2126) + 12));
                                                            uint64_t t2128 = (uint64_t)t2127;
                                                            F.l52 = t2128;
                                                            void * t2129 = F.l6;
                                                            void * t2130 = F.l12;
                                                            uint32_t t2131 = GM_LD(uint32_t, (((uint8_t *)t2130) + 4));
                                                            uint64_t t2132 = (uint64_t)t2131;
                                                            void * t2133 = gm_f_fat_pnqciib(t2129, t2132);
                                                            uint64_t t2134 = F.l52;
                                                            uint64_t t2135 = ((uintptr_t)t2134) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2136;
                                                            GM_ST(void *, (uint8_t *)&t2136, (void *)(((uint8_t *)t2133 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2136 + 8, (uintptr_t)(t2135));
                                                            void * t2137 = F.l6;
                                                            void * t2138 = F.l12;
                                                            uint32_t t2139 = GM_LD(uint32_t, (((uint8_t *)t2138) + 8));
                                                            uint64_t t2140 = (uint64_t)t2139;
                                                            void * t2141 = gm_f_fat_pnqciib(t2137, t2140);
                                                            uint64_t t2142 = F.l52;
                                                            uint64_t t2143 = ((uintptr_t)t2142) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2144;
                                                            GM_ST(void *, (uint8_t *)&t2144, (void *)(((uint8_t *)t2141 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2144 + 8, (uintptr_t)(t2143));
                                                            gm_b16_8 t2145 = GM_LD(gm_b16_8, ((uint8_t *)&t2144));
                                                            gm_f_copy_from_f7j6p05(t2136, t2145);
                                                            goto gm_lb9;
                                                        }
gm_lb114:;
                                                        {
                                                            uint8_t t2146 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t2147 = (uint8_t)(t2146 == ((uint8_t)99ULL));
                                                            if (!t2147) {
                                                                goto gm_lb115;
                                                            }
                                                            void * t2148 = F.l6;
                                                            void * t2149 = F.l12;
                                                            uint32_t t2150 = GM_LD(uint32_t, (((uint8_t *)t2149) + 4));
                                                            uint64_t t2151 = (uint64_t)t2150;
                                                            void * t2152 = gm_f_fat_pnqciib(t2148, t2151);
                                                            void * t2153 = F.l12;
                                                            uint32_t t2154 = GM_LD(uint32_t, (((uint8_t *)t2153) + 8));
                                                            uint64_t t2155 = ((uintptr_t)t2154) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2156;
                                                            GM_ST(void *, (uint8_t *)&t2156, (void *)(((uint8_t *)t2152 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2156 + 8, (uintptr_t)(t2155));
                                                            gm_f_fill_abmf5g5(t2156, ((uint8_t)0ULL));
                                                            goto gm_lb9;
                                                        }
gm_lb115:;
                                                        {
                                                            uint8_t t2157 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t2158 = (uint8_t)(t2157 == ((uint8_t)100ULL));
                                                            if (!t2158) {
                                                                goto gm_lb116;
                                                            }
                                                            void * t2159 = F.l0;
                                                            void * t2160 = F.l5;
                                                            void * t2161 = F.l7;
                                                            void * t2162 = F.l9;
                                                            uint64_t t2163 = gm_f_bc_pc_vubo137(t2161, t2162);
                                                            void * t2164 = F.l12;
                                                            uint32_t t2165 = GM_LD(uint32_t, (((uint8_t *)t2164) + 4));
                                                            void * t2166 = gm_f_vm_push_2g99aig((void *)NULL, cx, NULL, t2159, t2160, t2163, t2165);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            F.l119 = t2166;
                                                            uint8_t t2167 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l119)) != 0);
                                                            if (t2167) {
                                                                void * t2168 = GM_LD(void *, ((uint8_t *)&F.l119));
                                                                F.l118 = t2168;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t2169 = F.l118;
                                                            F.l5 = t2169;
                                                            void * t2170 = F.l5;
                                                            void * t2171 = GM_LD(void *, (((uint8_t *)t2170) + 16));
                                                            F.l6 = t2171;
                                                            void * t2172 = F.l5;
                                                            void * t2173 = GM_LD(void *, (((uint8_t *)t2172) + 8));
                                                            void * t2174 = GM_LD(void *, (((uint8_t *)t2173) + 16));
                                                            F.l7 = t2174;
                                                            void * t2175 = F.l7;
                                                            F.l9 = t2175;
                                                            goto gm_lb8;
                                                        }
gm_lb116:;
                                                        {
                                                            uint8_t t2176 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                            uint8_t t2177 = (uint8_t)(t2176 == ((uint8_t)101ULL));
                                                            if (!t2177) {
                                                                goto gm_lb117;
                                                            }
                                                            void * t2178 = F.l6;
                                                            void * t2179 = F.l12;
                                                            uint32_t t2180 = GM_LD(uint32_t, (((uint8_t *)t2179) + 4));
                                                            uint64_t t2181 = GM_LD(uint64_t, (((uint8_t *)t2178) + (uintptr_t)t2180 * 8));
                                                            F.l53 = t2181;
                                                            void * t2182 = F.l5;
                                                            uint8_t t2183 = (uint8_t)(GM_LD(void *, ((uint8_t *)t2182)) != 0);
                                                            if (t2183) {
                                                                void * t2184 = GM_LD(void *, ((uint8_t *)t2182));
                                                                F.l54 = t2184;
                                                            } else {
                                                                void * t2185 = F.l5;
                                                                void * t2186 = GM_LD(void *, (((uint8_t *)t2185) + 8));
                                                                uint64_t t2187 = GM_LD(uint64_t, ((((uint8_t *)t2186) + 48) + 8));
                                                                uint8_t t2188 = (!(t2187 == ((uint64_t)0ULL)));
                                                                if (t2188) {
                                                                    void * t2189 = F.l0;
                                                                    void * t2190 = F.l5;
                                                                    void * t2191 = GM_LD(void *, (((uint8_t *)t2190) + 8));
                                                                    void * t2192 = F.l6;
                                                                    gm_b0_1 t2193 = gm_f_vm_drop_locals_63aeq2c((void *)NULL, cx, NULL, t2189, t2191, t2192);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                void * t2194 = F.l0;
                                                                void * t2195 = F.l5;
                                                                gm_b16_8 t2196 = GM_LD(gm_b16_8, (((uint8_t *)t2195) + 24));
                                                                uint64_t t2197 = F.l53;
                                                                gm_f_wr_word_npte9fs(t2194, t2196, t2197);
                                                                F.l11 = ((uint8_t)1);
                                                                goto gm_lb6;
                                                            }
                                                            {
                                                                {
                                                                    void * t2198 = F.l5;
                                                                    {
                                                                        {
                                                                            uint8_t t2199 = (uint8_t)(GM_LD(void *, (((uint8_t *)t2198) + 40)) != 0);
                                                                            if (t2199) {
                                                                                goto gm_lb121;
                                                                            }
                                                                            F.l120 = ((uint8_t)1);
                                                                            goto gm_lb120;
                                                                        }
gm_lb121:;
                                                                        {
                                                                            F.l120 = ((uint8_t)0);
                                                                            goto gm_lb120;
                                                                        }
gm_lb122:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcgc0h5so8ul3j, 565, 24);
                                                                    }
gm_lb120:;
                                                                    uint8_t t2200 = F.l120;
                                                                    if (!t2200) {
                                                                        goto gm_lb119;
                                                                    }
                                                                    void * t2201 = F.l5;
                                                                    uint32_t t2202 = GM_LD(uint32_t, (((uint8_t *)t2201) + 68));
                                                                    uint8_t t2203 = (!(t2202 == ((uint32_t)4294967295ULL)));
                                                                    if (!t2203) {
                                                                        goto gm_lb119;
                                                                    }
                                                                    void * t2204 = F.l5;
                                                                    void * t2205 = GM_LD(void *, (((uint8_t *)t2204) + 8));
                                                                    uint64_t t2206 = GM_LD(uint64_t, ((((uint8_t *)t2205) + 48) + 8));
                                                                    uint8_t t2207 = ((t2206 == ((uint64_t)0ULL)));
                                                                    if (!t2207) {
                                                                        goto gm_lb119;
                                                                    }
                                                                    void * t2208 = F.l54;
                                                                    void * t2209 = GM_LD(void *, (((uint8_t *)t2208) + 16));
                                                                    void * t2210 = F.l5;
                                                                    uint32_t t2211 = GM_LD(uint32_t, (((uint8_t *)t2210) + 68));
                                                                    uint64_t t2212 = F.l53;
                                                                    GM_ST(uint64_t, (((uint8_t *)t2209) + (uintptr_t)t2211 * 8), t2212);
                                                                    void * t2213 = F.l0;
                                                                    void * t2214 = F.l5;
                                                                    gm_f_vm_pop_3snfhib(t2213, t2214);
                                                                    void * t2215 = F.l54;
                                                                    void * t2216 = F.l54;
                                                                    uint64_t t2217 = GM_LD(uint64_t, (((uint8_t *)t2216) + 56));
                                                                    uint64_t t2218 = (uint64_t)((uint64_t)t2217 + (uint64_t)((uint64_t)1ULL));
                                                                    GM_ST(uint64_t, (((uint8_t *)t2215) + 56), t2218);
                                                                    void * t2219 = F.l54;
                                                                    F.l5 = t2219;
                                                                    goto gm_lb118;
                                                                }
gm_lb119:;
                                                                void * t2220 = F.l0;
                                                                void * t2221 = F.l5;
                                                                uint64_t t2222 = F.l53;
                                                                gm_f_vm_ret_ng182f0((void *)&F.l121, (void *)NULL, cx, NULL, t2220, t2221, ((uint8_t)1), t2222);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                uint8_t t2223 = (uint8_t)!((((uint8_t *)&F.l121))[0] != 0);
                                                                if (t2223) {
                                                                } else {
                                                                    gm_t76123gfet73g t2224 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l121) + 8));
                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2224);
                                                                    goto gm_fdone;
                                                                }
                                                                void * t2225 = GM_LD(void *, (((uint8_t *)&F.l121) + 8));
                                                                F.l5 = t2225;
                                                            }
gm_lb118:;
                                                            void * t2226 = F.l5;
                                                            void * t2227 = GM_LD(void *, (((uint8_t *)t2226) + 16));
                                                            F.l6 = t2227;
                                                            void * t2228 = F.l5;
                                                            void * t2229 = GM_LD(void *, (((uint8_t *)t2228) + 8));
                                                            void * t2230 = GM_LD(void *, (((uint8_t *)t2229) + 16));
                                                            F.l7 = t2230;
                                                            void * t2231 = F.l7;
                                                            void * t2232 = F.l5;
                                                            uint64_t t2233 = GM_LD(uint64_t, (((uint8_t *)t2232) + 56));
                                                            void * t2234 = gm_f_bc_at_91tc4br(t2231, t2233);
                                                            F.l9 = t2234;
                                                            goto gm_lb8;
                                                        }
gm_lb117:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t2235 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                                    uint8_t t2236 = (uint8_t)(t2235 == ((uint8_t)102ULL));
                                                                    if (!t2236) {
                                                                        goto gm_lb125;
                                                                    }
                                                                    goto gm_lb124;
                                                                }
gm_lb125:;
                                                                {
                                                                    uint8_t t2237 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                                    uint8_t t2238 = (uint8_t)(t2237 == ((uint8_t)103ULL));
                                                                    if (!t2238) {
                                                                        goto gm_lb126;
                                                                    }
                                                                    goto gm_lb124;
                                                                }
gm_lb126:;
                                                                goto gm_lb123;
                                                            }
gm_lb124:;
                                                            void * t2239 = F.l12;
                                                            gm_t9qkh0rsooc8d t2240 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t2239));
                                                            uint8_t t2241 = GM_LD(uint8_t, (((uint8_t *)&t2240) + 0));
                                                            uint8_t t2242 = (uint8_t)((t2241 == ((uint8_t)103ULL)));
                                                            gm_t9qkh0rsooc8d t2243;
                                                            GM_ST(uint8_t, ((uint8_t *)&t2243 + 0), ((uint8_t)103ULL));
                                                            if (t2242) {
                                                                void * t2244 = F.l5;
                                                                gm_b16_8 t2245 = GM_LD(gm_b16_8, (((uint8_t *)t2244) + 24));
                                                                void * t2246 = F.l6;
                                                                void * t2247 = F.l12;
                                                                uint32_t t2248 = GM_LD(uint32_t, (((uint8_t *)t2247) + 4));
                                                                uint64_t t2249 = (uint64_t)t2248;
                                                                void * t2250 = gm_f_fat_pnqciib(t2246, t2249);
                                                                void * t2251 = F.l12;
                                                                uint32_t t2252 = GM_LD(uint32_t, (((uint8_t *)t2251) + 8));
                                                                uint64_t t2253 = ((uintptr_t)t2252) - (uintptr_t)((uint64_t)0ULL);
                                                                gm_b16_8 t2254;
                                                                GM_ST(void *, (uint8_t *)&t2254, (void *)(((uint8_t *)t2250 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                                GM_ST(uintptr_t, (uint8_t *)&t2254 + 8, (uintptr_t)(t2253));
                                                                gm_b16_8 t2255 = GM_LD(gm_b16_8, ((uint8_t *)&t2254));
                                                                gm_f_copy_from_f7j6p05(t2245, t2255);
                                                            }
                                                            void * t2256 = F.l5;
                                                            {
                                                                {
                                                                    uint8_t t2257 = (uint8_t)(GM_LD(void *, ((uint8_t *)t2256)) != 0);
                                                                    if (t2257) {
                                                                        goto gm_lb128;
                                                                    }
                                                                    F.l122 = ((uint8_t)1);
                                                                    goto gm_lb127;
                                                                }
gm_lb128:;
                                                                {
                                                                    F.l122 = ((uint8_t)0);
                                                                    goto gm_lb127;
                                                                }
gm_lb129:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcgc0h5so8ul3j, 581, 24);
                                                            }
gm_lb127:;
                                                            uint8_t t2258 = F.l122;
                                                            if (t2258) {
                                                                void * t2259 = F.l5;
                                                                void * t2260 = GM_LD(void *, (((uint8_t *)t2259) + 8));
                                                                uint64_t t2261 = GM_LD(uint64_t, ((((uint8_t *)t2260) + 48) + 8));
                                                                uint8_t t2262 = (!(t2261 == ((uint64_t)0ULL)));
                                                                if (t2262) {
                                                                    void * t2263 = F.l0;
                                                                    void * t2264 = F.l5;
                                                                    void * t2265 = GM_LD(void *, (((uint8_t *)t2264) + 8));
                                                                    void * t2266 = F.l6;
                                                                    gm_b0_1 t2267 = gm_f_vm_drop_locals_63aeq2c((void *)NULL, cx, NULL, t2263, t2265, t2266);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                F.l11 = ((uint8_t)1);
                                                                goto gm_lb6;
                                                            }
                                                            void * t2268 = F.l0;
                                                            void * t2269 = F.l5;
                                                            gm_f_vm_ret_ng182f0((void *)&F.l123, (void *)NULL, cx, NULL, t2268, t2269, ((uint8_t)0), ((uint64_t)0ULL));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            uint8_t t2270 = (uint8_t)!((((uint8_t *)&F.l123))[0] != 0);
                                                            if (t2270) {
                                                            } else {
                                                                gm_t76123gfet73g t2271 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l123) + 8));
                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2271);
                                                                goto gm_fdone;
                                                            }
                                                            void * t2272 = GM_LD(void *, (((uint8_t *)&F.l123) + 8));
                                                            F.l5 = t2272;
                                                            void * t2273 = F.l5;
                                                            void * t2274 = GM_LD(void *, (((uint8_t *)t2273) + 16));
                                                            F.l6 = t2274;
                                                            void * t2275 = F.l5;
                                                            void * t2276 = GM_LD(void *, (((uint8_t *)t2275) + 8));
                                                            void * t2277 = GM_LD(void *, (((uint8_t *)t2276) + 16));
                                                            F.l7 = t2277;
                                                            void * t2278 = F.l7;
                                                            void * t2279 = F.l5;
                                                            uint64_t t2280 = GM_LD(uint64_t, (((uint8_t *)t2279) + 56));
                                                            void * t2281 = gm_f_bc_at_91tc4br(t2278, t2280);
                                                            F.l9 = t2281;
                                                            goto gm_lb8;
                                                        }
gm_lb123:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t2282 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                                    uint8_t t2283 = (uint8_t)(t2282 == ((uint8_t)0ULL));
                                                                    if (!t2283) {
                                                                        goto gm_lb132;
                                                                    }
                                                                    goto gm_lb131;
                                                                }
gm_lb132:;
                                                                {
                                                                    uint8_t t2284 = GM_LD(uint8_t, (((uint8_t *)gm_h177) + 0));
                                                                    uint8_t t2285 = (uint8_t)(t2284 == ((uint8_t)1ULL));
                                                                    if (!t2285) {
                                                                        goto gm_lb133;
                                                                    }
                                                                    goto gm_lb131;
                                                                }
gm_lb133:;
                                                                goto gm_lb130;
                                                            }
gm_lb131:;
                                                            goto gm_lb6;
                                                        }
gm_lb130:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcgc0h5so8ul3j, 294, 13);
                                                    }
                                                }
gm_lb9:;
                                            }
                                            {
                                                void * t2286 = F.l9;
                                                void * t2287 = gm_f_bc_at_91tc4br(t2286, ((uint64_t)1ULL));
                                                F.l9 = t2287;
                                            }
                                        }
gm_lb8:;
                                    }
                                }
                            }
gm_lb6:;
                        }
                        switch (gm_c_vm_run_j1mlbuk_2288(&F, env, cx, inst, gm_out)) {
                        case 1:
                            goto gm_lb3;
                        case 2:
                            goto gm_lad;
                        case 3:
                            goto gm_fdone;
                        }
                    }
gm_lb5:;
                }
            }
        }
gm_lb3:;
    }
    {
        void * t2369 = F.l2;
        uint8_t t2370 = GM_LD(uint8_t, (((uint8_t *)t2369) + 160));
        if (t2370) {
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
        {
            {
                void * t2371 = GM_LD(void *, ((uint8_t *)&F.l1));
                uint64_t t2372 = GM_LD(uint64_t, ((((uint8_t *)t2371) + 136) + 8));
                uint8_t t2373 = ((t2372 == ((uint64_t)0ULL)));
                if (!t2373) {
                    goto gm_lb138;
                }
                uint32_t t2374 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 48));
                uint32_t t2375 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 8));
                uint8_t t2376 = ((t2374 == t2375));
                if (!t2376) {
                    goto gm_lb138;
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
            }
gm_lb138:;
        }
gm_lb137:;
        void * t2377 = F.l0;
        void * t2378 = GM_LD(void *, ((uint8_t *)&F.l1));
        uint32_t t2379 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 48));
        gm_tbl8il92l97ut t2380;
        GM_ST(uint32_t, (uint8_t *)&t2380 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t2380 + 0), t2378);
        GM_ST(uint32_t, ((uint8_t *)&t2380 + 8), t2379);
        uint32_t t2381 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 8));
        gm_b16_8 t2382 = F.l3;
        gm_f_vm_return_qeo1dqj((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t2377, t2380, t2381, t2382);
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
