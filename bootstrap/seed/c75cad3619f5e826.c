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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c4h9gubvsld_t;
typedef struct gm_cs9ufftihtbpo2 { uint32_t f0; uint32_t f1; } gm_cs9ufftihtbpo2;
typedef struct gm_csc7lc6jlkqkuq { uint64_t f0; uint64_t f1; } gm_csc7lc6jlkqkuq;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; } gm_thpdbp3q7rdrc;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
_Static_assert(sizeof(gm_cs9ufftihtbpo2) == 8 && _Alignof(gm_cs9ufftihtbpo2) == 4 && offsetof(gm_cs9ufftihtbpo2, f0) == 0 && offsetof(gm_cs9ufftihtbpo2, f1) == 4, "layout of `LineCol`");
_Static_assert(sizeof(gm_csc7lc6jlkqkuq) == 16 && _Alignof(gm_csc7lc6jlkqkuq) == 8 && offsetof(gm_csc7lc6jlkqkuq, f0) == 0 && offsetof(gm_csc7lc6jlkqkuq, f1) == 8, "layout of `Mark`");
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; } gm_t5hdnnftkup6m;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
_Static_assert(sizeof(gm_thpdbp3q7rdrc) == 16 && _Alignof(gm_thpdbp3q7rdrc) == 4 && offsetof(gm_thpdbp3q7rdrc, f0) == 0 && offsetof(gm_thpdbp3q7rdrc, f1) == 4 && offsetof(gm_thpdbp3q7rdrc, f2) == 8 && offsetof(gm_thpdbp3q7rdrc, f3) == 12, "layout of `(u32, u32, u32, u32)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint32_t f2; uint32_t f3; } gm_thrm96fhhdpt5;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_trqfvmjtt4sij f0; uint64_t f1; uint64_t f2; uint32_t f3; uint8_t pe[4]; } gm_t2792tsg5eg72;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t5hdnnftkup6m) == 24 && _Alignof(gm_t5hdnnftkup6m) == 8 && offsetof(gm_t5hdnnftkup6m, f0) == 0 && offsetof(gm_t5hdnnftkup6m, f1) == 16 && offsetof(gm_t5hdnnftkup6m, f2) == 20, "layout of `(string, u32, u32)`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
typedef struct { uint64_t f0; gm_tbgd14esf0jvi f1; } gm_tdlq2ugehok8g;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thrm96fhhdpt5) == 40 && _Alignof(gm_thrm96fhhdpt5) == 8 && offsetof(gm_thrm96fhhdpt5, f0) == 0 && offsetof(gm_thrm96fhhdpt5, f1) == 16 && offsetof(gm_thrm96fhhdpt5, f2) == 32 && offsetof(gm_thrm96fhhdpt5, f3) == 36, "layout of `(string, string, u32, u32)`");
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; } gm_tl7hpf5nlilqq;
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_t2792tsg5eg72) == 64 && _Alignof(gm_t2792tsg5eg72) == 8 && offsetof(gm_t2792tsg5eg72, f0) == 0 && offsetof(gm_t2792tsg5eg72, f1) == 40 && offsetof(gm_t2792tsg5eg72, f2) == 48 && offsetof(gm_t2792tsg5eg72, f3) == 56, "layout of `Diagnostics`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_tdlq2ugehok8g) == 40 && _Alignof(gm_tdlq2ugehok8g) == 8 && offsetof(gm_tdlq2ugehok8g, f0) == 0 && offsetof(gm_tdlq2ugehok8g, f1) == 8, "layout of `(usize, Edit)`");
_Static_assert(sizeof(gm_tl7hpf5nlilqq) == 56 && _Alignof(gm_tl7hpf5nlilqq) == 8 && offsetof(gm_tl7hpf5nlilqq, f0) == 0 && offsetof(gm_tl7hpf5nlilqq, f1) == 16, "layout of `Fix`");
typedef struct { uint64_t f0; gm_tl7hpf5nlilqq f1; } gm_tm101l8077enc;
_Static_assert(sizeof(gm_tm101l8077enc) == 64 && _Alignof(gm_tm101l8077enc) == 8 && offsetof(gm_tm101l8077enc, f0) == 0 && offsetof(gm_tm101l8077enc, f1) == 8, "layout of `(usize, Fix)`");
struct gm_fr_add_citations_0r051ne {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_add_fix_0gkcr4c {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* edits */
    gm_b0_1 ret;
};
struct gm_fr_add_fix_edits_em0b48a {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* l */
    gm_b0_1 ret;
};
struct gm_fr_add_label_50fj7vv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_any_since_o1kpm84 {
    gm_frame h;
    gm_t4gut2c9fj1kt l5; /* d */
    uint8_t ret;
};
struct gm_fr_before_05k9hcj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_citation_dbtpamq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_citations_kcbtd5u {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* ids */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_clear_ogqmkj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_contains_gkki4kq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deinit_gvn47sj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_diagnostics_n3kkhf4 {
    gm_frame h;
    gm_t2792tsg5eg72 ret;
};
struct gm_fr_empty_slice_1th396a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dgpnm3t {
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
struct gm_fr_empty_slice_s801pu6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_error_count_omtt6qd {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_error_s6hn871 {
    gm_frame h;
    gm_t4gut2c9fj1kt ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_1eek7pr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_file_o15fqku {
    gm_frame h;
    void * ret;
};
struct gm_fr_format_32n178h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l21cpr6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_has_errors_if7ai0m {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_heading_jklompb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_is_ascii_t9jud42 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_json_after_line_c5i6134 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_json_before_line_2trhgro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_json_location_e84g9mr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_json_location_split_5jggoqp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_json_string_n2ks51u {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lint_eo1tub5 {
    gm_frame h;
    gm_t4gut2c9fj1kt l3; /* d */
    gm_t4gut2c9fj1kt ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_jekodor {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_l10mna9 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_prbqo9j {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_rk274m7 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_location_3clcfto {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_mark_vedqs3l {
    gm_frame h;
    gm_t2lqu8jsj511d ret;
};
struct gm_fr_note_0ugpjlr {
    gm_frame h;
    gm_t4gut2c9fj1kt l2; /* d */
    gm_t4gut2c9fj1kt ret;
};
struct gm_fr_push_0o3323p {
    gm_frame h;
    gm_tl7hpf5nlilqq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_k96mobn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_kiclmcn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_l0rgbjf {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_o4ckdr1 {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_t4gut2c9fj1kt l4; /* old */
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_untabbed_n2b9umq {
    gm_frame h;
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
struct gm_fr_regrow_58vn30g {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8skjmj4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_kfs9rll {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_urfcki5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_render_all_pnh0ufh {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_t4gut2c9fj1kt l6; /* d */
    gm_b0_1 ret;
};
struct gm_fr_render_human_fmipkqr {
    gm_frame h;
    gm_trqfvmjtt4sij l14; /* shown */
    gm_b0_1 ret;
};
struct gm_fr_render_json_a7n3ru2 {
    gm_frame h;
    gm_tl7hpf5nlilqq l8; /* fx */
    gm_trqfvmjtt4sij l21; /* cited */
    gm_b0_1 ret;
};
struct gm_fr_render_pi7hvmf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_render_short_oijr4gl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reset_dg0kphe {
    gm_frame h;
    gm_t4gut2c9fj1kt l4; /* d */
    gm_b0_1 ret;
};
struct gm_fr_severity_name_auihisp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_sort_s8jqb1h {
    gm_frame h;
    gm_t4gut2c9fj1kt l5; /* d */
    gm_b0_1 ret;
};
struct gm_fr_spaces_d2e4env {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* s */
    gm_b16_8 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_suppress_sdgq6qj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_2jbb2bh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unsuppress_722t1fb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_warning_q0m5jjs {
    gm_frame h;
    gm_t4gut2c9fj1kt l2; /* d */
    gm_t4gut2c9fj1kt ret;
};
struct gm_fr_write_35ac6au {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_5ldgli3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_6qt0u2d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_bvpfm1k {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_capundt {
    gm_frame h;
    gm_thrm96fhhdpt5 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_ef6g7s0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_gelas9q {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_he17klq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_nsck6rd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_oig1hhm {
    gm_frame h;
    gm_thrm96fhhdpt5 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_oouhb7d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_s6arg96 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_u0r3vc4 {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqo886974tou(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_citations_0r051ne(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_citations_0r051ne_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_citations_0r051ne_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_any_since_o1kpm84(void * a0, gm_csc7lc6jlkqkuq a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint8_t gm_f_before_05k9hcj(gm_cseahvg8v7p0vs a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) uint64_t gm_f_char_count_76unqru(gm_b16_8 a0);
__attribute__((aligned(4))) uint64_t gm_f_char_offset_kr8000h(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_citation_dbtpamq(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_citations_kcbtd5u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_citations_kcbtd5u_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_citations_kcbtd5u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_clear_ogqmkj3(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_gvn47sj(void * a0);
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1th396a(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dgpnm3t(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jbu9fo3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s801pu6(void);
inline __attribute__((aligned(4))) uint64_t gm_f_error_count_omtt6qd(void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_nab29co(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l21cpr6(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l21cpr6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l21cpr6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint8_t gm_f_has_errors_if7ai0m(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_heading_jklompb(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_heading_jklompb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_heading_jklompb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_ascii_t9jud42(void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_after_line_c5i6134(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_after_line_c5i6134_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_after_line_c5i6134_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_json_before_line_2trhgro(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_json_before_line_2trhgro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_json_before_line_2trhgro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_json_location_e84g9mr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_json_location_e84g9mr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_json_location_e84g9mr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_location_split_5jggoqp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_location_split_5jggoqp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_location_split_5jggoqp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_json_string_n2ks51u(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_json_string_n2ks51u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_json_string_n2ks51u_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_cs9ufftihtbpo2 gm_f_line_col_9vn24mu(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_line_text_lc2jnq4(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_lint_eo1tub5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_lint_eo1tub5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jekodor(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jekodor_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jekodor_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jekodor_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_l10mna9(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_l10mna9_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_l10mna9_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_l10mna9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rk274m7(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rk274m7_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rk274m7_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rk274m7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_location_3clcfto(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_location_3clcfto_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_location_3clcfto_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2);
inline __attribute__((aligned(4))) gm_csc7lc6jlkqkuq gm_f_mark_vedqs3l(void * a0);
inline __attribute__((aligned(4))) void gm_f_note_0ugpjlr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_note_0ugpjlr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l0rgbjf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l0rgbjf_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l0rgbjf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l0rgbjf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_untabbed_n2b9umq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_untabbed_n2b9umq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_untabbed_n2b9umq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kfs9rll(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kfs9rll_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kfs9rll_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kfs9rll_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_all_pnh0ufh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_all_pnh0ufh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_human_fmipkqr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_human_fmipkqr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_human_fmipkqr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_json_a7n3ru2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_json_a7n3ru2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_json_a7n3ru2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_pi7hvmf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_pi7hvmf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_pi7hvmf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_short_oijr4gl(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_short_oijr4gl_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_short_oijr4gl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_reset_dg0kphe(void * a0, gm_csc7lc6jlkqkuq a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_severity_name_auihisp(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) void gm_f_sort_s8jqb1h(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_spaces_d2e4env(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_spaces_d2e4env_s8bq5vr(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_spaces_d2e4env_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_suppress_sdgq6qj(void * a0);
inline __attribute__((aligned(4))) void gm_f_truncate_2jbb2bh(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_unsuppress_722t1fb(void * a0);
inline __attribute__((aligned(4))) void gm_f_warning_q0m5jjs(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_warning_q0m5jjs_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_2venbiq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_2venbiq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_2venbiq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_35ac6au(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_35ac6au_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_35ac6au_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5ldgli3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5ldgli3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5ldgli3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6qt0u2d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6qt0u2d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6qt0u2d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_8d77kqn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_8d77kqn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_8d77kqn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_bvpfm1k(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_bvpfm1k_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_bvpfm1k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_capundt(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_capundt_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_capundt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_e55tuqo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_e55tuqo_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_e55tuqo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ef6g7s0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ef6g7s0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ef6g7s0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_fd01t33(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_fd01t33_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_fd01t33_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_gelas9q(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_gelas9q_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_gelas9q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_he17klq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_he17klq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_he17klq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_lldn1qi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_lldn1qi_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_lldn1qi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nsck6rd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nsck6rd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nsck6rd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_oig1hhm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_oig1hhm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_oig1hhm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_oouhb7d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_oouhb7d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_oouhb7d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_s6arg96(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_s6arg96_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_s6arg96_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_tgrsvka(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_tgrsvka_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_tgrsvka_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u0r3vc4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u0r3vc4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u0r3vc4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_vpdd5m4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_vpdd5m4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_vpdd5m4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline bool gm_lt467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_lt8l669blqfv(const uint8_t *a, const uint8_t *b);
GM_NOINLINE void gm_pf0nmuupvugn(gm_node *cx, gm_b16_8 a, const char *file, uint32_t line, uint32_t col);
extern const gm_c4h9gubvsld_t gm_c4h9gubvsld[1] __attribute__((aligned(8)));
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const uint8_t gm_s0g8veu8021ch[3];
extern const uint8_t gm_s13b5om17s13f[8];
extern const uint8_t gm_s1g7hoprcf07c[66];
extern const uint8_t gm_s2053hhvf16fm[2];
extern const uint8_t gm_s22g482qk7a40[3];
extern const uint8_t gm_s30r5bnne7rob[10];
extern const uint8_t gm_s3p8gug7bvl1p[3];
extern const uint8_t gm_s4k2ktjht9l4a[13];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s54i43u46bmip[3];
extern const uint8_t gm_s5rqsv8c71bds[11];
extern const uint8_t gm_s5s4ac22q52tj[14];
extern const uint8_t gm_s6gt8b7hsisgu[3];
extern const uint8_t gm_s75s8qhd4m46e[6];
extern const uint8_t gm_s79s3h98matgr[6];
extern const uint8_t gm_s9caepulv0516[9];
extern const uint8_t gm_s9cb6j5ok7bdk[3];
extern const uint8_t gm_s9qu470anjl4i[8];
extern const uint8_t gm_sap9oatgj29c2[13];
extern const uint8_t gm_sb7kik80lfbge[11];
extern const uint8_t gm_scp1b2sk2nlmr[8];
extern const uint8_t gm_sf4pu10dkcjd3[8];
extern const uint8_t gm_sgcj0gjfdljat[11];
extern const uint8_t gm_sgiadc3jhhq91[23];
extern const uint8_t gm_sh75rh8dk51gf[12];
extern const uint8_t gm_shhr567jcclrl[10];
extern const uint8_t gm_siv0q8us9f9sh[13];
extern const uint8_t gm_sjbb259gf4uuc[8];
extern const uint8_t gm_skg16mqffvnq6[4];
extern const uint8_t gm_smee1janbl2t9[3];
extern const uint8_t gm_spchsf3taendr[3];
extern const uint8_t gm_splv67uudsbdi[23];
extern const uint8_t gm_sqtultomupp4c[22];
extern const uint8_t gm_squbucrq6qmns[5];
extern const uint8_t gm_sr3arqfjtko1m[16];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src3d0v42kavhv7[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcgfglnv8p059r[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_stkqor0e327e6[4];
extern const uint8_t gm_su6414ei8c1ir[10];
extern const uint8_t gm_sue26fe85rntf[5];
extern const uint8_t gm_sun80ccb875r1[13];
extern const uint8_t gm_svj3dp4ur2bph[11];
extern const uint8_t gm_svkrg5dctlh9m[7];
extern const gm_tmpl gm_tpl7kgo5i3aumd2;
extern const gm_tmpl gm_tpl7ut0r685hcaa;
extern const gm_tmpl gm_tpl9jr09voqi3gh;
extern const gm_tmpl gm_tpl9sifsarv7t06;
extern const gm_tmpl gm_tpla6b7o385jo3o;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplkjc5mpc5i80h;
extern const gm_tmpl gm_tplmj3d4h2pi7q3;
extern const gm_tmpl gm_tplmueh9mdvaqub;
extern const gm_tmpl gm_tplp98fsht4k706;
extern const gm_tmpl gm_tplpfv6kueslks8;
extern const gm_tmpl gm_tplsgc0lnghs9b6;
extern const gm_tmpl gm_tpltur94fmrrcmk;
extern const gm_tmpl gm_tplv8uh6lopnmo9;
extern const gm_tmpl gm_tplvkvnlb2orh55;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eqo886974tou(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_add_fix_edits_em0b48a F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* message */
    gm_b16_8 gm_l2; /* edits */
    GM_STACK_CHECK(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_jekodor((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t4 = gm_l2;
    gm_b0_1 t5 = gm_f_extend_1eek7pr((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 120);
        gm_b16_8 t8 = gm_l1;
        gm_trqfvmjtt4sij t9 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_tl7hpf5nlilqq t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 16), t9);
        gm_b0_1 t11 = gm_f_push_0o3323p((void *)NULL, cx, NULL, t7, &t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_add_fix_edits_em0b48a F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* message */
    gm_b16_8 gm_l2; /* edits */
    GM_STACK_CHECK(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_jekodor_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t4 = gm_l2;
    gm_b0_1 t5 = gm_f_extend_1eek7pr_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 120);
        gm_b16_8 t8 = gm_l1;
        gm_trqfvmjtt4sij t9 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_tl7hpf5nlilqq t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 16), t9);
        gm_b0_1 t11 = gm_f_push_0o3323p_sso7d0d((void *)NULL, cx, NULL, t7, &t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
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
    gm_b0_1 t7 = gm_f_push_kiclmcn_s3ehn79((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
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
    gm_b0_1 t7 = gm_f_push_kiclmcn_s8bq5vr((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
    gm_b0_1 t5 = gm_f_push_3ef746b_s3ehn79((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
    gm_b0_1 t5 = gm_f_push_3ef746b_s8bq5vr((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint8_t gm_f_before_05k9hcj(gm_cseahvg8v7p0vs a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_before_05k9hcj F;
    gm_tl874t2atnlh3 gm_l0; /* a */
    gm_tl874t2atnlh3 gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 59u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_tl874t2atnlh3, a0);
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    uint32_t t2 = GM_LD(uint32_t, ((uint8_t *)&gm_l0));
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    gm_tcc1rq4n1avb2 t4;
    GM_ST(uint32_t, ((uint8_t *)&t4 + 0), t2);
    GM_ST(uint32_t, ((uint8_t *)&t4 + 4), t3);
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t7;
    GM_ST(uint32_t, ((uint8_t *)&t7 + 0), t5);
    GM_ST(uint32_t, ((uint8_t *)&t7 + 4), t6);
    uint8_t t8 = (uint8_t)gm_lt8l669blqfv(((uint8_t *)&t4), ((uint8_t *)&t7));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_clear_ogqmkj3(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_ogqmkj3 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint64_t t6 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t7 = (uintptr_t)((uint64_t)0ULL);
    if (t6 > t7 || t7 > (uintptr_t)t5) gm_trap_slice(t6, t7, t5, gm_srcrgc9bkquf6nr, 155, 15);
    uint64_t t8 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 184)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) void gm_f_deinit_gvn47sj(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_gvn47sj F;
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
    gm_b16_8 t21 = gm_f_empty_slice_5nn7ph0();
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
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_diagnostics_n3kkhf4 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_prbqo9j((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 60, 0);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 40), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 48), ((uint64_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 56), ((uint32_t)0ULL));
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
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_diagnostics_n3kkhf4 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_prbqo9j_s3ehn79((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 60, 0);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 40), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 48), ((uint64_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 56), ((uint32_t)0ULL));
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
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_diagnostics_n3kkhf4 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_prbqo9j_s8bq5vr((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 60, 0);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 40), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 48), ((uint64_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 56), ((uint32_t)0ULL));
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
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_diagnostics_n3kkhf4 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_prbqo9j_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 60, 0);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 40), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 48), ((uint64_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 56), ((uint32_t)0ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1th396a(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_1th396a F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 184)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dgpnm3t(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dgpnm3t F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s801pu6(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s801pu6 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t16 = gm_f_regrow_3cp9o8d_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_1eek7pr F;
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
        gm_b0_1 t16 = gm_f_regrow_urfcki5((void *)NULL, cx, NULL, t13, t14, t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_1eek7pr F;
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
        gm_b0_1 t16 = gm_f_regrow_urfcki5_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_32n178h F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_32n178h F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_ncqd055_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_32n178h F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l21cpr6(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l21cpr6 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svkrg5dctlh9m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl7kgo5i3aumd2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l21cpr6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l21cpr6 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svkrg5dctlh9m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_fdoda7b_s8bq5vr((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl7kgo5i3aumd2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l21cpr6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l21cpr6 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svkrg5dctlh9m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl7kgo5i3aumd2), t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_errors_if7ai0m(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_errors_if7ai0m F;
    void * gm_l0; /* ds */
    GM_STACK_CHECK_SHALLOW(&F, 27u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 40));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_heading_jklompb(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_heading_jklompb F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK(&F, 211u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = (uint8_t)(((((uint8_t *)t2) + 160))[16] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)t2) + 160));
        gm_l1 = t4;
    } else {
        void * t5 = gm_l0;
        gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t5));
        gm_b16_8 t7 = gm_f_severity_name_auihisp(t6);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    gm_t9qkh0rsooc8d t9 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t8));
    gm_b16_8 t10 = gm_f_severity_name_auihisp(t9);
    gm_b16_8 t11 = gm_l1;
    gm_t6j6smj7qoctu t12;
    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t10);
    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 16), t11);
    gm_b16_8 t13 = gm_f_format_l21cpr6((void *)NULL, cx, NULL, &t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
    F.ret = t14;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_heading_jklompb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_heading_jklompb F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK(&F, 211u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = (uint8_t)(((((uint8_t *)t2) + 160))[16] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)t2) + 160));
        gm_l1 = t4;
    } else {
        void * t5 = gm_l0;
        gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t5));
        gm_b16_8 t7 = gm_f_severity_name_auihisp(t6);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    gm_t9qkh0rsooc8d t9 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t8));
    gm_b16_8 t10 = gm_f_severity_name_auihisp(t9);
    gm_b16_8 t11 = gm_l1;
    gm_t6j6smj7qoctu t12;
    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t10);
    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 16), t11);
    gm_b16_8 t13 = gm_f_format_l21cpr6_s8bq5vr((void *)NULL, cx, NULL, &t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
    F.ret = t14;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_heading_jklompb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_heading_jklompb F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK(&F, 211u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = (uint8_t)(((((uint8_t *)t2) + 160))[16] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)t2) + 160));
        gm_l1 = t4;
    } else {
        void * t5 = gm_l0;
        gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t5));
        gm_b16_8 t7 = gm_f_severity_name_auihisp(t6);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    gm_t9qkh0rsooc8d t9 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t8));
    gm_b16_8 t10 = gm_f_severity_name_auihisp(t9);
    gm_b16_8 t11 = gm_l1;
    gm_t6j6smj7qoctu t12;
    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t10);
    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 16), t11);
    gm_b16_8 t13 = gm_f_format_l21cpr6_sso7d0d((void *)NULL, cx, NULL, &t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
    F.ret = t14;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_ascii_t9jud42(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_ascii_t9jud42 F;
    void * gm_l0; /* f */
    GM_STACK_CHECK_SHALLOW(&F, 19u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 72));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_after_line_c5i6134(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_json_after_line_c5i6134 F;
    void * gm_l0; /* sm */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* out */
    gm_b16_8 gm_l3; /* message */
    gm_tcc1rq4n1avb2 gm_l4; /* lc */
    GM_STACK_CHECK(&F, 124u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t4 = gm_f_file_o15fqku(t2, t3);
    uint32_t t5 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t6 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t4, t5));
    gm_l4 = t6;
    void * t7 = gm_l2;
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
    gm_t88rcucg1b7uk t9;
    GM_ST(uint32_t, ((uint8_t *)&t9 + 0), t8);
    gm_b0_1 t10 = gm_f_write_nsck6rd((void *)NULL, cx, NULL, t7, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t11 = gm_l3;
    void * t12 = gm_l2;
    gm_b0_1 t13 = gm_f_json_string_n2ks51u((void *)NULL, cx, NULL, t11, t12);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_after_line_c5i6134_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_json_after_line_c5i6134 F;
    void * gm_l0; /* sm */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* out */
    gm_b16_8 gm_l3; /* message */
    gm_tcc1rq4n1avb2 gm_l4; /* lc */
    GM_STACK_CHECK(&F, 124u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t4 = gm_f_file_o15fqku(t2, t3);
    uint32_t t5 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t6 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t4, t5));
    gm_l4 = t6;
    void * t7 = gm_l2;
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
    gm_t88rcucg1b7uk t9;
    GM_ST(uint32_t, ((uint8_t *)&t9 + 0), t8);
    gm_b0_1 t10 = gm_f_write_nsck6rd_s8bq5vr((void *)NULL, cx, NULL, t7, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t11 = gm_l3;
    void * t12 = gm_l2;
    gm_b0_1 t13 = gm_f_json_string_n2ks51u_s8bq5vr((void *)NULL, cx, NULL, t11, t12);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_after_line_c5i6134_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_json_after_line_c5i6134 F;
    void * gm_l0; /* sm */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* out */
    gm_b16_8 gm_l3; /* message */
    gm_tcc1rq4n1avb2 gm_l4; /* lc */
    GM_STACK_CHECK(&F, 124u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t4 = gm_f_file_o15fqku(t2, t3);
    uint32_t t5 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t6 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t4, t5));
    gm_l4 = t6;
    void * t7 = gm_l2;
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
    gm_t88rcucg1b7uk t9;
    GM_ST(uint32_t, ((uint8_t *)&t9 + 0), t8);
    gm_b0_1 t10 = gm_f_write_nsck6rd_sso7d0d((void *)NULL, cx, NULL, t7, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t11 = gm_l3;
    void * t12 = gm_l2;
    gm_b0_1 t13 = gm_f_json_string_n2ks51u_sso7d0d((void *)NULL, cx, NULL, t11, t12);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_location_split_5jggoqp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_json_location_split_5jggoqp F;
    void * gm_l0; /* sm */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* out */
    gm_b16_8 gm_l3; /* message */
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_b0_1 t5 = gm_f_json_before_line_2trhgro((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    gm_tl874t2atnlh3 t7 = gm_l1;
    void * t8 = gm_l2;
    gm_b16_8 t9 = gm_l3;
    gm_b0_1 t10 = gm_f_json_after_line_c5i6134((void *)NULL, cx, NULL, t6, t7, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t11 = gm_l2;
    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_t88rcucg1b7uk t13;
    GM_ST(uint32_t, ((uint8_t *)&t13 + 0), t12);
    gm_b0_1 t14 = gm_f_write_5ldgli3((void *)NULL, cx, NULL, t11, t13);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_location_split_5jggoqp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_json_location_split_5jggoqp F;
    void * gm_l0; /* sm */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* out */
    gm_b16_8 gm_l3; /* message */
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_b0_1 t5 = gm_f_json_before_line_2trhgro_s8bq5vr((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    gm_tl874t2atnlh3 t7 = gm_l1;
    void * t8 = gm_l2;
    gm_b16_8 t9 = gm_l3;
    gm_b0_1 t10 = gm_f_json_after_line_c5i6134_s8bq5vr((void *)NULL, cx, NULL, t6, t7, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t11 = gm_l2;
    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_t88rcucg1b7uk t13;
    GM_ST(uint32_t, ((uint8_t *)&t13 + 0), t12);
    gm_b0_1 t14 = gm_f_write_5ldgli3_s8bq5vr((void *)NULL, cx, NULL, t11, t13);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_location_split_5jggoqp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_json_location_split_5jggoqp F;
    void * gm_l0; /* sm */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* out */
    gm_b16_8 gm_l3; /* message */
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_b0_1 t5 = gm_f_json_before_line_2trhgro_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    gm_tl874t2atnlh3 t7 = gm_l1;
    void * t8 = gm_l2;
    gm_b16_8 t9 = gm_l3;
    gm_b0_1 t10 = gm_f_json_after_line_c5i6134_sso7d0d((void *)NULL, cx, NULL, t6, t7, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t11 = gm_l2;
    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_t88rcucg1b7uk t13;
    GM_ST(uint32_t, ((uint8_t *)&t13 + 0), t12);
    gm_b0_1 t14 = gm_f_write_5ldgli3_sso7d0d((void *)NULL, cx, NULL, t11, t13);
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
inline __attribute__((aligned(4))) void gm_f_lint_eo1tub5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_lint_eo1tub5 F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* code */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_tl874t2atnlh3 t2 = gm_l0;
        gm_b16_8 t3 = gm_l2;
        gm_f_warning_q0m5jjs((void *)&F.l3, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t4 = gm_l1;
        gm_th2lqbo77pvsc t5;
        GM_ST(uint8_t, (uint8_t *)&t5 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t5 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t5 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t5), t4);
        ((uint8_t *)&t5)[16] = 1;
        GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 160), t5);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l3), 184);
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
inline __attribute__((aligned(4))) void gm_f_lint_eo1tub5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_lint_eo1tub5 F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* code */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_tl874t2atnlh3 t2 = gm_l0;
        gm_b16_8 t3 = gm_l2;
        gm_f_warning_q0m5jjs_sso7d0d((void *)&F.l3, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t4 = gm_l1;
        gm_th2lqbo77pvsc t5;
        GM_ST(uint8_t, (uint8_t *)&t5 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t5 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t5 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t5), t4);
        ((uint8_t *)&t5)[16] = 1;
        GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 160), t5);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l3), 184);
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
inline __attribute__((aligned(4))) void gm_f_list_epvducg_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_epvducg F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_5nn7ph0();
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
inline __attribute__((aligned(4))) void gm_f_list_epvducg_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_epvducg F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_5nn7ph0();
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
inline __attribute__((aligned(4))) void gm_f_list_jekodor(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jekodor F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s801pu6();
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
inline __attribute__((aligned(4))) void gm_f_list_jekodor_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jekodor F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s801pu6();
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
inline __attribute__((aligned(4))) void gm_f_list_jekodor_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jekodor F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s801pu6();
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
inline __attribute__((aligned(4))) void gm_f_list_jekodor_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jekodor F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s801pu6();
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
inline __attribute__((aligned(4))) void gm_f_list_l10mna9(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_l10mna9 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dgpnm3t();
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
inline __attribute__((aligned(4))) void gm_f_list_l10mna9_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_l10mna9 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dgpnm3t();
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
inline __attribute__((aligned(4))) void gm_f_list_l10mna9_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_l10mna9 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dgpnm3t();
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
inline __attribute__((aligned(4))) void gm_f_list_l10mna9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_l10mna9 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dgpnm3t();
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
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_prbqo9j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_1th396a();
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
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_prbqo9j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_1th396a();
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
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_prbqo9j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_1th396a();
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
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_prbqo9j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_1th396a();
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
inline __attribute__((aligned(4))) void gm_f_list_rk274m7(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rk274m7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_jbu9fo3();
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
inline __attribute__((aligned(4))) void gm_f_list_rk274m7_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rk274m7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_jbu9fo3();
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
inline __attribute__((aligned(4))) void gm_f_list_rk274m7_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rk274m7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_jbu9fo3();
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
inline __attribute__((aligned(4))) void gm_f_list_rk274m7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rk274m7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_jbu9fo3();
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
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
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
inline __attribute__((aligned(4))) void gm_f_note_0ugpjlr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_note_0ugpjlr F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* message */
    GM_STACK_CHECK(&F, 57u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_tl874t2atnlh3 t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        gm_f_error_s6hn871((void *)&F.l2, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)0ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2), t4);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 184);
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
inline __attribute__((aligned(4))) void gm_f_note_0ugpjlr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_note_0ugpjlr F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* message */
    GM_STACK_CHECK(&F, 57u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_tl874t2atnlh3 t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        gm_f_error_s6hn871_sso7d0d((void *)&F.l2, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)0ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2), t4);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 184);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0o3323p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dgpnm3t();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_58vn30g((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)a1), 56);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0o3323p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dgpnm3t();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_58vn30g_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)a1), 56);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0o3323p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dgpnm3t();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_58vn30g_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)a1), 56);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0o3323p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dgpnm3t();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_58vn30g_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)a1), 56);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t11 = gm_f_regrow_0jmnnpk_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t11 = gm_f_regrow_0jmnnpk_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_k96mobn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s801pu6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_urfcki5((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_k96mobn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s801pu6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_urfcki5_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_k96mobn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s801pu6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_urfcki5_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_k96mobn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s801pu6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_urfcki5_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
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
        gm_b0_1 t11 = gm_f_regrow_8skjmj4_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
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
        gm_b0_1 t11 = gm_f_regrow_8skjmj4_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l0rgbjf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l0rgbjf F;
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
        gm_b16_8 t9 = gm_f_empty_slice_1th396a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_kfs9rll((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 184), ((uint8_t *)&F.l1), 184);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 184)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l0rgbjf_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l0rgbjf F;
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
        gm_b16_8 t9 = gm_f_empty_slice_1th396a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_kfs9rll_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 184), ((uint8_t *)&F.l1), 184);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 184)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l0rgbjf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l0rgbjf F;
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
        gm_b16_8 t9 = gm_f_empty_slice_1th396a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_kfs9rll_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 184), ((uint8_t *)&F.l1), 184);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 184)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l0rgbjf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l0rgbjf F;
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
        gm_b16_8 t9 = gm_f_empty_slice_1th396a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_kfs9rll_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 184), ((uint8_t *)&F.l1), 184);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 184)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)1ULL), ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_58vn30g F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)56ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_58vn30g F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)56ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_58vn30g F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)56ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_58vn30g F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)56ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kfs9rll(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_kfs9rll F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)184ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kfs9rll_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_kfs9rll F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)184ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kfs9rll_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_kfs9rll F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)184ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kfs9rll_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_kfs9rll F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)184ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_urfcki5 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_urfcki5 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_urfcki5 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_urfcki5 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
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
    gm_f_error_s6hn871_s3ehn79((void *)&t5, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t6 = gm_f_push_o4ckdr1_s3ehn79((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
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
    gm_f_error_s6hn871_s8bq5vr((void *)&t5, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t6 = gm_f_push_o4ckdr1_s8bq5vr((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) void gm_f_suppress_sdgq6qj(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_suppress_sdgq6qj F;
    void * gm_l0; /* ds */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 56));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 161, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 56), t7);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_2jbb2bh(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_2jbb2bh F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 184)));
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
inline __attribute__((aligned(4))) void gm_f_unsuppress_722t1fb(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_unsuppress_722t1fb F;
    void * gm_l0; /* ds */
    GM_STACK_CHECK_SHALLOW(&F, 45u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)t2) + 56));
    uint8_t t4 = (t3 > ((uint32_t)0ULL));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = gm_l0;
        uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)t6) + 56));
        uint32_t x10 = t7;
        uint32_t r8 = (uint32_t)(x10 - ((uint32_t)1ULL)); bool o9 = r8 > x10;
        if (o9) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 165, 28);
        uint32_t t11 = r8;
        GM_ST(uint32_t, (((uint8_t *)t5) + 56), t11);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_warning_q0m5jjs(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_warning_q0m5jjs F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* message */
    GM_STACK_CHECK(&F, 57u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_tl874t2atnlh3 t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        gm_f_error_s6hn871((void *)&F.l2, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)1ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2), t4);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 184);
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
inline __attribute__((aligned(4))) void gm_f_warning_q0m5jjs_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_warning_q0m5jjs F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* message */
    GM_STACK_CHECK(&F, 57u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_tl874t2atnlh3 t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        gm_f_error_s6hn871_sso7d0d((void *)&F.l2, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)1ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2), t4);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 184);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_35ac6au(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_35ac6au F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_shhr567jcclrl));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl7ut0r685hcaa), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_35ac6au_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_35ac6au F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_shhr567jcclrl));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_b0_1 t5 = gm_f_write_jog5i62_s8bq5vr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl7ut0r685hcaa), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_35ac6au_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_35ac6au F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_shhr567jcclrl));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl7ut0r685hcaa), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5ldgli3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_5ldgli3 F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_siv0q8us9f9sh));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(12));
    gm_b0_1 t5 = gm_f_write_e55tuqo((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpla6b7o385jo3o), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5ldgli3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_5ldgli3 F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_siv0q8us9f9sh));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(12));
    gm_b0_1 t5 = gm_f_write_e55tuqo_s8bq5vr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpla6b7o385jo3o), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5ldgli3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_5ldgli3 F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_siv0q8us9f9sh));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(12));
    gm_b0_1 t5 = gm_f_write_e55tuqo_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpla6b7o385jo3o), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6qt0u2d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_6qt0u2d F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf4pu10dkcjd3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b0_1 t4 = gm_f_write_2venbiq((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl9jr09voqi3gh), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6qt0u2d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_6qt0u2d F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf4pu10dkcjd3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b0_1 t4 = gm_f_write_2venbiq_s8bq5vr((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl9jr09voqi3gh), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6qt0u2d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_6qt0u2d F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf4pu10dkcjd3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b0_1 t4 = gm_f_write_2venbiq_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl9jr09voqi3gh), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_bvpfm1k(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_bvpfm1k F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s5s4ac22q52tj));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(13));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplp98fsht4k706), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_bvpfm1k_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_bvpfm1k F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s5s4ac22q52tj));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(13));
    gm_b0_1 t5 = gm_f_write_jog5i62_s8bq5vr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplp98fsht4k706), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_bvpfm1k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_bvpfm1k F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s5s4ac22q52tj));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(13));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplp98fsht4k706), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_capundt(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_capundt F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_splv67uudsbdi));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b0_1 t4 = gm_f_write_vpdd5m4((void *)NULL, cx, NULL, t2, &(*(gm_thrm96fhhdpt5 *)((uint8_t *)a1)), ((void *)&gm_tplsgc0lnghs9b6), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_capundt_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_capundt F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_splv67uudsbdi));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b0_1 t4 = gm_f_write_vpdd5m4_s8bq5vr((void *)NULL, cx, NULL, t2, &(*(gm_thrm96fhhdpt5 *)((uint8_t *)a1)), ((void *)&gm_tplsgc0lnghs9b6), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_capundt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_capundt F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_splv67uudsbdi));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b0_1 t4 = gm_f_write_vpdd5m4_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_thrm96fhhdpt5 *)((uint8_t *)a1)), ((void *)&gm_tplsgc0lnghs9b6), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ef6g7s0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_ef6g7s0 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s75s8qhd4m46e));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl9sifsarv7t06), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ef6g7s0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_ef6g7s0 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s75s8qhd4m46e));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b0_1 t5 = gm_f_write_jog5i62_s8bq5vr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl9sifsarv7t06), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ef6g7s0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_ef6g7s0 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s75s8qhd4m46e));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl9sifsarv7t06), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_gelas9q(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_gelas9q F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svj3dp4ur2bph));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b0_1 t4 = gm_f_write_8d77kqn((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplv8uh6lopnmo9), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_gelas9q_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_gelas9q F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svj3dp4ur2bph));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b0_1 t4 = gm_f_write_8d77kqn_s8bq5vr((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplv8uh6lopnmo9), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_gelas9q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_gelas9q F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svj3dp4ur2bph));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b0_1 t4 = gm_f_write_8d77kqn_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplv8uh6lopnmo9), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_he17klq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1) {
    struct gm_fr_write_he17klq F;
    void * gm_l0; /* l */
    gm_thpdbp3q7rdrc gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_thpdbp3q7rdrc t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s1g7hoprcf07c));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(65));
    gm_b0_1 t5 = gm_f_write_tgrsvka((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplmj3d4h2pi7q3), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_he17klq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1) {
    struct gm_fr_write_he17klq F;
    void * gm_l0; /* l */
    gm_thpdbp3q7rdrc gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_thpdbp3q7rdrc t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s1g7hoprcf07c));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(65));
    gm_b0_1 t5 = gm_f_write_tgrsvka_s8bq5vr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplmj3d4h2pi7q3), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_he17klq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1) {
    struct gm_fr_write_he17klq F;
    void * gm_l0; /* l */
    gm_thpdbp3q7rdrc gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_thpdbp3q7rdrc t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s1g7hoprcf07c));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(65));
    gm_b0_1 t5 = gm_f_write_tgrsvka_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplmj3d4h2pi7q3), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nsck6rd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_nsck6rd F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sqtultomupp4c));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(21));
    gm_b0_1 t5 = gm_f_write_e55tuqo((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplmueh9mdvaqub), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nsck6rd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_nsck6rd F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sqtultomupp4c));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(21));
    gm_b0_1 t5 = gm_f_write_e55tuqo_s8bq5vr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplmueh9mdvaqub), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nsck6rd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_nsck6rd F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sqtultomupp4c));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(21));
    gm_b0_1 t5 = gm_f_write_e55tuqo_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplmueh9mdvaqub), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_oig1hhm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_oig1hhm F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr3arqfjtko1m));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b0_1 t4 = gm_f_write_vpdd5m4((void *)NULL, cx, NULL, t2, &(*(gm_thrm96fhhdpt5 *)((uint8_t *)a1)), ((void *)&gm_tplpfv6kueslks8), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_oig1hhm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_oig1hhm F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr3arqfjtko1m));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b0_1 t4 = gm_f_write_vpdd5m4_s8bq5vr((void *)NULL, cx, NULL, t2, &(*(gm_thrm96fhhdpt5 *)((uint8_t *)a1)), ((void *)&gm_tplpfv6kueslks8), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_oig1hhm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_oig1hhm F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr3arqfjtko1m));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b0_1 t4 = gm_f_write_vpdd5m4_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_thrm96fhhdpt5 *)((uint8_t *)a1)), ((void *)&gm_tplpfv6kueslks8), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_oouhb7d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_oouhb7d F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s13b5om17s13f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b0_1 t4 = gm_f_write_2venbiq((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpltur94fmrrcmk), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_oouhb7d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_oouhb7d F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s13b5om17s13f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b0_1 t4 = gm_f_write_2venbiq_s8bq5vr((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpltur94fmrrcmk), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_oouhb7d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_oouhb7d F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s13b5om17s13f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b0_1 t4 = gm_f_write_2venbiq_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpltur94fmrrcmk), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_s6arg96(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_write_s6arg96 F;
    void * gm_l0; /* l */
    gm_tcc1rq4n1avb2 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tcc1rq4n1avb2 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sgiadc3jhhq91));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(22));
    gm_b0_1 t5 = gm_f_write_lldn1qi((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplkjc5mpc5i80h), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_s6arg96_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_write_s6arg96 F;
    void * gm_l0; /* l */
    gm_tcc1rq4n1avb2 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tcc1rq4n1avb2 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sgiadc3jhhq91));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(22));
    gm_b0_1 t5 = gm_f_write_lldn1qi_s8bq5vr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplkjc5mpc5i80h), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_s6arg96_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_write_s6arg96 F;
    void * gm_l0; /* l */
    gm_tcc1rq4n1avb2 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tcc1rq4n1avb2 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sgiadc3jhhq91));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(22));
    gm_b0_1 t5 = gm_f_write_lldn1qi_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplkjc5mpc5i80h), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u0r3vc4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_u0r3vc4 F;
    void * gm_l0; /* l */
    gm_t5hdnnftkup6m gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sb7kik80lfbge));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b0_1 t4 = gm_f_write_fd01t33((void *)NULL, cx, NULL, t2, &(*(gm_t5hdnnftkup6m *)((uint8_t *)a1)), ((void *)&gm_tplvkvnlb2orh55), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u0r3vc4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_u0r3vc4 F;
    void * gm_l0; /* l */
    gm_t5hdnnftkup6m gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sb7kik80lfbge));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b0_1 t4 = gm_f_write_fd01t33_s8bq5vr((void *)NULL, cx, NULL, t2, &(*(gm_t5hdnnftkup6m *)((uint8_t *)a1)), ((void *)&gm_tplvkvnlb2orh55), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u0r3vc4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_u0r3vc4 F;
    void * gm_l0; /* l */
    gm_t5hdnnftkup6m gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sb7kik80lfbge));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b0_1 t4 = gm_f_write_fd01t33_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t5hdnnftkup6m *)((uint8_t *)a1)), ((void *)&gm_tplvkvnlb2orh55), t3);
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
inline bool gm_lt467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) < GM_LD(uint32_t, b);
}
inline bool gm_lt8l669blqfv(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return gm_lt467d5cm1d5(a + 0, b + 0);
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return gm_lt467d5cm1d5(a + 4, b + 4);
    return false;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_citations_0r051ne(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_add_citations_0r051ne F;
    gm_b16_8 gm_l0; /* text */
    void * gm_l1; /* ids */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* at */
    gm_b16_8 gm_l4; /* id */
    GM_STACK_CHECK(&F, 372u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l5;
    gm_b16_8 gm_l6;
    gm_b16_8 t7 = gm_l0;
    gm_l2 = t7;
    {
        for (;;) {
            gm_b16_8 t8 = gm_l2;
            gm_b16_8 t9;
            GM_ST(void *, (uint8_t *)&t9, (void *)(gm_s54i43u46bmip));
            GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(2));
            gm_tf5srh4mp4b3i t10 = gm_f_find_nab29co(t8, t9);
            gm_l5 = t10;
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
            if (!t11) {
                goto gm_lb1;
            }
            uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
            gm_l3 = t12;
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t15 = gm_l3;
                gm_b16_8 t16;
                GM_ST(void *, (uint8_t *)&t16, (void *)(gm_s54i43u46bmip));
                GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(2));
                gm_l6 = t16;
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t r18; bool o19 = __builtin_add_overflow(t15, t17, &r18);
                if (o19) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 385, 21);
                uint64_t t20 = r18;
                uint64_t t21 = (uintptr_t)t20;
                uint64_t t22 = (uintptr_t)t14;
                if (t21 > t22 || t22 > (uintptr_t)t14) gm_trap_slice(t21, t22, t14, gm_srcgfglnv8p059r, 385, 16);
                uint64_t t23 = ((uintptr_t)t14) - (uintptr_t)t20;
                gm_b16_8 t24;
                GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t13 + (uintptr_t)t20 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
                gm_l2 = t24;
                gm_b16_8 t25 = gm_l2;
                gm_b16_8 t26 = gm_f_citation_dbtpamq(t25);
                gm_l4 = t26;
                {
                    {
                        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint8_t t28 = (t27 > ((uint64_t)0ULL));
                        if (!t28) {
                            goto gm_lb5;
                        }
                        gm_b16_8 t29 = gm_l4;
                        void * t30 = gm_l1;
                        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)t30));
                        uint8_t t32 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t31) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t31))) + i * 16, ((uint8_t *)&t29))) { t32 = 1; break; }
                        uint8_t t33 = (uint8_t)(!t32);
                        if (!t33) {
                            goto gm_lb5;
                        }
                        void * t34 = gm_l1;
                        gm_b16_8 t35 = gm_l4;
                        gm_b0_1 t36 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t34, t35);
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
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_citations_0r051ne_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_add_citations_0r051ne F;
    gm_b16_8 gm_l0; /* text */
    void * gm_l1; /* ids */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* at */
    gm_b16_8 gm_l4; /* id */
    GM_STACK_CHECK(&F, 372u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l5;
    gm_b16_8 gm_l6;
    gm_b16_8 t7 = gm_l0;
    gm_l2 = t7;
    {
        for (;;) {
            gm_b16_8 t8 = gm_l2;
            gm_b16_8 t9;
            GM_ST(void *, (uint8_t *)&t9, (void *)(gm_s54i43u46bmip));
            GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(2));
            gm_tf5srh4mp4b3i t10 = gm_f_find_nab29co(t8, t9);
            gm_l5 = t10;
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
            if (!t11) {
                goto gm_lb1;
            }
            uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
            gm_l3 = t12;
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t15 = gm_l3;
                gm_b16_8 t16;
                GM_ST(void *, (uint8_t *)&t16, (void *)(gm_s54i43u46bmip));
                GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(2));
                gm_l6 = t16;
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t r18; bool o19 = __builtin_add_overflow(t15, t17, &r18);
                if (o19) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 385, 21);
                uint64_t t20 = r18;
                uint64_t t21 = (uintptr_t)t20;
                uint64_t t22 = (uintptr_t)t14;
                if (t21 > t22 || t22 > (uintptr_t)t14) gm_trap_slice(t21, t22, t14, gm_srcgfglnv8p059r, 385, 16);
                uint64_t t23 = ((uintptr_t)t14) - (uintptr_t)t20;
                gm_b16_8 t24;
                GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t13 + (uintptr_t)t20 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
                gm_l2 = t24;
                gm_b16_8 t25 = gm_l2;
                gm_b16_8 t26 = gm_f_citation_dbtpamq(t25);
                gm_l4 = t26;
                {
                    {
                        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint8_t t28 = (t27 > ((uint64_t)0ULL));
                        if (!t28) {
                            goto gm_lb5;
                        }
                        gm_b16_8 t29 = gm_l4;
                        void * t30 = gm_l1;
                        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)t30));
                        uint8_t t32 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t31) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t31))) + i * 16, ((uint8_t *)&t29))) { t32 = 1; break; }
                        uint8_t t33 = (uint8_t)(!t32);
                        if (!t33) {
                            goto gm_lb5;
                        }
                        void * t34 = gm_l1;
                        gm_b16_8 t35 = gm_l4;
                        gm_b0_1 t36 = gm_f_push_3ef746b_s8bq5vr((void *)NULL, cx, NULL, t34, t35);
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
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_citations_0r051ne_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_add_citations_0r051ne F;
    gm_b16_8 gm_l0; /* text */
    void * gm_l1; /* ids */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* at */
    gm_b16_8 gm_l4; /* id */
    GM_STACK_CHECK(&F, 372u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l5;
    gm_b16_8 gm_l6;
    gm_b16_8 t7 = gm_l0;
    gm_l2 = t7;
    {
        for (;;) {
            gm_b16_8 t8 = gm_l2;
            gm_b16_8 t9;
            GM_ST(void *, (uint8_t *)&t9, (void *)(gm_s54i43u46bmip));
            GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(2));
            gm_tf5srh4mp4b3i t10 = gm_f_find_nab29co(t8, t9);
            gm_l5 = t10;
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
            if (!t11) {
                goto gm_lb1;
            }
            uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
            gm_l3 = t12;
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t15 = gm_l3;
                gm_b16_8 t16;
                GM_ST(void *, (uint8_t *)&t16, (void *)(gm_s54i43u46bmip));
                GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(2));
                gm_l6 = t16;
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t r18; bool o19 = __builtin_add_overflow(t15, t17, &r18);
                if (o19) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 385, 21);
                uint64_t t20 = r18;
                uint64_t t21 = (uintptr_t)t20;
                uint64_t t22 = (uintptr_t)t14;
                if (t21 > t22 || t22 > (uintptr_t)t14) gm_trap_slice(t21, t22, t14, gm_srcgfglnv8p059r, 385, 16);
                uint64_t t23 = ((uintptr_t)t14) - (uintptr_t)t20;
                gm_b16_8 t24;
                GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t13 + (uintptr_t)t20 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
                gm_l2 = t24;
                gm_b16_8 t25 = gm_l2;
                gm_b16_8 t26 = gm_f_citation_dbtpamq(t25);
                gm_l4 = t26;
                {
                    {
                        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint8_t t28 = (t27 > ((uint64_t)0ULL));
                        if (!t28) {
                            goto gm_lb5;
                        }
                        gm_b16_8 t29 = gm_l4;
                        void * t30 = gm_l1;
                        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)t30));
                        uint8_t t32 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t31) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t31))) + i * 16, ((uint8_t *)&t29))) { t32 = 1; break; }
                        uint8_t t33 = (uint8_t)(!t32);
                        if (!t33) {
                            goto gm_lb5;
                        }
                        void * t34 = gm_l1;
                        gm_b16_8 t35 = gm_l4;
                        gm_b0_1 t36 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t34, t35);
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
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3) {
    struct gm_fr_add_fix_0gkcr4c F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* message */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_b16_8 gm_l3; /* text */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_jekodor((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l4);
        gm_tl874t2atnlh3 t4 = gm_l2;
        gm_b16_8 t5 = gm_l3;
        gm_tbgd14esf0jvi t6;
        GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
        gm_b0_1 t7 = gm_f_push_k96mobn((void *)NULL, cx, NULL, t3, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t8 = gm_l0;
        void * t9 = (void *)(((uint8_t *)t8) + 120);
        gm_b16_8 t10 = gm_l1;
        gm_trqfvmjtt4sij t11 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l4));
        gm_tl7hpf5nlilqq t12;
        GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t10);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t12 + 16), t11);
        gm_b0_1 t13 = gm_f_push_0o3323p((void *)NULL, cx, NULL, t9, &t12);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3) {
    struct gm_fr_add_fix_0gkcr4c F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* message */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_b16_8 gm_l3; /* text */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_jekodor_s3ehn79((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l4);
        gm_tl874t2atnlh3 t4 = gm_l2;
        gm_b16_8 t5 = gm_l3;
        gm_tbgd14esf0jvi t6;
        GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
        gm_b0_1 t7 = gm_f_push_k96mobn_s3ehn79((void *)NULL, cx, NULL, t3, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t8 = gm_l0;
        void * t9 = (void *)(((uint8_t *)t8) + 120);
        gm_b16_8 t10 = gm_l1;
        gm_trqfvmjtt4sij t11 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l4));
        gm_tl7hpf5nlilqq t12;
        GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t10);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t12 + 16), t11);
        gm_b0_1 t13 = gm_f_push_0o3323p_s3ehn79((void *)NULL, cx, NULL, t9, &t12);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3) {
    struct gm_fr_add_fix_0gkcr4c F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* message */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_b16_8 gm_l3; /* text */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_jekodor_s8bq5vr((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l4);
        gm_tl874t2atnlh3 t4 = gm_l2;
        gm_b16_8 t5 = gm_l3;
        gm_tbgd14esf0jvi t6;
        GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
        gm_b0_1 t7 = gm_f_push_k96mobn_s8bq5vr((void *)NULL, cx, NULL, t3, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t8 = gm_l0;
        void * t9 = (void *)(((uint8_t *)t8) + 120);
        gm_b16_8 t10 = gm_l1;
        gm_trqfvmjtt4sij t11 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l4));
        gm_tl7hpf5nlilqq t12;
        GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t10);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t12 + 16), t11);
        gm_b0_1 t13 = gm_f_push_0o3323p_s8bq5vr((void *)NULL, cx, NULL, t9, &t12);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3) {
    struct gm_fr_add_fix_0gkcr4c F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* message */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_b16_8 gm_l3; /* text */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_jekodor_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l4);
        gm_tl874t2atnlh3 t4 = gm_l2;
        gm_b16_8 t5 = gm_l3;
        gm_tbgd14esf0jvi t6;
        GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
        gm_b0_1 t7 = gm_f_push_k96mobn_sso7d0d((void *)NULL, cx, NULL, t3, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t8 = gm_l0;
        void * t9 = (void *)(((uint8_t *)t8) + 120);
        gm_b16_8 t10 = gm_l1;
        gm_trqfvmjtt4sij t11 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l4));
        gm_tl7hpf5nlilqq t12;
        GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t10);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t12 + 16), t11);
        gm_b0_1 t13 = gm_f_push_0o3323p_sso7d0d((void *)NULL, cx, NULL, t9, &t12);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_any_since_o1kpm84(void * a0, gm_csc7lc6jlkqkuq a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_any_since_o1kpm84 F;
    void * gm_l0; /* ds */
    gm_t2lqu8jsj511d gm_l1; /* m */
    gm_b16_8 gm_l2; /* prefix */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 228u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t2lqu8jsj511d, a1);
    gm_l2 = a2;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    uint64_t t11 = (uintptr_t)t10;
    uint64_t t12 = (uintptr_t)t9;
    if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcgfglnv8p059r, 153, 14);
    uint64_t t13 = ((uintptr_t)t9) - (uintptr_t)t10;
    gm_b16_8 t14;
    GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)t10 * 184)));
    GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
    gm_l3 = t14;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l4;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t20 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t18) + (uintptr_t)t20 * 184), 184);
                        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 8));
                        gm_b16_8 t22 = gm_l2;
                        uint8_t t23 = gm_f_starts_with_6vvt01e(t21, t22);
                        if (t23) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 153, 5);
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
extern __attribute__((aligned(4))) uint8_t gm_f_before_05k9hcj(gm_cseahvg8v7p0vs a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_citation_dbtpamq(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_citation_dbtpamq F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* i */
    uint8_t gm_l2; /* <tmp> */
    uint8_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* <tmp> */
    uint8_t gm_l5; /* <tmp> */
    uint8_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 506u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t14 = ((t13 == ((uint64_t)0ULL)));
    if (t14) {
        gm_b16_8 t15;
        GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(0));
        F.ret = t15;
        goto gm_fret;
    }
    gm_l1 = ((uint64_t)0ULL);
    void * t16 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t17, gm_srcgfglnv8p059r, 396, 8);
    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)((uint64_t)0ULL) * 1));
    gm_l2 = t18;
    uint8_t t19 = gm_l2;
    uint8_t t20 = (((uint8_t)65ULL) <= t19);
    if (t20) {
        uint8_t t21 = gm_l2;
        uint8_t t22 = (t21 <= ((uint8_t)90ULL));
        gm_l8 = t22;
    } else {
        gm_l8 = ((uint8_t)0);
    }
    uint8_t t23 = gm_l8;
    if (t23) {
        {
            {
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t25 = (t24 > ((uint64_t)1ULL));
                if (!t25) {
                    goto gm_lb2;
                }
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)((uint64_t)1ULL) * 1));
                gm_l3 = t28;
                uint8_t t29 = gm_l3;
                uint8_t t30 = (((uint8_t)97ULL) <= t29);
                if (t30) {
                    uint8_t t31 = gm_l3;
                    uint8_t t32 = (t31 <= ((uint8_t)122ULL));
                    gm_l10 = t32;
                } else {
                    gm_l10 = ((uint8_t)0);
                }
                uint8_t t33 = gm_l10;
                if (t33) {
                    gm_l9 = ((uint8_t)1);
                } else {
                    void * t34 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t34) + (uintptr_t)((uint64_t)1ULL) * 1));
                    gm_l4 = t36;
                    uint8_t t37 = gm_l4;
                    uint8_t t38 = (((uint8_t)65ULL) <= t37);
                    if (t38) {
                        uint8_t t39 = gm_l4;
                        uint8_t t40 = (t39 <= ((uint8_t)90ULL));
                        gm_l11 = t40;
                    } else {
                        gm_l11 = ((uint8_t)0);
                    }
                    uint8_t t41 = gm_l11;
                    gm_l9 = t41;
                }
                uint8_t t42 = gm_l9;
                if (!t42) {
                    goto gm_lb2;
                }
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(0));
                F.ret = t43;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        gm_l1 = ((uint64_t)1ULL);
    } else {
        {
            for (;;) {
                uint64_t t44 = gm_l1;
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t46 = (t44 < t45);
                if (!t46) {
                    goto gm_lb3;
                }
                void * t47 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t49 = gm_l1;
                uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t47) + (uintptr_t)t49 * 1));
                gm_l5 = t50;
                uint8_t t51 = gm_l5;
                uint8_t t52 = (((uint8_t)48ULL) <= t51);
                if (t52) {
                    uint8_t t53 = gm_l5;
                    uint8_t t54 = (t53 <= ((uint8_t)57ULL));
                    gm_l12 = t54;
                } else {
                    gm_l12 = ((uint8_t)0);
                }
                uint8_t t55 = gm_l12;
                if (!t55) {
                    goto gm_lb3;
                }
                {
                    uint64_t t56 = gm_l1;
                    uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)1ULL), &r57);
                    if (o58) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 401, 49);
                    uint64_t t59 = r57;
                    gm_l1 = t59;
                }
gm_lb5:;
            }
        }
gm_lb3:;
        uint64_t t60 = gm_l1;
        uint8_t t61 = ((t60 == ((uint64_t)0ULL)));
        if (t61) {
            gm_b16_8 t62;
            GM_ST(void *, (uint8_t *)&t62, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(0));
            F.ret = t62;
            goto gm_fret;
        }
    }
    {
        for (;;) {
            uint64_t t63 = gm_l1;
            uint64_t r64; bool o65 = __builtin_add_overflow(t63, ((uint64_t)1ULL), &r64);
            if (o65) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 404, 11);
            uint64_t t66 = r64;
            uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t68 = (t66 < t67);
            if (!t68) {
                goto gm_lb6;
            }
            void * t69 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t71 = gm_l1;
            if ((uintptr_t)t71 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t71, t70, gm_srcgfglnv8p059r, 404, 29);
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)t69) + (uintptr_t)t71 * 1));
            uint8_t t73 = ((t72 == ((uint8_t)46ULL)));
            if (!t73) {
                goto gm_lb6;
            }
            void * t74 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t76 = gm_l1;
            uint64_t r77; bool o78 = __builtin_add_overflow(t76, ((uint64_t)1ULL), &r77);
            if (o78) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 404, 47);
            uint64_t t79 = r77;
            if ((uintptr_t)t79 >= (uintptr_t)(t75)) gm_trap_index((uintptr_t)t79, t75, gm_srcgfglnv8p059r, 404, 45);
            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)t74) + (uintptr_t)t79 * 1));
            gm_l6 = t80;
            uint8_t t81 = gm_l6;
            uint8_t t82 = (((uint8_t)48ULL) <= t81);
            if (t82) {
                uint8_t t83 = gm_l6;
                uint8_t t84 = (t83 <= ((uint8_t)57ULL));
                gm_l13 = t84;
            } else {
                gm_l13 = ((uint8_t)0);
            }
            uint8_t t85 = gm_l13;
            if (!t85) {
                goto gm_lb6;
            }
            {
                uint64_t t86 = gm_l1;
                uint64_t r87; bool o88 = __builtin_add_overflow(t86, ((uint64_t)1ULL), &r87);
                if (o88) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 405, 9);
                uint64_t t89 = r87;
                gm_l1 = t89;
                {
                    for (;;) {
                        uint64_t t90 = gm_l1;
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t92 = (t90 < t91);
                        if (!t92) {
                            goto gm_lb9;
                        }
                        void * t93 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t95 = gm_l1;
                        uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)t93) + (uintptr_t)t95 * 1));
                        gm_l7 = t96;
                        uint8_t t97 = gm_l7;
                        uint8_t t98 = (((uint8_t)48ULL) <= t97);
                        if (t98) {
                            uint8_t t99 = gm_l7;
                            uint8_t t100 = (t99 <= ((uint8_t)57ULL));
                            gm_l14 = t100;
                        } else {
                            gm_l14 = ((uint8_t)0);
                        }
                        uint8_t t101 = gm_l14;
                        if (!t101) {
                            goto gm_lb9;
                        }
                        {
                            uint64_t t102 = gm_l1;
                            uint64_t r103; bool o104 = __builtin_add_overflow(t102, ((uint64_t)1ULL), &r103);
                            if (o104) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 406, 49);
                            uint64_t t105 = r103;
                            gm_l1 = t105;
                        }
gm_lb11:;
                    }
                }
gm_lb9:;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    void * t106 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t108 = gm_l1;
    uint64_t t109 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t110 = (uintptr_t)t108;
    if (t109 > t110 || t110 > (uintptr_t)t107) gm_trap_slice(t109, t110, t107, gm_srcgfglnv8p059r, 408, 5);
    uint64_t t111 = ((uintptr_t)t108) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t112;
    GM_ST(void *, (uint8_t *)&t112, (void *)(((uint8_t *)t106 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(t111));
    F.ret = t112;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_citations_kcbtd5u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_citations_kcbtd5u F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tbgd14esf0jvi gm_l4; /* l */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* n */
    GM_STACK_CHECK(&F, 402u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_epvducg((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t12;
    }
    void * t13 = gm_l0;
    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t13) + 8));
    void * t15 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t16 = gm_f_add_citations_0r051ne((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t17 = gm_l0;
    gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 40));
    gm_l2 = t18;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l3;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t24 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t22) + (uintptr_t)t24 * 32), 32);
                        gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 16));
                        void * t26 = (void *)((uint8_t *)&F.l1);
                        gm_b0_1 t27 = gm_f_add_citations_0r051ne((void *)NULL, cx, NULL, t25, t26);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 377, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l3;
            uint64_t t29 = (uint64_t)((uint64_t)t28 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t29;
        }
    }
gm_lb1:;
    void * t30 = gm_l0;
    gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 80));
    gm_l5 = t31;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t32 = gm_l6;
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb6;
            }
            {
                void * t35 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t37 = gm_l6;
                {
                    {
                        gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t35) + (uintptr_t)t37 * 16));
                        gm_l7 = t38;
                        gm_b16_8 t39 = gm_l7;
                        void * t40 = (void *)((uint8_t *)&F.l1);
                        gm_b0_1 t41 = gm_f_add_citations_0r051ne((void *)NULL, cx, NULL, t39, t40);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 378, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t42 = gm_l6;
            uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t43;
        }
    }
gm_lb6:;
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
inline __attribute__((aligned(4))) void gm_f_citations_kcbtd5u_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_citations_kcbtd5u F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tbgd14esf0jvi gm_l4; /* l */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* n */
    GM_STACK_CHECK(&F, 402u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_epvducg_s8bq5vr((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t12;
    }
    void * t13 = gm_l0;
    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t13) + 8));
    void * t15 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t16 = gm_f_add_citations_0r051ne_s8bq5vr((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t17 = gm_l0;
    gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 40));
    gm_l2 = t18;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l3;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t24 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t22) + (uintptr_t)t24 * 32), 32);
                        gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 16));
                        void * t26 = (void *)((uint8_t *)&F.l1);
                        gm_b0_1 t27 = gm_f_add_citations_0r051ne_s8bq5vr((void *)NULL, cx, NULL, t25, t26);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 377, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l3;
            uint64_t t29 = (uint64_t)((uint64_t)t28 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t29;
        }
    }
gm_lb1:;
    void * t30 = gm_l0;
    gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 80));
    gm_l5 = t31;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t32 = gm_l6;
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb6;
            }
            {
                void * t35 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t37 = gm_l6;
                {
                    {
                        gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t35) + (uintptr_t)t37 * 16));
                        gm_l7 = t38;
                        gm_b16_8 t39 = gm_l7;
                        void * t40 = (void *)((uint8_t *)&F.l1);
                        gm_b0_1 t41 = gm_f_add_citations_0r051ne_s8bq5vr((void *)NULL, cx, NULL, t39, t40);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 378, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t42 = gm_l6;
            uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t43;
        }
    }
gm_lb6:;
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
inline __attribute__((aligned(4))) void gm_f_citations_kcbtd5u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_citations_kcbtd5u F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tbgd14esf0jvi gm_l4; /* l */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* n */
    GM_STACK_CHECK(&F, 402u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_epvducg_sso7d0d((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t12;
    }
    void * t13 = gm_l0;
    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t13) + 8));
    void * t15 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t16 = gm_f_add_citations_0r051ne_sso7d0d((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t17 = gm_l0;
    gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 40));
    gm_l2 = t18;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l3;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t24 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t22) + (uintptr_t)t24 * 32), 32);
                        gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 16));
                        void * t26 = (void *)((uint8_t *)&F.l1);
                        gm_b0_1 t27 = gm_f_add_citations_0r051ne_sso7d0d((void *)NULL, cx, NULL, t25, t26);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 377, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l3;
            uint64_t t29 = (uint64_t)((uint64_t)t28 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t29;
        }
    }
gm_lb1:;
    void * t30 = gm_l0;
    gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 80));
    gm_l5 = t31;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t32 = gm_l6;
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb6;
            }
            {
                void * t35 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t37 = gm_l6;
                {
                    {
                        gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t35) + (uintptr_t)t37 * 16));
                        gm_l7 = t38;
                        gm_b16_8 t39 = gm_l7;
                        void * t40 = (void *)((uint8_t *)&F.l1);
                        gm_b0_1 t41 = gm_f_add_citations_0r051ne_sso7d0d((void *)NULL, cx, NULL, t39, t40);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 378, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t42 = gm_l6;
            uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t43;
        }
    }
gm_lb6:;
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
extern __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) uint64_t gm_f_error_count_omtt6qd(void * a0);
inline __attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_error_s6hn871 F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* message */
    GM_STACK_CHECK(&F, 201u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = gm_l0;
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)2ULL));
    gm_trqfvmjtt4sij t5;
    gm_f_list_rk274m7((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t6;
    gm_f_list_epvducg((void *)&t6, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t7;
    gm_f_list_l10mna9((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_th2lqbo77pvsc t8;
    memset(&t8, 0, sizeof t8);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 36, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 8), t2);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 24), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 40), t5);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 80), t6);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 120), t7);
    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 160), t8);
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
inline __attribute__((aligned(4))) void gm_f_error_s6hn871_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_error_s6hn871 F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* message */
    GM_STACK_CHECK(&F, 201u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = gm_l0;
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)2ULL));
    gm_trqfvmjtt4sij t5;
    gm_f_list_rk274m7_s3ehn79((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t6;
    gm_f_list_epvducg_s3ehn79((void *)&t6, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t7;
    gm_f_list_l10mna9_s3ehn79((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_th2lqbo77pvsc t8;
    memset(&t8, 0, sizeof t8);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 36, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 8), t2);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 24), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 40), t5);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 80), t6);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 120), t7);
    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 160), t8);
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
inline __attribute__((aligned(4))) void gm_f_error_s6hn871_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_error_s6hn871 F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* message */
    GM_STACK_CHECK(&F, 201u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = gm_l0;
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)2ULL));
    gm_trqfvmjtt4sij t5;
    gm_f_list_rk274m7_s8bq5vr((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t6;
    gm_f_list_epvducg_s8bq5vr((void *)&t6, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t7;
    gm_f_list_l10mna9_s8bq5vr((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_th2lqbo77pvsc t8;
    memset(&t8, 0, sizeof t8);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 36, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 8), t2);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 24), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 40), t5);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 80), t6);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 120), t7);
    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 160), t8);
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
inline __attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_error_s6hn871 F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* message */
    GM_STACK_CHECK(&F, 201u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = gm_l0;
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)2ULL));
    gm_trqfvmjtt4sij t5;
    gm_f_list_rk274m7_sso7d0d((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t6;
    gm_f_list_epvducg_sso7d0d((void *)&t6, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t7;
    gm_f_list_l10mna9_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_th2lqbo77pvsc t8;
    memset(&t8, 0, sizeof t8);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 36, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 8), t2);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 24), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 40), t5);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 80), t6);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 120), t7);
    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_t4gut2c9fj1kt *)gm_out) + 160), t8);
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
extern __attribute__((aligned(4))) uint8_t gm_f_has_errors_if7ai0m(void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_heading_jklompb(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_heading_jklompb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_heading_jklompb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_json_after_line_c5i6134(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_json_after_line_c5i6134_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_json_after_line_c5i6134_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_before_line_2trhgro(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2) {
    struct gm_fr_json_before_line_2trhgro F;
    void * gm_l0; /* sm */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* out */
    void * gm_l3; /* f */
    gm_tcc1rq4n1avb2 gm_l4; /* lc */
    gm_tcc1rq4n1avb2 gm_l5; /* end */
    GM_STACK_CHECK(&F, 184u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t4 = gm_f_file_o15fqku(t2, t3);
    gm_l3 = t4;
    void * t5 = gm_l3;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t7 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t5, t6));
    gm_l4 = t7;
    void * t8 = gm_l3;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
    gm_tcc1rq4n1avb2 t10 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t8, t9));
    gm_l5 = t10;
    void * t11 = gm_l2;
    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
    uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
    uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
    gm_thpdbp3q7rdrc t16;
    GM_ST(uint32_t, ((uint8_t *)&t16 + 0), t12);
    GM_ST(uint32_t, ((uint8_t *)&t16 + 4), t13);
    GM_ST(uint32_t, ((uint8_t *)&t16 + 8), t14);
    GM_ST(uint32_t, ((uint8_t *)&t16 + 12), t15);
    gm_b0_1 t17 = gm_f_write_he17klq((void *)NULL, cx, NULL, t11, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t18 = gm_l3;
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)t18));
    void * t20 = gm_l2;
    gm_b0_1 t21 = gm_f_json_string_n2ks51u((void *)NULL, cx, NULL, t19, t20);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_before_line_2trhgro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2) {
    struct gm_fr_json_before_line_2trhgro F;
    void * gm_l0; /* sm */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* out */
    void * gm_l3; /* f */
    gm_tcc1rq4n1avb2 gm_l4; /* lc */
    gm_tcc1rq4n1avb2 gm_l5; /* end */
    GM_STACK_CHECK(&F, 184u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t4 = gm_f_file_o15fqku(t2, t3);
    gm_l3 = t4;
    void * t5 = gm_l3;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t7 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t5, t6));
    gm_l4 = t7;
    void * t8 = gm_l3;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
    gm_tcc1rq4n1avb2 t10 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t8, t9));
    gm_l5 = t10;
    void * t11 = gm_l2;
    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
    uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
    uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
    gm_thpdbp3q7rdrc t16;
    GM_ST(uint32_t, ((uint8_t *)&t16 + 0), t12);
    GM_ST(uint32_t, ((uint8_t *)&t16 + 4), t13);
    GM_ST(uint32_t, ((uint8_t *)&t16 + 8), t14);
    GM_ST(uint32_t, ((uint8_t *)&t16 + 12), t15);
    gm_b0_1 t17 = gm_f_write_he17klq_s8bq5vr((void *)NULL, cx, NULL, t11, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t18 = gm_l3;
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)t18));
    void * t20 = gm_l2;
    gm_b0_1 t21 = gm_f_json_string_n2ks51u_s8bq5vr((void *)NULL, cx, NULL, t19, t20);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_before_line_2trhgro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2) {
    struct gm_fr_json_before_line_2trhgro F;
    void * gm_l0; /* sm */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* out */
    void * gm_l3; /* f */
    gm_tcc1rq4n1avb2 gm_l4; /* lc */
    gm_tcc1rq4n1avb2 gm_l5; /* end */
    GM_STACK_CHECK(&F, 184u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t4 = gm_f_file_o15fqku(t2, t3);
    gm_l3 = t4;
    void * t5 = gm_l3;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t7 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t5, t6));
    gm_l4 = t7;
    void * t8 = gm_l3;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
    gm_tcc1rq4n1avb2 t10 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t8, t9));
    gm_l5 = t10;
    void * t11 = gm_l2;
    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
    uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
    uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
    gm_thpdbp3q7rdrc t16;
    GM_ST(uint32_t, ((uint8_t *)&t16 + 0), t12);
    GM_ST(uint32_t, ((uint8_t *)&t16 + 4), t13);
    GM_ST(uint32_t, ((uint8_t *)&t16 + 8), t14);
    GM_ST(uint32_t, ((uint8_t *)&t16 + 12), t15);
    gm_b0_1 t17 = gm_f_write_he17klq_sso7d0d((void *)NULL, cx, NULL, t11, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t18 = gm_l3;
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)t18));
    void * t20 = gm_l2;
    gm_b0_1 t21 = gm_f_json_string_n2ks51u_sso7d0d((void *)NULL, cx, NULL, t19, t20);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_location_e84g9mr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2) {
    struct gm_fr_json_location_e84g9mr F;
    void * gm_l0; /* sm */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* out */
    gm_tcc1rq4n1avb2 gm_l3; /* lc */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_b0_1 t5 = gm_f_json_before_line_2trhgro((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t8 = gm_f_file_o15fqku(t6, t7);
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t10 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t8, t9));
    gm_l3 = t10;
    void * t11 = gm_l2;
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
    uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t14;
    GM_ST(uint32_t, ((uint8_t *)&t14 + 0), t12);
    GM_ST(uint32_t, ((uint8_t *)&t14 + 4), t13);
    gm_b0_1 t15 = gm_f_write_s6arg96((void *)NULL, cx, NULL, t11, t14);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_location_e84g9mr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2) {
    struct gm_fr_json_location_e84g9mr F;
    void * gm_l0; /* sm */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* out */
    gm_tcc1rq4n1avb2 gm_l3; /* lc */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_b0_1 t5 = gm_f_json_before_line_2trhgro_s8bq5vr((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t8 = gm_f_file_o15fqku(t6, t7);
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t10 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t8, t9));
    gm_l3 = t10;
    void * t11 = gm_l2;
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
    uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t14;
    GM_ST(uint32_t, ((uint8_t *)&t14 + 0), t12);
    GM_ST(uint32_t, ((uint8_t *)&t14 + 4), t13);
    gm_b0_1 t15 = gm_f_write_s6arg96_s8bq5vr((void *)NULL, cx, NULL, t11, t14);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_json_location_e84g9mr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2) {
    struct gm_fr_json_location_e84g9mr F;
    void * gm_l0; /* sm */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* out */
    gm_tcc1rq4n1avb2 gm_l3; /* lc */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_b0_1 t5 = gm_f_json_before_line_2trhgro_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t8 = gm_f_file_o15fqku(t6, t7);
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t10 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t8, t9));
    gm_l3 = t10;
    void * t11 = gm_l2;
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
    uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t14;
    GM_ST(uint32_t, ((uint8_t *)&t14 + 0), t12);
    GM_ST(uint32_t, ((uint8_t *)&t14 + 4), t13);
    gm_b0_1 t15 = gm_f_write_s6arg96_sso7d0d((void *)NULL, cx, NULL, t11, t14);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_json_location_split_5jggoqp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_json_location_split_5jggoqp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_json_location_split_5jggoqp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_json_string_n2ks51u(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_json_string_n2ks51u F;
    gm_b16_8 gm_l0; /* s */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 411u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t17 = gm_l1;
    gm_b0_1 t18 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t17, ((uint8_t)34ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t19 = gm_l0;
    gm_l2 = t19;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l3;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t25 = gm_l3;
                {
                    {
                        uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)t23) + (uintptr_t)t25 * 1));
                        gm_l4 = t26;
                        {
                            {
                                uint8_t t27 = gm_l4;
                                uint8_t t28 = ((t27 == ((uint8_t)34ULL)));
                                if (!t28) {
                                    goto gm_lb7;
                                }
                                void * t29 = gm_l1;
                                gm_b16_8 t30;
                                GM_ST(void *, (uint8_t *)&t30, (void *)(gm_smee1janbl2t9));
                                GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(2));
                                gm_b0_1 t31 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t29, t30);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t32 = gm_l4;
                                uint8_t t33 = ((t32 == ((uint8_t)92ULL)));
                                if (!t33) {
                                    goto gm_lb8;
                                }
                                void * t34 = gm_l1;
                                gm_b16_8 t35;
                                GM_ST(void *, (uint8_t *)&t35, (void *)(gm_s3p8gug7bvl1p));
                                GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(2));
                                gm_b0_1 t36 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t34, t35);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t37 = gm_l4;
                                uint8_t t38 = ((t37 == ((uint8_t)10ULL)));
                                if (!t38) {
                                    goto gm_lb9;
                                }
                                void * t39 = gm_l1;
                                gm_b16_8 t40;
                                GM_ST(void *, (uint8_t *)&t40, (void *)(gm_s6gt8b7hsisgu));
                                GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(2));
                                gm_b0_1 t41 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t39, t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            {
                                uint8_t t42 = gm_l4;
                                uint8_t t43 = ((t42 == ((uint8_t)13ULL)));
                                if (!t43) {
                                    goto gm_lb10;
                                }
                                void * t44 = gm_l1;
                                gm_b16_8 t45;
                                GM_ST(void *, (uint8_t *)&t45, (void *)(gm_s9cb6j5ok7bdk));
                                GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(2));
                                gm_b0_1 t46 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t44, t45);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                uint8_t t47 = gm_l4;
                                uint8_t t48 = ((t47 == ((uint8_t)9ULL)));
                                if (!t48) {
                                    goto gm_lb11;
                                }
                                void * t49 = gm_l1;
                                gm_b16_8 t50;
                                GM_ST(void *, (uint8_t *)&t50, (void *)(gm_s22g482qk7a40));
                                GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(2));
                                gm_b0_1 t51 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t49, t50);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t52 = gm_l4;
                                uint8_t t53 = ((t52 == ((uint8_t)8ULL)));
                                if (!t53) {
                                    goto gm_lb12;
                                }
                                void * t54 = gm_l1;
                                gm_b16_8 t55;
                                GM_ST(void *, (uint8_t *)&t55, (void *)(gm_s0g8veu8021ch));
                                GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(2));
                                gm_b0_1 t56 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t54, t55);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb12:;
                            {
                                uint8_t t57 = gm_l4;
                                uint8_t t58 = ((t57 == ((uint8_t)12ULL)));
                                if (!t58) {
                                    goto gm_lb13;
                                }
                                void * t59 = gm_l1;
                                gm_b16_8 t60;
                                GM_ST(void *, (uint8_t *)&t60, (void *)(gm_spchsf3taendr));
                                GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(2));
                                gm_b0_1 t61 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t59, t60);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb13:;
                            {
                                uint8_t t62 = gm_l4;
                                uint8_t t63 = (t62 >= ((uint8_t)0ULL));
                                if (!t63) {
                                    goto gm_lb14;
                                }
                                uint8_t t64 = (t62 <= ((uint8_t)31ULL));
                                if (!t64) {
                                    goto gm_lb14;
                                }
                                void * t65 = gm_l1;
                                gm_b16_8 t66;
                                GM_ST(void *, (uint8_t *)&t66, (void *)(gm_squbucrq6qmns));
                                GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(4));
                                gm_b0_1 t67 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t68 = gm_l1;
                                void * t69 = GM_LD(void *, ((uint8_t *)gm_c4h9gubvsld));
                                uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)gm_c4h9gubvsld) + 8));
                                uint8_t t71 = gm_l4;
                                unsigned __int128 n72 = (unsigned __int128)((uint64_t)4ULL);
                                if (n72 >= 8) gm_trap_shift((uint64_t)n72, "u8", gm_srcgfglnv8p059r, 458, 30);
                                uint8_t t73 = (uint8_t)(t71 >> (int)n72);
                                if ((uintptr_t)t73 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t73, t70, gm_srcgfglnv8p059r, 458, 26);
                                uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)t69) + (uintptr_t)t73 * 1));
                                gm_b0_1 t75 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t68, t74);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t76 = gm_l1;
                                void * t77 = GM_LD(void *, ((uint8_t *)gm_c4h9gubvsld));
                                uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)gm_c4h9gubvsld) + 8));
                                uint8_t t79 = gm_l4;
                                uint8_t t80 = (uint8_t)(t79 & ((uint8_t)15ULL));
                                if ((uintptr_t)t80 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t80, t78, gm_srcgfglnv8p059r, 459, 26);
                                uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t77) + (uintptr_t)t80 * 1));
                                gm_b0_1 t82 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t76, t81);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb14:;
                            {
                                void * t83 = gm_l1;
                                uint8_t t84 = gm_l4;
                                gm_b0_1 t85 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t83, t84);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb15:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 448, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 447, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t86 = gm_l3;
            uint64_t t87 = (uint64_t)((uint64_t)t86 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t87;
        }
    }
gm_lb1:;
    void * t88 = gm_l1;
    gm_b0_1 t89 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t88, ((uint8_t)34ULL));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_json_string_n2ks51u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_json_string_n2ks51u F;
    gm_b16_8 gm_l0; /* s */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 411u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t17 = gm_l1;
    gm_b0_1 t18 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t17, ((uint8_t)34ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t19 = gm_l0;
    gm_l2 = t19;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l3;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t25 = gm_l3;
                {
                    {
                        uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)t23) + (uintptr_t)t25 * 1));
                        gm_l4 = t26;
                        {
                            {
                                uint8_t t27 = gm_l4;
                                uint8_t t28 = ((t27 == ((uint8_t)34ULL)));
                                if (!t28) {
                                    goto gm_lb7;
                                }
                                void * t29 = gm_l1;
                                gm_b16_8 t30;
                                GM_ST(void *, (uint8_t *)&t30, (void *)(gm_smee1janbl2t9));
                                GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(2));
                                gm_b0_1 t31 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t29, t30);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t32 = gm_l4;
                                uint8_t t33 = ((t32 == ((uint8_t)92ULL)));
                                if (!t33) {
                                    goto gm_lb8;
                                }
                                void * t34 = gm_l1;
                                gm_b16_8 t35;
                                GM_ST(void *, (uint8_t *)&t35, (void *)(gm_s3p8gug7bvl1p));
                                GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(2));
                                gm_b0_1 t36 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t34, t35);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t37 = gm_l4;
                                uint8_t t38 = ((t37 == ((uint8_t)10ULL)));
                                if (!t38) {
                                    goto gm_lb9;
                                }
                                void * t39 = gm_l1;
                                gm_b16_8 t40;
                                GM_ST(void *, (uint8_t *)&t40, (void *)(gm_s6gt8b7hsisgu));
                                GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(2));
                                gm_b0_1 t41 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t39, t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            {
                                uint8_t t42 = gm_l4;
                                uint8_t t43 = ((t42 == ((uint8_t)13ULL)));
                                if (!t43) {
                                    goto gm_lb10;
                                }
                                void * t44 = gm_l1;
                                gm_b16_8 t45;
                                GM_ST(void *, (uint8_t *)&t45, (void *)(gm_s9cb6j5ok7bdk));
                                GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(2));
                                gm_b0_1 t46 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t44, t45);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                uint8_t t47 = gm_l4;
                                uint8_t t48 = ((t47 == ((uint8_t)9ULL)));
                                if (!t48) {
                                    goto gm_lb11;
                                }
                                void * t49 = gm_l1;
                                gm_b16_8 t50;
                                GM_ST(void *, (uint8_t *)&t50, (void *)(gm_s22g482qk7a40));
                                GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(2));
                                gm_b0_1 t51 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t49, t50);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t52 = gm_l4;
                                uint8_t t53 = ((t52 == ((uint8_t)8ULL)));
                                if (!t53) {
                                    goto gm_lb12;
                                }
                                void * t54 = gm_l1;
                                gm_b16_8 t55;
                                GM_ST(void *, (uint8_t *)&t55, (void *)(gm_s0g8veu8021ch));
                                GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(2));
                                gm_b0_1 t56 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t54, t55);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb12:;
                            {
                                uint8_t t57 = gm_l4;
                                uint8_t t58 = ((t57 == ((uint8_t)12ULL)));
                                if (!t58) {
                                    goto gm_lb13;
                                }
                                void * t59 = gm_l1;
                                gm_b16_8 t60;
                                GM_ST(void *, (uint8_t *)&t60, (void *)(gm_spchsf3taendr));
                                GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(2));
                                gm_b0_1 t61 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t59, t60);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb13:;
                            {
                                uint8_t t62 = gm_l4;
                                uint8_t t63 = (t62 >= ((uint8_t)0ULL));
                                if (!t63) {
                                    goto gm_lb14;
                                }
                                uint8_t t64 = (t62 <= ((uint8_t)31ULL));
                                if (!t64) {
                                    goto gm_lb14;
                                }
                                void * t65 = gm_l1;
                                gm_b16_8 t66;
                                GM_ST(void *, (uint8_t *)&t66, (void *)(gm_squbucrq6qmns));
                                GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(4));
                                gm_b0_1 t67 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t68 = gm_l1;
                                void * t69 = GM_LD(void *, ((uint8_t *)gm_c4h9gubvsld));
                                uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)gm_c4h9gubvsld) + 8));
                                uint8_t t71 = gm_l4;
                                unsigned __int128 n72 = (unsigned __int128)((uint64_t)4ULL);
                                if (n72 >= 8) gm_trap_shift((uint64_t)n72, "u8", gm_srcgfglnv8p059r, 458, 30);
                                uint8_t t73 = (uint8_t)(t71 >> (int)n72);
                                if ((uintptr_t)t73 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t73, t70, gm_srcgfglnv8p059r, 458, 26);
                                uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)t69) + (uintptr_t)t73 * 1));
                                gm_b0_1 t75 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t68, t74);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t76 = gm_l1;
                                void * t77 = GM_LD(void *, ((uint8_t *)gm_c4h9gubvsld));
                                uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)gm_c4h9gubvsld) + 8));
                                uint8_t t79 = gm_l4;
                                uint8_t t80 = (uint8_t)(t79 & ((uint8_t)15ULL));
                                if ((uintptr_t)t80 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t80, t78, gm_srcgfglnv8p059r, 459, 26);
                                uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t77) + (uintptr_t)t80 * 1));
                                gm_b0_1 t82 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t76, t81);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb14:;
                            {
                                void * t83 = gm_l1;
                                uint8_t t84 = gm_l4;
                                gm_b0_1 t85 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t83, t84);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb15:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 448, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 447, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t86 = gm_l3;
            uint64_t t87 = (uint64_t)((uint64_t)t86 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t87;
        }
    }
gm_lb1:;
    void * t88 = gm_l1;
    gm_b0_1 t89 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t88, ((uint8_t)34ULL));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_json_string_n2ks51u_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_json_string_n2ks51u F;
    gm_b16_8 gm_l0; /* s */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 411u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t17 = gm_l1;
    gm_b0_1 t18 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t17, ((uint8_t)34ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t19 = gm_l0;
    gm_l2 = t19;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l3;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t25 = gm_l3;
                {
                    {
                        uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)t23) + (uintptr_t)t25 * 1));
                        gm_l4 = t26;
                        {
                            {
                                uint8_t t27 = gm_l4;
                                uint8_t t28 = ((t27 == ((uint8_t)34ULL)));
                                if (!t28) {
                                    goto gm_lb7;
                                }
                                void * t29 = gm_l1;
                                gm_b16_8 t30;
                                GM_ST(void *, (uint8_t *)&t30, (void *)(gm_smee1janbl2t9));
                                GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(2));
                                gm_b0_1 t31 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t29, t30);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t32 = gm_l4;
                                uint8_t t33 = ((t32 == ((uint8_t)92ULL)));
                                if (!t33) {
                                    goto gm_lb8;
                                }
                                void * t34 = gm_l1;
                                gm_b16_8 t35;
                                GM_ST(void *, (uint8_t *)&t35, (void *)(gm_s3p8gug7bvl1p));
                                GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(2));
                                gm_b0_1 t36 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t34, t35);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t37 = gm_l4;
                                uint8_t t38 = ((t37 == ((uint8_t)10ULL)));
                                if (!t38) {
                                    goto gm_lb9;
                                }
                                void * t39 = gm_l1;
                                gm_b16_8 t40;
                                GM_ST(void *, (uint8_t *)&t40, (void *)(gm_s6gt8b7hsisgu));
                                GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(2));
                                gm_b0_1 t41 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t39, t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            {
                                uint8_t t42 = gm_l4;
                                uint8_t t43 = ((t42 == ((uint8_t)13ULL)));
                                if (!t43) {
                                    goto gm_lb10;
                                }
                                void * t44 = gm_l1;
                                gm_b16_8 t45;
                                GM_ST(void *, (uint8_t *)&t45, (void *)(gm_s9cb6j5ok7bdk));
                                GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(2));
                                gm_b0_1 t46 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t44, t45);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                uint8_t t47 = gm_l4;
                                uint8_t t48 = ((t47 == ((uint8_t)9ULL)));
                                if (!t48) {
                                    goto gm_lb11;
                                }
                                void * t49 = gm_l1;
                                gm_b16_8 t50;
                                GM_ST(void *, (uint8_t *)&t50, (void *)(gm_s22g482qk7a40));
                                GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(2));
                                gm_b0_1 t51 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t49, t50);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t52 = gm_l4;
                                uint8_t t53 = ((t52 == ((uint8_t)8ULL)));
                                if (!t53) {
                                    goto gm_lb12;
                                }
                                void * t54 = gm_l1;
                                gm_b16_8 t55;
                                GM_ST(void *, (uint8_t *)&t55, (void *)(gm_s0g8veu8021ch));
                                GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(2));
                                gm_b0_1 t56 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t54, t55);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb12:;
                            {
                                uint8_t t57 = gm_l4;
                                uint8_t t58 = ((t57 == ((uint8_t)12ULL)));
                                if (!t58) {
                                    goto gm_lb13;
                                }
                                void * t59 = gm_l1;
                                gm_b16_8 t60;
                                GM_ST(void *, (uint8_t *)&t60, (void *)(gm_spchsf3taendr));
                                GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(2));
                                gm_b0_1 t61 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t59, t60);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb13:;
                            {
                                uint8_t t62 = gm_l4;
                                uint8_t t63 = (t62 >= ((uint8_t)0ULL));
                                if (!t63) {
                                    goto gm_lb14;
                                }
                                uint8_t t64 = (t62 <= ((uint8_t)31ULL));
                                if (!t64) {
                                    goto gm_lb14;
                                }
                                void * t65 = gm_l1;
                                gm_b16_8 t66;
                                GM_ST(void *, (uint8_t *)&t66, (void *)(gm_squbucrq6qmns));
                                GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(4));
                                gm_b0_1 t67 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t68 = gm_l1;
                                void * t69 = GM_LD(void *, ((uint8_t *)gm_c4h9gubvsld));
                                uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)gm_c4h9gubvsld) + 8));
                                uint8_t t71 = gm_l4;
                                unsigned __int128 n72 = (unsigned __int128)((uint64_t)4ULL);
                                if (n72 >= 8) gm_trap_shift((uint64_t)n72, "u8", gm_srcgfglnv8p059r, 458, 30);
                                uint8_t t73 = (uint8_t)(t71 >> (int)n72);
                                if ((uintptr_t)t73 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t73, t70, gm_srcgfglnv8p059r, 458, 26);
                                uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)t69) + (uintptr_t)t73 * 1));
                                gm_b0_1 t75 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t68, t74);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t76 = gm_l1;
                                void * t77 = GM_LD(void *, ((uint8_t *)gm_c4h9gubvsld));
                                uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)gm_c4h9gubvsld) + 8));
                                uint8_t t79 = gm_l4;
                                uint8_t t80 = (uint8_t)(t79 & ((uint8_t)15ULL));
                                if ((uintptr_t)t80 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t80, t78, gm_srcgfglnv8p059r, 459, 26);
                                uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t77) + (uintptr_t)t80 * 1));
                                gm_b0_1 t82 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t76, t81);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb14:;
                            {
                                void * t83 = gm_l1;
                                uint8_t t84 = gm_l4;
                                gm_b0_1 t85 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t83, t84);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb15:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 448, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 447, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t86 = gm_l3;
            uint64_t t87 = (uint64_t)((uint64_t)t86 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t87;
        }
    }
gm_lb1:;
    void * t88 = gm_l1;
    gm_b0_1 t89 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t88, ((uint8_t)34ULL));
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
extern __attribute__((aligned(4))) void gm_f_lint_eo1tub5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) void gm_f_lint_eo1tub5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_location_3clcfto(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2) {
    struct gm_fr_location_3clcfto F;
    void * gm_l0; /* sm */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* out */
    void * gm_l3; /* f */
    gm_tcc1rq4n1avb2 gm_l4; /* lc */
    GM_STACK_CHECK(&F, 173u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tl874t2atnlh3 t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t4 = (gm_eqff85ac10o3(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t5 = gm_l0;
    uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t7 = gm_f_file_o15fqku(t5, t6);
    gm_l3 = t7;
    void * t8 = gm_l3;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t10 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t8, t9));
    gm_l4 = t10;
    void * t11 = gm_l2;
    void * t12 = gm_l3;
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)t12));
    uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
    gm_t5hdnnftkup6m t16;
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t13);
    GM_ST(uint32_t, ((uint8_t *)&t16 + 16), t14);
    GM_ST(uint32_t, ((uint8_t *)&t16 + 20), t15);
    gm_b0_1 t17 = gm_f_write_u0r3vc4((void *)NULL, cx, NULL, t11, &t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_location_3clcfto_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2) {
    struct gm_fr_location_3clcfto F;
    void * gm_l0; /* sm */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* out */
    void * gm_l3; /* f */
    gm_tcc1rq4n1avb2 gm_l4; /* lc */
    GM_STACK_CHECK(&F, 173u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tl874t2atnlh3 t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t4 = (gm_eqff85ac10o3(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t5 = gm_l0;
    uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t7 = gm_f_file_o15fqku(t5, t6);
    gm_l3 = t7;
    void * t8 = gm_l3;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t10 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t8, t9));
    gm_l4 = t10;
    void * t11 = gm_l2;
    void * t12 = gm_l3;
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)t12));
    uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
    gm_t5hdnnftkup6m t16;
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t13);
    GM_ST(uint32_t, ((uint8_t *)&t16 + 16), t14);
    GM_ST(uint32_t, ((uint8_t *)&t16 + 20), t15);
    gm_b0_1 t17 = gm_f_write_u0r3vc4_s8bq5vr((void *)NULL, cx, NULL, t11, &t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_location_3clcfto_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2) {
    struct gm_fr_location_3clcfto F;
    void * gm_l0; /* sm */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* out */
    void * gm_l3; /* f */
    gm_tcc1rq4n1avb2 gm_l4; /* lc */
    GM_STACK_CHECK(&F, 173u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tl874t2atnlh3 t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t4 = (gm_eqff85ac10o3(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t5 = gm_l0;
    uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t7 = gm_f_file_o15fqku(t5, t6);
    gm_l3 = t7;
    void * t8 = gm_l3;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t10 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t8, t9));
    gm_l4 = t10;
    void * t11 = gm_l2;
    void * t12 = gm_l3;
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)t12));
    uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
    gm_t5hdnnftkup6m t16;
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t13);
    GM_ST(uint32_t, ((uint8_t *)&t16 + 16), t14);
    GM_ST(uint32_t, ((uint8_t *)&t16 + 20), t15);
    gm_b0_1 t17 = gm_f_write_u0r3vc4_sso7d0d((void *)NULL, cx, NULL, t11, &t16);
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
extern __attribute__((aligned(4))) gm_csc7lc6jlkqkuq gm_f_mark_vedqs3l(void * a0);
extern __attribute__((aligned(4))) void gm_f_note_0ugpjlr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) void gm_f_note_0ugpjlr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o4ckdr1 F;
    void * gm_l0; /* ds */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 337u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_t9qkh0rsooc8d t11 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
    uint8_t t13 = (uint8_t)((t12 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)2ULL));
    if (t13) {
        void * t15 = gm_l0;
        void * t16 = gm_l0;
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 48));
        uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)1ULL), &r18);
        if (o19) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 121, 31);
        uint64_t t20 = r18;
        GM_ST(uint64_t, (((uint8_t *)t15) + 48), t20);
    }
    void * t21 = gm_l0;
    uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)t21) + 56));
    uint8_t t23 = (t22 > ((uint32_t)0ULL));
    if (t23) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            gm_t9qkh0rsooc8d t24 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&t24) + 0));
            uint8_t t26 = (uint8_t)((t25 == ((uint8_t)2ULL)));
            if (!t26) {
                goto gm_lb2;
            }
            gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_scp1b2sk2nlmr));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(7));
            gm_t9qkh0rsooc8d t29;
            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)2ULL));
            uint8_t t30 = gm_f_contains_gkki4kq(t27, t28);
            if (!t30) {
                goto gm_lb2;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_tl874t2atnlh3 t31 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 24));
    gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t33 = (!gm_eqff85ac10o3(((uint8_t *)&t31), ((uint8_t *)&t32)));
    if (t33) {
        void * t34 = gm_l0;
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)t34));
        gm_l2 = t35;
        gm_l3 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t36 = gm_l3;
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t38 = (t36 < t37);
                if (!t38) {
                    goto gm_lb3;
                }
                {
                    void * t39 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t41 = gm_l3;
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t39) + (uintptr_t)t41 * 184), 184);
                            {
                                {
                                    gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 24));
                                    gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 24));
                                    uint8_t t44 = (gm_eqff85ac10o3(((uint8_t *)&t42), ((uint8_t *)&t43)));
                                    if (!t44) {
                                        goto gm_lb9;
                                    }
                                    gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
                                    gm_t9qkh0rsooc8d t46 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
                                    uint8_t t47 = (gm_eqo886974tou(((uint8_t *)&t45), ((uint8_t *)&t46)));
                                    if (!t47) {
                                        goto gm_lb9;
                                    }
                                    gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 8));
                                    gm_b16_8 t49 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
                                    uint8_t t50 = (gm_eq0iqiubfm7e(((uint8_t *)&t48), ((uint8_t *)&t49)));
                                    if (!t50) {
                                        goto gm_lb9;
                                    }
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
gm_lb9:;
                            }
gm_lb8:;
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 126, 9);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t51 = gm_l3;
                uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
                gm_l3 = t52;
            }
        }
gm_lb3:;
    }
    gm_t9qkh0rsooc8d t53 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&t53) + 0));
    uint8_t t55 = (uint8_t)((t54 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t56;
    GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)2ULL));
    if (t55) {
        void * t57 = gm_l0;
        void * t58 = gm_l0;
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t58) + 40));
        uint64_t r60; bool o61 = __builtin_add_overflow(t59, ((uint64_t)1ULL), &r60);
        if (o61) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 130, 31);
        uint64_t t62 = r60;
        GM_ST(uint64_t, (((uint8_t *)t57) + 40), t62);
    }
    void * t63 = gm_l0;
    void * t64 = (void *)((uint8_t *)t63);
    gm_b0_1 t65 = gm_f_push_l0rgbjf((void *)NULL, cx, NULL, t64, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o4ckdr1 F;
    void * gm_l0; /* ds */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 337u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_t9qkh0rsooc8d t11 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
    uint8_t t13 = (uint8_t)((t12 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)2ULL));
    if (t13) {
        void * t15 = gm_l0;
        void * t16 = gm_l0;
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 48));
        uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)1ULL), &r18);
        if (o19) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 121, 31);
        uint64_t t20 = r18;
        GM_ST(uint64_t, (((uint8_t *)t15) + 48), t20);
    }
    void * t21 = gm_l0;
    uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)t21) + 56));
    uint8_t t23 = (t22 > ((uint32_t)0ULL));
    if (t23) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            gm_t9qkh0rsooc8d t24 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&t24) + 0));
            uint8_t t26 = (uint8_t)((t25 == ((uint8_t)2ULL)));
            if (!t26) {
                goto gm_lb2;
            }
            gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_scp1b2sk2nlmr));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(7));
            gm_t9qkh0rsooc8d t29;
            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)2ULL));
            uint8_t t30 = gm_f_contains_gkki4kq(t27, t28);
            if (!t30) {
                goto gm_lb2;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_tl874t2atnlh3 t31 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 24));
    gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t33 = (!gm_eqff85ac10o3(((uint8_t *)&t31), ((uint8_t *)&t32)));
    if (t33) {
        void * t34 = gm_l0;
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)t34));
        gm_l2 = t35;
        gm_l3 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t36 = gm_l3;
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t38 = (t36 < t37);
                if (!t38) {
                    goto gm_lb3;
                }
                {
                    void * t39 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t41 = gm_l3;
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t39) + (uintptr_t)t41 * 184), 184);
                            {
                                {
                                    gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 24));
                                    gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 24));
                                    uint8_t t44 = (gm_eqff85ac10o3(((uint8_t *)&t42), ((uint8_t *)&t43)));
                                    if (!t44) {
                                        goto gm_lb9;
                                    }
                                    gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
                                    gm_t9qkh0rsooc8d t46 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
                                    uint8_t t47 = (gm_eqo886974tou(((uint8_t *)&t45), ((uint8_t *)&t46)));
                                    if (!t47) {
                                        goto gm_lb9;
                                    }
                                    gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 8));
                                    gm_b16_8 t49 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
                                    uint8_t t50 = (gm_eq0iqiubfm7e(((uint8_t *)&t48), ((uint8_t *)&t49)));
                                    if (!t50) {
                                        goto gm_lb9;
                                    }
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
gm_lb9:;
                            }
gm_lb8:;
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 126, 9);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t51 = gm_l3;
                uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
                gm_l3 = t52;
            }
        }
gm_lb3:;
    }
    gm_t9qkh0rsooc8d t53 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&t53) + 0));
    uint8_t t55 = (uint8_t)((t54 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t56;
    GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)2ULL));
    if (t55) {
        void * t57 = gm_l0;
        void * t58 = gm_l0;
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t58) + 40));
        uint64_t r60; bool o61 = __builtin_add_overflow(t59, ((uint64_t)1ULL), &r60);
        if (o61) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 130, 31);
        uint64_t t62 = r60;
        GM_ST(uint64_t, (((uint8_t *)t57) + 40), t62);
    }
    void * t63 = gm_l0;
    void * t64 = (void *)((uint8_t *)t63);
    gm_b0_1 t65 = gm_f_push_l0rgbjf_s3ehn79((void *)NULL, cx, NULL, t64, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o4ckdr1 F;
    void * gm_l0; /* ds */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 337u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_t9qkh0rsooc8d t11 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
    uint8_t t13 = (uint8_t)((t12 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)2ULL));
    if (t13) {
        void * t15 = gm_l0;
        void * t16 = gm_l0;
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 48));
        uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)1ULL), &r18);
        if (o19) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 121, 31);
        uint64_t t20 = r18;
        GM_ST(uint64_t, (((uint8_t *)t15) + 48), t20);
    }
    void * t21 = gm_l0;
    uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)t21) + 56));
    uint8_t t23 = (t22 > ((uint32_t)0ULL));
    if (t23) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            gm_t9qkh0rsooc8d t24 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&t24) + 0));
            uint8_t t26 = (uint8_t)((t25 == ((uint8_t)2ULL)));
            if (!t26) {
                goto gm_lb2;
            }
            gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_scp1b2sk2nlmr));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(7));
            gm_t9qkh0rsooc8d t29;
            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)2ULL));
            uint8_t t30 = gm_f_contains_gkki4kq(t27, t28);
            if (!t30) {
                goto gm_lb2;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_tl874t2atnlh3 t31 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 24));
    gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t33 = (!gm_eqff85ac10o3(((uint8_t *)&t31), ((uint8_t *)&t32)));
    if (t33) {
        void * t34 = gm_l0;
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)t34));
        gm_l2 = t35;
        gm_l3 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t36 = gm_l3;
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t38 = (t36 < t37);
                if (!t38) {
                    goto gm_lb3;
                }
                {
                    void * t39 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t41 = gm_l3;
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t39) + (uintptr_t)t41 * 184), 184);
                            {
                                {
                                    gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 24));
                                    gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 24));
                                    uint8_t t44 = (gm_eqff85ac10o3(((uint8_t *)&t42), ((uint8_t *)&t43)));
                                    if (!t44) {
                                        goto gm_lb9;
                                    }
                                    gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
                                    gm_t9qkh0rsooc8d t46 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
                                    uint8_t t47 = (gm_eqo886974tou(((uint8_t *)&t45), ((uint8_t *)&t46)));
                                    if (!t47) {
                                        goto gm_lb9;
                                    }
                                    gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 8));
                                    gm_b16_8 t49 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
                                    uint8_t t50 = (gm_eq0iqiubfm7e(((uint8_t *)&t48), ((uint8_t *)&t49)));
                                    if (!t50) {
                                        goto gm_lb9;
                                    }
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
gm_lb9:;
                            }
gm_lb8:;
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 126, 9);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t51 = gm_l3;
                uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
                gm_l3 = t52;
            }
        }
gm_lb3:;
    }
    gm_t9qkh0rsooc8d t53 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&t53) + 0));
    uint8_t t55 = (uint8_t)((t54 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t56;
    GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)2ULL));
    if (t55) {
        void * t57 = gm_l0;
        void * t58 = gm_l0;
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t58) + 40));
        uint64_t r60; bool o61 = __builtin_add_overflow(t59, ((uint64_t)1ULL), &r60);
        if (o61) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 130, 31);
        uint64_t t62 = r60;
        GM_ST(uint64_t, (((uint8_t *)t57) + 40), t62);
    }
    void * t63 = gm_l0;
    void * t64 = (void *)((uint8_t *)t63);
    gm_b0_1 t65 = gm_f_push_l0rgbjf_s8bq5vr((void *)NULL, cx, NULL, t64, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o4ckdr1 F;
    void * gm_l0; /* ds */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 337u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_t9qkh0rsooc8d t11 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
    uint8_t t13 = (uint8_t)((t12 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)2ULL));
    if (t13) {
        void * t15 = gm_l0;
        void * t16 = gm_l0;
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 48));
        uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)1ULL), &r18);
        if (o19) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 121, 31);
        uint64_t t20 = r18;
        GM_ST(uint64_t, (((uint8_t *)t15) + 48), t20);
    }
    void * t21 = gm_l0;
    uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)t21) + 56));
    uint8_t t23 = (t22 > ((uint32_t)0ULL));
    if (t23) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            gm_t9qkh0rsooc8d t24 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&t24) + 0));
            uint8_t t26 = (uint8_t)((t25 == ((uint8_t)2ULL)));
            if (!t26) {
                goto gm_lb2;
            }
            gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_scp1b2sk2nlmr));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(7));
            gm_t9qkh0rsooc8d t29;
            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)2ULL));
            uint8_t t30 = gm_f_contains_gkki4kq(t27, t28);
            if (!t30) {
                goto gm_lb2;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_tl874t2atnlh3 t31 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 24));
    gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t33 = (!gm_eqff85ac10o3(((uint8_t *)&t31), ((uint8_t *)&t32)));
    if (t33) {
        void * t34 = gm_l0;
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)t34));
        gm_l2 = t35;
        gm_l3 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t36 = gm_l3;
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t38 = (t36 < t37);
                if (!t38) {
                    goto gm_lb3;
                }
                {
                    void * t39 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t41 = gm_l3;
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t39) + (uintptr_t)t41 * 184), 184);
                            {
                                {
                                    gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 24));
                                    gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 24));
                                    uint8_t t44 = (gm_eqff85ac10o3(((uint8_t *)&t42), ((uint8_t *)&t43)));
                                    if (!t44) {
                                        goto gm_lb9;
                                    }
                                    gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
                                    gm_t9qkh0rsooc8d t46 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
                                    uint8_t t47 = (gm_eqo886974tou(((uint8_t *)&t45), ((uint8_t *)&t46)));
                                    if (!t47) {
                                        goto gm_lb9;
                                    }
                                    gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 8));
                                    gm_b16_8 t49 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
                                    uint8_t t50 = (gm_eq0iqiubfm7e(((uint8_t *)&t48), ((uint8_t *)&t49)));
                                    if (!t50) {
                                        goto gm_lb9;
                                    }
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
gm_lb9:;
                            }
gm_lb8:;
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 126, 9);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t51 = gm_l3;
                uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
                gm_l3 = t52;
            }
        }
gm_lb3:;
    }
    gm_t9qkh0rsooc8d t53 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&t53) + 0));
    uint8_t t55 = (uint8_t)((t54 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t56;
    GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)2ULL));
    if (t55) {
        void * t57 = gm_l0;
        void * t58 = gm_l0;
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t58) + 40));
        uint64_t r60; bool o61 = __builtin_add_overflow(t59, ((uint64_t)1ULL), &r60);
        if (o61) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 130, 31);
        uint64_t t62 = r60;
        GM_ST(uint64_t, (((uint8_t *)t57) + 40), t62);
    }
    void * t63 = gm_l0;
    void * t64 = (void *)((uint8_t *)t63);
    gm_b0_1 t65 = gm_f_push_l0rgbjf_sso7d0d((void *)NULL, cx, NULL, t64, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_untabbed_n2b9umq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_untabbed_n2b9umq F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* text */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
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
                        uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t11) + (uintptr_t)t13 * 1));
                        gm_l4 = t14;
                        void * t15 = gm_l0;
                        uint8_t t16 = gm_l4;
                        uint8_t t17 = ((t16 == ((uint8_t)9ULL)));
                        if (t17) {
                            gm_l5 = ((uint8_t)32ULL);
                        } else {
                            uint8_t t18 = gm_l4;
                            gm_l5 = t18;
                        }
                        uint8_t t19 = gm_l5;
                        gm_b0_1 t20 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t15, t19);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 285, 5);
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
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_untabbed_n2b9umq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_untabbed_n2b9umq F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* text */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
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
                        uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t11) + (uintptr_t)t13 * 1));
                        gm_l4 = t14;
                        void * t15 = gm_l0;
                        uint8_t t16 = gm_l4;
                        uint8_t t17 = ((t16 == ((uint8_t)9ULL)));
                        if (t17) {
                            gm_l5 = ((uint8_t)32ULL);
                        } else {
                            uint8_t t18 = gm_l4;
                            gm_l5 = t18;
                        }
                        uint8_t t19 = gm_l5;
                        gm_b0_1 t20 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t15, t19);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 285, 5);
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
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_untabbed_n2b9umq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_untabbed_n2b9umq F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* text */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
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
                        uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t11) + (uintptr_t)t13 * 1));
                        gm_l4 = t14;
                        void * t15 = gm_l0;
                        uint8_t t16 = gm_l4;
                        uint8_t t17 = ((t16 == ((uint8_t)9ULL)));
                        if (t17) {
                            gm_l5 = ((uint8_t)32ULL);
                        } else {
                            uint8_t t18 = gm_l4;
                            gm_l5 = t18;
                        }
                        uint8_t t19 = gm_l5;
                        gm_b0_1 t20 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t15, t19);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 285, 5);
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
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_render_all_pnh0ufh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_render_all_pnh0ufh F;
    void * gm_l0; /* sm */
    void * gm_l1; /* diags */
    gm_t9qkh0rsooc8d gm_l2; /* format */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 243u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_trqfvmjtt4sij t7;
    gm_f_list_uvfu1k1((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t7;
    void * t8 = gm_l1;
    gm_f_sort_s8jqb1h(t8);
    void * t9 = gm_l1;
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)t9));
    gm_l4 = t10;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l5;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t16 = gm_l5;
                {
                    {
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t14) + (uintptr_t)t16 * 184), 184);
                        void * t17 = gm_l0;
                        void * t18 = (void *)((uint8_t *)&F.l6);
                        gm_t9qkh0rsooc8d t19 = gm_l2;
                        void * t20 = (void *)((uint8_t *)&F.l3);
                        gm_b0_1 t21 = gm_f_render_pi7hvmf((void *)NULL, cx, NULL, t17, t18, t19, t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 211, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t22 = gm_l5;
            uint64_t t23 = (uint64_t)((uint64_t)t22 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t23;
        }
    }
gm_lb1:;
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
    gm_pf0nmuupvugn(cx, t25, gm_srcgfglnv8p059r, 212, 5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t26 = gm_l1;
    void * t27 = (void *)((uint8_t *)t26);
    gm_f_clear_ogqmkj3(t27);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_render_all_pnh0ufh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_render_all_pnh0ufh F;
    void * gm_l0; /* sm */
    void * gm_l1; /* diags */
    gm_t9qkh0rsooc8d gm_l2; /* format */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 243u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_trqfvmjtt4sij t7;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t7;
    void * t8 = gm_l1;
    gm_f_sort_s8jqb1h(t8);
    void * t9 = gm_l1;
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)t9));
    gm_l4 = t10;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l5;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t16 = gm_l5;
                {
                    {
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t14) + (uintptr_t)t16 * 184), 184);
                        void * t17 = gm_l0;
                        void * t18 = (void *)((uint8_t *)&F.l6);
                        gm_t9qkh0rsooc8d t19 = gm_l2;
                        void * t20 = (void *)((uint8_t *)&F.l3);
                        gm_b0_1 t21 = gm_f_render_pi7hvmf_sso7d0d((void *)NULL, cx, NULL, t17, t18, t19, t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 211, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t22 = gm_l5;
            uint64_t t23 = (uint64_t)((uint64_t)t22 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t23;
        }
    }
gm_lb1:;
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
    gm_pf0nmuupvugn(cx, t25, gm_srcgfglnv8p059r, 212, 5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t26 = gm_l1;
    void * t27 = (void *)((uint8_t *)t26);
    gm_f_clear_ogqmkj3(t27);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_render_human_fmipkqr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_render_human_fmipkqr F;
    void * gm_l0; /* sm */
    void * gm_l1; /* d */
    void * gm_l2; /* out */
    void * gm_l3; /* f */
    gm_tcc1rq4n1avb2 gm_l4; /* lc */
    uint32_t gm_l5; /* line */
    uint32_t gm_l6; /* col */
    gm_b16_8 gm_l7; /* number */
    uint64_t gm_l8; /* gutter */
    gm_b16_8 gm_l9; /* pad */
    gm_b16_8 gm_l10; /* text */
    uint32_t gm_l11; /* len */
    gm_tcc1rq4n1avb2 gm_l12; /* end */
    uint32_t gm_l13; /* width */
    uint32_t gm_l15; /* caret */
    uint32_t gm_l16; /* start */
    uint32_t gm_l17; /* stop */
    gm_b16_8 gm_l18; /* body */
    uint32_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* <tmp> */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    gm_tbgd14esf0jvi gm_l23; /* l */
    void * gm_l24; /* f */
    gm_tcc1rq4n1avb2 gm_l25; /* lc */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_b16_8 gm_l28; /* n */
    GM_STACK_CHECK(&F, 1904u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l29;
    {
        void * t17 = gm_l2;
        void * t18 = gm_l1;
        gm_b16_8 t19 = gm_f_heading_jklompb((void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t20 = gm_l1;
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t20) + 8));
        gm_t6j6smj7qoctu t22;
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t19);
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
        gm_b0_1 t23 = gm_f_write_oouhb7d((void *)NULL, cx, NULL, t17, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t24 = gm_l1;
        gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t24) + 24));
        gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
        uint8_t t27 = (!gm_eqff85ac10o3(((uint8_t *)&t25), ((uint8_t *)&t26)));
        if (t27) {
            void * t28 = gm_l0;
            void * t29 = gm_l1;
            uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)t29) + 24));
            void * t31 = gm_f_file_o15fqku(t28, t30);
            gm_l3 = t31;
            void * t32 = gm_l3;
            void * t33 = gm_l1;
            uint32_t t34 = GM_LD(uint32_t, ((((uint8_t *)t33) + 24) + 4));
            gm_tcc1rq4n1avb2 t35 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t32, t34));
            gm_l4 = t35;
            uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
            gm_l5 = t36;
            uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
            gm_l6 = t37;
            uint32_t t38 = gm_l5;
            gm_t88rcucg1b7uk t39;
            GM_ST(uint32_t, ((uint8_t *)&t39 + 0), t38);
            gm_b16_8 t40 = gm_f_format_32n178h((void *)NULL, cx, NULL, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t40;
            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint64_t t42 = (t41 > ((uint64_t)2ULL) ? t41 : ((uint64_t)2ULL));
            gm_l8 = t42;
            uint64_t t43 = gm_l8;
            gm_b16_8 t44 = gm_f_spaces_d2e4env((void *)NULL, cx, NULL, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t44;
            {
                void * t45 = gm_l2;
                gm_b16_8 t46 = gm_l9;
                void * t47 = gm_l3;
                gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)t47));
                uint32_t t49 = gm_l5;
                uint32_t t50 = gm_l6;
                gm_thrm96fhhdpt5 t51;
                GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t46);
                GM_ST(gm_b16_8, ((uint8_t *)&t51 + 16), t48);
                GM_ST(uint32_t, ((uint8_t *)&t51 + 32), t49);
                GM_ST(uint32_t, ((uint8_t *)&t51 + 36), t50);
                gm_b0_1 t52 = gm_f_write_oig1hhm((void *)NULL, cx, NULL, t45, &t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t53 = gm_l3;
            uint32_t t54 = gm_l5;
            gm_b16_8 t55 = gm_f_line_text_lc2jnq4(t53, t54);
            gm_l10 = t55;
            void * t56 = gm_l3;
            uint8_t t57 = gm_f_is_ascii_t9jud42(t56);
            if (t57) {
                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                if (!((uint64_t)(t58) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgfglnv8p059r, 242, 35);
                uint32_t t59 = (uint32_t)t58;
                gm_l11 = t59;
            } else {
                gm_b16_8 t60 = gm_l10;
                uint64_t t61 = gm_f_char_count_76unqru(t60);
                if (!((uint64_t)(t61) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgfglnv8p059r, 242, 57);
                uint32_t t62 = (uint32_t)t61;
                gm_l11 = t62;
            }
            void * t63 = gm_l3;
            void * t64 = gm_l1;
            uint32_t t65 = GM_LD(uint32_t, ((((uint8_t *)t64) + 24) + 8));
            gm_tcc1rq4n1avb2 t66 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t63, t65));
            gm_l12 = t66;
            uint32_t t67 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
            uint32_t t68 = gm_l5;
            uint8_t t69 = ((t67 == t68));
            if (t69) {
                uint32_t t70 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
                uint32_t t71 = gm_l6;
                uint32_t x74 = t70;
                uint32_t r72 = (uint32_t)(x74 - t71); bool o73 = r72 > x74;
                if (o73) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 244, 42);
                uint32_t t75 = r72;
                uint32_t t76 = (t75 > ((uint32_t)1ULL) ? t75 : ((uint32_t)1ULL));
                gm_l13 = t76;
            } else {
                uint32_t t77 = gm_l11;
                uint32_t r78; bool o79 = __builtin_add_overflow(t77, ((uint32_t)1ULL), &r78);
                if (o79) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 244, 70);
                uint32_t t80 = r78;
                uint32_t t81 = gm_l6;
                uint32_t x84 = t80;
                uint32_t r82 = (uint32_t)(x84 - t81); bool o83 = r82 > x84;
                if (o83) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 244, 70);
                uint32_t t85 = r82;
                uint32_t t86 = (t85 > ((uint32_t)1ULL) ? t85 : ((uint32_t)1ULL));
                gm_l13 = t86;
            }
            {
                gm_trqfvmjtt4sij t87;
                gm_f_list_uvfu1k1((void *)&t87, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l14 = t87;
            }
            uint32_t t88 = gm_l6;
            uint32_t x91 = t88;
            uint32_t r89 = (uint32_t)(x91 - ((uint32_t)1ULL)); bool o90 = r89 > x91;
            if (o90) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 246, 18);
            uint32_t t92 = r89;
            gm_l15 = t92;
            uint32_t t93 = gm_l11;
            uint8_t t94 = (t93 > ((uint32_t)200ULL));
            if (t94) {
                uint32_t t95 = gm_l6;
                uint32_t x98 = t95;
                uint32_t r96 = (uint32_t)(x98 - ((uint32_t)1ULL)); bool o97 = r96 > x98;
                if (o97) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 250, 23);
                uint32_t t99 = r96;
                if (((uint32_t)3ULL) == 0) gm_trap("division by zero", gm_srcgfglnv8p059r, 250, 35);
                uint32_t t100 = (uint32_t)(((uint32_t)120ULL) / ((uint32_t)3ULL));
                uint32_t x103 = t99;
                uint32_t r101 = (uint32_t)(x103 - t100); bool o102 = r101 > x103;
                uint32_t t104 = o102 ? (0 ? ((uint32_t)4294967295ULL) : ((uint32_t)0ULL)) : r101;
                gm_l16 = t104;
                uint32_t t105 = gm_l16;
                uint32_t r106; bool o107 = __builtin_add_overflow(t105, ((uint32_t)120ULL), &r106);
                if (o107) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 251, 22);
                uint32_t t108 = r106;
                uint32_t t109 = gm_l11;
                uint32_t t110 = (t108 < t109 ? t108 : t109);
                gm_l17 = t110;
                uint32_t t111 = gm_l16;
                uint8_t t112 = (t111 > ((uint32_t)0ULL));
                if (t112) {
                    void * t113 = (void *)((uint8_t *)&F.l14);
                    gm_b16_8 t114;
                    GM_ST(void *, (uint8_t *)&t114, (void *)(gm_skg16mqffvnq6));
                    GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(3));
                    gm_b0_1 t115 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t113, t114);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t116 = gm_l3;
                uint8_t t117 = gm_f_is_ascii_t9jud42(t116);
                if (t117) {
                    void * t118 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint32_t t120 = gm_l16;
                    uint32_t t121 = gm_l17;
                    uint64_t t122 = (uintptr_t)t120;
                    uint64_t t123 = (uintptr_t)t121;
                    if (t122 > t123 || t123 > (uintptr_t)t119) gm_trap_slice(t122, t123, t119, gm_srcgfglnv8p059r, 253, 40);
                    uint64_t t124 = ((uintptr_t)t121) - (uintptr_t)t120;
                    gm_b16_8 t125;
                    GM_ST(void *, (uint8_t *)&t125, (void *)(((uint8_t *)t118 + (uintptr_t)t120 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t125 + 8, (uintptr_t)(t124));
                    gm_l18 = t125;
                } else {
                    void * t126 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    gm_b16_8 t128 = gm_l10;
                    uint32_t t129 = gm_l16;
                    uint64_t t130 = (uint64_t)t129;
                    uint64_t t131 = gm_f_char_offset_kr8000h(t128, t130);
                    gm_b16_8 t132 = gm_l10;
                    uint32_t t133 = gm_l17;
                    uint64_t t134 = (uint64_t)t133;
                    uint64_t t135 = gm_f_char_offset_kr8000h(t132, t134);
                    uint64_t t136 = (uintptr_t)t131;
                    uint64_t t137 = (uintptr_t)t135;
                    if (t136 > t137 || t137 > (uintptr_t)t127) gm_trap_slice(t136, t137, t127, gm_srcgfglnv8p059r, 253, 63);
                    uint64_t t138 = ((uintptr_t)t135) - (uintptr_t)t131;
                    gm_b16_8 t139;
                    GM_ST(void *, (uint8_t *)&t139, (void *)(((uint8_t *)t126 + (uintptr_t)t131 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t139 + 8, (uintptr_t)(t138));
                    gm_l18 = t139;
                }
                void * t140 = (void *)((uint8_t *)&F.l14);
                gm_b16_8 t141 = gm_l18;
                gm_b0_1 t142 = gm_f_push_untabbed_n2b9umq((void *)NULL, cx, NULL, t140, t141);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t143 = gm_l17;
                uint32_t t144 = gm_l11;
                uint8_t t145 = (t143 < t144);
                if (t145) {
                    void * t146 = (void *)((uint8_t *)&F.l14);
                    gm_b16_8 t147;
                    GM_ST(void *, (uint8_t *)&t147, (void *)(gm_skg16mqffvnq6));
                    GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(3));
                    gm_b0_1 t148 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t146, t147);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint32_t t149 = gm_l13;
                uint32_t t150 = gm_l17;
                uint32_t r151; bool o152 = __builtin_add_overflow(t150, ((uint32_t)1ULL), &r151);
                if (o152) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 256, 31);
                uint32_t t153 = r151;
                uint32_t t154 = gm_l6;
                uint32_t x157 = t153;
                uint32_t r155 = (uint32_t)(x157 - t154); bool o156 = r155 > x157;
                if (o156) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 256, 31);
                uint32_t t158 = r155;
                uint32_t t159 = (t149 < t158 ? t149 : t158);
                gm_l13 = t159;
                uint32_t t160 = gm_l6;
                uint32_t x163 = t160;
                uint32_t r161 = (uint32_t)(x163 - ((uint32_t)1ULL)); bool o162 = r161 > x163;
                if (o162) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 257, 21);
                uint32_t t164 = r161;
                uint32_t t165 = gm_l16;
                uint32_t x168 = t164;
                uint32_t r166 = (uint32_t)(x168 - t165); bool o167 = r166 > x168;
                if (o167) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 257, 21);
                uint32_t t169 = r166;
                uint32_t t170 = gm_l16;
                uint8_t t171 = (t170 > ((uint32_t)0ULL));
                if (t171) {
                    gm_l29 = ((uint32_t)1ULL);
                } else {
                    gm_l29 = ((uint32_t)0ULL);
                }
                uint32_t t172 = gm_l29;
                uint32_t r173; bool o174 = __builtin_add_overflow(t169, t172, &r173);
                if (o174) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 257, 21);
                uint32_t t175 = r173;
                gm_l15 = t175;
            } else {
                void * t176 = (void *)((uint8_t *)&F.l14);
                gm_b16_8 t177 = gm_l10;
                gm_b0_1 t178 = gm_f_push_untabbed_n2b9umq((void *)NULL, cx, NULL, t176, t177);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t179 = gm_l2;
            gm_b16_8 t180 = gm_l9;
            gm_tnpifv20irnph t181;
            GM_ST(gm_b16_8, ((uint8_t *)&t181 + 0), t180);
            gm_b0_1 t182 = gm_f_write_ef6g7s0((void *)NULL, cx, NULL, t179, t181);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t183 = gm_l2;
                uint64_t t184 = gm_l8;
                uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t x188 = t184;
                uint64_t r186 = (uint64_t)(x188 - t185); bool o187 = r186 > x188;
                if (o187) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 262, 41);
                uint64_t t189 = r186;
                gm_b16_8 t190 = gm_f_spaces_d2e4env((void *)NULL, cx, NULL, t189);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t191 = gm_l7;
                gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                gm_b16_8 t193 = GM_LD(gm_b16_8, ((uint8_t *)&t192));
                gm_tfeab279c16rr t194;
                GM_ST(gm_b16_8, ((uint8_t *)&t194 + 0), t190);
                GM_ST(gm_b16_8, ((uint8_t *)&t194 + 16), t191);
                GM_ST(gm_b16_8, ((uint8_t *)&t194 + 32), t193);
                gm_b0_1 t195 = gm_f_write_gelas9q((void *)NULL, cx, NULL, t183, &t194);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t196 = gm_l2;
                gm_b16_8 t197 = gm_l9;
                uint32_t t198 = gm_l15;
                uint64_t t199 = (uint64_t)t198;
                gm_b16_8 t200 = gm_f_spaces_d2e4env((void *)NULL, cx, NULL, t199);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t201;
                GM_ST(gm_b16_8, ((uint8_t *)&t201 + 0), t197);
                GM_ST(gm_b16_8, ((uint8_t *)&t201 + 16), t200);
                gm_b0_1 t202 = gm_f_write_6qt0u2d((void *)NULL, cx, NULL, t196, &t201);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_l20 = ((uint32_t)0ULL);
            uint32_t t203 = gm_l13;
            uint32_t t204 = (t203 > ((uint32_t)1ULL) ? t203 : ((uint32_t)1ULL));
            gm_l19 = t204;
            {
                for (;;) {
                    uint32_t t205 = gm_l20;
                    uint32_t t206 = gm_l19;
                    uint8_t t207 = (t205 < t206);
                    if (!t207) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                void * t208 = gm_l2;
                                gm_b0_1 t209 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t208, ((uint8_t)94ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 264, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint32_t t210 = gm_l20;
                    uint32_t t211 = (uint32_t)((uint32_t)t210 + (uint32_t)((uint32_t)1ULL));
                    gm_l20 = t211;
                }
            }
gm_lb1:;
            void * t212 = gm_l2;
            gm_b0_1 t213 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t212, ((uint8_t)10ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        void * t214 = gm_l1;
        gm_b16_8 t215 = GM_LD(gm_b16_8, (((uint8_t *)t214) + 40));
        gm_l21 = t215;
        gm_l22 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t216 = gm_l22;
                uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                uint8_t t218 = (t216 < t217);
                if (!t218) {
                    goto gm_lb6;
                }
                {
                    void * t219 = GM_LD(void *, ((uint8_t *)&gm_l21));
                    uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                    uint64_t t221 = gm_l22;
                    {
                        {
                            {
                                memmove(((uint8_t *)&gm_l23), (((uint8_t *)t219) + (uintptr_t)t221 * 32), 32);
                            }
                            gm_tl874t2atnlh3 t222 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l23));
                            gm_tl874t2atnlh3 t223 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            uint8_t t224 = (gm_eqff85ac10o3(((uint8_t *)&t222), ((uint8_t *)&t223)));
                            if (t224) {
                                goto gm_lb8;
                            }
                            void * t225 = gm_l0;
                            uint32_t t226 = GM_LD(uint32_t, ((uint8_t *)&gm_l23));
                            void * t227 = gm_f_file_o15fqku(t225, t226);
                            gm_l24 = t227;
                            void * t228 = gm_l24;
                            uint32_t t229 = GM_LD(uint32_t, (((uint8_t *)&gm_l23) + 4));
                            gm_tcc1rq4n1avb2 t230 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t228, t229));
                            gm_l25 = t230;
                            {
                                void * t231 = gm_l2;
                                gm_b16_8 t232 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l23) + 16));
                                void * t233 = gm_l24;
                                gm_b16_8 t234 = GM_LD(gm_b16_8, ((uint8_t *)t233));
                                uint32_t t235 = GM_LD(uint32_t, ((uint8_t *)&gm_l25));
                                uint32_t t236 = GM_LD(uint32_t, (((uint8_t *)&gm_l25) + 4));
                                gm_thrm96fhhdpt5 t237;
                                GM_ST(gm_b16_8, ((uint8_t *)&t237 + 0), t232);
                                GM_ST(gm_b16_8, ((uint8_t *)&t237 + 16), t234);
                                GM_ST(uint32_t, ((uint8_t *)&t237 + 32), t235);
                                GM_ST(uint32_t, ((uint8_t *)&t237 + 36), t236);
                                gm_b0_1 t238 = gm_f_write_capundt((void *)NULL, cx, NULL, t231, &t237);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 267, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t239 = gm_l22;
                uint64_t t240 = (uint64_t)((uint64_t)t239 + (uint64_t)((uint64_t)1ULL));
                gm_l22 = t240;
            }
        }
gm_lb6:;
        void * t241 = gm_l1;
        gm_b16_8 t242 = GM_LD(gm_b16_8, (((uint8_t *)t241) + 80));
        gm_l26 = t242;
        gm_l27 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t243 = gm_l27;
                uint64_t t244 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                uint8_t t245 = (t243 < t244);
                if (!t245) {
                    goto gm_lb11;
                }
                {
                    void * t246 = GM_LD(void *, ((uint8_t *)&gm_l26));
                    uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                    uint64_t t248 = gm_l27;
                    {
                        {
                            gm_b16_8 t249 = GM_LD(gm_b16_8, (((uint8_t *)t246) + (uintptr_t)t248 * 16));
                            gm_l28 = t249;
                            void * t250 = gm_l2;
                            gm_b16_8 t251 = gm_l28;
                            gm_tnpifv20irnph t252;
                            GM_ST(gm_b16_8, ((uint8_t *)&t252 + 0), t251);
                            gm_b0_1 t253 = gm_f_write_bvpfm1k((void *)NULL, cx, NULL, t250, t252);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 273, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t254 = gm_l27;
                uint64_t t255 = (uint64_t)((uint64_t)t254 + (uint64_t)((uint64_t)1ULL));
                gm_l27 = t255;
            }
        }
gm_lb11:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_render_human_fmipkqr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_render_human_fmipkqr F;
    void * gm_l0; /* sm */
    void * gm_l1; /* d */
    void * gm_l2; /* out */
    void * gm_l3; /* f */
    gm_tcc1rq4n1avb2 gm_l4; /* lc */
    uint32_t gm_l5; /* line */
    uint32_t gm_l6; /* col */
    gm_b16_8 gm_l7; /* number */
    uint64_t gm_l8; /* gutter */
    gm_b16_8 gm_l9; /* pad */
    gm_b16_8 gm_l10; /* text */
    uint32_t gm_l11; /* len */
    gm_tcc1rq4n1avb2 gm_l12; /* end */
    uint32_t gm_l13; /* width */
    uint32_t gm_l15; /* caret */
    uint32_t gm_l16; /* start */
    uint32_t gm_l17; /* stop */
    gm_b16_8 gm_l18; /* body */
    uint32_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* <tmp> */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    gm_tbgd14esf0jvi gm_l23; /* l */
    void * gm_l24; /* f */
    gm_tcc1rq4n1avb2 gm_l25; /* lc */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_b16_8 gm_l28; /* n */
    GM_STACK_CHECK(&F, 1904u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l29;
    {
        void * t17 = gm_l2;
        void * t18 = gm_l1;
        gm_b16_8 t19 = gm_f_heading_jklompb_s8bq5vr((void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t20 = gm_l1;
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t20) + 8));
        gm_t6j6smj7qoctu t22;
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t19);
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
        gm_b0_1 t23 = gm_f_write_oouhb7d_s8bq5vr((void *)NULL, cx, NULL, t17, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t24 = gm_l1;
        gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t24) + 24));
        gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
        uint8_t t27 = (!gm_eqff85ac10o3(((uint8_t *)&t25), ((uint8_t *)&t26)));
        if (t27) {
            void * t28 = gm_l0;
            void * t29 = gm_l1;
            uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)t29) + 24));
            void * t31 = gm_f_file_o15fqku(t28, t30);
            gm_l3 = t31;
            void * t32 = gm_l3;
            void * t33 = gm_l1;
            uint32_t t34 = GM_LD(uint32_t, ((((uint8_t *)t33) + 24) + 4));
            gm_tcc1rq4n1avb2 t35 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t32, t34));
            gm_l4 = t35;
            uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
            gm_l5 = t36;
            uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
            gm_l6 = t37;
            uint32_t t38 = gm_l5;
            gm_t88rcucg1b7uk t39;
            GM_ST(uint32_t, ((uint8_t *)&t39 + 0), t38);
            gm_b16_8 t40 = gm_f_format_32n178h_s8bq5vr((void *)NULL, cx, NULL, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t40;
            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint64_t t42 = (t41 > ((uint64_t)2ULL) ? t41 : ((uint64_t)2ULL));
            gm_l8 = t42;
            uint64_t t43 = gm_l8;
            gm_b16_8 t44 = gm_f_spaces_d2e4env_s8bq5vr((void *)NULL, cx, NULL, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t44;
            {
                void * t45 = gm_l2;
                gm_b16_8 t46 = gm_l9;
                void * t47 = gm_l3;
                gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)t47));
                uint32_t t49 = gm_l5;
                uint32_t t50 = gm_l6;
                gm_thrm96fhhdpt5 t51;
                GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t46);
                GM_ST(gm_b16_8, ((uint8_t *)&t51 + 16), t48);
                GM_ST(uint32_t, ((uint8_t *)&t51 + 32), t49);
                GM_ST(uint32_t, ((uint8_t *)&t51 + 36), t50);
                gm_b0_1 t52 = gm_f_write_oig1hhm_s8bq5vr((void *)NULL, cx, NULL, t45, &t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t53 = gm_l3;
            uint32_t t54 = gm_l5;
            gm_b16_8 t55 = gm_f_line_text_lc2jnq4(t53, t54);
            gm_l10 = t55;
            void * t56 = gm_l3;
            uint8_t t57 = gm_f_is_ascii_t9jud42(t56);
            if (t57) {
                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                if (!((uint64_t)(t58) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgfglnv8p059r, 242, 35);
                uint32_t t59 = (uint32_t)t58;
                gm_l11 = t59;
            } else {
                gm_b16_8 t60 = gm_l10;
                uint64_t t61 = gm_f_char_count_76unqru(t60);
                if (!((uint64_t)(t61) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgfglnv8p059r, 242, 57);
                uint32_t t62 = (uint32_t)t61;
                gm_l11 = t62;
            }
            void * t63 = gm_l3;
            void * t64 = gm_l1;
            uint32_t t65 = GM_LD(uint32_t, ((((uint8_t *)t64) + 24) + 8));
            gm_tcc1rq4n1avb2 t66 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t63, t65));
            gm_l12 = t66;
            uint32_t t67 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
            uint32_t t68 = gm_l5;
            uint8_t t69 = ((t67 == t68));
            if (t69) {
                uint32_t t70 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
                uint32_t t71 = gm_l6;
                uint32_t x74 = t70;
                uint32_t r72 = (uint32_t)(x74 - t71); bool o73 = r72 > x74;
                if (o73) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 244, 42);
                uint32_t t75 = r72;
                uint32_t t76 = (t75 > ((uint32_t)1ULL) ? t75 : ((uint32_t)1ULL));
                gm_l13 = t76;
            } else {
                uint32_t t77 = gm_l11;
                uint32_t r78; bool o79 = __builtin_add_overflow(t77, ((uint32_t)1ULL), &r78);
                if (o79) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 244, 70);
                uint32_t t80 = r78;
                uint32_t t81 = gm_l6;
                uint32_t x84 = t80;
                uint32_t r82 = (uint32_t)(x84 - t81); bool o83 = r82 > x84;
                if (o83) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 244, 70);
                uint32_t t85 = r82;
                uint32_t t86 = (t85 > ((uint32_t)1ULL) ? t85 : ((uint32_t)1ULL));
                gm_l13 = t86;
            }
            {
                gm_trqfvmjtt4sij t87;
                gm_f_list_uvfu1k1_s8bq5vr((void *)&t87, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l14 = t87;
            }
            uint32_t t88 = gm_l6;
            uint32_t x91 = t88;
            uint32_t r89 = (uint32_t)(x91 - ((uint32_t)1ULL)); bool o90 = r89 > x91;
            if (o90) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 246, 18);
            uint32_t t92 = r89;
            gm_l15 = t92;
            uint32_t t93 = gm_l11;
            uint8_t t94 = (t93 > ((uint32_t)200ULL));
            if (t94) {
                uint32_t t95 = gm_l6;
                uint32_t x98 = t95;
                uint32_t r96 = (uint32_t)(x98 - ((uint32_t)1ULL)); bool o97 = r96 > x98;
                if (o97) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 250, 23);
                uint32_t t99 = r96;
                if (((uint32_t)3ULL) == 0) gm_trap("division by zero", gm_srcgfglnv8p059r, 250, 35);
                uint32_t t100 = (uint32_t)(((uint32_t)120ULL) / ((uint32_t)3ULL));
                uint32_t x103 = t99;
                uint32_t r101 = (uint32_t)(x103 - t100); bool o102 = r101 > x103;
                uint32_t t104 = o102 ? (0 ? ((uint32_t)4294967295ULL) : ((uint32_t)0ULL)) : r101;
                gm_l16 = t104;
                uint32_t t105 = gm_l16;
                uint32_t r106; bool o107 = __builtin_add_overflow(t105, ((uint32_t)120ULL), &r106);
                if (o107) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 251, 22);
                uint32_t t108 = r106;
                uint32_t t109 = gm_l11;
                uint32_t t110 = (t108 < t109 ? t108 : t109);
                gm_l17 = t110;
                uint32_t t111 = gm_l16;
                uint8_t t112 = (t111 > ((uint32_t)0ULL));
                if (t112) {
                    void * t113 = (void *)((uint8_t *)&F.l14);
                    gm_b16_8 t114;
                    GM_ST(void *, (uint8_t *)&t114, (void *)(gm_skg16mqffvnq6));
                    GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(3));
                    gm_b0_1 t115 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t113, t114);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t116 = gm_l3;
                uint8_t t117 = gm_f_is_ascii_t9jud42(t116);
                if (t117) {
                    void * t118 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint32_t t120 = gm_l16;
                    uint32_t t121 = gm_l17;
                    uint64_t t122 = (uintptr_t)t120;
                    uint64_t t123 = (uintptr_t)t121;
                    if (t122 > t123 || t123 > (uintptr_t)t119) gm_trap_slice(t122, t123, t119, gm_srcgfglnv8p059r, 253, 40);
                    uint64_t t124 = ((uintptr_t)t121) - (uintptr_t)t120;
                    gm_b16_8 t125;
                    GM_ST(void *, (uint8_t *)&t125, (void *)(((uint8_t *)t118 + (uintptr_t)t120 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t125 + 8, (uintptr_t)(t124));
                    gm_l18 = t125;
                } else {
                    void * t126 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    gm_b16_8 t128 = gm_l10;
                    uint32_t t129 = gm_l16;
                    uint64_t t130 = (uint64_t)t129;
                    uint64_t t131 = gm_f_char_offset_kr8000h(t128, t130);
                    gm_b16_8 t132 = gm_l10;
                    uint32_t t133 = gm_l17;
                    uint64_t t134 = (uint64_t)t133;
                    uint64_t t135 = gm_f_char_offset_kr8000h(t132, t134);
                    uint64_t t136 = (uintptr_t)t131;
                    uint64_t t137 = (uintptr_t)t135;
                    if (t136 > t137 || t137 > (uintptr_t)t127) gm_trap_slice(t136, t137, t127, gm_srcgfglnv8p059r, 253, 63);
                    uint64_t t138 = ((uintptr_t)t135) - (uintptr_t)t131;
                    gm_b16_8 t139;
                    GM_ST(void *, (uint8_t *)&t139, (void *)(((uint8_t *)t126 + (uintptr_t)t131 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t139 + 8, (uintptr_t)(t138));
                    gm_l18 = t139;
                }
                void * t140 = (void *)((uint8_t *)&F.l14);
                gm_b16_8 t141 = gm_l18;
                gm_b0_1 t142 = gm_f_push_untabbed_n2b9umq_s8bq5vr((void *)NULL, cx, NULL, t140, t141);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t143 = gm_l17;
                uint32_t t144 = gm_l11;
                uint8_t t145 = (t143 < t144);
                if (t145) {
                    void * t146 = (void *)((uint8_t *)&F.l14);
                    gm_b16_8 t147;
                    GM_ST(void *, (uint8_t *)&t147, (void *)(gm_skg16mqffvnq6));
                    GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(3));
                    gm_b0_1 t148 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t146, t147);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint32_t t149 = gm_l13;
                uint32_t t150 = gm_l17;
                uint32_t r151; bool o152 = __builtin_add_overflow(t150, ((uint32_t)1ULL), &r151);
                if (o152) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 256, 31);
                uint32_t t153 = r151;
                uint32_t t154 = gm_l6;
                uint32_t x157 = t153;
                uint32_t r155 = (uint32_t)(x157 - t154); bool o156 = r155 > x157;
                if (o156) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 256, 31);
                uint32_t t158 = r155;
                uint32_t t159 = (t149 < t158 ? t149 : t158);
                gm_l13 = t159;
                uint32_t t160 = gm_l6;
                uint32_t x163 = t160;
                uint32_t r161 = (uint32_t)(x163 - ((uint32_t)1ULL)); bool o162 = r161 > x163;
                if (o162) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 257, 21);
                uint32_t t164 = r161;
                uint32_t t165 = gm_l16;
                uint32_t x168 = t164;
                uint32_t r166 = (uint32_t)(x168 - t165); bool o167 = r166 > x168;
                if (o167) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 257, 21);
                uint32_t t169 = r166;
                uint32_t t170 = gm_l16;
                uint8_t t171 = (t170 > ((uint32_t)0ULL));
                if (t171) {
                    gm_l29 = ((uint32_t)1ULL);
                } else {
                    gm_l29 = ((uint32_t)0ULL);
                }
                uint32_t t172 = gm_l29;
                uint32_t r173; bool o174 = __builtin_add_overflow(t169, t172, &r173);
                if (o174) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 257, 21);
                uint32_t t175 = r173;
                gm_l15 = t175;
            } else {
                void * t176 = (void *)((uint8_t *)&F.l14);
                gm_b16_8 t177 = gm_l10;
                gm_b0_1 t178 = gm_f_push_untabbed_n2b9umq_s8bq5vr((void *)NULL, cx, NULL, t176, t177);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t179 = gm_l2;
            gm_b16_8 t180 = gm_l9;
            gm_tnpifv20irnph t181;
            GM_ST(gm_b16_8, ((uint8_t *)&t181 + 0), t180);
            gm_b0_1 t182 = gm_f_write_ef6g7s0_s8bq5vr((void *)NULL, cx, NULL, t179, t181);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t183 = gm_l2;
                uint64_t t184 = gm_l8;
                uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t x188 = t184;
                uint64_t r186 = (uint64_t)(x188 - t185); bool o187 = r186 > x188;
                if (o187) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 262, 41);
                uint64_t t189 = r186;
                gm_b16_8 t190 = gm_f_spaces_d2e4env_s8bq5vr((void *)NULL, cx, NULL, t189);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t191 = gm_l7;
                gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                gm_b16_8 t193 = GM_LD(gm_b16_8, ((uint8_t *)&t192));
                gm_tfeab279c16rr t194;
                GM_ST(gm_b16_8, ((uint8_t *)&t194 + 0), t190);
                GM_ST(gm_b16_8, ((uint8_t *)&t194 + 16), t191);
                GM_ST(gm_b16_8, ((uint8_t *)&t194 + 32), t193);
                gm_b0_1 t195 = gm_f_write_gelas9q_s8bq5vr((void *)NULL, cx, NULL, t183, &t194);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t196 = gm_l2;
                gm_b16_8 t197 = gm_l9;
                uint32_t t198 = gm_l15;
                uint64_t t199 = (uint64_t)t198;
                gm_b16_8 t200 = gm_f_spaces_d2e4env_s8bq5vr((void *)NULL, cx, NULL, t199);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t201;
                GM_ST(gm_b16_8, ((uint8_t *)&t201 + 0), t197);
                GM_ST(gm_b16_8, ((uint8_t *)&t201 + 16), t200);
                gm_b0_1 t202 = gm_f_write_6qt0u2d_s8bq5vr((void *)NULL, cx, NULL, t196, &t201);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_l20 = ((uint32_t)0ULL);
            uint32_t t203 = gm_l13;
            uint32_t t204 = (t203 > ((uint32_t)1ULL) ? t203 : ((uint32_t)1ULL));
            gm_l19 = t204;
            {
                for (;;) {
                    uint32_t t205 = gm_l20;
                    uint32_t t206 = gm_l19;
                    uint8_t t207 = (t205 < t206);
                    if (!t207) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                void * t208 = gm_l2;
                                gm_b0_1 t209 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t208, ((uint8_t)94ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 264, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint32_t t210 = gm_l20;
                    uint32_t t211 = (uint32_t)((uint32_t)t210 + (uint32_t)((uint32_t)1ULL));
                    gm_l20 = t211;
                }
            }
gm_lb1:;
            void * t212 = gm_l2;
            gm_b0_1 t213 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t212, ((uint8_t)10ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        void * t214 = gm_l1;
        gm_b16_8 t215 = GM_LD(gm_b16_8, (((uint8_t *)t214) + 40));
        gm_l21 = t215;
        gm_l22 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t216 = gm_l22;
                uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                uint8_t t218 = (t216 < t217);
                if (!t218) {
                    goto gm_lb6;
                }
                {
                    void * t219 = GM_LD(void *, ((uint8_t *)&gm_l21));
                    uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                    uint64_t t221 = gm_l22;
                    {
                        {
                            {
                                memmove(((uint8_t *)&gm_l23), (((uint8_t *)t219) + (uintptr_t)t221 * 32), 32);
                            }
                            gm_tl874t2atnlh3 t222 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l23));
                            gm_tl874t2atnlh3 t223 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            uint8_t t224 = (gm_eqff85ac10o3(((uint8_t *)&t222), ((uint8_t *)&t223)));
                            if (t224) {
                                goto gm_lb8;
                            }
                            void * t225 = gm_l0;
                            uint32_t t226 = GM_LD(uint32_t, ((uint8_t *)&gm_l23));
                            void * t227 = gm_f_file_o15fqku(t225, t226);
                            gm_l24 = t227;
                            void * t228 = gm_l24;
                            uint32_t t229 = GM_LD(uint32_t, (((uint8_t *)&gm_l23) + 4));
                            gm_tcc1rq4n1avb2 t230 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t228, t229));
                            gm_l25 = t230;
                            {
                                void * t231 = gm_l2;
                                gm_b16_8 t232 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l23) + 16));
                                void * t233 = gm_l24;
                                gm_b16_8 t234 = GM_LD(gm_b16_8, ((uint8_t *)t233));
                                uint32_t t235 = GM_LD(uint32_t, ((uint8_t *)&gm_l25));
                                uint32_t t236 = GM_LD(uint32_t, (((uint8_t *)&gm_l25) + 4));
                                gm_thrm96fhhdpt5 t237;
                                GM_ST(gm_b16_8, ((uint8_t *)&t237 + 0), t232);
                                GM_ST(gm_b16_8, ((uint8_t *)&t237 + 16), t234);
                                GM_ST(uint32_t, ((uint8_t *)&t237 + 32), t235);
                                GM_ST(uint32_t, ((uint8_t *)&t237 + 36), t236);
                                gm_b0_1 t238 = gm_f_write_capundt_s8bq5vr((void *)NULL, cx, NULL, t231, &t237);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 267, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t239 = gm_l22;
                uint64_t t240 = (uint64_t)((uint64_t)t239 + (uint64_t)((uint64_t)1ULL));
                gm_l22 = t240;
            }
        }
gm_lb6:;
        void * t241 = gm_l1;
        gm_b16_8 t242 = GM_LD(gm_b16_8, (((uint8_t *)t241) + 80));
        gm_l26 = t242;
        gm_l27 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t243 = gm_l27;
                uint64_t t244 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                uint8_t t245 = (t243 < t244);
                if (!t245) {
                    goto gm_lb11;
                }
                {
                    void * t246 = GM_LD(void *, ((uint8_t *)&gm_l26));
                    uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                    uint64_t t248 = gm_l27;
                    {
                        {
                            gm_b16_8 t249 = GM_LD(gm_b16_8, (((uint8_t *)t246) + (uintptr_t)t248 * 16));
                            gm_l28 = t249;
                            void * t250 = gm_l2;
                            gm_b16_8 t251 = gm_l28;
                            gm_tnpifv20irnph t252;
                            GM_ST(gm_b16_8, ((uint8_t *)&t252 + 0), t251);
                            gm_b0_1 t253 = gm_f_write_bvpfm1k_s8bq5vr((void *)NULL, cx, NULL, t250, t252);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 273, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t254 = gm_l27;
                uint64_t t255 = (uint64_t)((uint64_t)t254 + (uint64_t)((uint64_t)1ULL));
                gm_l27 = t255;
            }
        }
gm_lb11:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_render_human_fmipkqr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_render_human_fmipkqr F;
    void * gm_l0; /* sm */
    void * gm_l1; /* d */
    void * gm_l2; /* out */
    void * gm_l3; /* f */
    gm_tcc1rq4n1avb2 gm_l4; /* lc */
    uint32_t gm_l5; /* line */
    uint32_t gm_l6; /* col */
    gm_b16_8 gm_l7; /* number */
    uint64_t gm_l8; /* gutter */
    gm_b16_8 gm_l9; /* pad */
    gm_b16_8 gm_l10; /* text */
    uint32_t gm_l11; /* len */
    gm_tcc1rq4n1avb2 gm_l12; /* end */
    uint32_t gm_l13; /* width */
    uint32_t gm_l15; /* caret */
    uint32_t gm_l16; /* start */
    uint32_t gm_l17; /* stop */
    gm_b16_8 gm_l18; /* body */
    uint32_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* <tmp> */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    gm_tbgd14esf0jvi gm_l23; /* l */
    void * gm_l24; /* f */
    gm_tcc1rq4n1avb2 gm_l25; /* lc */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_b16_8 gm_l28; /* n */
    GM_STACK_CHECK(&F, 1904u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l29;
    {
        void * t17 = gm_l2;
        void * t18 = gm_l1;
        gm_b16_8 t19 = gm_f_heading_jklompb_sso7d0d((void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t20 = gm_l1;
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t20) + 8));
        gm_t6j6smj7qoctu t22;
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t19);
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
        gm_b0_1 t23 = gm_f_write_oouhb7d_sso7d0d((void *)NULL, cx, NULL, t17, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t24 = gm_l1;
        gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t24) + 24));
        gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
        uint8_t t27 = (!gm_eqff85ac10o3(((uint8_t *)&t25), ((uint8_t *)&t26)));
        if (t27) {
            void * t28 = gm_l0;
            void * t29 = gm_l1;
            uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)t29) + 24));
            void * t31 = gm_f_file_o15fqku(t28, t30);
            gm_l3 = t31;
            void * t32 = gm_l3;
            void * t33 = gm_l1;
            uint32_t t34 = GM_LD(uint32_t, ((((uint8_t *)t33) + 24) + 4));
            gm_tcc1rq4n1avb2 t35 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t32, t34));
            gm_l4 = t35;
            uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
            gm_l5 = t36;
            uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
            gm_l6 = t37;
            uint32_t t38 = gm_l5;
            gm_t88rcucg1b7uk t39;
            GM_ST(uint32_t, ((uint8_t *)&t39 + 0), t38);
            gm_b16_8 t40 = gm_f_format_32n178h_sso7d0d((void *)NULL, cx, NULL, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t40;
            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint64_t t42 = (t41 > ((uint64_t)2ULL) ? t41 : ((uint64_t)2ULL));
            gm_l8 = t42;
            uint64_t t43 = gm_l8;
            gm_b16_8 t44 = gm_f_spaces_d2e4env_sso7d0d((void *)NULL, cx, NULL, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t44;
            {
                void * t45 = gm_l2;
                gm_b16_8 t46 = gm_l9;
                void * t47 = gm_l3;
                gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)t47));
                uint32_t t49 = gm_l5;
                uint32_t t50 = gm_l6;
                gm_thrm96fhhdpt5 t51;
                GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t46);
                GM_ST(gm_b16_8, ((uint8_t *)&t51 + 16), t48);
                GM_ST(uint32_t, ((uint8_t *)&t51 + 32), t49);
                GM_ST(uint32_t, ((uint8_t *)&t51 + 36), t50);
                gm_b0_1 t52 = gm_f_write_oig1hhm_sso7d0d((void *)NULL, cx, NULL, t45, &t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t53 = gm_l3;
            uint32_t t54 = gm_l5;
            gm_b16_8 t55 = gm_f_line_text_lc2jnq4(t53, t54);
            gm_l10 = t55;
            void * t56 = gm_l3;
            uint8_t t57 = gm_f_is_ascii_t9jud42(t56);
            if (t57) {
                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                if (!((uint64_t)(t58) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgfglnv8p059r, 242, 35);
                uint32_t t59 = (uint32_t)t58;
                gm_l11 = t59;
            } else {
                gm_b16_8 t60 = gm_l10;
                uint64_t t61 = gm_f_char_count_76unqru(t60);
                if (!((uint64_t)(t61) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgfglnv8p059r, 242, 57);
                uint32_t t62 = (uint32_t)t61;
                gm_l11 = t62;
            }
            void * t63 = gm_l3;
            void * t64 = gm_l1;
            uint32_t t65 = GM_LD(uint32_t, ((((uint8_t *)t64) + 24) + 8));
            gm_tcc1rq4n1avb2 t66 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t63, t65));
            gm_l12 = t66;
            uint32_t t67 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
            uint32_t t68 = gm_l5;
            uint8_t t69 = ((t67 == t68));
            if (t69) {
                uint32_t t70 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
                uint32_t t71 = gm_l6;
                uint32_t x74 = t70;
                uint32_t r72 = (uint32_t)(x74 - t71); bool o73 = r72 > x74;
                if (o73) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 244, 42);
                uint32_t t75 = r72;
                uint32_t t76 = (t75 > ((uint32_t)1ULL) ? t75 : ((uint32_t)1ULL));
                gm_l13 = t76;
            } else {
                uint32_t t77 = gm_l11;
                uint32_t r78; bool o79 = __builtin_add_overflow(t77, ((uint32_t)1ULL), &r78);
                if (o79) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 244, 70);
                uint32_t t80 = r78;
                uint32_t t81 = gm_l6;
                uint32_t x84 = t80;
                uint32_t r82 = (uint32_t)(x84 - t81); bool o83 = r82 > x84;
                if (o83) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 244, 70);
                uint32_t t85 = r82;
                uint32_t t86 = (t85 > ((uint32_t)1ULL) ? t85 : ((uint32_t)1ULL));
                gm_l13 = t86;
            }
            {
                gm_trqfvmjtt4sij t87;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t87, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l14 = t87;
            }
            uint32_t t88 = gm_l6;
            uint32_t x91 = t88;
            uint32_t r89 = (uint32_t)(x91 - ((uint32_t)1ULL)); bool o90 = r89 > x91;
            if (o90) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 246, 18);
            uint32_t t92 = r89;
            gm_l15 = t92;
            uint32_t t93 = gm_l11;
            uint8_t t94 = (t93 > ((uint32_t)200ULL));
            if (t94) {
                uint32_t t95 = gm_l6;
                uint32_t x98 = t95;
                uint32_t r96 = (uint32_t)(x98 - ((uint32_t)1ULL)); bool o97 = r96 > x98;
                if (o97) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 250, 23);
                uint32_t t99 = r96;
                if (((uint32_t)3ULL) == 0) gm_trap("division by zero", gm_srcgfglnv8p059r, 250, 35);
                uint32_t t100 = (uint32_t)(((uint32_t)120ULL) / ((uint32_t)3ULL));
                uint32_t x103 = t99;
                uint32_t r101 = (uint32_t)(x103 - t100); bool o102 = r101 > x103;
                uint32_t t104 = o102 ? (0 ? ((uint32_t)4294967295ULL) : ((uint32_t)0ULL)) : r101;
                gm_l16 = t104;
                uint32_t t105 = gm_l16;
                uint32_t r106; bool o107 = __builtin_add_overflow(t105, ((uint32_t)120ULL), &r106);
                if (o107) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 251, 22);
                uint32_t t108 = r106;
                uint32_t t109 = gm_l11;
                uint32_t t110 = (t108 < t109 ? t108 : t109);
                gm_l17 = t110;
                uint32_t t111 = gm_l16;
                uint8_t t112 = (t111 > ((uint32_t)0ULL));
                if (t112) {
                    void * t113 = (void *)((uint8_t *)&F.l14);
                    gm_b16_8 t114;
                    GM_ST(void *, (uint8_t *)&t114, (void *)(gm_skg16mqffvnq6));
                    GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(3));
                    gm_b0_1 t115 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t113, t114);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t116 = gm_l3;
                uint8_t t117 = gm_f_is_ascii_t9jud42(t116);
                if (t117) {
                    void * t118 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint32_t t120 = gm_l16;
                    uint32_t t121 = gm_l17;
                    uint64_t t122 = (uintptr_t)t120;
                    uint64_t t123 = (uintptr_t)t121;
                    if (t122 > t123 || t123 > (uintptr_t)t119) gm_trap_slice(t122, t123, t119, gm_srcgfglnv8p059r, 253, 40);
                    uint64_t t124 = ((uintptr_t)t121) - (uintptr_t)t120;
                    gm_b16_8 t125;
                    GM_ST(void *, (uint8_t *)&t125, (void *)(((uint8_t *)t118 + (uintptr_t)t120 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t125 + 8, (uintptr_t)(t124));
                    gm_l18 = t125;
                } else {
                    void * t126 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    gm_b16_8 t128 = gm_l10;
                    uint32_t t129 = gm_l16;
                    uint64_t t130 = (uint64_t)t129;
                    uint64_t t131 = gm_f_char_offset_kr8000h(t128, t130);
                    gm_b16_8 t132 = gm_l10;
                    uint32_t t133 = gm_l17;
                    uint64_t t134 = (uint64_t)t133;
                    uint64_t t135 = gm_f_char_offset_kr8000h(t132, t134);
                    uint64_t t136 = (uintptr_t)t131;
                    uint64_t t137 = (uintptr_t)t135;
                    if (t136 > t137 || t137 > (uintptr_t)t127) gm_trap_slice(t136, t137, t127, gm_srcgfglnv8p059r, 253, 63);
                    uint64_t t138 = ((uintptr_t)t135) - (uintptr_t)t131;
                    gm_b16_8 t139;
                    GM_ST(void *, (uint8_t *)&t139, (void *)(((uint8_t *)t126 + (uintptr_t)t131 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t139 + 8, (uintptr_t)(t138));
                    gm_l18 = t139;
                }
                void * t140 = (void *)((uint8_t *)&F.l14);
                gm_b16_8 t141 = gm_l18;
                gm_b0_1 t142 = gm_f_push_untabbed_n2b9umq_sso7d0d((void *)NULL, cx, NULL, t140, t141);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t143 = gm_l17;
                uint32_t t144 = gm_l11;
                uint8_t t145 = (t143 < t144);
                if (t145) {
                    void * t146 = (void *)((uint8_t *)&F.l14);
                    gm_b16_8 t147;
                    GM_ST(void *, (uint8_t *)&t147, (void *)(gm_skg16mqffvnq6));
                    GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(3));
                    gm_b0_1 t148 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t146, t147);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint32_t t149 = gm_l13;
                uint32_t t150 = gm_l17;
                uint32_t r151; bool o152 = __builtin_add_overflow(t150, ((uint32_t)1ULL), &r151);
                if (o152) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 256, 31);
                uint32_t t153 = r151;
                uint32_t t154 = gm_l6;
                uint32_t x157 = t153;
                uint32_t r155 = (uint32_t)(x157 - t154); bool o156 = r155 > x157;
                if (o156) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 256, 31);
                uint32_t t158 = r155;
                uint32_t t159 = (t149 < t158 ? t149 : t158);
                gm_l13 = t159;
                uint32_t t160 = gm_l6;
                uint32_t x163 = t160;
                uint32_t r161 = (uint32_t)(x163 - ((uint32_t)1ULL)); bool o162 = r161 > x163;
                if (o162) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 257, 21);
                uint32_t t164 = r161;
                uint32_t t165 = gm_l16;
                uint32_t x168 = t164;
                uint32_t r166 = (uint32_t)(x168 - t165); bool o167 = r166 > x168;
                if (o167) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 257, 21);
                uint32_t t169 = r166;
                uint32_t t170 = gm_l16;
                uint8_t t171 = (t170 > ((uint32_t)0ULL));
                if (t171) {
                    gm_l29 = ((uint32_t)1ULL);
                } else {
                    gm_l29 = ((uint32_t)0ULL);
                }
                uint32_t t172 = gm_l29;
                uint32_t r173; bool o174 = __builtin_add_overflow(t169, t172, &r173);
                if (o174) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 257, 21);
                uint32_t t175 = r173;
                gm_l15 = t175;
            } else {
                void * t176 = (void *)((uint8_t *)&F.l14);
                gm_b16_8 t177 = gm_l10;
                gm_b0_1 t178 = gm_f_push_untabbed_n2b9umq_sso7d0d((void *)NULL, cx, NULL, t176, t177);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t179 = gm_l2;
            gm_b16_8 t180 = gm_l9;
            gm_tnpifv20irnph t181;
            GM_ST(gm_b16_8, ((uint8_t *)&t181 + 0), t180);
            gm_b0_1 t182 = gm_f_write_ef6g7s0_sso7d0d((void *)NULL, cx, NULL, t179, t181);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t183 = gm_l2;
                uint64_t t184 = gm_l8;
                uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t x188 = t184;
                uint64_t r186 = (uint64_t)(x188 - t185); bool o187 = r186 > x188;
                if (o187) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 262, 41);
                uint64_t t189 = r186;
                gm_b16_8 t190 = gm_f_spaces_d2e4env_sso7d0d((void *)NULL, cx, NULL, t189);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t191 = gm_l7;
                gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                gm_b16_8 t193 = GM_LD(gm_b16_8, ((uint8_t *)&t192));
                gm_tfeab279c16rr t194;
                GM_ST(gm_b16_8, ((uint8_t *)&t194 + 0), t190);
                GM_ST(gm_b16_8, ((uint8_t *)&t194 + 16), t191);
                GM_ST(gm_b16_8, ((uint8_t *)&t194 + 32), t193);
                gm_b0_1 t195 = gm_f_write_gelas9q_sso7d0d((void *)NULL, cx, NULL, t183, &t194);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t196 = gm_l2;
                gm_b16_8 t197 = gm_l9;
                uint32_t t198 = gm_l15;
                uint64_t t199 = (uint64_t)t198;
                gm_b16_8 t200 = gm_f_spaces_d2e4env_sso7d0d((void *)NULL, cx, NULL, t199);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t201;
                GM_ST(gm_b16_8, ((uint8_t *)&t201 + 0), t197);
                GM_ST(gm_b16_8, ((uint8_t *)&t201 + 16), t200);
                gm_b0_1 t202 = gm_f_write_6qt0u2d_sso7d0d((void *)NULL, cx, NULL, t196, &t201);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_l20 = ((uint32_t)0ULL);
            uint32_t t203 = gm_l13;
            uint32_t t204 = (t203 > ((uint32_t)1ULL) ? t203 : ((uint32_t)1ULL));
            gm_l19 = t204;
            {
                for (;;) {
                    uint32_t t205 = gm_l20;
                    uint32_t t206 = gm_l19;
                    uint8_t t207 = (t205 < t206);
                    if (!t207) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                void * t208 = gm_l2;
                                gm_b0_1 t209 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t208, ((uint8_t)94ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 264, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint32_t t210 = gm_l20;
                    uint32_t t211 = (uint32_t)((uint32_t)t210 + (uint32_t)((uint32_t)1ULL));
                    gm_l20 = t211;
                }
            }
gm_lb1:;
            void * t212 = gm_l2;
            gm_b0_1 t213 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t212, ((uint8_t)10ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        void * t214 = gm_l1;
        gm_b16_8 t215 = GM_LD(gm_b16_8, (((uint8_t *)t214) + 40));
        gm_l21 = t215;
        gm_l22 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t216 = gm_l22;
                uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                uint8_t t218 = (t216 < t217);
                if (!t218) {
                    goto gm_lb6;
                }
                {
                    void * t219 = GM_LD(void *, ((uint8_t *)&gm_l21));
                    uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                    uint64_t t221 = gm_l22;
                    {
                        {
                            {
                                memmove(((uint8_t *)&gm_l23), (((uint8_t *)t219) + (uintptr_t)t221 * 32), 32);
                            }
                            gm_tl874t2atnlh3 t222 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l23));
                            gm_tl874t2atnlh3 t223 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            uint8_t t224 = (gm_eqff85ac10o3(((uint8_t *)&t222), ((uint8_t *)&t223)));
                            if (t224) {
                                goto gm_lb8;
                            }
                            void * t225 = gm_l0;
                            uint32_t t226 = GM_LD(uint32_t, ((uint8_t *)&gm_l23));
                            void * t227 = gm_f_file_o15fqku(t225, t226);
                            gm_l24 = t227;
                            void * t228 = gm_l24;
                            uint32_t t229 = GM_LD(uint32_t, (((uint8_t *)&gm_l23) + 4));
                            gm_tcc1rq4n1avb2 t230 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t228, t229));
                            gm_l25 = t230;
                            {
                                void * t231 = gm_l2;
                                gm_b16_8 t232 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l23) + 16));
                                void * t233 = gm_l24;
                                gm_b16_8 t234 = GM_LD(gm_b16_8, ((uint8_t *)t233));
                                uint32_t t235 = GM_LD(uint32_t, ((uint8_t *)&gm_l25));
                                uint32_t t236 = GM_LD(uint32_t, (((uint8_t *)&gm_l25) + 4));
                                gm_thrm96fhhdpt5 t237;
                                GM_ST(gm_b16_8, ((uint8_t *)&t237 + 0), t232);
                                GM_ST(gm_b16_8, ((uint8_t *)&t237 + 16), t234);
                                GM_ST(uint32_t, ((uint8_t *)&t237 + 32), t235);
                                GM_ST(uint32_t, ((uint8_t *)&t237 + 36), t236);
                                gm_b0_1 t238 = gm_f_write_capundt_sso7d0d((void *)NULL, cx, NULL, t231, &t237);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 267, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t239 = gm_l22;
                uint64_t t240 = (uint64_t)((uint64_t)t239 + (uint64_t)((uint64_t)1ULL));
                gm_l22 = t240;
            }
        }
gm_lb6:;
        void * t241 = gm_l1;
        gm_b16_8 t242 = GM_LD(gm_b16_8, (((uint8_t *)t241) + 80));
        gm_l26 = t242;
        gm_l27 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t243 = gm_l27;
                uint64_t t244 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                uint8_t t245 = (t243 < t244);
                if (!t245) {
                    goto gm_lb11;
                }
                {
                    void * t246 = GM_LD(void *, ((uint8_t *)&gm_l26));
                    uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                    uint64_t t248 = gm_l27;
                    {
                        {
                            gm_b16_8 t249 = GM_LD(gm_b16_8, (((uint8_t *)t246) + (uintptr_t)t248 * 16));
                            gm_l28 = t249;
                            void * t250 = gm_l2;
                            gm_b16_8 t251 = gm_l28;
                            gm_tnpifv20irnph t252;
                            GM_ST(gm_b16_8, ((uint8_t *)&t252 + 0), t251);
                            gm_b0_1 t253 = gm_f_write_bvpfm1k_sso7d0d((void *)NULL, cx, NULL, t250, t252);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 273, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t254 = gm_l27;
                uint64_t t255 = (uint64_t)((uint64_t)t254 + (uint64_t)((uint64_t)1ULL));
                gm_l27 = t255;
            }
        }
gm_lb11:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_render_json_a7n3ru2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_render_json_a7n3ru2 F;
    void * gm_l0; /* sm */
    void * gm_l1; /* d */
    void * gm_l2; /* out */
    uint8_t gm_l3; /* located */
    gm_b16_8 gm_l4; /* c */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* j */
    gm_tbgd14esf0jvi gm_l12; /* e */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* i */
    gm_tbgd14esf0jvi gm_l16; /* l */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* i */
    gm_b16_8 gm_l20; /* n */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* i */
    gm_b16_8 gm_l25; /* id */
    GM_STACK_CHECK(&F, 2185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tm101l8077enc gm_l26;
    gm_tdlq2ugehok8g gm_l27;
    gm_tdlq2ugehok8g gm_l28;
    gm_tf1bjg81u0glv gm_l29;
    gm_tf1bjg81u0glv gm_l30;
    {
        {
            {
                void * t31 = gm_l1;
                gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t31) + 24));
                gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                uint8_t t34 = (!gm_eqff85ac10o3(((uint8_t *)&t32), ((uint8_t *)&t33)));
                gm_l3 = t34;
                void * t35 = gm_l2;
                gm_b0_1 t36 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t35, ((uint8_t)123ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    {
                        void * t37 = gm_l1;
                        uint8_t t38 = (uint8_t)(((((uint8_t *)t37) + 160))[16] != 0);
                        if (!t38) {
                            goto gm_lb3;
                        }
                        gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)t37) + 160));
                        gm_l4 = t39;
                        void * t40 = gm_l2;
                        gm_b16_8 t41;
                        GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sjbb259gf4uuc));
                        GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(7));
                        gm_b0_1 t42 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t40, t41);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t43 = gm_l4;
                        void * t44 = gm_l2;
                        gm_b0_1 t45 = gm_f_json_string_n2ks51u((void *)NULL, cx, NULL, t43, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t46 = gm_l2;
                        gm_b0_1 t47 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t46, ((uint8_t)44ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb2;
                    }
gm_lb3:;
                }
gm_lb2:;
                uint8_t t48 = gm_l3;
                if (t48) {
                    void * t49 = gm_l0;
                    void * t50 = gm_l1;
                    gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t50) + 24));
                    void * t52 = gm_l2;
                    gm_b0_1 t53 = gm_f_json_before_line_2trhgro((void *)NULL, cx, NULL, t49, t51, t52);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t54 = gm_l2;
                    gm_b0_1 t55 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t54, ((uint8_t)44ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t56 = gm_l2;
                gm_b16_8 t57;
                GM_ST(void *, (uint8_t *)&t57, (void *)(gm_su6414ei8c1ir));
                GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(9));
                gm_b0_1 t58 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t56, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t59 = gm_l1;
                gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)t59) + 120));
                gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                gm_l5 = t61;
                gm_l6 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t62 = gm_l6;
                        uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint8_t t64 = (t62 < t63);
                        if (!t64) {
                            goto gm_lb4;
                        }
                        {
                            {
                                uint64_t t65 = gm_l6;
                                void * t66 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint64_t t68 = gm_l6;
                                gm_tl7hpf5nlilqq t69 = GM_LD(gm_tl7hpf5nlilqq, (((uint8_t *)t66) + (uintptr_t)t68 * 56));
                                GM_ST(uint64_t, ((uint8_t *)&gm_l26 + 0), t65);
                                GM_ST(gm_tl7hpf5nlilqq, ((uint8_t *)&gm_l26 + 8), t69);
                            }
                            {
                                {
                                    uint64_t t70 = GM_LD(uint64_t, ((uint8_t *)&gm_l26));
                                    gm_l7 = t70;
                                    memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l26) + 8), 56);
                                    uint64_t t71 = gm_l7;
                                    uint8_t t72 = (t71 > ((uint64_t)0ULL));
                                    if (t72) {
                                        void * t73 = gm_l2;
                                        gm_b0_1 t74 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t73, ((uint8_t)44ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t75 = gm_l2;
                                    gm_b16_8 t76;
                                    GM_ST(void *, (uint8_t *)&t76, (void *)(gm_s5rqsv8c71bds));
                                    GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(10));
                                    gm_b0_1 t77 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t75, t76);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 16));
                                    gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
                                    gm_l9 = t79;
                                    gm_l10 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t80 = gm_l10;
                                            uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                            uint8_t t82 = (t80 < t81);
                                            if (!t82) {
                                                goto gm_lb9;
                                            }
                                            {
                                                {
                                                    uint64_t t83 = gm_l10;
                                                    void * t84 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                                    uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                                    uint64_t t86 = gm_l10;
                                                    gm_tbgd14esf0jvi t87 = GM_LD(gm_tbgd14esf0jvi, (((uint8_t *)t84) + (uintptr_t)t86 * 32));
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l27 + 0), t83);
                                                    GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&gm_l27 + 8), t87);
                                                }
                                                {
                                                    {
                                                        uint64_t t88 = GM_LD(uint64_t, ((uint8_t *)&gm_l27));
                                                        gm_l11 = t88;
                                                        memmove(((uint8_t *)&gm_l12), (((uint8_t *)&gm_l27) + 8), 32);
                                                        uint64_t t89 = gm_l11;
                                                        uint8_t t90 = (t89 > ((uint64_t)0ULL));
                                                        if (t90) {
                                                            void * t91 = gm_l2;
                                                            gm_b0_1 t92 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t91, ((uint8_t)44ULL));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        void * t93 = gm_l2;
                                                        gm_b0_1 t94 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t93, ((uint8_t)123ULL));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        void * t95 = gm_l0;
                                                        gm_tl874t2atnlh3 t96 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l12));
                                                        void * t97 = gm_l2;
                                                        gm_b0_1 t98 = gm_f_json_location_e84g9mr((void *)NULL, cx, NULL, t95, t96, t97);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        void * t99 = gm_l2;
                                                        gm_b16_8 t100;
                                                        GM_ST(void *, (uint8_t *)&t100, (void *)(gm_s9caepulv0516));
                                                        GM_ST(uintptr_t, (uint8_t *)&t100 + 8, (uintptr_t)(8));
                                                        gm_b0_1 t101 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t99, t100);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t102 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 16));
                                                        void * t103 = gm_l2;
                                                        gm_b0_1 t104 = gm_f_json_string_n2ks51u((void *)NULL, cx, NULL, t102, t103);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        void * t105 = gm_l2;
                                                        gm_b0_1 t106 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t105, ((uint8_t)125ULL));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb12;
                                                    }
gm_lb13:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 327, 9);
                                                }
gm_lb12:;
                                            }
gm_lb11:;
                                            uint64_t t107 = gm_l10;
                                            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
                                            gm_l10 = t108;
                                        }
                                    }
gm_lb9:;
                                    void * t109 = gm_l2;
                                    gm_b16_8 t110;
                                    GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sap9oatgj29c2));
                                    GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(12));
                                    gm_b0_1 t111 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t109, t110);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                                    void * t113 = gm_l2;
                                    gm_b0_1 t114 = gm_f_json_string_n2ks51u((void *)NULL, cx, NULL, t112, t113);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t115 = gm_l2;
                                    gm_b0_1 t116 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t115, ((uint8_t)125ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 324, 5);
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint64_t t117 = gm_l6;
                        uint64_t t118 = (uint64_t)((uint64_t)t117 + (uint64_t)((uint64_t)1ULL));
                        gm_l6 = t118;
                    }
                }
gm_lb4:;
            }
            {
                void * t119 = gm_l2;
                gm_b16_8 t120;
                GM_ST(void *, (uint8_t *)&t120, (void *)(gm_s4k2ktjht9l4a));
                GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(12));
                gm_b0_1 t121 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t119, t120);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t122 = gm_l1;
                gm_b16_8 t123 = GM_LD(gm_b16_8, (((uint8_t *)t122) + 40));
                gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
                gm_l13 = t124;
                gm_l14 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t125 = gm_l14;
                        uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                        uint8_t t127 = (t125 < t126);
                        if (!t127) {
                            goto gm_lb14;
                        }
                        {
                            {
                                uint64_t t128 = gm_l14;
                                void * t129 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t131 = gm_l14;
                                gm_tbgd14esf0jvi t132 = GM_LD(gm_tbgd14esf0jvi, (((uint8_t *)t129) + (uintptr_t)t131 * 32));
                                GM_ST(uint64_t, ((uint8_t *)&gm_l28 + 0), t128);
                                GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&gm_l28 + 8), t132);
                            }
                            {
                                {
                                    uint64_t t133 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                                    gm_l15 = t133;
                                    memmove(((uint8_t *)&gm_l16), (((uint8_t *)&gm_l28) + 8), 32);
                                    uint64_t t134 = gm_l15;
                                    uint8_t t135 = (t134 > ((uint64_t)0ULL));
                                    if (t135) {
                                        void * t136 = gm_l2;
                                        gm_b0_1 t137 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t136, ((uint8_t)44ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t138 = gm_l2;
                                    gm_b0_1 t139 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t138, ((uint8_t)123ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t140 = gm_l0;
                                    gm_tl874t2atnlh3 t141 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l16));
                                    void * t142 = gm_l2;
                                    gm_b16_8 t143 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 16));
                                    gm_b0_1 t144 = gm_f_json_location_split_5jggoqp((void *)NULL, cx, NULL, t140, t141, t142, t143);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t145 = gm_l2;
                                    gm_b0_1 t146 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t145, ((uint8_t)125ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb17;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 340, 5);
                            }
gm_lb17:;
                        }
gm_lb16:;
                        uint64_t t147 = gm_l14;
                        uint64_t t148 = (uint64_t)((uint64_t)t147 + (uint64_t)((uint64_t)1ULL));
                        gm_l14 = t148;
                    }
                }
gm_lb14:;
                void * t149 = gm_l2;
                gm_b16_8 t150;
                GM_ST(void *, (uint8_t *)&t150, (void *)(gm_s2053hhvf16fm));
                GM_ST(uintptr_t, (uint8_t *)&t150 + 8, (uintptr_t)(1));
                gm_b0_1 t151 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t149, t150);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t152 = gm_l3;
                if (t152) {
                    void * t153 = gm_l0;
                    void * t154 = gm_l1;
                    gm_tl874t2atnlh3 t155 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t154) + 24));
                    void * t156 = gm_l2;
                    void * t157 = gm_l1;
                    gm_b16_8 t158 = GM_LD(gm_b16_8, (((uint8_t *)t157) + 8));
                    gm_b0_1 t159 = gm_f_json_after_line_c5i6134((void *)NULL, cx, NULL, t153, t155, t156, t158);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    void * t160 = gm_l2;
                    gm_b16_8 t161;
                    GM_ST(void *, (uint8_t *)&t161, (void *)(gm_sh75rh8dk51gf));
                    GM_ST(uintptr_t, (uint8_t *)&t161 + 8, (uintptr_t)(11));
                    gm_b0_1 t162 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t160, t161);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t163 = gm_l1;
                    gm_b16_8 t164 = GM_LD(gm_b16_8, (((uint8_t *)t163) + 8));
                    void * t165 = gm_l2;
                    gm_b0_1 t166 = gm_f_json_string_n2ks51u((void *)NULL, cx, NULL, t164, t165);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            {
                void * t167 = gm_l2;
                gm_b16_8 t168;
                GM_ST(void *, (uint8_t *)&t168, (void *)(gm_sgcj0gjfdljat));
                GM_ST(uintptr_t, (uint8_t *)&t168 + 8, (uintptr_t)(10));
                gm_b0_1 t169 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t167, t168);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t170 = gm_l1;
                gm_b16_8 t171 = GM_LD(gm_b16_8, (((uint8_t *)t170) + 80));
                gm_b16_8 t172 = GM_LD(gm_b16_8, ((uint8_t *)&t171));
                gm_l17 = t172;
                gm_l18 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t173 = gm_l18;
                        uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                        uint8_t t175 = (t173 < t174);
                        if (!t175) {
                            goto gm_lb19;
                        }
                        {
                            uint64_t t176 = gm_l18;
                            void * t177 = GM_LD(void *, ((uint8_t *)&gm_l17));
                            uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint64_t t179 = gm_l18;
                            gm_b16_8 t180 = GM_LD(gm_b16_8, (((uint8_t *)t177) + (uintptr_t)t179 * 16));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l29 + 0), t176);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l29 + 8), t180);
                            {
                                {
                                    uint64_t t181 = GM_LD(uint64_t, ((uint8_t *)&gm_l29));
                                    gm_l19 = t181;
                                    gm_b16_8 t182 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                                    gm_l20 = t182;
                                    uint64_t t183 = gm_l19;
                                    uint8_t t184 = (t183 > ((uint64_t)0ULL));
                                    if (t184) {
                                        void * t185 = gm_l2;
                                        gm_b0_1 t186 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t185, ((uint8_t)44ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    gm_b16_8 t187 = gm_l20;
                                    void * t188 = gm_l2;
                                    gm_b0_1 t189 = gm_f_json_string_n2ks51u((void *)NULL, cx, NULL, t187, t188);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb22;
                                }
gm_lb23:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 354, 5);
                            }
gm_lb22:;
                        }
gm_lb21:;
                        uint64_t t190 = gm_l18;
                        uint64_t t191 = (uint64_t)((uint64_t)t190 + (uint64_t)((uint64_t)1ULL));
                        gm_l18 = t191;
                    }
                }
gm_lb19:;
                void * t192 = gm_l2;
                gm_b16_8 t193;
                GM_ST(void *, (uint8_t *)&t193, (void *)(gm_s2053hhvf16fm));
                GM_ST(uintptr_t, (uint8_t *)&t193 + 8, (uintptr_t)(1));
                gm_b0_1 t194 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t192, t193);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t195 = gm_l3;
                if (t195) {
                    void * t196 = gm_l2;
                    void * t197 = gm_l1;
                    uint32_t t198 = GM_LD(uint32_t, ((((uint8_t *)t197) + 24) + 4));
                    gm_t88rcucg1b7uk t199;
                    GM_ST(uint32_t, ((uint8_t *)&t199 + 0), t198);
                    gm_b0_1 t200 = gm_f_write_5ldgli3((void *)NULL, cx, NULL, t196, t199);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t201 = gm_l2;
                gm_b16_8 t202;
                GM_ST(void *, (uint8_t *)&t202, (void *)(gm_sun80ccb875r1));
                GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(12));
                gm_b0_1 t203 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t201, t202);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t204 = gm_l1;
                gm_t9qkh0rsooc8d t205 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t204));
                gm_b16_8 t206 = gm_f_severity_name_auihisp(t205);
                void * t207 = gm_l2;
                gm_b0_1 t208 = gm_f_json_string_n2ks51u((void *)NULL, cx, NULL, t206, t207);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t209 = gm_l2;
                gm_b16_8 t210;
                GM_ST(void *, (uint8_t *)&t210, (void *)(gm_s30r5bnne7rob));
                GM_ST(uintptr_t, (uint8_t *)&t210 + 8, (uintptr_t)(9));
                gm_b0_1 t211 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t209, t210);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t212 = gm_l1;
                gm_trqfvmjtt4sij t213;
                gm_f_citations_kcbtd5u((void *)&t213, (void *)NULL, cx, NULL, t212);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l21 = t213;
            }
            {
                gm_b16_8 t214 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                gm_b16_8 t215 = GM_LD(gm_b16_8, ((uint8_t *)&t214));
                gm_l22 = t215;
                gm_l23 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t216 = gm_l23;
                        uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                        uint8_t t218 = (t216 < t217);
                        if (!t218) {
                            goto gm_lb24;
                        }
                        {
                            uint64_t t219 = gm_l23;
                            void * t220 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint64_t t222 = gm_l23;
                            gm_b16_8 t223 = GM_LD(gm_b16_8, (((uint8_t *)t220) + (uintptr_t)t222 * 16));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l30 + 0), t219);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l30 + 8), t223);
                            {
                                {
                                    uint64_t t224 = GM_LD(uint64_t, ((uint8_t *)&gm_l30));
                                    gm_l24 = t224;
                                    gm_b16_8 t225 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l30) + 8));
                                    gm_l25 = t225;
                                    uint64_t t226 = gm_l24;
                                    uint8_t t227 = (t226 > ((uint64_t)0ULL));
                                    if (t227) {
                                        void * t228 = gm_l2;
                                        gm_b0_1 t229 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t228, ((uint8_t)44ULL));
                                        if (gm_unw.kind) {
                                            goto gm_ld30_1;
                                        }
                                    }
                                    gm_b16_8 t230 = gm_l25;
                                    void * t231 = gm_l2;
                                    gm_b0_1 t232 = gm_f_json_string_n2ks51u((void *)NULL, cx, NULL, t230, t231);
                                    if (gm_unw.kind) {
                                        goto gm_ld30_1;
                                    }
                                    goto gm_lb27;
                                }
gm_lb28:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 365, 5);
                            }
gm_lb27:;
                        }
gm_lb26:;
                        uint64_t t233 = gm_l23;
                        uint64_t t234 = (uint64_t)((uint64_t)t233 + (uint64_t)((uint64_t)1ULL));
                        gm_l23 = t234;
                    }
                }
gm_lb24:;
                void * t235 = gm_l2;
                gm_b16_8 t236;
                GM_ST(void *, (uint8_t *)&t236, (void *)(gm_stkqor0e327e6));
                GM_ST(uintptr_t, (uint8_t *)&t236 + 8, (uintptr_t)(3));
                gm_b0_1 t237 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t235, t236);
                if (gm_unw.kind) {
                    goto gm_ld30_1;
                }
            }
        }
        {
            void * t239 = (void *)((uint8_t *)&F.l21);
            gm_f_deinit_gvn47sj(t239);
        }
        goto gm_ls240;
gm_ld30_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t242 = (void *)((uint8_t *)&F.l21);
            gm_f_deinit_gvn47sj(t242);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls240:;
gm_lb1:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_render_json_a7n3ru2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_render_json_a7n3ru2 F;
    void * gm_l0; /* sm */
    void * gm_l1; /* d */
    void * gm_l2; /* out */
    uint8_t gm_l3; /* located */
    gm_b16_8 gm_l4; /* c */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* j */
    gm_tbgd14esf0jvi gm_l12; /* e */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* i */
    gm_tbgd14esf0jvi gm_l16; /* l */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* i */
    gm_b16_8 gm_l20; /* n */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* i */
    gm_b16_8 gm_l25; /* id */
    GM_STACK_CHECK(&F, 2185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tm101l8077enc gm_l26;
    gm_tdlq2ugehok8g gm_l27;
    gm_tdlq2ugehok8g gm_l28;
    gm_tf1bjg81u0glv gm_l29;
    gm_tf1bjg81u0glv gm_l30;
    {
        {
            {
                void * t31 = gm_l1;
                gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t31) + 24));
                gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                uint8_t t34 = (!gm_eqff85ac10o3(((uint8_t *)&t32), ((uint8_t *)&t33)));
                gm_l3 = t34;
                void * t35 = gm_l2;
                gm_b0_1 t36 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t35, ((uint8_t)123ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    {
                        void * t37 = gm_l1;
                        uint8_t t38 = (uint8_t)(((((uint8_t *)t37) + 160))[16] != 0);
                        if (!t38) {
                            goto gm_lb3;
                        }
                        gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)t37) + 160));
                        gm_l4 = t39;
                        void * t40 = gm_l2;
                        gm_b16_8 t41;
                        GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sjbb259gf4uuc));
                        GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(7));
                        gm_b0_1 t42 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t40, t41);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t43 = gm_l4;
                        void * t44 = gm_l2;
                        gm_b0_1 t45 = gm_f_json_string_n2ks51u_s8bq5vr((void *)NULL, cx, NULL, t43, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t46 = gm_l2;
                        gm_b0_1 t47 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t46, ((uint8_t)44ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb2;
                    }
gm_lb3:;
                }
gm_lb2:;
                uint8_t t48 = gm_l3;
                if (t48) {
                    void * t49 = gm_l0;
                    void * t50 = gm_l1;
                    gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t50) + 24));
                    void * t52 = gm_l2;
                    gm_b0_1 t53 = gm_f_json_before_line_2trhgro_s8bq5vr((void *)NULL, cx, NULL, t49, t51, t52);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t54 = gm_l2;
                    gm_b0_1 t55 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t54, ((uint8_t)44ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t56 = gm_l2;
                gm_b16_8 t57;
                GM_ST(void *, (uint8_t *)&t57, (void *)(gm_su6414ei8c1ir));
                GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(9));
                gm_b0_1 t58 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t56, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t59 = gm_l1;
                gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)t59) + 120));
                gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                gm_l5 = t61;
                gm_l6 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t62 = gm_l6;
                        uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint8_t t64 = (t62 < t63);
                        if (!t64) {
                            goto gm_lb4;
                        }
                        {
                            {
                                uint64_t t65 = gm_l6;
                                void * t66 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint64_t t68 = gm_l6;
                                gm_tl7hpf5nlilqq t69 = GM_LD(gm_tl7hpf5nlilqq, (((uint8_t *)t66) + (uintptr_t)t68 * 56));
                                GM_ST(uint64_t, ((uint8_t *)&gm_l26 + 0), t65);
                                GM_ST(gm_tl7hpf5nlilqq, ((uint8_t *)&gm_l26 + 8), t69);
                            }
                            {
                                {
                                    uint64_t t70 = GM_LD(uint64_t, ((uint8_t *)&gm_l26));
                                    gm_l7 = t70;
                                    memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l26) + 8), 56);
                                    uint64_t t71 = gm_l7;
                                    uint8_t t72 = (t71 > ((uint64_t)0ULL));
                                    if (t72) {
                                        void * t73 = gm_l2;
                                        gm_b0_1 t74 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t73, ((uint8_t)44ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t75 = gm_l2;
                                    gm_b16_8 t76;
                                    GM_ST(void *, (uint8_t *)&t76, (void *)(gm_s5rqsv8c71bds));
                                    GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(10));
                                    gm_b0_1 t77 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t75, t76);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 16));
                                    gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
                                    gm_l9 = t79;
                                    gm_l10 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t80 = gm_l10;
                                            uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                            uint8_t t82 = (t80 < t81);
                                            if (!t82) {
                                                goto gm_lb9;
                                            }
                                            {
                                                {
                                                    uint64_t t83 = gm_l10;
                                                    void * t84 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                                    uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                                    uint64_t t86 = gm_l10;
                                                    gm_tbgd14esf0jvi t87 = GM_LD(gm_tbgd14esf0jvi, (((uint8_t *)t84) + (uintptr_t)t86 * 32));
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l27 + 0), t83);
                                                    GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&gm_l27 + 8), t87);
                                                }
                                                {
                                                    {
                                                        uint64_t t88 = GM_LD(uint64_t, ((uint8_t *)&gm_l27));
                                                        gm_l11 = t88;
                                                        memmove(((uint8_t *)&gm_l12), (((uint8_t *)&gm_l27) + 8), 32);
                                                        uint64_t t89 = gm_l11;
                                                        uint8_t t90 = (t89 > ((uint64_t)0ULL));
                                                        if (t90) {
                                                            void * t91 = gm_l2;
                                                            gm_b0_1 t92 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t91, ((uint8_t)44ULL));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        void * t93 = gm_l2;
                                                        gm_b0_1 t94 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t93, ((uint8_t)123ULL));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        void * t95 = gm_l0;
                                                        gm_tl874t2atnlh3 t96 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l12));
                                                        void * t97 = gm_l2;
                                                        gm_b0_1 t98 = gm_f_json_location_e84g9mr_s8bq5vr((void *)NULL, cx, NULL, t95, t96, t97);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        void * t99 = gm_l2;
                                                        gm_b16_8 t100;
                                                        GM_ST(void *, (uint8_t *)&t100, (void *)(gm_s9caepulv0516));
                                                        GM_ST(uintptr_t, (uint8_t *)&t100 + 8, (uintptr_t)(8));
                                                        gm_b0_1 t101 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t99, t100);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t102 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 16));
                                                        void * t103 = gm_l2;
                                                        gm_b0_1 t104 = gm_f_json_string_n2ks51u_s8bq5vr((void *)NULL, cx, NULL, t102, t103);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        void * t105 = gm_l2;
                                                        gm_b0_1 t106 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t105, ((uint8_t)125ULL));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb12;
                                                    }
gm_lb13:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 327, 9);
                                                }
gm_lb12:;
                                            }
gm_lb11:;
                                            uint64_t t107 = gm_l10;
                                            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
                                            gm_l10 = t108;
                                        }
                                    }
gm_lb9:;
                                    void * t109 = gm_l2;
                                    gm_b16_8 t110;
                                    GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sap9oatgj29c2));
                                    GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(12));
                                    gm_b0_1 t111 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t109, t110);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                                    void * t113 = gm_l2;
                                    gm_b0_1 t114 = gm_f_json_string_n2ks51u_s8bq5vr((void *)NULL, cx, NULL, t112, t113);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t115 = gm_l2;
                                    gm_b0_1 t116 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t115, ((uint8_t)125ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 324, 5);
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint64_t t117 = gm_l6;
                        uint64_t t118 = (uint64_t)((uint64_t)t117 + (uint64_t)((uint64_t)1ULL));
                        gm_l6 = t118;
                    }
                }
gm_lb4:;
            }
            {
                void * t119 = gm_l2;
                gm_b16_8 t120;
                GM_ST(void *, (uint8_t *)&t120, (void *)(gm_s4k2ktjht9l4a));
                GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(12));
                gm_b0_1 t121 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t119, t120);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t122 = gm_l1;
                gm_b16_8 t123 = GM_LD(gm_b16_8, (((uint8_t *)t122) + 40));
                gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
                gm_l13 = t124;
                gm_l14 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t125 = gm_l14;
                        uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                        uint8_t t127 = (t125 < t126);
                        if (!t127) {
                            goto gm_lb14;
                        }
                        {
                            {
                                uint64_t t128 = gm_l14;
                                void * t129 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t131 = gm_l14;
                                gm_tbgd14esf0jvi t132 = GM_LD(gm_tbgd14esf0jvi, (((uint8_t *)t129) + (uintptr_t)t131 * 32));
                                GM_ST(uint64_t, ((uint8_t *)&gm_l28 + 0), t128);
                                GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&gm_l28 + 8), t132);
                            }
                            {
                                {
                                    uint64_t t133 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                                    gm_l15 = t133;
                                    memmove(((uint8_t *)&gm_l16), (((uint8_t *)&gm_l28) + 8), 32);
                                    uint64_t t134 = gm_l15;
                                    uint8_t t135 = (t134 > ((uint64_t)0ULL));
                                    if (t135) {
                                        void * t136 = gm_l2;
                                        gm_b0_1 t137 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t136, ((uint8_t)44ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t138 = gm_l2;
                                    gm_b0_1 t139 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t138, ((uint8_t)123ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t140 = gm_l0;
                                    gm_tl874t2atnlh3 t141 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l16));
                                    void * t142 = gm_l2;
                                    gm_b16_8 t143 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 16));
                                    gm_b0_1 t144 = gm_f_json_location_split_5jggoqp_s8bq5vr((void *)NULL, cx, NULL, t140, t141, t142, t143);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t145 = gm_l2;
                                    gm_b0_1 t146 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t145, ((uint8_t)125ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb17;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 340, 5);
                            }
gm_lb17:;
                        }
gm_lb16:;
                        uint64_t t147 = gm_l14;
                        uint64_t t148 = (uint64_t)((uint64_t)t147 + (uint64_t)((uint64_t)1ULL));
                        gm_l14 = t148;
                    }
                }
gm_lb14:;
                void * t149 = gm_l2;
                gm_b16_8 t150;
                GM_ST(void *, (uint8_t *)&t150, (void *)(gm_s2053hhvf16fm));
                GM_ST(uintptr_t, (uint8_t *)&t150 + 8, (uintptr_t)(1));
                gm_b0_1 t151 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t149, t150);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t152 = gm_l3;
                if (t152) {
                    void * t153 = gm_l0;
                    void * t154 = gm_l1;
                    gm_tl874t2atnlh3 t155 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t154) + 24));
                    void * t156 = gm_l2;
                    void * t157 = gm_l1;
                    gm_b16_8 t158 = GM_LD(gm_b16_8, (((uint8_t *)t157) + 8));
                    gm_b0_1 t159 = gm_f_json_after_line_c5i6134_s8bq5vr((void *)NULL, cx, NULL, t153, t155, t156, t158);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    void * t160 = gm_l2;
                    gm_b16_8 t161;
                    GM_ST(void *, (uint8_t *)&t161, (void *)(gm_sh75rh8dk51gf));
                    GM_ST(uintptr_t, (uint8_t *)&t161 + 8, (uintptr_t)(11));
                    gm_b0_1 t162 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t160, t161);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t163 = gm_l1;
                    gm_b16_8 t164 = GM_LD(gm_b16_8, (((uint8_t *)t163) + 8));
                    void * t165 = gm_l2;
                    gm_b0_1 t166 = gm_f_json_string_n2ks51u_s8bq5vr((void *)NULL, cx, NULL, t164, t165);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            {
                void * t167 = gm_l2;
                gm_b16_8 t168;
                GM_ST(void *, (uint8_t *)&t168, (void *)(gm_sgcj0gjfdljat));
                GM_ST(uintptr_t, (uint8_t *)&t168 + 8, (uintptr_t)(10));
                gm_b0_1 t169 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t167, t168);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t170 = gm_l1;
                gm_b16_8 t171 = GM_LD(gm_b16_8, (((uint8_t *)t170) + 80));
                gm_b16_8 t172 = GM_LD(gm_b16_8, ((uint8_t *)&t171));
                gm_l17 = t172;
                gm_l18 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t173 = gm_l18;
                        uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                        uint8_t t175 = (t173 < t174);
                        if (!t175) {
                            goto gm_lb19;
                        }
                        {
                            uint64_t t176 = gm_l18;
                            void * t177 = GM_LD(void *, ((uint8_t *)&gm_l17));
                            uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint64_t t179 = gm_l18;
                            gm_b16_8 t180 = GM_LD(gm_b16_8, (((uint8_t *)t177) + (uintptr_t)t179 * 16));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l29 + 0), t176);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l29 + 8), t180);
                            {
                                {
                                    uint64_t t181 = GM_LD(uint64_t, ((uint8_t *)&gm_l29));
                                    gm_l19 = t181;
                                    gm_b16_8 t182 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                                    gm_l20 = t182;
                                    uint64_t t183 = gm_l19;
                                    uint8_t t184 = (t183 > ((uint64_t)0ULL));
                                    if (t184) {
                                        void * t185 = gm_l2;
                                        gm_b0_1 t186 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t185, ((uint8_t)44ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    gm_b16_8 t187 = gm_l20;
                                    void * t188 = gm_l2;
                                    gm_b0_1 t189 = gm_f_json_string_n2ks51u_s8bq5vr((void *)NULL, cx, NULL, t187, t188);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb22;
                                }
gm_lb23:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 354, 5);
                            }
gm_lb22:;
                        }
gm_lb21:;
                        uint64_t t190 = gm_l18;
                        uint64_t t191 = (uint64_t)((uint64_t)t190 + (uint64_t)((uint64_t)1ULL));
                        gm_l18 = t191;
                    }
                }
gm_lb19:;
                void * t192 = gm_l2;
                gm_b16_8 t193;
                GM_ST(void *, (uint8_t *)&t193, (void *)(gm_s2053hhvf16fm));
                GM_ST(uintptr_t, (uint8_t *)&t193 + 8, (uintptr_t)(1));
                gm_b0_1 t194 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t192, t193);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t195 = gm_l3;
                if (t195) {
                    void * t196 = gm_l2;
                    void * t197 = gm_l1;
                    uint32_t t198 = GM_LD(uint32_t, ((((uint8_t *)t197) + 24) + 4));
                    gm_t88rcucg1b7uk t199;
                    GM_ST(uint32_t, ((uint8_t *)&t199 + 0), t198);
                    gm_b0_1 t200 = gm_f_write_5ldgli3_s8bq5vr((void *)NULL, cx, NULL, t196, t199);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t201 = gm_l2;
                gm_b16_8 t202;
                GM_ST(void *, (uint8_t *)&t202, (void *)(gm_sun80ccb875r1));
                GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(12));
                gm_b0_1 t203 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t201, t202);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t204 = gm_l1;
                gm_t9qkh0rsooc8d t205 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t204));
                gm_b16_8 t206 = gm_f_severity_name_auihisp(t205);
                void * t207 = gm_l2;
                gm_b0_1 t208 = gm_f_json_string_n2ks51u_s8bq5vr((void *)NULL, cx, NULL, t206, t207);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t209 = gm_l2;
                gm_b16_8 t210;
                GM_ST(void *, (uint8_t *)&t210, (void *)(gm_s30r5bnne7rob));
                GM_ST(uintptr_t, (uint8_t *)&t210 + 8, (uintptr_t)(9));
                gm_b0_1 t211 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t209, t210);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t212 = gm_l1;
                gm_trqfvmjtt4sij t213;
                gm_f_citations_kcbtd5u_s8bq5vr((void *)&t213, (void *)NULL, cx, NULL, t212);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l21 = t213;
            }
            {
                gm_b16_8 t214 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                gm_b16_8 t215 = GM_LD(gm_b16_8, ((uint8_t *)&t214));
                gm_l22 = t215;
                gm_l23 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t216 = gm_l23;
                        uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                        uint8_t t218 = (t216 < t217);
                        if (!t218) {
                            goto gm_lb24;
                        }
                        {
                            uint64_t t219 = gm_l23;
                            void * t220 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint64_t t222 = gm_l23;
                            gm_b16_8 t223 = GM_LD(gm_b16_8, (((uint8_t *)t220) + (uintptr_t)t222 * 16));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l30 + 0), t219);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l30 + 8), t223);
                            {
                                {
                                    uint64_t t224 = GM_LD(uint64_t, ((uint8_t *)&gm_l30));
                                    gm_l24 = t224;
                                    gm_b16_8 t225 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l30) + 8));
                                    gm_l25 = t225;
                                    uint64_t t226 = gm_l24;
                                    uint8_t t227 = (t226 > ((uint64_t)0ULL));
                                    if (t227) {
                                        void * t228 = gm_l2;
                                        gm_b0_1 t229 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t228, ((uint8_t)44ULL));
                                        if (gm_unw.kind) {
                                            goto gm_ld30_1;
                                        }
                                    }
                                    gm_b16_8 t230 = gm_l25;
                                    void * t231 = gm_l2;
                                    gm_b0_1 t232 = gm_f_json_string_n2ks51u_s8bq5vr((void *)NULL, cx, NULL, t230, t231);
                                    if (gm_unw.kind) {
                                        goto gm_ld30_1;
                                    }
                                    goto gm_lb27;
                                }
gm_lb28:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 365, 5);
                            }
gm_lb27:;
                        }
gm_lb26:;
                        uint64_t t233 = gm_l23;
                        uint64_t t234 = (uint64_t)((uint64_t)t233 + (uint64_t)((uint64_t)1ULL));
                        gm_l23 = t234;
                    }
                }
gm_lb24:;
                void * t235 = gm_l2;
                gm_b16_8 t236;
                GM_ST(void *, (uint8_t *)&t236, (void *)(gm_stkqor0e327e6));
                GM_ST(uintptr_t, (uint8_t *)&t236 + 8, (uintptr_t)(3));
                gm_b0_1 t237 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t235, t236);
                if (gm_unw.kind) {
                    goto gm_ld30_1;
                }
            }
        }
        {
            void * t239 = (void *)((uint8_t *)&F.l21);
            gm_f_deinit_gvn47sj(t239);
        }
        goto gm_ls240;
gm_ld30_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t242 = (void *)((uint8_t *)&F.l21);
            gm_f_deinit_gvn47sj(t242);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls240:;
gm_lb1:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_render_json_a7n3ru2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_render_json_a7n3ru2 F;
    void * gm_l0; /* sm */
    void * gm_l1; /* d */
    void * gm_l2; /* out */
    uint8_t gm_l3; /* located */
    gm_b16_8 gm_l4; /* c */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* j */
    gm_tbgd14esf0jvi gm_l12; /* e */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* i */
    gm_tbgd14esf0jvi gm_l16; /* l */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* i */
    gm_b16_8 gm_l20; /* n */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* i */
    gm_b16_8 gm_l25; /* id */
    GM_STACK_CHECK(&F, 2185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tm101l8077enc gm_l26;
    gm_tdlq2ugehok8g gm_l27;
    gm_tdlq2ugehok8g gm_l28;
    gm_tf1bjg81u0glv gm_l29;
    gm_tf1bjg81u0glv gm_l30;
    {
        {
            {
                void * t31 = gm_l1;
                gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t31) + 24));
                gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                uint8_t t34 = (!gm_eqff85ac10o3(((uint8_t *)&t32), ((uint8_t *)&t33)));
                gm_l3 = t34;
                void * t35 = gm_l2;
                gm_b0_1 t36 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t35, ((uint8_t)123ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    {
                        void * t37 = gm_l1;
                        uint8_t t38 = (uint8_t)(((((uint8_t *)t37) + 160))[16] != 0);
                        if (!t38) {
                            goto gm_lb3;
                        }
                        gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)t37) + 160));
                        gm_l4 = t39;
                        void * t40 = gm_l2;
                        gm_b16_8 t41;
                        GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sjbb259gf4uuc));
                        GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(7));
                        gm_b0_1 t42 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t40, t41);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t43 = gm_l4;
                        void * t44 = gm_l2;
                        gm_b0_1 t45 = gm_f_json_string_n2ks51u_sso7d0d((void *)NULL, cx, NULL, t43, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t46 = gm_l2;
                        gm_b0_1 t47 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t46, ((uint8_t)44ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb2;
                    }
gm_lb3:;
                }
gm_lb2:;
                uint8_t t48 = gm_l3;
                if (t48) {
                    void * t49 = gm_l0;
                    void * t50 = gm_l1;
                    gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t50) + 24));
                    void * t52 = gm_l2;
                    gm_b0_1 t53 = gm_f_json_before_line_2trhgro_sso7d0d((void *)NULL, cx, NULL, t49, t51, t52);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t54 = gm_l2;
                    gm_b0_1 t55 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t54, ((uint8_t)44ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t56 = gm_l2;
                gm_b16_8 t57;
                GM_ST(void *, (uint8_t *)&t57, (void *)(gm_su6414ei8c1ir));
                GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(9));
                gm_b0_1 t58 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t56, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t59 = gm_l1;
                gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)t59) + 120));
                gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                gm_l5 = t61;
                gm_l6 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t62 = gm_l6;
                        uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint8_t t64 = (t62 < t63);
                        if (!t64) {
                            goto gm_lb4;
                        }
                        {
                            {
                                uint64_t t65 = gm_l6;
                                void * t66 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint64_t t68 = gm_l6;
                                gm_tl7hpf5nlilqq t69 = GM_LD(gm_tl7hpf5nlilqq, (((uint8_t *)t66) + (uintptr_t)t68 * 56));
                                GM_ST(uint64_t, ((uint8_t *)&gm_l26 + 0), t65);
                                GM_ST(gm_tl7hpf5nlilqq, ((uint8_t *)&gm_l26 + 8), t69);
                            }
                            {
                                {
                                    uint64_t t70 = GM_LD(uint64_t, ((uint8_t *)&gm_l26));
                                    gm_l7 = t70;
                                    memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l26) + 8), 56);
                                    uint64_t t71 = gm_l7;
                                    uint8_t t72 = (t71 > ((uint64_t)0ULL));
                                    if (t72) {
                                        void * t73 = gm_l2;
                                        gm_b0_1 t74 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t73, ((uint8_t)44ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t75 = gm_l2;
                                    gm_b16_8 t76;
                                    GM_ST(void *, (uint8_t *)&t76, (void *)(gm_s5rqsv8c71bds));
                                    GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(10));
                                    gm_b0_1 t77 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t75, t76);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 16));
                                    gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
                                    gm_l9 = t79;
                                    gm_l10 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t80 = gm_l10;
                                            uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                            uint8_t t82 = (t80 < t81);
                                            if (!t82) {
                                                goto gm_lb9;
                                            }
                                            {
                                                {
                                                    uint64_t t83 = gm_l10;
                                                    void * t84 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                                    uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                                    uint64_t t86 = gm_l10;
                                                    gm_tbgd14esf0jvi t87 = GM_LD(gm_tbgd14esf0jvi, (((uint8_t *)t84) + (uintptr_t)t86 * 32));
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l27 + 0), t83);
                                                    GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&gm_l27 + 8), t87);
                                                }
                                                {
                                                    {
                                                        uint64_t t88 = GM_LD(uint64_t, ((uint8_t *)&gm_l27));
                                                        gm_l11 = t88;
                                                        memmove(((uint8_t *)&gm_l12), (((uint8_t *)&gm_l27) + 8), 32);
                                                        uint64_t t89 = gm_l11;
                                                        uint8_t t90 = (t89 > ((uint64_t)0ULL));
                                                        if (t90) {
                                                            void * t91 = gm_l2;
                                                            gm_b0_1 t92 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t91, ((uint8_t)44ULL));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        void * t93 = gm_l2;
                                                        gm_b0_1 t94 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t93, ((uint8_t)123ULL));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        void * t95 = gm_l0;
                                                        gm_tl874t2atnlh3 t96 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l12));
                                                        void * t97 = gm_l2;
                                                        gm_b0_1 t98 = gm_f_json_location_e84g9mr_sso7d0d((void *)NULL, cx, NULL, t95, t96, t97);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        void * t99 = gm_l2;
                                                        gm_b16_8 t100;
                                                        GM_ST(void *, (uint8_t *)&t100, (void *)(gm_s9caepulv0516));
                                                        GM_ST(uintptr_t, (uint8_t *)&t100 + 8, (uintptr_t)(8));
                                                        gm_b0_1 t101 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t99, t100);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t102 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 16));
                                                        void * t103 = gm_l2;
                                                        gm_b0_1 t104 = gm_f_json_string_n2ks51u_sso7d0d((void *)NULL, cx, NULL, t102, t103);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        void * t105 = gm_l2;
                                                        gm_b0_1 t106 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t105, ((uint8_t)125ULL));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb12;
                                                    }
gm_lb13:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 327, 9);
                                                }
gm_lb12:;
                                            }
gm_lb11:;
                                            uint64_t t107 = gm_l10;
                                            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
                                            gm_l10 = t108;
                                        }
                                    }
gm_lb9:;
                                    void * t109 = gm_l2;
                                    gm_b16_8 t110;
                                    GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sap9oatgj29c2));
                                    GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(12));
                                    gm_b0_1 t111 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t109, t110);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                                    void * t113 = gm_l2;
                                    gm_b0_1 t114 = gm_f_json_string_n2ks51u_sso7d0d((void *)NULL, cx, NULL, t112, t113);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t115 = gm_l2;
                                    gm_b0_1 t116 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t115, ((uint8_t)125ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 324, 5);
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint64_t t117 = gm_l6;
                        uint64_t t118 = (uint64_t)((uint64_t)t117 + (uint64_t)((uint64_t)1ULL));
                        gm_l6 = t118;
                    }
                }
gm_lb4:;
            }
            {
                void * t119 = gm_l2;
                gm_b16_8 t120;
                GM_ST(void *, (uint8_t *)&t120, (void *)(gm_s4k2ktjht9l4a));
                GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(12));
                gm_b0_1 t121 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t119, t120);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t122 = gm_l1;
                gm_b16_8 t123 = GM_LD(gm_b16_8, (((uint8_t *)t122) + 40));
                gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
                gm_l13 = t124;
                gm_l14 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t125 = gm_l14;
                        uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                        uint8_t t127 = (t125 < t126);
                        if (!t127) {
                            goto gm_lb14;
                        }
                        {
                            {
                                uint64_t t128 = gm_l14;
                                void * t129 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t131 = gm_l14;
                                gm_tbgd14esf0jvi t132 = GM_LD(gm_tbgd14esf0jvi, (((uint8_t *)t129) + (uintptr_t)t131 * 32));
                                GM_ST(uint64_t, ((uint8_t *)&gm_l28 + 0), t128);
                                GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&gm_l28 + 8), t132);
                            }
                            {
                                {
                                    uint64_t t133 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                                    gm_l15 = t133;
                                    memmove(((uint8_t *)&gm_l16), (((uint8_t *)&gm_l28) + 8), 32);
                                    uint64_t t134 = gm_l15;
                                    uint8_t t135 = (t134 > ((uint64_t)0ULL));
                                    if (t135) {
                                        void * t136 = gm_l2;
                                        gm_b0_1 t137 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t136, ((uint8_t)44ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t138 = gm_l2;
                                    gm_b0_1 t139 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t138, ((uint8_t)123ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t140 = gm_l0;
                                    gm_tl874t2atnlh3 t141 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l16));
                                    void * t142 = gm_l2;
                                    gm_b16_8 t143 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 16));
                                    gm_b0_1 t144 = gm_f_json_location_split_5jggoqp_sso7d0d((void *)NULL, cx, NULL, t140, t141, t142, t143);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t145 = gm_l2;
                                    gm_b0_1 t146 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t145, ((uint8_t)125ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb17;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 340, 5);
                            }
gm_lb17:;
                        }
gm_lb16:;
                        uint64_t t147 = gm_l14;
                        uint64_t t148 = (uint64_t)((uint64_t)t147 + (uint64_t)((uint64_t)1ULL));
                        gm_l14 = t148;
                    }
                }
gm_lb14:;
                void * t149 = gm_l2;
                gm_b16_8 t150;
                GM_ST(void *, (uint8_t *)&t150, (void *)(gm_s2053hhvf16fm));
                GM_ST(uintptr_t, (uint8_t *)&t150 + 8, (uintptr_t)(1));
                gm_b0_1 t151 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t149, t150);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t152 = gm_l3;
                if (t152) {
                    void * t153 = gm_l0;
                    void * t154 = gm_l1;
                    gm_tl874t2atnlh3 t155 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t154) + 24));
                    void * t156 = gm_l2;
                    void * t157 = gm_l1;
                    gm_b16_8 t158 = GM_LD(gm_b16_8, (((uint8_t *)t157) + 8));
                    gm_b0_1 t159 = gm_f_json_after_line_c5i6134_sso7d0d((void *)NULL, cx, NULL, t153, t155, t156, t158);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    void * t160 = gm_l2;
                    gm_b16_8 t161;
                    GM_ST(void *, (uint8_t *)&t161, (void *)(gm_sh75rh8dk51gf));
                    GM_ST(uintptr_t, (uint8_t *)&t161 + 8, (uintptr_t)(11));
                    gm_b0_1 t162 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t160, t161);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t163 = gm_l1;
                    gm_b16_8 t164 = GM_LD(gm_b16_8, (((uint8_t *)t163) + 8));
                    void * t165 = gm_l2;
                    gm_b0_1 t166 = gm_f_json_string_n2ks51u_sso7d0d((void *)NULL, cx, NULL, t164, t165);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            {
                void * t167 = gm_l2;
                gm_b16_8 t168;
                GM_ST(void *, (uint8_t *)&t168, (void *)(gm_sgcj0gjfdljat));
                GM_ST(uintptr_t, (uint8_t *)&t168 + 8, (uintptr_t)(10));
                gm_b0_1 t169 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t167, t168);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t170 = gm_l1;
                gm_b16_8 t171 = GM_LD(gm_b16_8, (((uint8_t *)t170) + 80));
                gm_b16_8 t172 = GM_LD(gm_b16_8, ((uint8_t *)&t171));
                gm_l17 = t172;
                gm_l18 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t173 = gm_l18;
                        uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                        uint8_t t175 = (t173 < t174);
                        if (!t175) {
                            goto gm_lb19;
                        }
                        {
                            uint64_t t176 = gm_l18;
                            void * t177 = GM_LD(void *, ((uint8_t *)&gm_l17));
                            uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint64_t t179 = gm_l18;
                            gm_b16_8 t180 = GM_LD(gm_b16_8, (((uint8_t *)t177) + (uintptr_t)t179 * 16));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l29 + 0), t176);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l29 + 8), t180);
                            {
                                {
                                    uint64_t t181 = GM_LD(uint64_t, ((uint8_t *)&gm_l29));
                                    gm_l19 = t181;
                                    gm_b16_8 t182 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                                    gm_l20 = t182;
                                    uint64_t t183 = gm_l19;
                                    uint8_t t184 = (t183 > ((uint64_t)0ULL));
                                    if (t184) {
                                        void * t185 = gm_l2;
                                        gm_b0_1 t186 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t185, ((uint8_t)44ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    gm_b16_8 t187 = gm_l20;
                                    void * t188 = gm_l2;
                                    gm_b0_1 t189 = gm_f_json_string_n2ks51u_sso7d0d((void *)NULL, cx, NULL, t187, t188);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb22;
                                }
gm_lb23:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 354, 5);
                            }
gm_lb22:;
                        }
gm_lb21:;
                        uint64_t t190 = gm_l18;
                        uint64_t t191 = (uint64_t)((uint64_t)t190 + (uint64_t)((uint64_t)1ULL));
                        gm_l18 = t191;
                    }
                }
gm_lb19:;
                void * t192 = gm_l2;
                gm_b16_8 t193;
                GM_ST(void *, (uint8_t *)&t193, (void *)(gm_s2053hhvf16fm));
                GM_ST(uintptr_t, (uint8_t *)&t193 + 8, (uintptr_t)(1));
                gm_b0_1 t194 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t192, t193);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t195 = gm_l3;
                if (t195) {
                    void * t196 = gm_l2;
                    void * t197 = gm_l1;
                    uint32_t t198 = GM_LD(uint32_t, ((((uint8_t *)t197) + 24) + 4));
                    gm_t88rcucg1b7uk t199;
                    GM_ST(uint32_t, ((uint8_t *)&t199 + 0), t198);
                    gm_b0_1 t200 = gm_f_write_5ldgli3_sso7d0d((void *)NULL, cx, NULL, t196, t199);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t201 = gm_l2;
                gm_b16_8 t202;
                GM_ST(void *, (uint8_t *)&t202, (void *)(gm_sun80ccb875r1));
                GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(12));
                gm_b0_1 t203 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t201, t202);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t204 = gm_l1;
                gm_t9qkh0rsooc8d t205 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t204));
                gm_b16_8 t206 = gm_f_severity_name_auihisp(t205);
                void * t207 = gm_l2;
                gm_b0_1 t208 = gm_f_json_string_n2ks51u_sso7d0d((void *)NULL, cx, NULL, t206, t207);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t209 = gm_l2;
                gm_b16_8 t210;
                GM_ST(void *, (uint8_t *)&t210, (void *)(gm_s30r5bnne7rob));
                GM_ST(uintptr_t, (uint8_t *)&t210 + 8, (uintptr_t)(9));
                gm_b0_1 t211 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t209, t210);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t212 = gm_l1;
                gm_trqfvmjtt4sij t213;
                gm_f_citations_kcbtd5u_sso7d0d((void *)&t213, (void *)NULL, cx, NULL, t212);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l21 = t213;
            }
            {
                gm_b16_8 t214 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                gm_b16_8 t215 = GM_LD(gm_b16_8, ((uint8_t *)&t214));
                gm_l22 = t215;
                gm_l23 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t216 = gm_l23;
                        uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                        uint8_t t218 = (t216 < t217);
                        if (!t218) {
                            goto gm_lb24;
                        }
                        {
                            uint64_t t219 = gm_l23;
                            void * t220 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint64_t t222 = gm_l23;
                            gm_b16_8 t223 = GM_LD(gm_b16_8, (((uint8_t *)t220) + (uintptr_t)t222 * 16));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l30 + 0), t219);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l30 + 8), t223);
                            {
                                {
                                    uint64_t t224 = GM_LD(uint64_t, ((uint8_t *)&gm_l30));
                                    gm_l24 = t224;
                                    gm_b16_8 t225 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l30) + 8));
                                    gm_l25 = t225;
                                    uint64_t t226 = gm_l24;
                                    uint8_t t227 = (t226 > ((uint64_t)0ULL));
                                    if (t227) {
                                        void * t228 = gm_l2;
                                        gm_b0_1 t229 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t228, ((uint8_t)44ULL));
                                        if (gm_unw.kind) {
                                            goto gm_ld30_1;
                                        }
                                    }
                                    gm_b16_8 t230 = gm_l25;
                                    void * t231 = gm_l2;
                                    gm_b0_1 t232 = gm_f_json_string_n2ks51u_sso7d0d((void *)NULL, cx, NULL, t230, t231);
                                    if (gm_unw.kind) {
                                        goto gm_ld30_1;
                                    }
                                    goto gm_lb27;
                                }
gm_lb28:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 365, 5);
                            }
gm_lb27:;
                        }
gm_lb26:;
                        uint64_t t233 = gm_l23;
                        uint64_t t234 = (uint64_t)((uint64_t)t233 + (uint64_t)((uint64_t)1ULL));
                        gm_l23 = t234;
                    }
                }
gm_lb24:;
                void * t235 = gm_l2;
                gm_b16_8 t236;
                GM_ST(void *, (uint8_t *)&t236, (void *)(gm_stkqor0e327e6));
                GM_ST(uintptr_t, (uint8_t *)&t236 + 8, (uintptr_t)(3));
                gm_b0_1 t237 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t235, t236);
                if (gm_unw.kind) {
                    goto gm_ld30_1;
                }
            }
        }
        {
            void * t239 = (void *)((uint8_t *)&F.l21);
            gm_f_deinit_gvn47sj(t239);
        }
        goto gm_ls240;
gm_ld30_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t242 = (void *)((uint8_t *)&F.l21);
            gm_f_deinit_gvn47sj(t242);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls240:;
gm_lb1:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_render_pi7hvmf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, void * a3) {
    struct gm_fr_render_pi7hvmf F;
    void * gm_l0; /* sm */
    void * gm_l1; /* d */
    gm_t9qkh0rsooc8d gm_l2; /* format */
    void * gm_l3; /* out */
    GM_STACK_CHECK(&F, 103u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = gm_l0;
            void * t9 = gm_l1;
            void * t10 = gm_l3;
            gm_b0_1 t11 = gm_f_render_human_fmipkqr((void *)NULL, cx, NULL, t8, t9, t10);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)1ULL));
            if (!t13) {
                goto gm_lb3;
            }
            void * t14 = gm_l0;
            void * t15 = gm_l1;
            void * t16 = gm_l3;
            gm_b0_1 t17 = gm_f_render_short_oijr4gl((void *)NULL, cx, NULL, t14, t15, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)2ULL));
            if (!t19) {
                goto gm_lb4;
            }
            void * t20 = gm_l0;
            void * t21 = gm_l1;
            void * t22 = gm_l3;
            gm_b0_1 t23 = gm_f_render_json_a7n3ru2((void *)NULL, cx, NULL, t20, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 218, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_render_pi7hvmf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, void * a3) {
    struct gm_fr_render_pi7hvmf F;
    void * gm_l0; /* sm */
    void * gm_l1; /* d */
    gm_t9qkh0rsooc8d gm_l2; /* format */
    void * gm_l3; /* out */
    GM_STACK_CHECK(&F, 103u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = gm_l0;
            void * t9 = gm_l1;
            void * t10 = gm_l3;
            gm_b0_1 t11 = gm_f_render_human_fmipkqr_s8bq5vr((void *)NULL, cx, NULL, t8, t9, t10);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)1ULL));
            if (!t13) {
                goto gm_lb3;
            }
            void * t14 = gm_l0;
            void * t15 = gm_l1;
            void * t16 = gm_l3;
            gm_b0_1 t17 = gm_f_render_short_oijr4gl_s8bq5vr((void *)NULL, cx, NULL, t14, t15, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)2ULL));
            if (!t19) {
                goto gm_lb4;
            }
            void * t20 = gm_l0;
            void * t21 = gm_l1;
            void * t22 = gm_l3;
            gm_b0_1 t23 = gm_f_render_json_a7n3ru2_s8bq5vr((void *)NULL, cx, NULL, t20, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 218, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_render_pi7hvmf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, void * a3) {
    struct gm_fr_render_pi7hvmf F;
    void * gm_l0; /* sm */
    void * gm_l1; /* d */
    gm_t9qkh0rsooc8d gm_l2; /* format */
    void * gm_l3; /* out */
    GM_STACK_CHECK(&F, 103u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = gm_l0;
            void * t9 = gm_l1;
            void * t10 = gm_l3;
            gm_b0_1 t11 = gm_f_render_human_fmipkqr_sso7d0d((void *)NULL, cx, NULL, t8, t9, t10);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)1ULL));
            if (!t13) {
                goto gm_lb3;
            }
            void * t14 = gm_l0;
            void * t15 = gm_l1;
            void * t16 = gm_l3;
            gm_b0_1 t17 = gm_f_render_short_oijr4gl_sso7d0d((void *)NULL, cx, NULL, t14, t15, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)2ULL));
            if (!t19) {
                goto gm_lb4;
            }
            void * t20 = gm_l0;
            void * t21 = gm_l1;
            void * t22 = gm_l3;
            gm_b0_1 t23 = gm_f_render_json_a7n3ru2_sso7d0d((void *)NULL, cx, NULL, t20, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 218, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_render_short_oijr4gl(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_render_short_oijr4gl F;
    void * gm_l0; /* sm */
    void * gm_l1; /* d */
    void * gm_l2; /* out */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_tbgd14esf0jvi gm_l5; /* l */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l8; /* n */
    GM_STACK_CHECK(&F, 591u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t12 = gm_l0;
    void * t13 = gm_l1;
    gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t13) + 24));
    void * t15 = gm_l2;
    gm_b0_1 t16 = gm_f_location_3clcfto((void *)NULL, cx, NULL, t12, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t17 = gm_l2;
    void * t18 = gm_l1;
    gm_b16_8 t19 = gm_f_heading_jklompb((void *)NULL, cx, NULL, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t20 = gm_l1;
    gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t20) + 8));
    gm_t6j6smj7qoctu t22;
    GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t19);
    GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
    gm_b0_1 t23 = gm_f_write_oouhb7d((void *)NULL, cx, NULL, t17, &t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t24 = gm_l1;
    gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t24) + 40));
    gm_l3 = t25;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t26 = gm_l4;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t31 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t29) + (uintptr_t)t31 * 32), 32);
                        gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l5));
                        gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        uint8_t t34 = (gm_eqff85ac10o3(((uint8_t *)&t32), ((uint8_t *)&t33)));
                        if (t34) {
                            goto gm_lb3;
                        }
                        void * t35 = gm_l0;
                        gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l5));
                        void * t37 = gm_l2;
                        gm_b0_1 t38 = gm_f_location_3clcfto((void *)NULL, cx, NULL, t35, t36, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t39 = gm_l2;
                        gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 16));
                        gm_tnpifv20irnph t41;
                        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t40);
                        gm_b0_1 t42 = gm_f_write_35ac6au((void *)NULL, cx, NULL, t39, t41);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 291, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t43 = gm_l4;
            uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t44;
        }
    }
gm_lb1:;
    void * t45 = gm_l1;
    gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)t45) + 80));
    gm_l6 = t46;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t47 = gm_l7;
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb6;
            }
            {
                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t52 = gm_l7;
                {
                    {
                        gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)t50) + (uintptr_t)t52 * 16));
                        gm_l8 = t53;
                        void * t54 = gm_l0;
                        void * t55 = gm_l1;
                        gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 24));
                        void * t57 = gm_l2;
                        gm_b0_1 t58 = gm_f_location_3clcfto((void *)NULL, cx, NULL, t54, t56, t57);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t59 = gm_l2;
                        gm_b16_8 t60 = gm_l8;
                        gm_tnpifv20irnph t61;
                        GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t60);
                        gm_b0_1 t62 = gm_f_write_35ac6au((void *)NULL, cx, NULL, t59, t61);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 296, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t63 = gm_l7;
            uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t64;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_render_short_oijr4gl_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_render_short_oijr4gl F;
    void * gm_l0; /* sm */
    void * gm_l1; /* d */
    void * gm_l2; /* out */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_tbgd14esf0jvi gm_l5; /* l */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l8; /* n */
    GM_STACK_CHECK(&F, 591u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t12 = gm_l0;
    void * t13 = gm_l1;
    gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t13) + 24));
    void * t15 = gm_l2;
    gm_b0_1 t16 = gm_f_location_3clcfto_s8bq5vr((void *)NULL, cx, NULL, t12, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t17 = gm_l2;
    void * t18 = gm_l1;
    gm_b16_8 t19 = gm_f_heading_jklompb_s8bq5vr((void *)NULL, cx, NULL, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t20 = gm_l1;
    gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t20) + 8));
    gm_t6j6smj7qoctu t22;
    GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t19);
    GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
    gm_b0_1 t23 = gm_f_write_oouhb7d_s8bq5vr((void *)NULL, cx, NULL, t17, &t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t24 = gm_l1;
    gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t24) + 40));
    gm_l3 = t25;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t26 = gm_l4;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t31 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t29) + (uintptr_t)t31 * 32), 32);
                        gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l5));
                        gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        uint8_t t34 = (gm_eqff85ac10o3(((uint8_t *)&t32), ((uint8_t *)&t33)));
                        if (t34) {
                            goto gm_lb3;
                        }
                        void * t35 = gm_l0;
                        gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l5));
                        void * t37 = gm_l2;
                        gm_b0_1 t38 = gm_f_location_3clcfto_s8bq5vr((void *)NULL, cx, NULL, t35, t36, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t39 = gm_l2;
                        gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 16));
                        gm_tnpifv20irnph t41;
                        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t40);
                        gm_b0_1 t42 = gm_f_write_35ac6au_s8bq5vr((void *)NULL, cx, NULL, t39, t41);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 291, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t43 = gm_l4;
            uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t44;
        }
    }
gm_lb1:;
    void * t45 = gm_l1;
    gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)t45) + 80));
    gm_l6 = t46;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t47 = gm_l7;
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb6;
            }
            {
                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t52 = gm_l7;
                {
                    {
                        gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)t50) + (uintptr_t)t52 * 16));
                        gm_l8 = t53;
                        void * t54 = gm_l0;
                        void * t55 = gm_l1;
                        gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 24));
                        void * t57 = gm_l2;
                        gm_b0_1 t58 = gm_f_location_3clcfto_s8bq5vr((void *)NULL, cx, NULL, t54, t56, t57);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t59 = gm_l2;
                        gm_b16_8 t60 = gm_l8;
                        gm_tnpifv20irnph t61;
                        GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t60);
                        gm_b0_1 t62 = gm_f_write_35ac6au_s8bq5vr((void *)NULL, cx, NULL, t59, t61);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 296, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t63 = gm_l7;
            uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t64;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_render_short_oijr4gl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_render_short_oijr4gl F;
    void * gm_l0; /* sm */
    void * gm_l1; /* d */
    void * gm_l2; /* out */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_tbgd14esf0jvi gm_l5; /* l */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l8; /* n */
    GM_STACK_CHECK(&F, 591u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t12 = gm_l0;
    void * t13 = gm_l1;
    gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t13) + 24));
    void * t15 = gm_l2;
    gm_b0_1 t16 = gm_f_location_3clcfto_sso7d0d((void *)NULL, cx, NULL, t12, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t17 = gm_l2;
    void * t18 = gm_l1;
    gm_b16_8 t19 = gm_f_heading_jklompb_sso7d0d((void *)NULL, cx, NULL, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t20 = gm_l1;
    gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t20) + 8));
    gm_t6j6smj7qoctu t22;
    GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t19);
    GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
    gm_b0_1 t23 = gm_f_write_oouhb7d_sso7d0d((void *)NULL, cx, NULL, t17, &t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t24 = gm_l1;
    gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t24) + 40));
    gm_l3 = t25;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t26 = gm_l4;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t31 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t29) + (uintptr_t)t31 * 32), 32);
                        gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l5));
                        gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        uint8_t t34 = (gm_eqff85ac10o3(((uint8_t *)&t32), ((uint8_t *)&t33)));
                        if (t34) {
                            goto gm_lb3;
                        }
                        void * t35 = gm_l0;
                        gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l5));
                        void * t37 = gm_l2;
                        gm_b0_1 t38 = gm_f_location_3clcfto_sso7d0d((void *)NULL, cx, NULL, t35, t36, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t39 = gm_l2;
                        gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 16));
                        gm_tnpifv20irnph t41;
                        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t40);
                        gm_b0_1 t42 = gm_f_write_35ac6au_sso7d0d((void *)NULL, cx, NULL, t39, t41);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 291, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t43 = gm_l4;
            uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t44;
        }
    }
gm_lb1:;
    void * t45 = gm_l1;
    gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)t45) + 80));
    gm_l6 = t46;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t47 = gm_l7;
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb6;
            }
            {
                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t52 = gm_l7;
                {
                    {
                        gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)t50) + (uintptr_t)t52 * 16));
                        gm_l8 = t53;
                        void * t54 = gm_l0;
                        void * t55 = gm_l1;
                        gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 24));
                        void * t57 = gm_l2;
                        gm_b0_1 t58 = gm_f_location_3clcfto_sso7d0d((void *)NULL, cx, NULL, t54, t56, t57);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t59 = gm_l2;
                        gm_b16_8 t60 = gm_l8;
                        gm_tnpifv20irnph t61;
                        GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t60);
                        gm_b0_1 t62 = gm_f_write_35ac6au_sso7d0d((void *)NULL, cx, NULL, t59, t61);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 296, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t63 = gm_l7;
            uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t64;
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_reset_dg0kphe(void * a0, gm_csc7lc6jlkqkuq a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_reset_dg0kphe F;
    void * gm_l0; /* ds */
    gm_t2lqu8jsj511d gm_l1; /* m */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 253u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t2lqu8jsj511d, a1);
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    uint64_t t11 = (uintptr_t)t10;
    uint64_t t12 = (uintptr_t)t9;
    if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcgfglnv8p059r, 144, 14);
    uint64_t t13 = ((uintptr_t)t9) - (uintptr_t)t10;
    gm_b16_8 t14;
    GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)t10 * 184)));
    GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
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
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t18) + (uintptr_t)t20 * 184), 184);
                        gm_t9qkh0rsooc8d t21 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l4));
                        uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&t21) + 0));
                        uint8_t t23 = (uint8_t)((t22 == ((uint8_t)2ULL)));
                        gm_t9qkh0rsooc8d t24;
                        GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)2ULL));
                        if (t23) {
                            void * t25 = gm_l0;
                            void * t26 = gm_l0;
                            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)t26) + 40));
                            uint64_t x30 = t27;
                            uint64_t r28 = (uint64_t)(x30 - ((uint64_t)1ULL)); bool o29 = r28 > x30;
                            if (o29) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 145, 35);
                            uint64_t t31 = r28;
                            GM_ST(uint64_t, (((uint8_t *)t25) + 40), t31);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 144, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t32 = gm_l3;
            uint64_t t33 = (uint64_t)((uint64_t)t32 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t33;
        }
    }
gm_lb1:;
    void * t34 = gm_l0;
    void * t35 = (void *)((uint8_t *)t34);
    uint64_t t36 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    gm_f_truncate_2jbb2bh(t35, t36);
    void * t37 = gm_l0;
    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    GM_ST(uint64_t, (((uint8_t *)t37) + 48), t38);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_severity_name_auihisp(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_severity_name_auihisp F;
    gm_t9qkh0rsooc8d gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 119u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sue26fe85rntf));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(4));
            gm_l1 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)1ULL));
            if (!t10) {
                goto gm_lb3;
            }
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_s9qu470anjl4i));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(7));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)2ULL));
            if (!t13) {
                goto gm_lb4;
            }
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_s79s3h98matgr));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(5));
            gm_l1 = t14;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 10, 47);
    }
gm_lb1:;
    gm_b16_8 t15 = gm_l1;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_sort_s8jqb1h(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_s8jqb1h F;
    void * gm_l0; /* ds */
    gm_b16_8 gm_l1; /* xs */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    uint64_t gm_l6; /* j */
    GM_STACK_CHECK_SHALLOW(&F, 323u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)t10));
    gm_l1 = t11;
    gm_l3 = ((uint64_t)1ULL);
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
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
                        uint64_t t16 = gm_l3;
                        gm_l4 = t16;
                        {
                            void * t17 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t19 = gm_l4;
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t17) + (uintptr_t)t19 * 184), 184);
                        }
                        uint64_t t20 = gm_l4;
                        gm_l6 = t20;
                        {
                            for (;;) {
                                uint64_t t21 = gm_l6;
                                uint8_t t22 = (t21 > ((uint64_t)0ULL));
                                if (!t22) {
                                    goto gm_lb6;
                                }
                                gm_tl874t2atnlh3 t23 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l5) + 24));
                                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t26 = gm_l6;
                                uint64_t x29 = t26;
                                uint64_t r27 = (uint64_t)(x29 - ((uint64_t)1ULL)); bool o28 = r27 > x29;
                                if (o28) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 185, 43);
                                uint64_t t30 = r27;
                                if ((uintptr_t)t30 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t30, t25, gm_srcgfglnv8p059r, 185, 40);
                                gm_tl874t2atnlh3 t31 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t24) + (uintptr_t)t30 * 184) + 24));
                                uint8_t t32 = gm_f_before_05k9hcj(GM_CONV(gm_cseahvg8v7p0vs, t23), GM_CONV(gm_cseahvg8v7p0vs, t31));
                                if (!t32) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    uint64_t t35 = gm_l6;
                                    if ((uintptr_t)t35 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t35, t34, gm_srcgfglnv8p059r, 186, 13);
                                    void * t36 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    uint64_t t38 = gm_l6;
                                    uint64_t x41 = t38;
                                    uint64_t r39 = (uint64_t)(x41 - ((uint64_t)1ULL)); bool o40 = r39 > x41;
                                    if (o40) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 186, 24);
                                    uint64_t t42 = r39;
                                    if ((uintptr_t)t42 >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)t42, t37, gm_srcgfglnv8p059r, 186, 21);
                                    memmove((((uint8_t *)t33) + (uintptr_t)t35 * 184), (((uint8_t *)t36) + (uintptr_t)t42 * 184), 184);
                                    uint64_t t43 = gm_l6;
                                    uint64_t x46 = t43;
                                    uint64_t r44 = (uint64_t)(x46 - ((uint64_t)1ULL)); bool o45 = r44 > x46;
                                    if (o45) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 187, 13);
                                    uint64_t t47 = r44;
                                    gm_l6 = t47;
                                }
gm_lb8:;
                            }
                        }
gm_lb6:;
                        {
                            void * t48 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t50 = gm_l6;
                            if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srcgfglnv8p059r, 189, 9);
                            memmove((((uint8_t *)t48) + (uintptr_t)t50 * 184), ((uint8_t *)&F.l5), 184);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 182, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t51 = gm_l3;
            uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t52;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_spaces_d2e4env(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_spaces_d2e4env F;
    uint64_t gm_l0; /* n */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 177u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t7;
    gm_f_list_uvfu1k1((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t7;
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t8 = gm_l0;
    gm_l2 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = gm_l2;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t12 = (void *)((uint8_t *)&F.l1);
                        gm_b0_1 t13 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t12, ((uint8_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 279, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t14 = gm_l3;
            uint64_t t15 = (uint64_t)((uint64_t)t14 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t15;
        }
    }
gm_lb1:;
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
    F.ret = t17;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_spaces_d2e4env_s8bq5vr(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_spaces_d2e4env F;
    uint64_t gm_l0; /* n */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 177u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t7;
    gm_f_list_uvfu1k1_s8bq5vr((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t7;
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t8 = gm_l0;
    gm_l2 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = gm_l2;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t12 = (void *)((uint8_t *)&F.l1);
                        gm_b0_1 t13 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t12, ((uint8_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 279, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t14 = gm_l3;
            uint64_t t15 = (uint64_t)((uint64_t)t14 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t15;
        }
    }
gm_lb1:;
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
    F.ret = t17;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_spaces_d2e4env_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_spaces_d2e4env F;
    uint64_t gm_l0; /* n */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 177u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t7;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t7;
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t8 = gm_l0;
    gm_l2 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = gm_l2;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t12 = (void *)((uint8_t *)&F.l1);
                        gm_b0_1 t13 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t12, ((uint8_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgfglnv8p059r, 279, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t14 = gm_l3;
            uint64_t t15 = (uint64_t)((uint64_t)t14 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t15;
        }
    }
gm_lb1:;
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
    F.ret = t17;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_suppress_sdgq6qj(void * a0);
extern __attribute__((aligned(4))) void gm_f_unsuppress_722t1fb(void * a0);
extern __attribute__((aligned(4))) void gm_f_warning_q0m5jjs(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) void gm_f_warning_q0m5jjs_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
