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
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[16]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[16]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[16]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[16]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[16]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[16]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[16]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[16]; } gm_c3hrssuef1h_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4gec7eqdhb_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9ejei69efl_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9t763nmkvm_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ka4u36tp38m_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_knq4uqgsr5j_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kraveji4d7i_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ksrcgic061n_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint8_t a[2]; } gm_t5liq177ejcou;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint32_t f0; uint8_t f1; uint8_t p2[3]; uint32_t f2; } gm_tm0qiisklbpmb;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint32_t a[3]; } gm_tnvjvq9sj1ue3;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
_Static_assert(sizeof(gm_t5liq177ejcou) == 2 && _Alignof(gm_t5liq177ejcou) == 1 && offsetof(gm_t5liq177ejcou, a) == 0, "layout of `[2]bool`");
typedef struct { gm_b16_8 f0; gm_tmn7n0n9raou5 f1; uint8_t f2; uint8_t f3; uint8_t p4[6]; gm_b16_8 f4; uint8_t f5; uint8_t pe[7]; } gm_t72botj6mlufl;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
_Static_assert(sizeof(gm_tm0qiisklbpmb) == 12 && _Alignof(gm_tm0qiisklbpmb) == 4 && offsetof(gm_tm0qiisklbpmb, f0) == 0 && offsetof(gm_tm0qiisklbpmb, f1) == 4 && offsetof(gm_tm0qiisklbpmb, f2) == 8, "layout of `(u32, bool, u32)`");
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[3]; uint32_t f2; uint8_t f3; uint8_t p4[7]; int64_t f4; } gm_tmmfvjso9i1fl;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tnvjvq9sj1ue3) == 12 && _Alignof(gm_tnvjvq9sj1ue3) == 4 && offsetof(gm_tnvjvq9sj1ue3, a) == 0, "layout of `[3]u32`");
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_t72botj6mlufl) == 56 && _Alignof(gm_t72botj6mlufl) == 8 && offsetof(gm_t72botj6mlufl, f0) == 0 && offsetof(gm_t72botj6mlufl, f1) == 16 && offsetof(gm_t72botj6mlufl, f2) == 24 && offsetof(gm_t72botj6mlufl, f3) == 25 && offsetof(gm_t72botj6mlufl, f4) == 32 && offsetof(gm_t72botj6mlufl, f5) == 48, "layout of `Sym`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { uint64_t f0; gm_t72botj6mlufl f1; } gm_thleed0bd45mn;
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_tmmfvjso9i1fl) == 32 && _Alignof(gm_tmmfvjso9i1fl) == 8 && offsetof(gm_tmmfvjso9i1fl, f0) == 0 && offsetof(gm_tmmfvjso9i1fl, f1) == 8 && offsetof(gm_tmmfvjso9i1fl, f2) == 12 && offsetof(gm_tmmfvjso9i1fl, f3) == 16 && offsetof(gm_tmmfvjso9i1fl, f4) == 24, "layout of `ObjReloc`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_thleed0bd45mn) == 64 && _Alignof(gm_thleed0bd45mn) == 8 && offsetof(gm_thleed0bd45mn, f0) == 0 && offsetof(gm_thleed0bd45mn, f1) == 8, "layout of `(usize, Sym)`");
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_describe_threads_j0acl1v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_k21v01c {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_tu5iuke {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_2955pua {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fill_hhnc55b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_722uua4 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_2buf226 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_b1hf3tu_4 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_format_sdtql8r {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_p217beu {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_ffgu6bs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hash_map_cuh4fs9 {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_insist_vokri9m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_is_zero_o0op2en {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_7nhp7gb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_odgtuo9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_long_c9h8d87 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_macho_reloc_vtdn52j {
    gm_frame h;
    gm_tm0qiisklbpmb ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_name_6oibfav {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_pad_to_jsqssjv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_1u676uc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_5c6qgui {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_reloc_mhutqsd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_6bac8qf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_word_i4e59fq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_45n6i3r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_llnllse {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_macho_v0i0k5a {
    gm_frame h;
    gm_trqfvmjtt4sij l34; /* symtab */
    gm_trqfvmjtt4sij l35; /* strings */
    gm_ti1pf1a08scv7 l36; /* names */
    gm_t72botj6mlufl l46; /* x */
    gm_trqfvmjtt4sij l48; /* rel */
    gm_b16_8 l50; /* rel_n */
    uint64_t l54; /* k */
    void * l55; /* s */
    void * l57; /* r */
    gm_trqfvmjtt4sij l64; /* out */
    gm_trqfvmjtt4sij ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_describe_threads_j0acl1v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_describe_threads_j0acl1v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_k21v01c(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tu5iuke(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_2955pua(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_2955pua_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fill_hhnc55b(void *env, gm_node *cx, gm_node *inst, int64_t a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_722uua4(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_2buf226(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_4(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sdtql8r(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sdtql8r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_p217beu(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ffgu6bs(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ffgu6bs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) void gm_f_hash_map_cuh4fs9(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_cuh4fs9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_insist_vokri9m(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_o0op2en(uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_long_c9h8d87(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_tm0qiisklbpmb gm_f_macho_reloc_vtdn52j(gm_t9qkh0rsooc8d a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_6j075c3(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_6j075c3_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_e6rv4na(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_e6rv4na_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_name_6oibfav(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_pad_bqroem3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_pad_bqroem3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1u676uc(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1u676uc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_int_lcm5fgf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_int_lcm5fgf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_reloc_mhutqsd(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint32_t a1, uint8_t a2, uint32_t a3, uint8_t a4);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6bac8qf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6bac8qf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_word_i4e59fq(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_45n6i3r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_45n6i3r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_5qef5td(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_5qef5td_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_llnllse(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_llnllse_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) void gm_f_write_macho_v0i0k5a(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_write_macho_v0i0k5a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
extern const gm_c3hrssuef1h_t gm_c3hrssuef1h[1] __attribute__((aligned(8)));
extern const gm_k4gec7eqdhb_t gm_k4gec7eqdhb[1] __attribute__((aligned(8)));
extern const gm_k9ejei69efl_t gm_k9ejei69efl[1] __attribute__((aligned(8)));
extern const gm_k9t763nmkvm_t gm_k9t763nmkvm[1] __attribute__((aligned(8)));
extern const gm_ka4u36tp38m_t gm_ka4u36tp38m[1] __attribute__((aligned(8)));
extern const gm_knq4uqgsr5j_t gm_knq4uqgsr5j[1] __attribute__((aligned(8)));
extern const gm_kraveji4d7i_t gm_kraveji4d7i[1] __attribute__((aligned(8)));
extern const gm_ksrcgic061n_t gm_ksrcgic061n[1] __attribute__((aligned(8)));
extern const uint8_t gm_s288c9ppq3g1d[8];
extern const uint8_t gm_s7l364ovtqdus[5];
extern const uint8_t gm_scse5dtccd9vf[51];
extern const uint8_t gm_shaig3doj1bg7[5];
extern const uint8_t gm_shq9t6lutffbf[4];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src7svim2n95chf[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srco6vk2t1k7lkg[];
extern const char gm_srcppn2t3g9eo6g[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_stkadnepftc1c[35];
extern const gm_tmpl gm_tpl45g4k55r77bt;
extern const gm_tmpl gm_tpldrlq7uo0cbrm;
extern const gm_tmpl gm_tpli6589k90khul;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_k21v01c(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_k21v01c F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tu5iuke(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_tu5iuke F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_2955pua(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_entry_2955pua F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint8_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 551u);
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
    uint64_t t7 = gm_f_key_hash_odgtuo9(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_2buf226(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_ffgu6bs((void *)NULL, cx, NULL, t28);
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
        gm_b16_8 t63 = gm_l1;
        uint8_t t64 = gm_l2;
        gm_th2lqbo77pvsc t65;
        GM_ST(uint8_t, (uint8_t *)&t65 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t65 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t65 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t63);
        GM_ST(uint8_t, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_2955pua_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_entry_2955pua F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint8_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 551u);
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
    uint64_t t7 = gm_f_key_hash_odgtuo9(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_2buf226(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_ffgu6bs_sso7d0d((void *)NULL, cx, NULL, t28);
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
        gm_b16_8 t63 = gm_l1;
        uint8_t t64 = gm_l2;
        gm_th2lqbo77pvsc t65;
        GM_ST(uint8_t, (uint8_t *)&t65 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t65 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t65 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t63);
        GM_ST(uint8_t, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t62), t65);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_722uua4(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_722uua4 F;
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
    uint64_t t11 = gm_f_key_hash_odgtuo9(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_2buf226(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_2buf226(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_2buf226 F;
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
                            uint8_t t62 = gm_f_key_eq_7nhp7gb(t60, t61);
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_4(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_4 F;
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
    uint64_t t6 = gm_f_key_hash_odgtuo9(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sdtql8r(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_sdtql8r F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shaig3doj1bg7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli6589k90khul), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sdtql8r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_sdtql8r F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shaig3doj1bg7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli6589k90khul), t3);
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
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_p217beu(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_p217beu F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 130u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_722uua4(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tqs5p4n2tq19v t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 24) + 16));
    gm_tqs5p4n2tq19v t13;
    GM_ST(uint8_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[1] = 1;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ffgu6bs(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_ffgu6bs F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_4));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ffgu6bs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_ffgu6bs F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_4));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_cuh4fs9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_cuh4fs9 F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_k21v01c();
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_o0op2en(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_zero_o0op2en F;
    uint64_t gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    if (!((uint64_t)(t2) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 57, 40);
    uint32_t t3 = (uint32_t)t2;
    gm_tcc1rq4n1avb2 t4;
    GM_ST(uint32_t, ((uint8_t *)&t4 + 0), ((uint32_t)4ULL));
    GM_ST(uint32_t, ((uint8_t *)&t4 + 4), ((uint32_t)6ULL));
    uint8_t t5 = 0;
    if (gm_eq467d5cm1d5(((uint8_t *)&t4) + 0, ((uint8_t *)&t3))) t5 = 1;
    if (gm_eq467d5cm1d5(((uint8_t *)&t4) + 4, ((uint8_t *)&t3))) t5 = 1;
    uint8_t t6 = (uint8_t)(t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_7nhp7gb F;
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
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)t11));
    void * t13 = gm_l1;
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)t13));
    uint8_t t15 = (gm_eq0iqiubfm7e(((uint8_t *)&t12), ((uint8_t *)&t14)));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_odgtuo9 F;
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
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash0iqiubfm7e(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_long_c9h8d87(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_long_c9h8d87 F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l64);
    uint64_t t3 = gm_l0;
    gm_b0_1 t4 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t2, t3, ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_pad_to_jsqssjv F;
    void * gm_l0; /* out */
    uint64_t gm_l1; /* align */
    GM_STACK_CHECK(&F, 57u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        for (;;) {
            void * t5 = gm_l0;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 8));
            uint64_t t7 = gm_l1;
            if (t7 == 0) gm_trap("division by zero", gm_srcppn2t3g9eo6g, 192, 11);
            uint64_t t8 = (uint64_t)(t6 % t7);
            uint8_t t9 = (!(t8 == ((uint64_t)0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                gm_b0_1 t11 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t10, ((uint8_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_pad_to_jsqssjv F;
    void * gm_l0; /* out */
    uint64_t gm_l1; /* align */
    GM_STACK_CHECK(&F, 57u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        for (;;) {
            void * t5 = gm_l0;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 8));
            uint64_t t7 = gm_l1;
            if (t7 == 0) gm_trap("division by zero", gm_srcppn2t3g9eo6g, 192, 11);
            uint64_t t8 = (uint64_t)(t6 % t7);
            uint8_t t9 = (!(t8 == ((uint64_t)0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                gm_b0_1 t11 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t10, ((uint8_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1u676uc(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_1u676uc F;
    void * gm_l0; /* l */
    gm_tmmfvjso9i1fl gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_tu5iuke();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_6bac8qf((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1u676uc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_1u676uc F;
    void * gm_l0; /* l */
    gm_tmmfvjso9i1fl gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_tu5iuke();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_6bac8qf_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_put_5c6qgui F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint8_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_f_entry_2955pua((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint8_t t7 = gm_l2;
        GM_ST(uint8_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_put_5c6qgui F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint8_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_f_entry_2955pua_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint8_t t7 = gm_l2;
        GM_ST(uint8_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6bac8qf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_6bac8qf F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6bac8qf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_6bac8qf F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_word_i4e59fq(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_word_i4e59fq F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l64);
    uint64_t t3 = gm_l0;
    gm_b0_1 t4 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t2, t3, ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_45n6i3r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_45n6i3r F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s7l364ovtqdus));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_5qef5td((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl45g4k55r77bt), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_45n6i3r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_45n6i3r F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s7l364ovtqdus));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_5qef5td_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl45g4k55r77bt), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_llnllse(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_llnllse F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_shq9t6lutffbf));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_5qef5td((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpldrlq7uo0cbrm), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_llnllse_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_llnllse F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_shq9t6lutffbf));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_5qef5td_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpldrlq7uo0cbrm), t4);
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
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h) {
    uint64_t n = GM_LD(uintptr_t, v + 8); const uint8_t *d = GM_LD(void *, v);
    h = gm_mix64(h, n);
    h = gm_mix_bytes(h, d, n);
    return h;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_describe_threads_j0acl1v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2) {
    struct gm_fr_describe_threads_j0acl1v F;
    void * gm_l0; /* secs */
    gm_b16_8 gm_l1; /* places */
    uint32_t gm_l2; /* start */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* s */
    void * gm_l6; /* sec */
    uint64_t gm_l7; /* at */
    GM_STACK_CHECK(&F, 469u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l4;
            uint64_t t9 = gm_l3;
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t11 = gm_l4;
                        gm_l5 = t11;
                        void * t12 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t14 = gm_l5;
                        uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t12) + (uintptr_t)t14 * 16));
                        gm_tcc1rq4n1avb2 t16;
                        GM_ST(uint32_t, ((uint8_t *)&t16 + 0), ((uint32_t)5ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t16 + 4), ((uint32_t)6ULL));
                        uint8_t t17 = 0;
                        if (gm_eq467d5cm1d5(((uint8_t *)&t16) + 0, ((uint8_t *)&t15))) t17 = 1;
                        if (gm_eq467d5cm1d5(((uint8_t *)&t16) + 4, ((uint8_t *)&t15))) t17 = 1;
                        uint8_t t18 = (uint8_t)(!t17);
                        if (t18) {
                            goto gm_lb3;
                        }
                        void * t19 = gm_l0;
                        void * t20 = GM_LD(void *, ((uint8_t *)t19));
                        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t19) + 8));
                        if ((uintptr_t)((uint32_t)7ULL) >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)((uint32_t)7ULL), t21, gm_src7svim2n95chf, 239, 17);
                        void * t22 = (void *)(((uint8_t *)t20) + (uintptr_t)((uint32_t)7ULL) * 112);
                        gm_l6 = t22;
                        void * t23 = gm_l6;
                        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t23) + 16) + 8));
                        uint64_t t25 = (uint64_t)t24;
                        gm_l7 = t25;
                        {
                            void * t26 = gm_l6;
                            void * t27 = (void *)(((uint8_t *)t26) + 72);
                            uint64_t t28 = gm_l7;
                            uint32_t t29 = gm_l2;
                            gm_t9qkh0rsooc8d t30;
                            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)20ULL));
                            gm_tmmfvjso9i1fl t31;
                            GM_ST(uint8_t, (uint8_t *)&t31 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t31 + 10, 0);
                            GM_ST(uint8_t, (uint8_t *)&t31 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t31 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t31 + 20, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t31 + 0), t28);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 8), t30);
                            GM_ST(uint32_t, ((uint8_t *)&t31 + 12), t29);
                            GM_ST(uint8_t, ((uint8_t *)&t31 + 16), ((uint8_t)0));
                            GM_ST(int64_t, ((uint8_t *)&t31 + 24), ((int64_t)0LL));
                            gm_b0_1 t32 = gm_f_push_1u676uc((void *)NULL, cx, NULL, t27, &t31);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t33 = gm_l6;
                            void * t34 = (void *)(((uint8_t *)t33) + 72);
                            uint64_t t35 = gm_l7;
                            uint64_t r36; bool o37 = __builtin_add_overflow(t35, ((uint64_t)16ULL), &r36);
                            if (o37) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 242, 38);
                            uint64_t t38 = r36;
                            void * t39 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t41 = gm_l5;
                            uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)t39) + (uintptr_t)t41 * 16));
                            void * t43 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t45 = gm_l5;
                            uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 16) + 8));
                            gm_t9qkh0rsooc8d t47;
                            GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)20ULL));
                            if (!((uint64_t)(t46) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 242, 106);
                            int64_t t48 = (int64_t)t46;
                            gm_tmmfvjso9i1fl t49;
                            GM_ST(uint8_t, (uint8_t *)&t49 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t49 + 10, 0);
                            GM_ST(uint8_t, (uint8_t *)&t49 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t49 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t49 + 20, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t49 + 0), t38);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t49 + 8), t47);
                            GM_ST(uint32_t, ((uint8_t *)&t49 + 12), t42);
                            GM_ST(uint8_t, ((uint8_t *)&t49 + 16), ((uint8_t)1));
                            GM_ST(int64_t, ((uint8_t *)&t49 + 24), t48);
                            gm_b0_1 t50 = gm_f_push_1u676uc((void *)NULL, cx, NULL, t34, &t49);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t51 = gm_l6;
                        void * t52 = (void *)(((uint8_t *)t51) + 16);
                        gm_b0_1 t53 = gm_f_pad_bqroem3((void *)NULL, cx, NULL, t52, ((uint64_t)24ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t56 = gm_l5;
                        uint64_t t57 = gm_l7;
                        gm_tb31k5l794t7p t58;
                        GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t58 + 0), ((uint32_t)7ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t58 + 8), t57);
                        GM_ST(gm_tb31k5l794t7p, (((uint8_t *)t54) + (uintptr_t)t56 * 16), t58);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 237, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t59 = gm_l4;
            uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t60;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_describe_threads_j0acl1v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2) {
    struct gm_fr_describe_threads_j0acl1v F;
    void * gm_l0; /* secs */
    gm_b16_8 gm_l1; /* places */
    uint32_t gm_l2; /* start */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* s */
    void * gm_l6; /* sec */
    uint64_t gm_l7; /* at */
    GM_STACK_CHECK(&F, 469u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l4;
            uint64_t t9 = gm_l3;
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t11 = gm_l4;
                        gm_l5 = t11;
                        void * t12 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t14 = gm_l5;
                        uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t12) + (uintptr_t)t14 * 16));
                        gm_tcc1rq4n1avb2 t16;
                        GM_ST(uint32_t, ((uint8_t *)&t16 + 0), ((uint32_t)5ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t16 + 4), ((uint32_t)6ULL));
                        uint8_t t17 = 0;
                        if (gm_eq467d5cm1d5(((uint8_t *)&t16) + 0, ((uint8_t *)&t15))) t17 = 1;
                        if (gm_eq467d5cm1d5(((uint8_t *)&t16) + 4, ((uint8_t *)&t15))) t17 = 1;
                        uint8_t t18 = (uint8_t)(!t17);
                        if (t18) {
                            goto gm_lb3;
                        }
                        void * t19 = gm_l0;
                        void * t20 = GM_LD(void *, ((uint8_t *)t19));
                        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t19) + 8));
                        if ((uintptr_t)((uint32_t)7ULL) >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)((uint32_t)7ULL), t21, gm_src7svim2n95chf, 239, 17);
                        void * t22 = (void *)(((uint8_t *)t20) + (uintptr_t)((uint32_t)7ULL) * 112);
                        gm_l6 = t22;
                        void * t23 = gm_l6;
                        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t23) + 16) + 8));
                        uint64_t t25 = (uint64_t)t24;
                        gm_l7 = t25;
                        {
                            void * t26 = gm_l6;
                            void * t27 = (void *)(((uint8_t *)t26) + 72);
                            uint64_t t28 = gm_l7;
                            uint32_t t29 = gm_l2;
                            gm_t9qkh0rsooc8d t30;
                            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)20ULL));
                            gm_tmmfvjso9i1fl t31;
                            GM_ST(uint8_t, (uint8_t *)&t31 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t31 + 10, 0);
                            GM_ST(uint8_t, (uint8_t *)&t31 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t31 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t31 + 20, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t31 + 0), t28);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 8), t30);
                            GM_ST(uint32_t, ((uint8_t *)&t31 + 12), t29);
                            GM_ST(uint8_t, ((uint8_t *)&t31 + 16), ((uint8_t)0));
                            GM_ST(int64_t, ((uint8_t *)&t31 + 24), ((int64_t)0LL));
                            gm_b0_1 t32 = gm_f_push_1u676uc_sso7d0d((void *)NULL, cx, NULL, t27, &t31);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t33 = gm_l6;
                            void * t34 = (void *)(((uint8_t *)t33) + 72);
                            uint64_t t35 = gm_l7;
                            uint64_t r36; bool o37 = __builtin_add_overflow(t35, ((uint64_t)16ULL), &r36);
                            if (o37) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 242, 38);
                            uint64_t t38 = r36;
                            void * t39 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t41 = gm_l5;
                            uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)t39) + (uintptr_t)t41 * 16));
                            void * t43 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t45 = gm_l5;
                            uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 16) + 8));
                            gm_t9qkh0rsooc8d t47;
                            GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)20ULL));
                            if (!((uint64_t)(t46) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 242, 106);
                            int64_t t48 = (int64_t)t46;
                            gm_tmmfvjso9i1fl t49;
                            GM_ST(uint8_t, (uint8_t *)&t49 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t49 + 10, 0);
                            GM_ST(uint8_t, (uint8_t *)&t49 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t49 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t49 + 20, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t49 + 0), t38);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t49 + 8), t47);
                            GM_ST(uint32_t, ((uint8_t *)&t49 + 12), t42);
                            GM_ST(uint8_t, ((uint8_t *)&t49 + 16), ((uint8_t)1));
                            GM_ST(int64_t, ((uint8_t *)&t49 + 24), t48);
                            gm_b0_1 t50 = gm_f_push_1u676uc_sso7d0d((void *)NULL, cx, NULL, t34, &t49);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t51 = gm_l6;
                        void * t52 = (void *)(((uint8_t *)t51) + 16);
                        gm_b0_1 t53 = gm_f_pad_bqroem3_sso7d0d((void *)NULL, cx, NULL, t52, ((uint64_t)24ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t56 = gm_l5;
                        uint64_t t57 = gm_l7;
                        gm_tb31k5l794t7p t58;
                        GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t58 + 0), ((uint32_t)7ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t58 + 8), t57);
                        GM_ST(gm_tb31k5l794t7p, (((uint8_t *)t54) + (uintptr_t)t56 * 16), t58);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 237, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t59 = gm_l4;
            uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t60;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fill_hhnc55b(void *env, gm_node *cx, gm_node *inst, int64_t a0, uint64_t a1) {
    struct gm_fr_fill_hhnc55b F;
    int64_t gm_l0; /* v */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* w */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 218u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t7 = gm_l0;
    uint64_t t8;
    memset(&t8, 0, sizeof t8); memcpy(&t8, ((uint8_t *)&t7), sizeof t8 < 8 ? sizeof t8 : 8);
    gm_l2 = t8;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t9 = gm_l1;
    gm_l3 = t9;
    {
        for (;;) {
            uint64_t t10 = gm_l4;
            uint64_t t11 = gm_l3;
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t13 = gm_l4;
                        gm_l5 = t13;
                        void * t14 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l55));
                        void * t15 = GM_LD(void *, (((uint8_t *)t14) + 16));
                        uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 16) + 8));
                        void * t17 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l57));
                        uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)t17));
                        uint64_t t19 = (uint64_t)t18;
                        uint64_t t20 = gm_l5;
                        uint64_t r21; bool o22 = __builtin_add_overflow(t19, t20, &r21);
                        if (o22) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 124, 44);
                        uint64_t t23 = r21;
                        if ((uintptr_t)t23 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t23, t16, gm_src7svim2n95chf, 124, 36);
                        uint64_t t24 = gm_l2;
                        uint64_t t25 = gm_l5;
                        uint64_t r26; bool o27 = __builtin_mul_overflow(((uint64_t)8ULL), t25, &r26);
                        if (o27) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 124, 76);
                        uint64_t t28 = r26;
                        uint64_t t29 = (uint64_t)t28;
                        unsigned __int128 n30 = (unsigned __int128)t29;
                        if (n30 >= 64) gm_trap_shift((uint64_t)n30, "u64", gm_src7svim2n95chf, 124, 67);
                        uint64_t t31 = (uint64_t)(t24 >> (int)n30);
                        uint8_t t32 = (uint8_t)t31;
                        GM_ST(uint8_t, (((uint8_t *)t15) + (uintptr_t)t23 * 1), t32);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 124, 17);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t33 = gm_l4;
            uint64_t t34 = (uint64_t)((uint64_t)t33 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t34;
        }
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_is_zero_o0op2en(uint64_t a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_long_c9h8d87(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) gm_tm0qiisklbpmb gm_f_macho_reloc_vtdn52j(gm_t9qkh0rsooc8d a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_macho_reloc_vtdn52j F;
    gm_t9qkh0rsooc8d gm_l0; /* k */
    gm_t9qkh0rsooc8d gm_l1; /* arch */
    GM_STACK_CHECK_SHALLOW(&F, 222u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tm0qiisklbpmb gm_l2;
    {
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)20ULL));
            if (!t19) {
                goto gm_lb2;
            }
            gm_tm0qiisklbpmb t20;
            GM_ST(uint8_t, (uint8_t *)&t20 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t20 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t20 + 0), ((uint32_t)0ULL));
            GM_ST(uint8_t, ((uint8_t *)&t20 + 4), ((uint8_t)0));
            GM_ST(uint32_t, ((uint8_t *)&t20 + 8), ((uint32_t)3ULL));
            gm_l2 = t20;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
            if (!t22) {
                goto gm_lb3;
            }
            gm_tm0qiisklbpmb t23;
            GM_ST(uint8_t, (uint8_t *)&t23 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t23 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t23 + 0), ((uint32_t)1ULL));
            GM_ST(uint8_t, ((uint8_t *)&t23 + 4), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t23 + 8), ((uint32_t)2ULL));
            gm_l2 = t23;
            goto gm_lb1;
        }
gm_lb3:;
        {
            {
                {
                    uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)1ULL));
                    if (!t25) {
                        goto gm_lb6;
                    }
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t27 = (uint8_t)(t26 == ((uint8_t)10ULL));
                    if (!t27) {
                        goto gm_lb7;
                    }
                    goto gm_lb5;
                }
gm_lb7:;
                goto gm_lb4;
            }
gm_lb5:;
            gm_tm0qiisklbpmb t28;
            GM_ST(uint8_t, (uint8_t *)&t28 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t28 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t28 + 0), ((uint32_t)2ULL));
            GM_ST(uint8_t, ((uint8_t *)&t28 + 4), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t28 + 8), ((uint32_t)2ULL));
            gm_l2 = t28;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)2ULL));
            if (!t30) {
                goto gm_lb8;
            }
            gm_tm0qiisklbpmb t31;
            GM_ST(uint8_t, (uint8_t *)&t31 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t31 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t31 + 0), ((uint32_t)3ULL));
            GM_ST(uint8_t, ((uint8_t *)&t31 + 4), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t31 + 8), ((uint32_t)2ULL));
            gm_l2 = t31;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)11ULL));
            if (!t33) {
                goto gm_lb9;
            }
            gm_tm0qiisklbpmb t34;
            GM_ST(uint8_t, (uint8_t *)&t34 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t34 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t34 + 0), ((uint32_t)9ULL));
            GM_ST(uint8_t, ((uint8_t *)&t34 + 4), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t34 + 8), ((uint32_t)2ULL));
            gm_l2 = t34;
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)4ULL));
            if (!t36) {
                goto gm_lb10;
            }
            gm_tm0qiisklbpmb t37;
            GM_ST(uint8_t, (uint8_t *)&t37 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t37 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t37 + 0), ((uint32_t)3ULL));
            GM_ST(uint8_t, ((uint8_t *)&t37 + 4), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t37 + 8), ((uint32_t)2ULL));
            gm_l2 = t37;
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)5ULL));
            if (!t39) {
                goto gm_lb11;
            }
            gm_tm0qiisklbpmb t40;
            GM_ST(uint8_t, (uint8_t *)&t40 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t40 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t40 + 0), ((uint32_t)4ULL));
            GM_ST(uint8_t, ((uint8_t *)&t40 + 4), ((uint8_t)0));
            GM_ST(uint32_t, ((uint8_t *)&t40 + 8), ((uint32_t)2ULL));
            gm_l2 = t40;
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)6ULL));
            if (!t42) {
                goto gm_lb12;
            }
            gm_tm0qiisklbpmb t43;
            GM_ST(uint8_t, (uint8_t *)&t43 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t43 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t43 + 0), ((uint32_t)5ULL));
            GM_ST(uint8_t, ((uint8_t *)&t43 + 4), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t43 + 8), ((uint32_t)2ULL));
            gm_l2 = t43;
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)7ULL));
            if (!t45) {
                goto gm_lb13;
            }
            gm_tm0qiisklbpmb t46;
            GM_ST(uint8_t, (uint8_t *)&t46 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t46 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t46 + 0), ((uint32_t)6ULL));
            GM_ST(uint8_t, ((uint8_t *)&t46 + 4), ((uint8_t)0));
            GM_ST(uint32_t, ((uint8_t *)&t46 + 8), ((uint32_t)2ULL));
            gm_l2 = t46;
            goto gm_lb1;
        }
gm_lb13:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)12ULL));
            if (!t48) {
                goto gm_lb14;
            }
            gm_tm0qiisklbpmb t49;
            GM_ST(uint8_t, (uint8_t *)&t49 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t49 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t49 + 0), ((uint32_t)8ULL));
            GM_ST(uint8_t, ((uint8_t *)&t49 + 4), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t49 + 8), ((uint32_t)2ULL));
            gm_l2 = t49;
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)13ULL));
            if (!t51) {
                goto gm_lb15;
            }
            gm_tm0qiisklbpmb t52;
            GM_ST(uint8_t, (uint8_t *)&t52 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t52 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t52 + 0), ((uint32_t)9ULL));
            GM_ST(uint8_t, ((uint8_t *)&t52 + 4), ((uint8_t)0));
            GM_ST(uint32_t, ((uint8_t *)&t52 + 8), ((uint32_t)2ULL));
            gm_l2 = t52;
            goto gm_lb1;
        }
gm_lb15:;
        {
            gm_b16_8 t53;
            GM_ST(void *, (uint8_t *)&t53, (void *)(gm_stkadnepftc1c));
            GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(34));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t53)), GM_LD(uintptr_t, ((uint8_t *)&t53) + 8), gm_src7svim2n95chf, 31, 10);
        }
gm_lb16:;
        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 19, 66);
    }
gm_lb1:;
    gm_tm0qiisklbpmb t54 = gm_l2;
    F.ret = t54;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_name_6oibfav(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_name_6oibfav F;
    gm_b16_8 gm_l0; /* x */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t3 = (t2 > ((uint64_t)16ULL));
    if (t3) {
        void * t4 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t6 = ((uintptr_t)((uint64_t)16ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
        gm_l1 = t7;
    } else {
        gm_b16_8 t8 = gm_l0;
        gm_l1 = t8;
    }
    void * t9 = (void *)((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l64);
    gm_b16_8 t10 = gm_l1;
    gm_b0_1 t11 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t12 = (void *)((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l64);
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t x16 = ((uint64_t)16ULL);
    uint64_t r14 = (uint64_t)(x16 - t13); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 152, 19);
    uint64_t t17 = r14;
    gm_b0_1 t18 = gm_f_pad_bqroem3((void *)NULL, cx, NULL, t12, t17);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_reloc_mhutqsd(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint32_t a1, uint8_t a2, uint32_t a3, uint8_t a4) {
    struct gm_fr_put_reloc_mhutqsd F;
    uint32_t gm_l0; /* num_ */
    uint32_t gm_l1; /* kind */
    uint8_t gm_l2; /* pc */
    uint32_t gm_l3; /* size */
    uint8_t gm_l4; /* ext */
    void * gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint32_t gm_l6;
    uint32_t gm_l7;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l48);
    void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l57));
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)t3));
    gm_b0_1 t5 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t2, t4, ((uint64_t)4ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l48);
    uint32_t t7 = gm_l0;
    uint32_t t8 = (uint32_t)(t7 & ((uint32_t)16777215ULL));
    uint8_t t9 = gm_l2;
    if (t9) {
        unsigned __int128 n10 = (unsigned __int128)((uint64_t)24ULL);
        if (n10 >= 32) gm_trap_shift((uint64_t)n10, "u32", gm_src7svim2n95chf, 118, 66);
        uint32_t r11 = (uint32_t)((uint32_t)((uint32_t)1ULL) << (int)n10);
        bool o12 = (uint32_t)(r11 >> (int)n10) != ((uint32_t)1ULL);
        if (o12) gm_trap("integer overflow in `<<`", gm_src7svim2n95chf, 118, 66);
        uint32_t t13 = r11;
        gm_l6 = t13;
    } else {
        gm_l6 = ((uint32_t)0ULL);
    }
    uint32_t t14 = gm_l6;
    uint32_t t15 = (uint32_t)(t8 | t14);
    uint32_t t16 = gm_l3;
    unsigned __int128 n17 = (unsigned __int128)((uint64_t)25ULL);
    if (n17 >= 32) gm_trap_shift((uint64_t)n17, "u32", gm_src7svim2n95chf, 118, 84);
    uint32_t r18 = (uint32_t)((uint32_t)t16 << (int)n17);
    bool o19 = (uint32_t)(r18 >> (int)n17) != t16;
    if (o19) gm_trap("integer overflow in `<<`", gm_src7svim2n95chf, 118, 84);
    uint32_t t20 = r18;
    uint32_t t21 = (uint32_t)(t15 | t20);
    uint8_t t22 = gm_l4;
    if (t22) {
        unsigned __int128 n23 = (unsigned __int128)((uint64_t)27ULL);
        if (n23 >= 32) gm_trap_shift((uint64_t)n23, "u32", gm_src7svim2n95chf, 118, 108);
        uint32_t r24 = (uint32_t)((uint32_t)((uint32_t)1ULL) << (int)n23);
        bool o25 = (uint32_t)(r24 >> (int)n23) != ((uint32_t)1ULL);
        if (o25) gm_trap("integer overflow in `<<`", gm_src7svim2n95chf, 118, 108);
        uint32_t t26 = r24;
        gm_l7 = t26;
    } else {
        gm_l7 = ((uint32_t)0ULL);
    }
    uint32_t t27 = gm_l7;
    uint32_t t28 = (uint32_t)(t21 | t27);
    uint32_t t29 = gm_l1;
    unsigned __int128 n30 = (unsigned __int128)((uint64_t)28ULL);
    if (n30 >= 32) gm_trap_shift((uint64_t)n30, "u32", gm_src7svim2n95chf, 118, 126);
    uint32_t r31 = (uint32_t)((uint32_t)t29 << (int)n30);
    bool o32 = (uint32_t)(r31 >> (int)n30) != t29;
    if (o32) gm_trap("integer overflow in `<<`", gm_src7svim2n95chf, 118, 126);
    uint32_t t33 = r31;
    uint32_t t34 = (uint32_t)(t28 | t33);
    uint64_t t35 = (uint64_t)t34;
    gm_b0_1 t36 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t6, t35, ((uint64_t)4ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t37 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l50));
    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l50) + 8));
    uint64_t t39 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l54));
    if ((uintptr_t)t39 >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)t39, t38, gm_src7svim2n95chf, 119, 17);
    void * t40 = (void *)(((uint8_t *)t37) + (uintptr_t)t39 * 8);
    gm_l5 = t40;
    void * t41 = gm_l5;
    void * t42 = gm_l5;
    uint64_t t43 = GM_LD(uint64_t, ((uint8_t *)t42));
    uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
    if (o45) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 119, 17);
    uint64_t t46 = r44;
    GM_ST(uint64_t, ((uint8_t *)t41), t46);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_word_i4e59fq(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_write_macho_v0i0k5a(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_write_macho_v0i0k5a F;
    void * gm_l0; /* o */
    uint8_t gm_l1; /* arm */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* used */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* k */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tb31k5l794t7p gm_l9; /* p */
    gm_b16_8 gm_l10; /* numbers */
    uint32_t gm_l11; /* nsects */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    gm_b16_8 gm_l15; /* addrs */
    gm_b16_8 gm_l16; /* offs */
    uint64_t gm_l17; /* cmds */
    uint64_t gm_l18; /* at */
    uint64_t gm_l19; /* start */
    gm_tqs5p4n2tq19v gm_l20; /* <tmp> */
    gm_t5liq177ejcou gm_l21; /* <tmp> */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint8_t gm_l24; /* zero */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* k */
    void * gm_l28; /* s */
    uint64_t gm_l29; /* memory */
    uint64_t gm_l30; /* bytes */
    uint64_t gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint64_t gm_l33; /* k */
    gm_b16_8 gm_l37; /* index */
    uint32_t gm_l38; /* count */
    gm_tnvjvq9sj1ue3 gm_l39; /* ends */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* group */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint64_t gm_l45; /* s */
    gm_tb31k5l794t7p gm_l47; /* p */
    gm_b16_8 gm_l49; /* rel_at */
    uint64_t gm_l51; /* rel_start */
    uint64_t gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint64_t gm_l56; /* j */
    gm_closure gm_l58; /* put_reloc */
    gm_closure gm_l59; /* fill */
    uint32_t gm_l60; /* kind */
    uint8_t gm_l61; /* pc */
    uint32_t gm_l62; /* size */
    uint64_t gm_l63; /* sym_at */
    gm_closure gm_l65; /* word */
    gm_closure gm_l66; /* long */
    gm_closure gm_l67; /* name */
    uint64_t gm_l68; /* <tmp> */
    uint64_t gm_l69; /* <tmp> */
    uint64_t gm_l70; /* k */
    void * gm_l71; /* s */
    uint64_t gm_l72; /* <tmp> */
    uint64_t gm_l73; /* <tmp> */
    uint64_t gm_l74; /* k */
    GM_STACK_CHECK(&F, 8356u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l75;
    gm_thleed0bd45mn gm_l76;
    uint64_t gm_l77;
    uint64_t gm_l78;
    uint8_t gm_l79;
    uint8_t gm_l80;
    gm_tqs5p4n2tq19v gm_l81;
    uint8_t gm_l82;
    uint8_t gm_l83;
    uint8_t gm_l84;
    uint64_t gm_l85;
    gm_tm0qiisklbpmb gm_l86;
    uint8_t gm_l87;
    uint64_t gm_l88;
    uint64_t gm_l89;
    uint64_t gm_l90;
    uint32_t gm_l91;
    {
        void * t70 = gm_l0;
        gm_t9qkh0rsooc8d t71 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t70));
        uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&t71) + 0));
        uint8_t t73 = (uint8_t)((t72 == ((uint8_t)1ULL)));
        gm_t9qkh0rsooc8d t74;
        GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)1ULL));
        gm_l1 = t73;
        void * t75 = gm_l0;
        uint64_t t76 = GM_LD(uint64_t, ((((uint8_t *)t75) + 8) + 8));
        gm_l2 = t76;
        uint64_t t77 = gm_l2;
        gm_b16_8 t78 = gm_f_make_fill_6j075c3((void *)NULL, cx, NULL, t77, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kraveji4d7i)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t78;
        gm_l5 = ((uint64_t)0ULL);
        uint64_t t79 = gm_l2;
        gm_l4 = t79;
        {
            for (;;) {
                uint64_t t81 = gm_l5;
                uint64_t t82 = gm_l4;
                uint8_t t83 = (t81 < t82);
                if (!t83) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t84 = gm_l5;
                            gm_l6 = t84;
                            void * t85 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t87 = gm_l6;
                            if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_src7svim2n95chf, 43, 21);
                            void * t88 = gm_l0;
                            void * t89 = GM_LD(void *, (((uint8_t *)t88) + 8));
                            uint64_t t90 = GM_LD(uint64_t, ((((uint8_t *)t88) + 8) + 8));
                            uint64_t t91 = gm_l6;
                            if ((uintptr_t)t91 >= (uintptr_t)(t90)) gm_trap_index((uintptr_t)t91, t90, gm_src7svim2n95chf, 43, 31);
                            uint64_t t92 = GM_LD(uint64_t, ((((uint8_t *)t89) + (uintptr_t)t91 * 112) + 56));
                            void * t93 = gm_l0;
                            void * t94 = GM_LD(void *, (((uint8_t *)t93) + 8));
                            uint64_t t95 = GM_LD(uint64_t, ((((uint8_t *)t93) + 8) + 8));
                            uint64_t t96 = gm_l6;
                            if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_src7svim2n95chf, 43, 54);
                            uint64_t t97 = GM_LD(uint64_t, (((((uint8_t *)t94) + (uintptr_t)t96 * 112) + 16) + 8));
                            uint64_t t98 = (uint64_t)t97;
                            uint64_t t99 = (t92 > t98 ? t92 : t98);
                            uint8_t t100 = (t99 > ((uint64_t)0ULL));
                            GM_ST(uint8_t, (((uint8_t *)t85) + (uintptr_t)t87 * 1), t100);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 43, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t101 = gm_l5;
                uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t102;
            }
        }
gm_lb1:;
        void * t103 = gm_l0;
        gm_b16_8 t104 = GM_LD(gm_b16_8, (((uint8_t *)t103) + 64));
        gm_l7 = t104;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t106 = gm_l8;
                uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t108 = (t106 < t107);
                if (!t108) {
                    goto gm_lb6;
                }
                {
                    void * t109 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t111 = gm_l8;
                    {
                        {
                            gm_tb31k5l794t7p t112 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t109) + (uintptr_t)t111 * 16));
                            gm_l9 = t112;
                            uint32_t t113 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                            uint8_t t114 = (!(t113 == ((uint32_t)4294967295ULL)));
                            if (t114) {
                                void * t115 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint32_t t117 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                if ((uintptr_t)t117 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t117, t116, gm_src7svim2n95chf, 44, 52);
                                GM_ST(uint8_t, (((uint8_t *)t115) + (uintptr_t)t117 * 1), ((uint8_t)1));
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 44, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t118 = gm_l8;
                uint64_t t119 = (uint64_t)((uint64_t)t118 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t119;
            }
        }
gm_lb6:;
    }
    {
        uint64_t t120 = gm_l2;
        gm_b16_8 t121 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t120, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ka4u36tp38m)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t121;
        gm_l11 = ((uint32_t)0ULL);
        gm_l13 = ((uint64_t)0ULL);
        uint64_t t122 = gm_l2;
        gm_l12 = t122;
        {
            for (;;) {
                uint64_t t124 = gm_l13;
                uint64_t t125 = gm_l12;
                uint8_t t126 = (t124 < t125);
                if (!t126) {
                    goto gm_lb11;
                }
                {
                    {
                        {
                            uint64_t t127 = gm_l13;
                            gm_l14 = t127;
                            void * t128 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t130 = gm_l14;
                            if ((uintptr_t)t130 >= (uintptr_t)(t129)) gm_trap_index((uintptr_t)t130, t129, gm_src7svim2n95chf, 48, 16);
                            uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)t128) + (uintptr_t)t130 * 1));
                            uint8_t t132 = (uint8_t)!t131;
                            if (t132) {
                                goto gm_lb13;
                            }
                            uint32_t t133 = gm_l11;
                            uint32_t r134; bool o135 = __builtin_add_overflow(t133, ((uint32_t)1ULL), &r134);
                            if (o135) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 49, 9);
                            uint32_t t136 = r134;
                            gm_l11 = t136;
                            void * t137 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t139 = gm_l14;
                            if ((uintptr_t)t139 >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)t139, t138, gm_src7svim2n95chf, 50, 9);
                            uint32_t t140 = gm_l11;
                            GM_ST(uint32_t, (((uint8_t *)t137) + (uintptr_t)t139 * 4), t140);
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 47, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t141 = gm_l13;
                uint64_t t142 = (uint64_t)((uint64_t)t141 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t142;
            }
        }
gm_lb11:;
        uint64_t t143 = gm_l2;
        gm_b16_8 t144 = gm_f_make_fill_e6rv4na((void *)NULL, cx, NULL, t143, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k9ejei69efl)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t144;
        uint64_t t145 = gm_l2;
        gm_b16_8 t146 = gm_f_make_fill_e6rv4na((void *)NULL, cx, NULL, t145, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k4gec7eqdhb)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t146;
        uint32_t t147 = gm_l11;
        uint64_t t148 = (uint64_t)t147;
        uint64_t r149; bool o150 = __builtin_mul_overflow(((uint64_t)80ULL), t148, &r149);
        if (o150) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 54, 18);
        uint64_t t151 = r149;
        uint64_t r152; bool o153 = __builtin_add_overflow(((uint64_t)72ULL), t151, &r152);
        if (o153) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t154 = r152;
        uint64_t r155; bool o156 = __builtin_add_overflow(t154, ((uint64_t)24ULL), &r155);
        if (o156) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t157 = r155;
        uint64_t r158; bool o159 = __builtin_add_overflow(t157, ((uint64_t)24ULL), &r158);
        if (o159) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t160 = r158;
        uint64_t r161; bool o162 = __builtin_add_overflow(t160, ((uint64_t)80ULL), &r161);
        if (o162) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t163 = r161;
        gm_l17 = t163;
        gm_l18 = ((uint64_t)0ULL);
    }
    {
        uint64_t t164 = gm_l17;
        uint64_t r165; bool o166 = __builtin_add_overflow(((uint64_t)32ULL), t164, &r165);
        if (o166) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 56, 15);
        uint64_t t167 = r165;
        uint64_t r168; bool o169 = __builtin_add_overflow(t167, ((uint64_t)15ULL), &r168);
        if (o169) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 56, 15);
        uint64_t t170 = r168;
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_src7svim2n95chf, 56, 14);
        uint64_t t171 = (uint64_t)(t170 / ((uint64_t)16ULL));
        uint64_t r172; bool o173 = __builtin_mul_overflow(t171, ((uint64_t)16ULL), &r172);
        if (o173) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 56, 14);
        uint64_t t174 = r172;
        gm_l19 = t174;
        gm_tqs5p4n2tq19v t175;
        GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t175 + 1), ((uint8_t)1));
        gm_l20 = t175;
        uint8_t t176 = GM_LD(uint8_t, ((uint8_t *)&gm_l20));
        uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 1));
        gm_t5liq177ejcou t178;
        GM_ST(uint8_t, ((uint8_t *)&t178 + 0), t176);
        GM_ST(uint8_t, ((uint8_t *)&t178 + 1), t177);
        gm_l21 = t178;
        void * t179 = (void *)((uint8_t *)&gm_l21);
        uint64_t t180 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t181;
        GM_ST(void *, (uint8_t *)&t181, (void *)(((uint8_t *)t179 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t181 + 8, (uintptr_t)(t180));
        gm_l22 = t181;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t183 = gm_l23;
                uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                uint8_t t185 = (t183 < t184);
                if (!t185) {
                    goto gm_lb16;
                }
                {
                    void * t186 = GM_LD(void *, ((uint8_t *)&gm_l22));
                    uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint64_t t188 = gm_l23;
                    {
                        {
                            uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)t186) + (uintptr_t)t188 * 1));
                            gm_l24 = t189;
                            gm_l26 = ((uint64_t)0ULL);
                            uint64_t t190 = gm_l2;
                            gm_l25 = t190;
                            {
                                for (;;) {
                                    uint64_t t192 = gm_l26;
                                    uint64_t t193 = gm_l25;
                                    uint8_t t194 = (t192 < t193);
                                    if (!t194) {
                                        goto gm_lb21;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t195 = gm_l26;
                                                gm_l27 = t195;
                                                uint64_t t196 = gm_l27;
                                                uint8_t t197 = gm_f_is_zero_o0op2en(t196);
                                                if (gm_unw.kind) {
                                                    goto gm_ll191;
                                                }
                                                uint8_t t198 = gm_l24;
                                                uint8_t t199 = (!(t197 == t198));
                                                if (t199) {
                                                    goto gm_lb23;
                                                }
                                                void * t200 = gm_l0;
                                                void * t201 = GM_LD(void *, (((uint8_t *)t200) + 8));
                                                uint64_t t202 = GM_LD(uint64_t, ((((uint8_t *)t200) + 8) + 8));
                                                uint64_t t203 = gm_l27;
                                                if ((uintptr_t)t203 >= (uintptr_t)(t202)) gm_trap_index((uintptr_t)t203, t202, gm_src7svim2n95chf, 61, 19);
                                                void * t204 = (void *)(((uint8_t *)t201) + (uintptr_t)t203 * 112);
                                                gm_l28 = t204;
                                                uint64_t t205 = gm_l18;
                                                void * t206 = gm_l28;
                                                uint64_t t207 = GM_LD(uint64_t, (((uint8_t *)t206) + 64));
                                                uint64_t r208; bool o209 = __builtin_add_overflow(t205, t207, &r208);
                                                if (o209) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 62, 19);
                                                uint64_t t210 = r208;
                                                uint64_t x213 = t210;
                                                uint64_t r211 = (uint64_t)(x213 - ((uint64_t)1ULL)); bool o212 = r211 > x213;
                                                if (o212) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 62, 19);
                                                uint64_t t214 = r211;
                                                void * t215 = gm_l28;
                                                uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)t215) + 64));
                                                if (t216 == 0) gm_trap("division by zero", gm_src7svim2n95chf, 62, 18);
                                                uint64_t t217 = (uint64_t)(t214 / t216);
                                                void * t218 = gm_l28;
                                                uint64_t t219 = GM_LD(uint64_t, (((uint8_t *)t218) + 64));
                                                uint64_t r220; bool o221 = __builtin_mul_overflow(t217, t219, &r220);
                                                if (o221) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 62, 18);
                                                uint64_t t222 = r220;
                                                gm_l18 = t222;
                                                void * t223 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                uint64_t t225 = gm_l27;
                                                if ((uintptr_t)t225 >= (uintptr_t)(t224)) gm_trap_index((uintptr_t)t225, t224, gm_src7svim2n95chf, 63, 13);
                                                uint64_t t226 = gm_l18;
                                                GM_ST(uint64_t, (((uint8_t *)t223) + (uintptr_t)t225 * 8), t226);
                                                void * t227 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                uint64_t t229 = gm_l27;
                                                if ((uintptr_t)t229 >= (uintptr_t)(t228)) gm_trap_index((uintptr_t)t229, t228, gm_src7svim2n95chf, 64, 13);
                                                uint8_t t230 = gm_l24;
                                                if (t230) {
                                                    gm_l75 = ((uint64_t)0ULL);
                                                } else {
                                                    uint64_t t231 = gm_l19;
                                                    uint64_t t232 = gm_l18;
                                                    uint64_t r233; bool o234 = __builtin_add_overflow(t231, t232, &r233);
                                                    if (o234) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 64, 41);
                                                    uint64_t t235 = r233;
                                                    gm_l75 = t235;
                                                }
                                                uint64_t t236 = gm_l75;
                                                GM_ST(uint64_t, (((uint8_t *)t227) + (uintptr_t)t229 * 8), t236);
                                                uint64_t t237 = gm_l18;
                                                void * t238 = gm_l28;
                                                uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)t238) + 56));
                                                void * t240 = gm_l28;
                                                uint64_t t241 = GM_LD(uint64_t, ((((uint8_t *)t240) + 16) + 8));
                                                uint64_t t242 = (uint64_t)t241;
                                                uint64_t t243 = (t239 > t242 ? t239 : t242);
                                                uint64_t r244; bool o245 = __builtin_add_overflow(t237, t243, &r244);
                                                if (o245) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 65, 13);
                                                uint64_t t246 = r244;
                                                gm_l18 = t246;
                                                goto gm_lb24;
                                            }
gm_lb25:;
                                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 59, 9);
                                        }
gm_lb24:;
                                    }
gm_lb23:;
                                    uint64_t t247 = gm_l26;
                                    uint64_t t248 = (uint64_t)((uint64_t)t247 + (uint64_t)((uint64_t)1ULL));
                                    gm_l26 = t248;
                                }
                            }
                            goto gm_ls249;
gm_ll191:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb21; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                            }
                            goto gm_ll182;
gm_ls249:;
gm_lb21:;
                            goto gm_lb19;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 58, 5);
                    }
gm_lb19:;
                }
gm_lb18:;
                uint64_t t250 = gm_l23;
                uint64_t t251 = (uint64_t)((uint64_t)t250 + (uint64_t)((uint64_t)1ULL));
                gm_l23 = t251;
            }
        }
        goto gm_ls252;
gm_ll182:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        }
        goto gm_lad;
gm_ls252:;
gm_lb16:;
    }
    {
        uint64_t t253 = gm_l18;
        gm_l29 = t253;
        gm_l30 = ((uint64_t)0ULL);
        gm_l32 = ((uint64_t)0ULL);
        uint64_t t254 = gm_l2;
        gm_l31 = t254;
        {
            for (;;) {
                uint64_t t256 = gm_l32;
                uint64_t t257 = gm_l31;
                uint8_t t258 = (t256 < t257);
                if (!t258) {
                    goto gm_lb26;
                }
                {
                    {
                        {
                            uint64_t t259 = gm_l32;
                            gm_l33 = t259;
                            uint64_t t260 = gm_l33;
                            uint8_t t261 = gm_f_is_zero_o0op2en(t260);
                            if (gm_unw.kind) {
                                goto gm_ll255;
                            }
                            uint8_t t262 = (uint8_t)!t261;
                            if (t262) {
                                uint64_t t263 = gm_l30;
                                void * t264 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t266 = gm_l33;
                                if ((uintptr_t)t266 >= (uintptr_t)(t265)) gm_trap_index((uintptr_t)t266, t265, gm_src7svim2n95chf, 70, 59);
                                uint64_t t267 = GM_LD(uint64_t, (((uint8_t *)t264) + (uintptr_t)t266 * 8));
                                void * t268 = gm_l0;
                                void * t269 = GM_LD(void *, (((uint8_t *)t268) + 8));
                                uint64_t t270 = GM_LD(uint64_t, ((((uint8_t *)t268) + 8) + 8));
                                uint64_t t271 = gm_l33;
                                if ((uintptr_t)t271 >= (uintptr_t)(t270)) gm_trap_index((uintptr_t)t271, t270, gm_src7svim2n95chf, 70, 74);
                                uint64_t t272 = GM_LD(uint64_t, (((((uint8_t *)t269) + (uintptr_t)t271 * 112) + 16) + 8));
                                uint64_t t273 = (uint64_t)t272;
                                uint64_t r274; bool o275 = __builtin_add_overflow(t267, t273, &r274);
                                if (o275) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 70, 59);
                                uint64_t t276 = r274;
                                uint64_t t277 = (t263 > t276 ? t263 : t276);
                                gm_l30 = t277;
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 70, 5);
                    }
gm_lb29:;
                }
gm_lb28:;
                uint64_t t278 = gm_l32;
                uint64_t t279 = (uint64_t)((uint64_t)t278 + (uint64_t)((uint64_t)1ULL));
                gm_l32 = t279;
            }
        }
        goto gm_ls280;
gm_ll255:;
        if (gm_unw.frame == &F.h && gm_unw.label == 5) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb26; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb28; }
        }
        goto gm_lad;
gm_ls280:;
gm_lb26:;
        gm_trqfvmjtt4sij t281;
        gm_f_list_uvfu1k1((void *)&t281, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l34 = t281;
        gm_trqfvmjtt4sij t282;
        gm_f_list_uvfu1k1((void *)&t282, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l35 = t282;
        void * t283 = (void *)((uint8_t *)&F.l35);
        gm_b0_1 t284 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t283, ((uint8_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti1pf1a08scv7 t285;
        gm_f_hash_map_cuh4fs9((void *)&t285, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l36 = t285;
        void * t286 = gm_l0;
        uint64_t t287 = GM_LD(uint64_t, ((((uint8_t *)t286) + 48) + 8));
        gm_b16_8 t288 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t287, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k9t763nmkvm)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l37 = t288;
        gm_l38 = ((uint32_t)0ULL);
        gm_tnvjvq9sj1ue3 t289;
        for (size_t i290 = 0; i290 < 3; i290++) GM_ST(uint32_t, (uint8_t *)&t289 + i290 * 4, ((uint32_t)0ULL));
        gm_l39 = t289;
        gm_l41 = ((uint64_t)0ULL);
        gm_l40 = ((uint64_t)3ULL);
        {
            for (;;) {
                uint64_t t292 = gm_l41;
                uint64_t t293 = gm_l40;
                uint8_t t294 = (t292 < t293);
                if (!t294) {
                    goto gm_lb31;
                }
                {
                    {
                        {
                            uint64_t t295 = gm_l41;
                            gm_l42 = t295;
                            void * t296 = gm_l0;
                            gm_b16_8 t297 = GM_LD(gm_b16_8, (((uint8_t *)t296) + 48));
                            gm_l43 = t297;
                            gm_l44 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t299 = gm_l44;
                                    uint64_t t300 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                    uint8_t t301 = (t299 < t300);
                                    if (!t301) {
                                        goto gm_lb36;
                                    }
                                    {
                                        {
                                            uint64_t t302 = gm_l44;
                                            void * t303 = GM_LD(void *, ((uint8_t *)&gm_l43));
                                            uint64_t t304 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                            uint64_t t305 = gm_l44;
                                            gm_t72botj6mlufl t306 = GM_LD(gm_t72botj6mlufl, (((uint8_t *)t303) + (uintptr_t)t305 * 56));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l76 + 0), t302);
                                            GM_ST(gm_t72botj6mlufl, ((uint8_t *)&gm_l76 + 8), t306);
                                        }
                                        {
                                            {
                                                uint64_t t307 = GM_LD(uint64_t, ((uint8_t *)&gm_l76));
                                                gm_l45 = t307;
                                                memmove(((uint8_t *)&F.l46), (((uint8_t *)&gm_l76) + 8), 56);
                                                void * t308 = gm_l0;
                                                void * t309 = GM_LD(void *, (((uint8_t *)t308) + 64));
                                                uint64_t t310 = GM_LD(uint64_t, ((((uint8_t *)t308) + 64) + 8));
                                                uint64_t t311 = gm_l45;
                                                if ((uintptr_t)t311 >= (uintptr_t)(t310)) gm_trap_index((uintptr_t)t311, t310, gm_src7svim2n95chf, 82, 18);
                                                gm_tb31k5l794t7p t312 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t309) + (uintptr_t)t311 * 16));
                                                gm_l47 = t312;
                                                uint32_t t313 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                uint8_t t314 = ((t313 == ((uint32_t)4294967295ULL)));
                                                if (t314) {
                                                    gm_l77 = ((uint64_t)2ULL);
                                                } else {
                                                    uint8_t t315 = GM_LD(uint8_t, (((uint8_t *)&F.l46) + 24));
                                                    if (t315) {
                                                        gm_l78 = ((uint64_t)1ULL);
                                                    } else {
                                                        gm_l78 = ((uint64_t)0ULL);
                                                    }
                                                    uint64_t t316 = gm_l78;
                                                    gm_l77 = t316;
                                                }
                                                uint64_t t317 = gm_l77;
                                                uint64_t t318 = gm_l42;
                                                uint8_t t319 = (!(t317 == t318));
                                                if (t319) {
                                                    goto gm_lb38;
                                                }
                                                void * t320 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t321 = GM_LD(uint64_t, (((uint8_t *)&F.l35) + 8));
                                                uint64_t t322 = (uint64_t)t321;
                                                gm_b0_1 t323 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t320, t322, ((uint64_t)4ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll298;
                                                }
                                                {
                                                    {
                                                        uint64_t t324 = gm_l42;
                                                        uint8_t t325 = ((t324 == ((uint64_t)0ULL)));
                                                        if (!t325) {
                                                            goto gm_lb42;
                                                        }
                                                        uint32_t t326 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                        uint8_t t327 = (!(t326 == ((uint32_t)0ULL)));
                                                        if (t327) {
                                                            gm_l79 = ((uint8_t)1);
                                                        } else {
                                                            uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)&F.l46) + 8));
                                                            uint8_t t329 = ((t328 == ((uint64_t)0ULL)));
                                                            gm_l79 = t329;
                                                        }
                                                        uint8_t t330 = gm_l79;
                                                        if (!t330) {
                                                            goto gm_lb42;
                                                        }
                                                        void * t331 = (void *)((uint8_t *)&F.l35);
                                                        uint64_t t332 = gm_l45;
                                                        gm_t4ce0jd3tdro4 t333;
                                                        GM_ST(uint64_t, ((uint8_t *)&t333 + 0), t332);
                                                        gm_b0_1 t334 = gm_f_write_45n6i3r((void *)NULL, cx, NULL, t331, t333);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll298;
                                                        }
                                                        goto gm_lb41;
                                                    }
gm_lb42:;
                                                    void * t335 = (void *)((uint8_t *)&F.l35);
                                                    gm_b0_1 t336 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t335, ((uint8_t)95ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll298;
                                                    }
                                                    void * t337 = (void *)((uint8_t *)&F.l35);
                                                    gm_b16_8 t338 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                    gm_b0_1 t339 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t337, t338);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll298;
                                                    }
                                                    uint64_t t340 = gm_l42;
                                                    uint8_t t341 = ((t340 == ((uint64_t)0ULL)));
                                                    if (t341) {
                                                        void * t342 = (void *)((uint8_t *)&F.l36);
                                                        gm_b16_8 t343 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                        gm_tqs5p4n2tq19v t344 = gm_f_get_p217beu(t342, t343);
                                                        gm_l81 = t344;
                                                        {
                                                            {
                                                                uint8_t t345 = (uint8_t)((((uint8_t *)&gm_l81))[1] != 0);
                                                                if (t345) {
                                                                    goto gm_lb44;
                                                                }
                                                                gm_l80 = ((uint8_t)0);
                                                                goto gm_lb43;
                                                            }
gm_lb44:;
                                                            {
                                                                gm_l80 = ((uint8_t)1);
                                                                goto gm_lb43;
                                                            }
gm_lb45:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 90, 24);
                                                        }
gm_lb43:;
                                                        uint8_t t346 = gm_l80;
                                                        if (t346) {
                                                            void * t347 = (void *)((uint8_t *)&F.l35);
                                                            uint64_t t348 = gm_l45;
                                                            gm_t4ce0jd3tdro4 t349;
                                                            GM_ST(uint64_t, ((uint8_t *)&t349 + 0), t348);
                                                            gm_b0_1 t350 = gm_f_write_llnllse((void *)NULL, cx, NULL, t347, t349);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll298;
                                                            }
                                                        }
                                                        void * t351 = (void *)((uint8_t *)&F.l36);
                                                        gm_b16_8 t352 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                        gm_b0_1 t353 = gm_f_put_5c6qgui((void *)NULL, cx, NULL, t351, t352, ((uint8_t)1));
                                                        if (gm_unw.kind) {
                                                            goto gm_ll298;
                                                        }
                                                    }
                                                    void * t354 = (void *)((uint8_t *)&F.l35);
                                                    gm_b0_1 t355 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t354, ((uint8_t)0ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll298;
                                                    }
                                                }
gm_lb41:;
                                                void * t356 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t357 = gm_l42;
                                                uint8_t t358 = ((t357 == ((uint64_t)2ULL)));
                                                if (t358) {
                                                    gm_l82 = ((uint8_t)0ULL);
                                                } else {
                                                    gm_l82 = ((uint8_t)14ULL);
                                                }
                                                uint8_t t359 = gm_l82;
                                                uint64_t t360 = gm_l42;
                                                uint8_t t361 = ((t360 == ((uint64_t)0ULL)));
                                                if (t361) {
                                                    gm_l83 = ((uint8_t)0ULL);
                                                } else {
                                                    gm_l83 = ((uint8_t)1ULL);
                                                }
                                                uint8_t t362 = gm_l83;
                                                uint8_t t363 = (uint8_t)(t359 | t362);
                                                gm_b0_1 t364 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t356, t363);
                                                if (gm_unw.kind) {
                                                    goto gm_ll298;
                                                }
                                                void * t365 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t366 = gm_l42;
                                                uint8_t t367 = ((t366 == ((uint64_t)2ULL)));
                                                if (t367) {
                                                    gm_l84 = ((uint8_t)0ULL);
                                                } else {
                                                    void * t368 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                                    uint64_t t369 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                    uint32_t t370 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                    if ((uintptr_t)t370 >= (uintptr_t)(t369)) gm_trap_index((uintptr_t)t370, t369, gm_src7svim2n95chf, 96, 49);
                                                    uint32_t t371 = GM_LD(uint32_t, (((uint8_t *)t368) + (uintptr_t)t370 * 4));
                                                    if (!((uint64_t)(t371) <= 255ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 96, 49);
                                                    uint8_t t372 = (uint8_t)t371;
                                                    gm_l84 = t372;
                                                }
                                                uint8_t t373 = gm_l84;
                                                gm_b0_1 t374 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t365, t373);
                                                if (gm_unw.kind) {
                                                    goto gm_ll298;
                                                }
                                                void * t375 = (void *)((uint8_t *)&F.l34);
                                                gm_b0_1 t376 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t375, ((uint64_t)0ULL), ((uint64_t)2ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll298;
                                                }
                                                void * t377 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t378 = gm_l42;
                                                uint8_t t379 = ((t378 == ((uint64_t)2ULL)));
                                                if (t379) {
                                                    gm_l85 = ((uint64_t)0ULL);
                                                } else {
                                                    void * t380 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint32_t t382 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                    if ((uintptr_t)t382 >= (uintptr_t)(t381)) gm_trap_index((uintptr_t)t382, t381, gm_src7svim2n95chf, 98, 54);
                                                    uint64_t t383 = GM_LD(uint64_t, (((uint8_t *)t380) + (uintptr_t)t382 * 8));
                                                    uint64_t t384 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                                    uint64_t r385; bool o386 = __builtin_add_overflow(t383, t384, &r385);
                                                    if (o386) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 98, 54);
                                                    uint64_t t387 = r385;
                                                    gm_l85 = t387;
                                                }
                                                uint64_t t388 = gm_l85;
                                                gm_b0_1 t389 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t377, t388, ((uint64_t)8ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll298;
                                                }
                                                void * t390 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                uint64_t t391 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                uint64_t t392 = gm_l45;
                                                if ((uintptr_t)t392 >= (uintptr_t)(t391)) gm_trap_index((uintptr_t)t392, t391, gm_src7svim2n95chf, 99, 13);
                                                uint32_t t393 = gm_l38;
                                                GM_ST(uint32_t, (((uint8_t *)t390) + (uintptr_t)t392 * 4), t393);
                                                uint32_t t394 = gm_l38;
                                                uint32_t r395; bool o396 = __builtin_add_overflow(t394, ((uint32_t)1ULL), &r395);
                                                if (o396) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 100, 13);
                                                uint32_t t397 = r395;
                                                gm_l38 = t397;
                                                goto gm_lb39;
                                            }
gm_lb40:;
                                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 81, 9);
                                        }
gm_lb39:;
                                    }
gm_lb38:;
                                    uint64_t t398 = gm_l44;
                                    uint64_t t399 = (uint64_t)((uint64_t)t398 + (uint64_t)((uint64_t)1ULL));
                                    gm_l44 = t399;
                                }
                            }
                            goto gm_ls400;
gm_ll298:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb36; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb38; }
                            }
                            goto gm_ll291;
gm_ls400:;
gm_lb36:;
                            uint64_t t401 = gm_l42;
                            uint32_t t402 = gm_l38;
                            GM_ST(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)t401 * 4), t402);
                            goto gm_lb34;
                        }
gm_lb35:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 80, 5);
                    }
gm_lb34:;
                }
gm_lb33:;
                uint64_t t403 = gm_l41;
                uint64_t t404 = (uint64_t)((uint64_t)t403 + (uint64_t)((uint64_t)1ULL));
                gm_l41 = t404;
            }
        }
        goto gm_ls405;
gm_ll291:;
        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb31; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb33; }
        }
        goto gm_lad;
gm_ls405:;
gm_lb31:;
    }
    {
        gm_trqfvmjtt4sij t406;
        gm_f_list_uvfu1k1((void *)&t406, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l48 = t406;
        uint64_t t407 = gm_l2;
        gm_b16_8 t408 = gm_f_make_fill_e6rv4na((void *)NULL, cx, NULL, t407, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_knq4uqgsr5j)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l49 = t408;
        uint64_t t409 = gm_l2;
        gm_b16_8 t410 = gm_f_make_fill_e6rv4na((void *)NULL, cx, NULL, t409, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ksrcgic061n)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l50 = t410;
        uint64_t t411 = gm_l19;
        uint64_t t412 = gm_l30;
        uint64_t r413; bool o414 = __builtin_add_overflow(t411, t412, &r413);
        if (o414) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 108, 19);
        uint64_t t415 = r413;
        uint64_t r416; bool o417 = __builtin_add_overflow(t415, ((uint64_t)7ULL), &r416);
        if (o417) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 108, 19);
        uint64_t t418 = r416;
        if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_src7svim2n95chf, 108, 18);
        uint64_t t419 = (uint64_t)(t418 / ((uint64_t)8ULL));
        uint64_t r420; bool o421 = __builtin_mul_overflow(t419, ((uint64_t)8ULL), &r420);
        if (o421) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 108, 18);
        uint64_t t422 = r420;
        gm_l51 = t422;
        gm_l53 = ((uint64_t)0ULL);
        uint64_t t423 = gm_l2;
        gm_l52 = t423;
        {
            for (;;) {
                uint64_t t425 = gm_l53;
                uint64_t t426 = gm_l52;
                uint8_t t427 = (t425 < t426);
                if (!t427) {
                    goto gm_lb46;
                }
                {
                    {
                        {
                            uint64_t t428 = gm_l53;
                            F.l54 = t428;
                            void * t429 = gm_l0;
                            void * t430 = GM_LD(void *, (((uint8_t *)t429) + 8));
                            uint64_t t431 = GM_LD(uint64_t, ((((uint8_t *)t429) + 8) + 8));
                            uint64_t t432 = F.l54;
                            if ((uintptr_t)t432 >= (uintptr_t)(t431)) gm_trap_index((uintptr_t)t432, t431, gm_src7svim2n95chf, 110, 15);
                            void * t433 = (void *)(((uint8_t *)t430) + (uintptr_t)t432 * 112);
                            F.l55 = t433;
                            void * t434 = GM_LD(void *, ((uint8_t *)&gm_l49));
                            uint64_t t435 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                            uint64_t t436 = F.l54;
                            if ((uintptr_t)t436 >= (uintptr_t)(t435)) gm_trap_index((uintptr_t)t436, t435, gm_src7svim2n95chf, 111, 9);
                            uint64_t t437 = gm_l51;
                            uint64_t t438 = GM_LD(uint64_t, (((uint8_t *)&F.l48) + 8));
                            uint64_t t439 = (uint64_t)t438;
                            uint64_t r440; bool o441 = __builtin_add_overflow(t437, t439, &r440);
                            if (o441) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 111, 21);
                            uint64_t t442 = r440;
                            GM_ST(uint64_t, (((uint8_t *)t434) + (uintptr_t)t436 * 8), t442);
                            void * t443 = F.l55;
                            uint64_t t444 = GM_LD(uint64_t, ((((uint8_t *)t443) + 72) + 8));
                            gm_l56 = t444;
                            {
                                for (;;) {
                                    uint64_t t446 = gm_l56;
                                    uint8_t t447 = (t446 > ((uint64_t)0ULL));
                                    if (!t447) {
                                        goto gm_lb51;
                                    }
                                    {
                                        uint64_t t448 = gm_l56;
                                        uint64_t x451 = t448;
                                        uint64_t r449 = (uint64_t)(x451 - ((uint64_t)1ULL)); bool o450 = r449 > x451;
                                        if (o450) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 114, 13);
                                        uint64_t t452 = r449;
                                        gm_l56 = t452;
                                        void * t453 = F.l55;
                                        void * t454 = GM_LD(void *, (((uint8_t *)t453) + 72));
                                        uint64_t t455 = GM_LD(uint64_t, ((((uint8_t *)t453) + 72) + 8));
                                        uint64_t t456 = gm_l56;
                                        if ((uintptr_t)t456 >= (uintptr_t)(t455)) gm_trap_index((uintptr_t)t456, t455, gm_src7svim2n95chf, 115, 19);
                                        void * t457 = (void *)(((uint8_t *)t454) + (uintptr_t)t456 * 32);
                                        F.l57 = t457;
                                        gm_closure t458 = ((gm_closure){(void *)gm_f_put_reloc_mhutqsd, (void *)&F.h, cx});
                                        gm_l58 = t458;
                                        gm_closure t459 = ((gm_closure){(void *)gm_f_fill_hhnc55b, (void *)&F.h, cx});
                                        gm_l59 = t459;
                                        void * t460 = F.l57;
                                        gm_t9qkh0rsooc8d t461 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t460) + 8));
                                        uint8_t t462 = GM_LD(uint8_t, (((uint8_t *)&t461) + 0));
                                        uint8_t t463 = (uint8_t)((t462 == ((uint8_t)21ULL)));
                                        gm_t9qkh0rsooc8d t464;
                                        GM_ST(uint8_t, ((uint8_t *)&t464 + 0), ((uint8_t)21ULL));
                                        if (t463) {
                                            gm_closure t465 = gm_l59;
                                            void * t466 = F.l57;
                                            int64_t t467 = GM_LD(int64_t, (((uint8_t *)t466) + 24));
                                            gm_closure t468 = t465;
                                            gm_node *ccx469 = t468.cx;
                                            void * t470 = t468.code;
                                            gm_b0_1 t471;
                                            if (GM_PTR_TAGGED(t470)) {
                                                ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t470))(t467, ((uint64_t)4ULL));
                                            } else {
                                                t471 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t470)(t468.env, ccx469, NULL, t467, ((uint64_t)4ULL));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll445;
                                            }
                                            goto gm_lb53;
                                        }
                                        void * t472 = F.l57;
                                        gm_t9qkh0rsooc8d t473 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t472) + 8));
                                        void * t474 = gm_l0;
                                        gm_t9qkh0rsooc8d t475 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t474));
                                        gm_tm0qiisklbpmb t476 = gm_f_macho_reloc_vtdn52j(t473, t475);
                                        gm_l86 = t476;
                                        uint32_t t477 = GM_LD(uint32_t, ((uint8_t *)&gm_l86));
                                        gm_l60 = t477;
                                        uint8_t t478 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 4));
                                        gm_l61 = t478;
                                        uint32_t t479 = GM_LD(uint32_t, (((uint8_t *)&gm_l86) + 8));
                                        gm_l62 = t479;
                                        void * t480 = F.l57;
                                        uint8_t t481 = GM_LD(uint8_t, (((uint8_t *)t480) + 16));
                                        if (t481) {
                                            gm_closure t482 = gm_l59;
                                            void * t483 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                            uint64_t t484 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            void * t485 = F.l57;
                                            uint32_t t486 = GM_LD(uint32_t, (((uint8_t *)t485) + 12));
                                            if ((uintptr_t)t486 >= (uintptr_t)(t484)) gm_trap_index((uintptr_t)t486, t484, gm_src7svim2n95chf, 133, 22);
                                            uint64_t t487 = GM_LD(uint64_t, (((uint8_t *)t483) + (uintptr_t)t486 * 8));
                                            if (!((uint64_t)(t487) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 133, 22);
                                            int64_t t488 = (int64_t)t487;
                                            void * t489 = F.l57;
                                            int64_t t490 = GM_LD(int64_t, (((uint8_t *)t489) + 24));
                                            int64_t r491; bool o492 = __builtin_add_overflow(t488, t490, &r491);
                                            if (o492) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 133, 22);
                                            int64_t t493 = r491;
                                            gm_closure t494 = t482;
                                            gm_node *ccx495 = t494.cx;
                                            void * t496 = t494.code;
                                            gm_b0_1 t497;
                                            if (GM_PTR_TAGGED(t496)) {
                                                ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t496))(t493, ((uint64_t)8ULL));
                                            } else {
                                                t497 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t496)(t494.env, ccx495, NULL, t493, ((uint64_t)8ULL));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll445;
                                            }
                                            gm_closure t498 = gm_l58;
                                            void * t499 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                            uint64_t t500 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                            void * t501 = F.l57;
                                            uint32_t t502 = GM_LD(uint32_t, (((uint8_t *)t501) + 12));
                                            if ((uintptr_t)t502 >= (uintptr_t)(t500)) gm_trap_index((uintptr_t)t502, t500, gm_src7svim2n95chf, 134, 27);
                                            uint32_t t503 = GM_LD(uint32_t, (((uint8_t *)t499) + (uintptr_t)t502 * 4));
                                            uint32_t t504 = gm_l60;
                                            uint8_t t505 = gm_l61;
                                            uint32_t t506 = gm_l62;
                                            gm_closure t507 = t498;
                                            gm_node *ccx508 = t507.cx;
                                            gm_node cn509; { gm_node *f = gm_find(cx, 587034433); if (f) { cn509 = *f; cn509.next = ccx508; ccx508 = &cn509; } }
                                            void * t510 = t507.code;
                                            gm_b0_1 t511;
                                            if (GM_PTR_TAGGED(t510)) {
                                                ((void (*)(uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))GM_PTR_UNTAG(t510))(t503, t504, t505, t506, ((uint8_t)0));
                                            } else {
                                                t511 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))t510)(t507.env, ccx508, NULL, t503, t504, t505, t506, ((uint8_t)0));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll445;
                                            }
                                            goto gm_lb53;
                                        }
                                        void * t512 = F.l57;
                                        gm_t9qkh0rsooc8d t513 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t512) + 8));
                                        uint8_t t514 = GM_LD(uint8_t, (((uint8_t *)&t513) + 0));
                                        uint8_t t515 = (uint8_t)((t514 == ((uint8_t)20ULL)));
                                        gm_t9qkh0rsooc8d t516;
                                        GM_ST(uint8_t, ((uint8_t *)&t516 + 0), ((uint8_t)20ULL));
                                        if (t515) {
                                            gm_closure t517 = gm_l59;
                                            void * t518 = F.l57;
                                            int64_t t519 = GM_LD(int64_t, (((uint8_t *)t518) + 24));
                                            gm_closure t520 = t517;
                                            gm_node *ccx521 = t520.cx;
                                            void * t522 = t520.code;
                                            gm_b0_1 t523;
                                            if (GM_PTR_TAGGED(t522)) {
                                                ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t522))(t519, ((uint64_t)8ULL));
                                            } else {
                                                t523 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t522)(t520.env, ccx521, NULL, t519, ((uint64_t)8ULL));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll445;
                                            }
                                        } else {
                                            uint8_t t524 = gm_l1;
                                            uint8_t t525 = (uint8_t)!t524;
                                            if (t525) {
                                                gm_closure t526 = gm_l59;
                                                void * t527 = F.l57;
                                                int64_t t528 = GM_LD(int64_t, (((uint8_t *)t527) + 24));
                                                int64_t r529; bool o530 = __builtin_add_overflow(t528, ((int64_t)4LL), &r529);
                                                if (o530) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 137, 76);
                                                int64_t t531 = r529;
                                                gm_closure t532 = t526;
                                                gm_node *ccx533 = t532.cx;
                                                void * t534 = t532.code;
                                                gm_b0_1 t535;
                                                if (GM_PTR_TAGGED(t534)) {
                                                    ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t534))(t531, ((uint64_t)4ULL));
                                                } else {
                                                    t535 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t534)(t532.env, ccx533, NULL, t531, ((uint64_t)4ULL));
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll445;
                                                }
                                            }
                                        }
                                        {
                                            {
                                                uint8_t t536 = gm_l1;
                                                if (!t536) {
                                                    goto gm_lb55;
                                                }
                                                void * t537 = F.l57;
                                                gm_t9qkh0rsooc8d t538 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t537) + 8));
                                                uint8_t t539 = GM_LD(uint8_t, (((uint8_t *)&t538) + 0));
                                                uint8_t t540 = (uint8_t)(!(t539 == ((uint8_t)20ULL)));
                                                if (!t540) {
                                                    goto gm_lb55;
                                                }
                                                void * t541 = F.l57;
                                                int64_t t542 = GM_LD(int64_t, (((uint8_t *)t541) + 24));
                                                uint8_t t543 = (!(t542 == ((int64_t)0LL)));
                                                if (!t543) {
                                                    goto gm_lb55;
                                                }
                                                void * t544 = F.l57;
                                                int64_t t545 = GM_LD(int64_t, (((uint8_t *)t544) + 24));
                                                uint8_t t546 = (t545 >= ((int64_t)-8388608LL));
                                                gm_t9qkh0rsooc8d t547;
                                                GM_ST(uint8_t, ((uint8_t *)&t547 + 0), ((uint8_t)20ULL));
                                                if (t546) {
                                                    void * t548 = F.l57;
                                                    int64_t t549 = GM_LD(int64_t, (((uint8_t *)t548) + 24));
                                                    uint8_t t550 = (t549 < ((int64_t)8388608LL));
                                                    gm_l87 = t550;
                                                } else {
                                                    gm_l87 = ((uint8_t)0);
                                                }
                                                uint8_t t551 = gm_l87;
                                                gm_f_insist_vokri9m(t551);
                                                gm_closure t552 = gm_l58;
                                                void * t553 = F.l57;
                                                int64_t t554 = GM_LD(int64_t, (((uint8_t *)t553) + 24));
                                                uint64_t t555;
                                                memset(&t555, 0, sizeof t555); memcpy(&t555, ((uint8_t *)&t554), sizeof t555 < 8 ? sizeof t555 : 8);
                                                uint64_t t556 = (uint64_t)(t555 & ((uint64_t)16777215ULL));
                                                if (!((uint64_t)(t556) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 140, 27);
                                                uint32_t t557 = (uint32_t)t556;
                                                gm_closure t558 = t552;
                                                gm_node *ccx559 = t558.cx;
                                                gm_node cn560; { gm_node *f = gm_find(cx, 587034433); if (f) { cn560 = *f; cn560.next = ccx559; ccx559 = &cn560; } }
                                                void * t561 = t558.code;
                                                gm_b0_1 t562;
                                                if (GM_PTR_TAGGED(t561)) {
                                                    ((void (*)(uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))GM_PTR_UNTAG(t561))(t557, ((uint32_t)10ULL), ((uint8_t)0), ((uint32_t)2ULL), ((uint8_t)0));
                                                } else {
                                                    t562 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))t561)(t558.env, ccx559, NULL, t557, ((uint32_t)10ULL), ((uint8_t)0), ((uint32_t)2ULL), ((uint8_t)0));
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll445;
                                                }
                                                goto gm_lb54;
                                            }
gm_lb55:;
                                        }
gm_lb54:;
                                        gm_closure t563 = gm_l58;
                                        void * t564 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                        uint64_t t565 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                        void * t566 = F.l57;
                                        uint32_t t567 = GM_LD(uint32_t, (((uint8_t *)t566) + 12));
                                        if ((uintptr_t)t567 >= (uintptr_t)(t565)) gm_trap_index((uintptr_t)t567, t565, gm_src7svim2n95chf, 142, 23);
                                        uint32_t t568 = GM_LD(uint32_t, (((uint8_t *)t564) + (uintptr_t)t567 * 4));
                                        uint32_t t569 = gm_l60;
                                        uint8_t t570 = gm_l61;
                                        uint32_t t571 = gm_l62;
                                        gm_closure t572 = t563;
                                        gm_node *ccx573 = t572.cx;
                                        gm_node cn574; { gm_node *f = gm_find(cx, 587034433); if (f) { cn574 = *f; cn574.next = ccx573; ccx573 = &cn574; } }
                                        void * t575 = t572.code;
                                        gm_b0_1 t576;
                                        if (GM_PTR_TAGGED(t575)) {
                                            ((void (*)(uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))GM_PTR_UNTAG(t575))(t568, t569, t570, t571, ((uint8_t)1));
                                        } else {
                                            t576 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))t575)(t572.env, ccx573, NULL, t568, t569, t570, t571, ((uint8_t)1));
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll445;
                                        }
                                    }
gm_lb53:;
                                }
                            }
                            goto gm_ls577;
gm_ll445:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb51; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb53; }
                            }
                            goto gm_ll424;
gm_ls577:;
gm_lb51:;
                            goto gm_lb49;
                        }
gm_lb50:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 109, 5);
                    }
gm_lb49:;
                }
gm_lb48:;
                uint64_t t578 = gm_l53;
                uint64_t t579 = (uint64_t)((uint64_t)t578 + (uint64_t)((uint64_t)1ULL));
                gm_l53 = t579;
            }
        }
        goto gm_ls580;
gm_ll424:;
        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb46; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb48; }
        }
        goto gm_lad;
gm_ls580:;
gm_lb46:;
    }
    {
        uint64_t t581 = gm_l51;
        uint64_t t582 = GM_LD(uint64_t, (((uint8_t *)&F.l48) + 8));
        uint64_t t583 = (uint64_t)t582;
        uint64_t r584; bool o585 = __builtin_add_overflow(t581, t583, &r584);
        if (o585) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 145, 15);
        uint64_t t586 = r584;
        gm_l63 = t586;
        gm_trqfvmjtt4sij t587;
        gm_f_list_uvfu1k1((void *)&t587, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l64 = t587;
        gm_closure t588 = ((gm_closure){(void *)gm_f_word_i4e59fq, (void *)&F.h, cx});
        gm_l65 = t588;
        gm_closure t589 = ((gm_closure){(void *)gm_f_long_c9h8d87, (void *)&F.h, cx});
        gm_l66 = t589;
        gm_closure t590 = ((gm_closure){(void *)gm_f_name_6oibfav, (void *)&F.h, cx});
        gm_l67 = t590;
        gm_closure t591 = gm_l65;
        gm_closure t592 = t591;
        gm_node *ccx593 = t592.cx;
        gm_node cn594; { gm_node *f = gm_find(cx, 587034433); if (f) { cn594 = *f; cn594.next = ccx593; ccx593 = &cn594; } }
        void * t595 = t592.code;
        gm_b0_1 t596;
        if (GM_PTR_TAGGED(t595)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t595))(((uint64_t)4277009103ULL));
        } else {
            t596 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t595)(t592.env, ccx593, NULL, ((uint64_t)4277009103ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t597 = gm_l65;
        uint8_t t598 = gm_l1;
        if (t598) {
            gm_l88 = ((uint64_t)16777228ULL);
        } else {
            gm_l88 = ((uint64_t)16777223ULL);
        }
        uint64_t t599 = gm_l88;
        gm_closure t600 = t597;
        gm_node *ccx601 = t600.cx;
        gm_node cn602; { gm_node *f = gm_find(cx, 587034433); if (f) { cn602 = *f; cn602.next = ccx601; ccx601 = &cn602; } }
        void * t603 = t600.code;
        gm_b0_1 t604;
        if (GM_PTR_TAGGED(t603)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t603))(t599);
        } else {
            t604 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t603)(t600.env, ccx601, NULL, t599);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t605 = gm_l65;
        uint8_t t606 = gm_l1;
        if (t606) {
            gm_l89 = ((uint64_t)0ULL);
        } else {
            gm_l89 = ((uint64_t)3ULL);
        }
        uint64_t t607 = gm_l89;
        gm_closure t608 = t605;
        gm_node *ccx609 = t608.cx;
        gm_node cn610; { gm_node *f = gm_find(cx, 587034433); if (f) { cn610 = *f; cn610.next = ccx609; ccx609 = &cn610; } }
        void * t611 = t608.code;
        gm_b0_1 t612;
        if (GM_PTR_TAGGED(t611)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t611))(t607);
        } else {
            t612 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t611)(t608.env, ccx609, NULL, t607);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t613 = gm_l65;
        gm_closure t614 = t613;
        gm_node *ccx615 = t614.cx;
        gm_node cn616; { gm_node *f = gm_find(cx, 587034433); if (f) { cn616 = *f; cn616.next = ccx615; ccx615 = &cn616; } }
        void * t617 = t614.code;
        gm_b0_1 t618;
        if (GM_PTR_TAGGED(t617)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t617))(((uint64_t)1ULL));
        } else {
            t618 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t617)(t614.env, ccx615, NULL, ((uint64_t)1ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t619 = gm_l65;
        gm_closure t620 = t619;
        gm_node *ccx621 = t620.cx;
        gm_node cn622; { gm_node *f = gm_find(cx, 587034433); if (f) { cn622 = *f; cn622.next = ccx621; ccx621 = &cn622; } }
        void * t623 = t620.code;
        gm_b0_1 t624;
        if (GM_PTR_TAGGED(t623)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t623))(((uint64_t)4ULL));
        } else {
            t624 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t623)(t620.env, ccx621, NULL, ((uint64_t)4ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t625 = gm_l65;
        uint64_t t626 = gm_l17;
        gm_closure t627 = t625;
        gm_node *ccx628 = t627.cx;
        gm_node cn629; { gm_node *f = gm_find(cx, 587034433); if (f) { cn629 = *f; cn629.next = ccx628; ccx628 = &cn629; } }
        void * t630 = t627.code;
        gm_b0_1 t631;
        if (GM_PTR_TAGGED(t630)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t630))(t626);
        } else {
            t631 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t630)(t627.env, ccx628, NULL, t626);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t632 = gm_l65;
        gm_closure t633 = t632;
        gm_node *ccx634 = t633.cx;
        gm_node cn635; { gm_node *f = gm_find(cx, 587034433); if (f) { cn635 = *f; cn635.next = ccx634; ccx634 = &cn635; } }
        void * t636 = t633.code;
        gm_b0_1 t637;
        if (GM_PTR_TAGGED(t636)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t636))(((uint64_t)0ULL));
        } else {
            t637 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t636)(t633.env, ccx634, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t638 = gm_l65;
        gm_closure t639 = t638;
        gm_node *ccx640 = t639.cx;
        gm_node cn641; { gm_node *f = gm_find(cx, 587034433); if (f) { cn641 = *f; cn641.next = ccx640; ccx640 = &cn641; } }
        void * t642 = t639.code;
        gm_b0_1 t643;
        if (GM_PTR_TAGGED(t642)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t642))(((uint64_t)0ULL));
        } else {
            t643 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t642)(t639.env, ccx640, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t644 = gm_l65;
        gm_closure t645 = t644;
        gm_node *ccx646 = t645.cx;
        gm_node cn647; { gm_node *f = gm_find(cx, 587034433); if (f) { cn647 = *f; cn647.next = ccx646; ccx646 = &cn647; } }
        void * t648 = t645.code;
        gm_b0_1 t649;
        if (GM_PTR_TAGGED(t648)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t648))(((uint64_t)25ULL));
        } else {
            t649 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t648)(t645.env, ccx646, NULL, ((uint64_t)25ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t650 = gm_l65;
        uint32_t t651 = gm_l11;
        uint64_t t652 = (uint64_t)t651;
        uint64_t r653; bool o654 = __builtin_mul_overflow(((uint64_t)80ULL), t652, &r653);
        if (o654) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 164, 15);
        uint64_t t655 = r653;
        uint64_t r656; bool o657 = __builtin_add_overflow(((uint64_t)72ULL), t655, &r656);
        if (o657) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 164, 10);
        uint64_t t658 = r656;
        gm_closure t659 = t650;
        gm_node *ccx660 = t659.cx;
        gm_node cn661; { gm_node *f = gm_find(cx, 587034433); if (f) { cn661 = *f; cn661.next = ccx660; ccx660 = &cn661; } }
        void * t662 = t659.code;
        gm_b0_1 t663;
        if (GM_PTR_TAGGED(t662)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t662))(t658);
        } else {
            t663 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t662)(t659.env, ccx660, NULL, t658);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t664 = gm_l67;
        gm_b16_8 t665;
        GM_ST(void *, (uint8_t *)&t665, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t665 + 8, (uintptr_t)(0));
        gm_closure t666 = t664;
        gm_node *ccx667 = t666.cx;
        gm_node cn668; { gm_node *f = gm_find(cx, 587034433); if (f) { cn668 = *f; cn668.next = ccx667; ccx667 = &cn668; } }
        void * t669 = t666.code;
        gm_b0_1 t670;
        if (GM_PTR_TAGGED(t669)) {
            ((void (*)(gm_b16_8))GM_PTR_UNTAG(t669))(t665);
        } else {
            t670 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t669)(t666.env, ccx667, NULL, t665);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t671 = gm_l66;
        gm_closure t672 = t671;
        gm_node *ccx673 = t672.cx;
        gm_node cn674; { gm_node *f = gm_find(cx, 587034433); if (f) { cn674 = *f; cn674.next = ccx673; ccx673 = &cn674; } }
        void * t675 = t672.code;
        gm_b0_1 t676;
        if (GM_PTR_TAGGED(t675)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t675))(((uint64_t)0ULL));
        } else {
            t676 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t675)(t672.env, ccx673, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t677 = gm_l66;
        uint64_t t678 = gm_l29;
        gm_closure t679 = t677;
        gm_node *ccx680 = t679.cx;
        gm_node cn681; { gm_node *f = gm_find(cx, 587034433); if (f) { cn681 = *f; cn681.next = ccx680; ccx680 = &cn681; } }
        void * t682 = t679.code;
        gm_b0_1 t683;
        if (GM_PTR_TAGGED(t682)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t682))(t678);
        } else {
            t683 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t682)(t679.env, ccx680, NULL, t678);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t684 = gm_l66;
        uint64_t t685 = gm_l19;
        gm_closure t686 = t684;
        gm_node *ccx687 = t686.cx;
        gm_node cn688; { gm_node *f = gm_find(cx, 587034433); if (f) { cn688 = *f; cn688.next = ccx687; ccx687 = &cn688; } }
        void * t689 = t686.code;
        gm_b0_1 t690;
        if (GM_PTR_TAGGED(t689)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t689))(t685);
        } else {
            t690 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t689)(t686.env, ccx687, NULL, t685);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t691 = gm_l66;
        uint64_t t692 = gm_l30;
        gm_closure t693 = t691;
        gm_node *ccx694 = t693.cx;
        gm_node cn695; { gm_node *f = gm_find(cx, 587034433); if (f) { cn695 = *f; cn695.next = ccx694; ccx694 = &cn695; } }
        void * t696 = t693.code;
        gm_b0_1 t697;
        if (GM_PTR_TAGGED(t696)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t696))(t692);
        } else {
            t697 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t696)(t693.env, ccx694, NULL, t692);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t698 = gm_l65;
        gm_closure t699 = t698;
        gm_node *ccx700 = t699.cx;
        gm_node cn701; { gm_node *f = gm_find(cx, 587034433); if (f) { cn701 = *f; cn701.next = ccx700; ccx700 = &cn701; } }
        void * t702 = t699.code;
        gm_b0_1 t703;
        if (GM_PTR_TAGGED(t702)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t702))(((uint64_t)7ULL));
        } else {
            t703 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t702)(t699.env, ccx700, NULL, ((uint64_t)7ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_closure t704 = gm_l65;
        gm_closure t705 = t704;
        gm_node *ccx706 = t705.cx;
        gm_node cn707; { gm_node *f = gm_find(cx, 587034433); if (f) { cn707 = *f; cn707.next = ccx706; ccx706 = &cn707; } }
        void * t708 = t705.code;
        gm_b0_1 t709;
        if (GM_PTR_TAGGED(t708)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t708))(((uint64_t)7ULL));
        } else {
            t709 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t708)(t705.env, ccx706, NULL, ((uint64_t)7ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t710 = gm_l65;
        uint32_t t711 = gm_l11;
        uint64_t t712 = (uint64_t)t711;
        gm_closure t713 = t710;
        gm_node *ccx714 = t713.cx;
        gm_node cn715; { gm_node *f = gm_find(cx, 587034433); if (f) { cn715 = *f; cn715.next = ccx714; ccx714 = &cn715; } }
        void * t716 = t713.code;
        gm_b0_1 t717;
        if (GM_PTR_TAGGED(t716)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t716))(t712);
        } else {
            t717 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t716)(t713.env, ccx714, NULL, t712);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t718 = gm_l65;
        gm_closure t719 = t718;
        gm_node *ccx720 = t719.cx;
        gm_node cn721; { gm_node *f = gm_find(cx, 587034433); if (f) { cn721 = *f; cn721.next = ccx720; ccx720 = &cn721; } }
        void * t722 = t719.code;
        gm_b0_1 t723;
        if (GM_PTR_TAGGED(t722)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t722))(((uint64_t)0ULL));
        } else {
            t723 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t722)(t719.env, ccx720, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l69 = ((uint64_t)0ULL);
        uint64_t t724 = gm_l2;
        gm_l68 = t724;
        {
            for (;;) {
                uint64_t t726 = gm_l69;
                uint64_t t727 = gm_l68;
                uint8_t t728 = (t726 < t727);
                if (!t728) {
                    goto gm_lb56;
                }
                {
                    {
                        {
                            uint64_t t729 = gm_l69;
                            gm_l70 = t729;
                            void * t730 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t731 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t732 = gm_l70;
                            if ((uintptr_t)t732 >= (uintptr_t)(t731)) gm_trap_index((uintptr_t)t732, t731, gm_src7svim2n95chf, 175, 16);
                            uint8_t t733 = GM_LD(uint8_t, (((uint8_t *)t730) + (uintptr_t)t732 * 1));
                            uint8_t t734 = (uint8_t)!t733;
                            if (t734) {
                                goto gm_lb58;
                            }
                            void * t735 = gm_l0;
                            void * t736 = GM_LD(void *, (((uint8_t *)t735) + 8));
                            uint64_t t737 = GM_LD(uint64_t, ((((uint8_t *)t735) + 8) + 8));
                            uint64_t t738 = gm_l70;
                            if ((uintptr_t)t738 >= (uintptr_t)(t737)) gm_trap_index((uintptr_t)t738, t737, gm_src7svim2n95chf, 176, 15);
                            void * t739 = (void *)(((uint8_t *)t736) + (uintptr_t)t738 * 112);
                            gm_l71 = t739;
                            uint64_t t740 = gm_l70;
                            uint8_t t741 = (t740 < ((uint64_t)8ULL));
                            if (t741) {
                                gm_closure t742 = gm_l67;
                                uint64_t t743 = gm_l70;
                                gm_b16_8 t744 = GM_LD(gm_b16_8, (((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t743 * 40));
                                gm_closure t745 = t742;
                                gm_node *ccx746 = t745.cx;
                                gm_node cn747; { gm_node *f = gm_find(cx, 587034433); if (f) { cn747 = *f; cn747.next = ccx746; ccx746 = &cn747; } }
                                void * t748 = t745.code;
                                gm_b0_1 t749;
                                if (GM_PTR_TAGGED(t748)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t748))(t744);
                                } else {
                                    t749 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t748)(t745.env, ccx746, NULL, t744);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll725;
                                }
                                gm_closure t750 = gm_l67;
                                uint64_t t751 = gm_l70;
                                gm_b16_8 t752 = GM_LD(gm_b16_8, ((((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t751 * 40) + 16));
                                gm_closure t753 = t750;
                                gm_node *ccx754 = t753.cx;
                                gm_node cn755; { gm_node *f = gm_find(cx, 587034433); if (f) { cn755 = *f; cn755.next = ccx754; ccx754 = &cn755; } }
                                void * t756 = t753.code;
                                gm_b0_1 t757;
                                if (GM_PTR_TAGGED(t756)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t756))(t752);
                                } else {
                                    t757 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t756)(t753.env, ccx754, NULL, t752);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll725;
                                }
                            } else {
                                gm_closure t758 = gm_l67;
                                void * t759 = gm_l71;
                                void * t760 = GM_LD(void *, ((uint8_t *)t759));
                                uint64_t t761 = GM_LD(uint64_t, (((uint8_t *)t759) + 8));
                                uint64_t t762 = (uintptr_t)((uint64_t)1ULL);
                                uint64_t t763 = (uintptr_t)t761;
                                if (t762 > t763 || t763 > (uintptr_t)t761) gm_trap_slice(t762, t763, t761, gm_src7svim2n95chf, 182, 37);
                                uint64_t t764 = ((uintptr_t)t761) - (uintptr_t)((uint64_t)1ULL);
                                gm_b16_8 t765;
                                GM_ST(void *, (uint8_t *)&t765, (void *)(((uint8_t *)t760 + (uintptr_t)((uint64_t)1ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t765 + 8, (uintptr_t)(t764));
                                gm_tnpifv20irnph t766;
                                GM_ST(gm_b16_8, ((uint8_t *)&t766 + 0), t765);
                                gm_b16_8 t767 = gm_f_format_sdtql8r((void *)NULL, cx, NULL, t766);
                                if (gm_unw.kind) {
                                    goto gm_ll725;
                                }
                                gm_b16_8 t768 = GM_LD(gm_b16_8, ((uint8_t *)&t767));
                                gm_closure t769 = t758;
                                gm_node *ccx770 = t769.cx;
                                gm_node cn771; { gm_node *f = gm_find(cx, 587034433); if (f) { cn771 = *f; cn771.next = ccx770; ccx770 = &cn771; } }
                                void * t772 = t769.code;
                                gm_b0_1 t773;
                                if (GM_PTR_TAGGED(t772)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t772))(t768);
                                } else {
                                    t773 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t772)(t769.env, ccx770, NULL, t768);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll725;
                                }
                                gm_closure t774 = gm_l67;
                                gm_b16_8 t775;
                                GM_ST(void *, (uint8_t *)&t775, (void *)(gm_s288c9ppq3g1d));
                                GM_ST(uintptr_t, (uint8_t *)&t775 + 8, (uintptr_t)(7));
                                gm_closure t776 = t774;
                                gm_node *ccx777 = t776.cx;
                                gm_node cn778; { gm_node *f = gm_find(cx, 587034433); if (f) { cn778 = *f; cn778.next = ccx777; ccx777 = &cn778; } }
                                void * t779 = t776.code;
                                gm_b0_1 t780;
                                if (GM_PTR_TAGGED(t779)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t779))(t775);
                                } else {
                                    t780 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t779)(t776.env, ccx777, NULL, t775);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll725;
                                }
                            }
                            gm_closure t781 = gm_l66;
                            void * t782 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t783 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t784 = gm_l70;
                            if ((uintptr_t)t784 >= (uintptr_t)(t783)) gm_trap_index((uintptr_t)t784, t783, gm_src7svim2n95chf, 185, 14);
                            uint64_t t785 = GM_LD(uint64_t, (((uint8_t *)t782) + (uintptr_t)t784 * 8));
                            gm_closure t786 = t781;
                            gm_node *ccx787 = t786.cx;
                            gm_node cn788; { gm_node *f = gm_find(cx, 587034433); if (f) { cn788 = *f; cn788.next = ccx787; ccx787 = &cn788; } }
                            void * t789 = t786.code;
                            gm_b0_1 t790;
                            if (GM_PTR_TAGGED(t789)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t789))(t785);
                            } else {
                                t790 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t789)(t786.env, ccx787, NULL, t785);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t791 = gm_l66;
                            void * t792 = gm_l71;
                            uint64_t t793 = GM_LD(uint64_t, (((uint8_t *)t792) + 56));
                            void * t794 = gm_l71;
                            uint64_t t795 = GM_LD(uint64_t, ((((uint8_t *)t794) + 16) + 8));
                            uint64_t t796 = (uint64_t)t795;
                            uint64_t t797 = (t793 > t796 ? t793 : t796);
                            gm_closure t798 = t791;
                            gm_node *ccx799 = t798.cx;
                            gm_node cn800; { gm_node *f = gm_find(cx, 587034433); if (f) { cn800 = *f; cn800.next = ccx799; ccx799 = &cn800; } }
                            void * t801 = t798.code;
                            gm_b0_1 t802;
                            if (GM_PTR_TAGGED(t801)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t801))(t797);
                            } else {
                                t802 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t801)(t798.env, ccx799, NULL, t797);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t803 = gm_l65;
                            void * t804 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t805 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint64_t t806 = gm_l70;
                            if ((uintptr_t)t806 >= (uintptr_t)(t805)) gm_trap_index((uintptr_t)t806, t805, gm_src7svim2n95chf, 187, 14);
                            uint64_t t807 = GM_LD(uint64_t, (((uint8_t *)t804) + (uintptr_t)t806 * 8));
                            gm_closure t808 = t803;
                            gm_node *ccx809 = t808.cx;
                            gm_node cn810; { gm_node *f = gm_find(cx, 587034433); if (f) { cn810 = *f; cn810.next = ccx809; ccx809 = &cn810; } }
                            void * t811 = t808.code;
                            gm_b0_1 t812;
                            if (GM_PTR_TAGGED(t811)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t811))(t807);
                            } else {
                                t812 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t811)(t808.env, ccx809, NULL, t807);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t813 = gm_l65;
                            void * t814 = gm_l71;
                            uint64_t t815 = GM_LD(uint64_t, (((uint8_t *)t814) + 64));
                            uint32_t t816 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t815) & (((unsigned __int128)1 << 64) - 1)), 64);
                            uint64_t t817 = (uint64_t)t816;
                            gm_closure t818 = t813;
                            gm_node *ccx819 = t818.cx;
                            gm_node cn820; { gm_node *f = gm_find(cx, 587034433); if (f) { cn820 = *f; cn820.next = ccx819; ccx819 = &cn820; } }
                            void * t821 = t818.code;
                            gm_b0_1 t822;
                            if (GM_PTR_TAGGED(t821)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t821))(t817);
                            } else {
                                t822 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t821)(t818.env, ccx819, NULL, t817);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t823 = gm_l65;
                            void * t824 = GM_LD(void *, ((uint8_t *)&F.l50));
                            uint64_t t825 = GM_LD(uint64_t, (((uint8_t *)&F.l50) + 8));
                            uint64_t t826 = gm_l70;
                            if ((uintptr_t)t826 >= (uintptr_t)(t825)) gm_trap_index((uintptr_t)t826, t825, gm_src7svim2n95chf, 189, 17);
                            uint64_t t827 = GM_LD(uint64_t, (((uint8_t *)t824) + (uintptr_t)t826 * 8));
                            uint8_t t828 = ((t827 == ((uint64_t)0ULL)));
                            if (t828) {
                                gm_l90 = ((uint64_t)0ULL);
                            } else {
                                void * t829 = GM_LD(void *, ((uint8_t *)&gm_l49));
                                uint64_t t830 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                                uint64_t t831 = gm_l70;
                                if ((uintptr_t)t831 >= (uintptr_t)(t830)) gm_trap_index((uintptr_t)t831, t830, gm_src7svim2n95chf, 189, 41);
                                uint64_t t832 = GM_LD(uint64_t, (((uint8_t *)t829) + (uintptr_t)t831 * 8));
                                gm_l90 = t832;
                            }
                            uint64_t t833 = gm_l90;
                            gm_closure t834 = t823;
                            gm_node *ccx835 = t834.cx;
                            gm_node cn836; { gm_node *f = gm_find(cx, 587034433); if (f) { cn836 = *f; cn836.next = ccx835; ccx835 = &cn836; } }
                            void * t837 = t834.code;
                            gm_b0_1 t838;
                            if (GM_PTR_TAGGED(t837)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t837))(t833);
                            } else {
                                t838 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t837)(t834.env, ccx835, NULL, t833);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t839 = gm_l65;
                            void * t840 = GM_LD(void *, ((uint8_t *)&F.l50));
                            uint64_t t841 = GM_LD(uint64_t, (((uint8_t *)&F.l50) + 8));
                            uint64_t t842 = gm_l70;
                            if ((uintptr_t)t842 >= (uintptr_t)(t841)) gm_trap_index((uintptr_t)t842, t841, gm_src7svim2n95chf, 190, 14);
                            uint64_t t843 = GM_LD(uint64_t, (((uint8_t *)t840) + (uintptr_t)t842 * 8));
                            gm_closure t844 = t839;
                            gm_node *ccx845 = t844.cx;
                            gm_node cn846; { gm_node *f = gm_find(cx, 587034433); if (f) { cn846 = *f; cn846.next = ccx845; ccx845 = &cn846; } }
                            void * t847 = t844.code;
                            gm_b0_1 t848;
                            if (GM_PTR_TAGGED(t847)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t847))(t843);
                            } else {
                                t848 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t847)(t844.env, ccx845, NULL, t843);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t849 = gm_l65;
                            uint64_t t850 = gm_l70;
                            uint8_t t851 = (t850 < ((uint64_t)8ULL));
                            if (t851) {
                                uint64_t t852 = gm_l70;
                                uint32_t t853 = GM_LD(uint32_t, ((((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t852 * 40) + 32));
                                gm_l91 = t853;
                            } else {
                                gm_l91 = ((uint32_t)33554432ULL);
                            }
                            uint32_t t854 = gm_l91;
                            uint64_t t855 = (uint64_t)t854;
                            gm_closure t856 = t849;
                            gm_node *ccx857 = t856.cx;
                            gm_node cn858; { gm_node *f = gm_find(cx, 587034433); if (f) { cn858 = *f; cn858.next = ccx857; ccx857 = &cn858; } }
                            void * t859 = t856.code;
                            gm_b0_1 t860;
                            if (GM_PTR_TAGGED(t859)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t859))(t855);
                            } else {
                                t860 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t859)(t856.env, ccx857, NULL, t855);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t861 = gm_l65;
                            gm_closure t862 = t861;
                            gm_node *ccx863 = t862.cx;
                            gm_node cn864; { gm_node *f = gm_find(cx, 587034433); if (f) { cn864 = *f; cn864.next = ccx863; ccx863 = &cn864; } }
                            void * t865 = t862.code;
                            gm_b0_1 t866;
                            if (GM_PTR_TAGGED(t865)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t865))(((uint64_t)0ULL));
                            } else {
                                t866 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t865)(t862.env, ccx863, NULL, ((uint64_t)0ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t867 = gm_l65;
                            gm_closure t868 = t867;
                            gm_node *ccx869 = t868.cx;
                            gm_node cn870; { gm_node *f = gm_find(cx, 587034433); if (f) { cn870 = *f; cn870.next = ccx869; ccx869 = &cn870; } }
                            void * t871 = t868.code;
                            gm_b0_1 t872;
                            if (GM_PTR_TAGGED(t871)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t871))(((uint64_t)0ULL));
                            } else {
                                t872 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t871)(t868.env, ccx869, NULL, ((uint64_t)0ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t873 = gm_l65;
                            gm_closure t874 = t873;
                            gm_node *ccx875 = t874.cx;
                            gm_node cn876; { gm_node *f = gm_find(cx, 587034433); if (f) { cn876 = *f; cn876.next = ccx875; ccx875 = &cn876; } }
                            void * t877 = t874.code;
                            gm_b0_1 t878;
                            if (GM_PTR_TAGGED(t877)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t877))(((uint64_t)0ULL));
                            } else {
                                t878 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t877)(t874.env, ccx875, NULL, ((uint64_t)0ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            goto gm_lb59;
                        }
gm_lb60:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 174, 5);
                    }
gm_lb59:;
                }
gm_lb58:;
                uint64_t t879 = gm_l69;
                uint64_t t880 = (uint64_t)((uint64_t)t879 + (uint64_t)((uint64_t)1ULL));
                gm_l69 = t880;
            }
        }
        goto gm_ls881;
gm_ll725:;
        if (gm_unw.frame == &F.h && gm_unw.label == 10) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb56; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb58; }
        }
        goto gm_lad;
gm_ls881:;
gm_lb56:;
    }
    {
        gm_closure t882 = gm_l65;
        gm_closure t883 = t882;
        gm_node *ccx884 = t883.cx;
        gm_node cn885; { gm_node *f = gm_find(cx, 587034433); if (f) { cn885 = *f; cn885.next = ccx884; ccx884 = &cn885; } }
        void * t886 = t883.code;
        gm_b0_1 t887;
        if (GM_PTR_TAGGED(t886)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t886))(((uint64_t)50ULL));
        } else {
            t887 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t886)(t883.env, ccx884, NULL, ((uint64_t)50ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t888 = gm_l65;
        gm_closure t889 = t888;
        gm_node *ccx890 = t889.cx;
        gm_node cn891; { gm_node *f = gm_find(cx, 587034433); if (f) { cn891 = *f; cn891.next = ccx890; ccx890 = &cn891; } }
        void * t892 = t889.code;
        gm_b0_1 t893;
        if (GM_PTR_TAGGED(t892)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t892))(((uint64_t)24ULL));
        } else {
            t893 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t892)(t889.env, ccx890, NULL, ((uint64_t)24ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t894 = gm_l65;
        gm_closure t895 = t894;
        gm_node *ccx896 = t895.cx;
        gm_node cn897; { gm_node *f = gm_find(cx, 587034433); if (f) { cn897 = *f; cn897.next = ccx896; ccx896 = &cn897; } }
        void * t898 = t895.code;
        gm_b0_1 t899;
        if (GM_PTR_TAGGED(t898)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t898))(((uint64_t)1ULL));
        } else {
            t899 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t898)(t895.env, ccx896, NULL, ((uint64_t)1ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t900 = gm_l65;
        gm_closure t901 = t900;
        gm_node *ccx902 = t901.cx;
        gm_node cn903; { gm_node *f = gm_find(cx, 587034433); if (f) { cn903 = *f; cn903.next = ccx902; ccx902 = &cn903; } }
        void * t904 = t901.code;
        gm_b0_1 t905;
        if (GM_PTR_TAGGED(t904)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t904))(((uint64_t)720896ULL));
        } else {
            t905 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t904)(t901.env, ccx902, NULL, ((uint64_t)720896ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t906 = gm_l65;
        gm_closure t907 = t906;
        gm_node *ccx908 = t907.cx;
        gm_node cn909; { gm_node *f = gm_find(cx, 587034433); if (f) { cn909 = *f; cn909.next = ccx908; ccx908 = &cn909; } }
        void * t910 = t907.code;
        gm_b0_1 t911;
        if (GM_PTR_TAGGED(t910)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t910))(((uint64_t)720896ULL));
        } else {
            t911 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t910)(t907.env, ccx908, NULL, ((uint64_t)720896ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t912 = gm_l65;
        gm_closure t913 = t912;
        gm_node *ccx914 = t913.cx;
        gm_node cn915; { gm_node *f = gm_find(cx, 587034433); if (f) { cn915 = *f; cn915.next = ccx914; ccx914 = &cn915; } }
        void * t916 = t913.code;
        gm_b0_1 t917;
        if (GM_PTR_TAGGED(t916)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t916))(((uint64_t)0ULL));
        } else {
            t917 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t916)(t913.env, ccx914, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t918 = gm_l65;
        gm_closure t919 = t918;
        gm_node *ccx920 = t919.cx;
        gm_node cn921; { gm_node *f = gm_find(cx, 587034433); if (f) { cn921 = *f; cn921.next = ccx920; ccx920 = &cn921; } }
        void * t922 = t919.code;
        gm_b0_1 t923;
        if (GM_PTR_TAGGED(t922)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t922))(((uint64_t)2ULL));
        } else {
            t923 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t922)(t919.env, ccx920, NULL, ((uint64_t)2ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t924 = gm_l65;
        gm_closure t925 = t924;
        gm_node *ccx926 = t925.cx;
        gm_node cn927; { gm_node *f = gm_find(cx, 587034433); if (f) { cn927 = *f; cn927.next = ccx926; ccx926 = &cn927; } }
        void * t928 = t925.code;
        gm_b0_1 t929;
        if (GM_PTR_TAGGED(t928)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t928))(((uint64_t)24ULL));
        } else {
            t929 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t928)(t925.env, ccx926, NULL, ((uint64_t)24ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t930 = gm_l65;
        uint64_t t931 = gm_l63;
        gm_closure t932 = t930;
        gm_node *ccx933 = t932.cx;
        gm_node cn934; { gm_node *f = gm_find(cx, 587034433); if (f) { cn934 = *f; cn934.next = ccx933; ccx933 = &cn934; } }
        void * t935 = t932.code;
        gm_b0_1 t936;
        if (GM_PTR_TAGGED(t935)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t935))(t931);
        } else {
            t936 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t935)(t932.env, ccx933, NULL, t931);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t937 = gm_l65;
        uint32_t t938 = gm_l38;
        uint64_t t939 = (uint64_t)t938;
        gm_closure t940 = t937;
        gm_node *ccx941 = t940.cx;
        gm_node cn942; { gm_node *f = gm_find(cx, 587034433); if (f) { cn942 = *f; cn942.next = ccx941; ccx941 = &cn942; } }
        void * t943 = t940.code;
        gm_b0_1 t944;
        if (GM_PTR_TAGGED(t943)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t943))(t939);
        } else {
            t944 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t943)(t940.env, ccx941, NULL, t939);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t945 = gm_l65;
        uint64_t t946 = gm_l63;
        uint64_t t947 = GM_LD(uint64_t, (((uint8_t *)&F.l34) + 8));
        uint64_t t948 = (uint64_t)t947;
        uint64_t r949; bool o950 = __builtin_add_overflow(t946, t948, &r949);
        if (o950) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 208, 10);
        uint64_t t951 = r949;
        gm_closure t952 = t945;
        gm_node *ccx953 = t952.cx;
        gm_node cn954; { gm_node *f = gm_find(cx, 587034433); if (f) { cn954 = *f; cn954.next = ccx953; ccx953 = &cn954; } }
        void * t955 = t952.code;
        gm_b0_1 t956;
        if (GM_PTR_TAGGED(t955)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t955))(t951);
        } else {
            t956 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t955)(t952.env, ccx953, NULL, t951);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t957 = gm_l65;
        uint64_t t958 = GM_LD(uint64_t, (((uint8_t *)&F.l35) + 8));
        uint64_t t959 = (uint64_t)t958;
        gm_closure t960 = t957;
        gm_node *ccx961 = t960.cx;
        gm_node cn962; { gm_node *f = gm_find(cx, 587034433); if (f) { cn962 = *f; cn962.next = ccx961; ccx961 = &cn962; } }
        void * t963 = t960.code;
        gm_b0_1 t964;
        if (GM_PTR_TAGGED(t963)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t963))(t959);
        } else {
            t964 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t963)(t960.env, ccx961, NULL, t959);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t965 = gm_l65;
        gm_closure t966 = t965;
        gm_node *ccx967 = t966.cx;
        gm_node cn968; { gm_node *f = gm_find(cx, 587034433); if (f) { cn968 = *f; cn968.next = ccx967; ccx967 = &cn968; } }
        void * t969 = t966.code;
        gm_b0_1 t970;
        if (GM_PTR_TAGGED(t969)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t969))(((uint64_t)11ULL));
        } else {
            t970 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t969)(t966.env, ccx967, NULL, ((uint64_t)11ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t971 = gm_l65;
        gm_closure t972 = t971;
        gm_node *ccx973 = t972.cx;
        gm_node cn974; { gm_node *f = gm_find(cx, 587034433); if (f) { cn974 = *f; cn974.next = ccx973; ccx973 = &cn974; } }
        void * t975 = t972.code;
        gm_b0_1 t976;
        if (GM_PTR_TAGGED(t975)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t975))(((uint64_t)80ULL));
        } else {
            t976 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t975)(t972.env, ccx973, NULL, ((uint64_t)80ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t977 = gm_l65;
        gm_closure t978 = t977;
        gm_node *ccx979 = t978.cx;
        gm_node cn980; { gm_node *f = gm_find(cx, 587034433); if (f) { cn980 = *f; cn980.next = ccx979; ccx979 = &cn980; } }
        void * t981 = t978.code;
        gm_b0_1 t982;
        if (GM_PTR_TAGGED(t981)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t981))(((uint64_t)0ULL));
        } else {
            t982 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t981)(t978.env, ccx979, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t983 = gm_l65;
        uint32_t t984 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint64_t t985 = (uint64_t)t984;
        gm_closure t986 = t983;
        gm_node *ccx987 = t986.cx;
        gm_node cn988; { gm_node *f = gm_find(cx, 587034433); if (f) { cn988 = *f; cn988.next = ccx987; ccx987 = &cn988; } }
        void * t989 = t986.code;
        gm_b0_1 t990;
        if (GM_PTR_TAGGED(t989)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t989))(t985);
        } else {
            t990 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t989)(t986.env, ccx987, NULL, t985);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t991 = gm_l65;
        uint32_t t992 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint64_t t993 = (uint64_t)t992;
        gm_closure t994 = t991;
        gm_node *ccx995 = t994.cx;
        gm_node cn996; { gm_node *f = gm_find(cx, 587034433); if (f) { cn996 = *f; cn996.next = ccx995; ccx995 = &cn996; } }
        void * t997 = t994.code;
        gm_b0_1 t998;
        if (GM_PTR_TAGGED(t997)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t997))(t993);
        } else {
            t998 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t997)(t994.env, ccx995, NULL, t993);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t999 = gm_l65;
        uint32_t t1000 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)1ULL) * 4));
        uint32_t t1001 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint32_t x1004 = t1000;
        uint32_t r1002 = (uint32_t)(x1004 - t1001); bool o1003 = r1002 > x1004;
        if (o1003) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 216, 14);
        uint32_t t1005 = r1002;
        uint64_t t1006 = (uint64_t)t1005;
        gm_closure t1007 = t999;
        gm_node *ccx1008 = t1007.cx;
        gm_node cn1009; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1009 = *f; cn1009.next = ccx1008; ccx1008 = &cn1009; } }
        void * t1010 = t1007.code;
        gm_b0_1 t1011;
        if (GM_PTR_TAGGED(t1010)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1010))(t1006);
        } else {
            t1011 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1010)(t1007.env, ccx1008, NULL, t1006);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1012 = gm_l65;
        uint32_t t1013 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)1ULL) * 4));
        uint64_t t1014 = (uint64_t)t1013;
        gm_closure t1015 = t1012;
        gm_node *ccx1016 = t1015.cx;
        gm_node cn1017; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1017 = *f; cn1017.next = ccx1016; ccx1016 = &cn1017; } }
        void * t1018 = t1015.code;
        gm_b0_1 t1019;
        if (GM_PTR_TAGGED(t1018)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1018))(t1014);
        } else {
            t1019 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1018)(t1015.env, ccx1016, NULL, t1014);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1020 = gm_l65;
        uint32_t t1021 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)2ULL) * 4));
        uint32_t t1022 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)1ULL) * 4));
        uint32_t x1025 = t1021;
        uint32_t r1023 = (uint32_t)(x1025 - t1022); bool o1024 = r1023 > x1025;
        if (o1024) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 218, 14);
        uint32_t t1026 = r1023;
        uint64_t t1027 = (uint64_t)t1026;
        gm_closure t1028 = t1020;
        gm_node *ccx1029 = t1028.cx;
        gm_node cn1030; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1030 = *f; cn1030.next = ccx1029; ccx1029 = &cn1030; } }
        void * t1031 = t1028.code;
        gm_b0_1 t1032;
        if (GM_PTR_TAGGED(t1031)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1031))(t1027);
        } else {
            t1032 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1031)(t1028.env, ccx1029, NULL, t1027);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1033 = (void *)((uint8_t *)&F.l64);
        gm_b0_1 t1034 = gm_f_pad_bqroem3((void *)NULL, cx, NULL, t1033, ((uint64_t)48ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t1035 = (void *)((uint8_t *)&F.l64);
        gm_b0_1 t1036 = gm_f_pad_to_jsqssjv((void *)NULL, cx, NULL, t1035, ((uint64_t)16ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t1037 = GM_LD(uint64_t, (((uint8_t *)&F.l64) + 8));
        uint64_t t1038 = (uint64_t)t1037;
        uint64_t t1039 = gm_l19;
        uint8_t t1040 = ((t1038 == t1039));
        gm_f_insist_vokri9m(t1040);
        gm_l73 = ((uint64_t)0ULL);
        uint64_t t1041 = gm_l2;
        gm_l72 = t1041;
        {
            for (;;) {
                uint64_t t1043 = gm_l73;
                uint64_t t1044 = gm_l72;
                uint8_t t1045 = (t1043 < t1044);
                if (!t1045) {
                    goto gm_lb61;
                }
                {
                    {
                        {
                            uint64_t t1046 = gm_l73;
                            gm_l74 = t1046;
                            uint64_t t1047 = gm_l74;
                            uint8_t t1048 = gm_f_is_zero_o0op2en(t1047);
                            if (gm_unw.kind) {
                                goto gm_ll1042;
                            }
                            if (t1048) {
                                goto gm_lb63;
                            }
                            {
                                for (;;) {
                                    uint64_t t1050 = GM_LD(uint64_t, (((uint8_t *)&F.l64) + 8));
                                    uint64_t t1051 = (uint64_t)t1050;
                                    void * t1052 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                    uint64_t t1053 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint64_t t1054 = gm_l74;
                                    if ((uintptr_t)t1054 >= (uintptr_t)(t1053)) gm_trap_index((uintptr_t)t1054, t1053, gm_src7svim2n95chf, 224, 30);
                                    uint64_t t1055 = GM_LD(uint64_t, (((uint8_t *)t1052) + (uintptr_t)t1054 * 8));
                                    uint8_t t1056 = (t1051 < t1055);
                                    if (!t1056) {
                                        goto gm_lb66;
                                    }
                                    {
                                        void * t1057 = (void *)((uint8_t *)&F.l64);
                                        gm_b0_1 t1058 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t1057, ((uint8_t)0ULL));
                                        if (gm_unw.kind) {
                                            goto gm_ll1049;
                                        }
                                    }
gm_lb68:;
                                }
                            }
                            goto gm_ls1059;
gm_ll1049:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 12) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb66; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb68; }
                            }
                            goto gm_ll1042;
gm_ls1059:;
gm_lb66:;
                            void * t1060 = (void *)((uint8_t *)&F.l64);
                            void * t1061 = gm_l0;
                            void * t1062 = GM_LD(void *, (((uint8_t *)t1061) + 8));
                            uint64_t t1063 = GM_LD(uint64_t, ((((uint8_t *)t1061) + 8) + 8));
                            uint64_t t1064 = gm_l74;
                            if ((uintptr_t)t1064 >= (uintptr_t)(t1063)) gm_trap_index((uintptr_t)t1064, t1063, gm_src7svim2n95chf, 225, 20);
                            gm_b16_8 t1065 = GM_LD(gm_b16_8, ((((uint8_t *)t1062) + (uintptr_t)t1064 * 112) + 16));
                            gm_b16_8 t1066 = GM_LD(gm_b16_8, ((uint8_t *)&t1065));
                            gm_b0_1 t1067 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t1060, t1066);
                            if (gm_unw.kind) {
                                goto gm_ll1042;
                            }
                            goto gm_lb64;
                        }
gm_lb65:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 222, 5);
                    }
gm_lb64:;
                }
gm_lb63:;
                uint64_t t1068 = gm_l73;
                uint64_t t1069 = (uint64_t)((uint64_t)t1068 + (uint64_t)((uint64_t)1ULL));
                gm_l73 = t1069;
            }
        }
        goto gm_ls1070;
gm_ll1042:;
        if (gm_unw.frame == &F.h && gm_unw.label == 11) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb61; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb63; }
        }
        goto gm_lad;
gm_ls1070:;
gm_lb61:;
        void * t1071 = (void *)((uint8_t *)&F.l64);
        gm_b0_1 t1072 = gm_f_pad_to_jsqssjv((void *)NULL, cx, NULL, t1071, ((uint64_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1073 = (void *)((uint8_t *)&F.l64);
        gm_b16_8 t1074 = GM_LD(gm_b16_8, ((uint8_t *)&F.l48));
        gm_b16_8 t1075 = GM_LD(gm_b16_8, ((uint8_t *)&t1074));
        gm_b0_1 t1076 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t1073, t1075);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1077 = (void *)((uint8_t *)&F.l64);
        gm_b16_8 t1078 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
        gm_b16_8 t1079 = GM_LD(gm_b16_8, ((uint8_t *)&t1078));
        gm_b0_1 t1080 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t1077, t1079);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1081 = (void *)((uint8_t *)&F.l64);
        gm_b16_8 t1082 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
        gm_b16_8 t1083 = GM_LD(gm_b16_8, ((uint8_t *)&t1082));
        gm_b0_1 t1084 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t1081, t1083);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l64), 40);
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
__attribute__((aligned(4))) void gm_f_write_macho_v0i0k5a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_write_macho_v0i0k5a F;
    void * gm_l0; /* o */
    uint8_t gm_l1; /* arm */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* used */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* k */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tb31k5l794t7p gm_l9; /* p */
    gm_b16_8 gm_l10; /* numbers */
    uint32_t gm_l11; /* nsects */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    gm_b16_8 gm_l15; /* addrs */
    gm_b16_8 gm_l16; /* offs */
    uint64_t gm_l17; /* cmds */
    uint64_t gm_l18; /* at */
    uint64_t gm_l19; /* start */
    gm_tqs5p4n2tq19v gm_l20; /* <tmp> */
    gm_t5liq177ejcou gm_l21; /* <tmp> */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint8_t gm_l24; /* zero */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* k */
    void * gm_l28; /* s */
    uint64_t gm_l29; /* memory */
    uint64_t gm_l30; /* bytes */
    uint64_t gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint64_t gm_l33; /* k */
    gm_b16_8 gm_l37; /* index */
    uint32_t gm_l38; /* count */
    gm_tnvjvq9sj1ue3 gm_l39; /* ends */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* group */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint64_t gm_l45; /* s */
    gm_tb31k5l794t7p gm_l47; /* p */
    gm_b16_8 gm_l49; /* rel_at */
    uint64_t gm_l51; /* rel_start */
    uint64_t gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint64_t gm_l56; /* j */
    gm_closure gm_l58; /* put_reloc */
    gm_closure gm_l59; /* fill */
    uint32_t gm_l60; /* kind */
    uint8_t gm_l61; /* pc */
    uint32_t gm_l62; /* size */
    uint64_t gm_l63; /* sym_at */
    gm_closure gm_l65; /* word */
    gm_closure gm_l66; /* long */
    gm_closure gm_l67; /* name */
    uint64_t gm_l68; /* <tmp> */
    uint64_t gm_l69; /* <tmp> */
    uint64_t gm_l70; /* k */
    void * gm_l71; /* s */
    uint64_t gm_l72; /* <tmp> */
    uint64_t gm_l73; /* <tmp> */
    uint64_t gm_l74; /* k */
    GM_STACK_CHECK(&F, 8356u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l75;
    gm_thleed0bd45mn gm_l76;
    uint64_t gm_l77;
    uint64_t gm_l78;
    uint8_t gm_l79;
    uint8_t gm_l80;
    gm_tqs5p4n2tq19v gm_l81;
    uint8_t gm_l82;
    uint8_t gm_l83;
    uint8_t gm_l84;
    uint64_t gm_l85;
    gm_tm0qiisklbpmb gm_l86;
    uint8_t gm_l87;
    uint64_t gm_l88;
    uint64_t gm_l89;
    uint64_t gm_l90;
    uint32_t gm_l91;
    {
        void * t70 = gm_l0;
        gm_t9qkh0rsooc8d t71 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t70));
        uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&t71) + 0));
        uint8_t t73 = (uint8_t)((t72 == ((uint8_t)1ULL)));
        gm_t9qkh0rsooc8d t74;
        GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)1ULL));
        gm_l1 = t73;
        void * t75 = gm_l0;
        uint64_t t76 = GM_LD(uint64_t, ((((uint8_t *)t75) + 8) + 8));
        gm_l2 = t76;
        uint64_t t77 = gm_l2;
        gm_b16_8 t78 = gm_f_make_fill_6j075c3_sso7d0d((void *)NULL, cx, NULL, t77, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kraveji4d7i)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t78;
        gm_l5 = ((uint64_t)0ULL);
        uint64_t t79 = gm_l2;
        gm_l4 = t79;
        {
            for (;;) {
                uint64_t t81 = gm_l5;
                uint64_t t82 = gm_l4;
                uint8_t t83 = (t81 < t82);
                if (!t83) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t84 = gm_l5;
                            gm_l6 = t84;
                            void * t85 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t87 = gm_l6;
                            if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_src7svim2n95chf, 43, 21);
                            void * t88 = gm_l0;
                            void * t89 = GM_LD(void *, (((uint8_t *)t88) + 8));
                            uint64_t t90 = GM_LD(uint64_t, ((((uint8_t *)t88) + 8) + 8));
                            uint64_t t91 = gm_l6;
                            if ((uintptr_t)t91 >= (uintptr_t)(t90)) gm_trap_index((uintptr_t)t91, t90, gm_src7svim2n95chf, 43, 31);
                            uint64_t t92 = GM_LD(uint64_t, ((((uint8_t *)t89) + (uintptr_t)t91 * 112) + 56));
                            void * t93 = gm_l0;
                            void * t94 = GM_LD(void *, (((uint8_t *)t93) + 8));
                            uint64_t t95 = GM_LD(uint64_t, ((((uint8_t *)t93) + 8) + 8));
                            uint64_t t96 = gm_l6;
                            if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_src7svim2n95chf, 43, 54);
                            uint64_t t97 = GM_LD(uint64_t, (((((uint8_t *)t94) + (uintptr_t)t96 * 112) + 16) + 8));
                            uint64_t t98 = (uint64_t)t97;
                            uint64_t t99 = (t92 > t98 ? t92 : t98);
                            uint8_t t100 = (t99 > ((uint64_t)0ULL));
                            GM_ST(uint8_t, (((uint8_t *)t85) + (uintptr_t)t87 * 1), t100);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 43, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t101 = gm_l5;
                uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t102;
            }
        }
gm_lb1:;
        void * t103 = gm_l0;
        gm_b16_8 t104 = GM_LD(gm_b16_8, (((uint8_t *)t103) + 64));
        gm_l7 = t104;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t106 = gm_l8;
                uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t108 = (t106 < t107);
                if (!t108) {
                    goto gm_lb6;
                }
                {
                    void * t109 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t111 = gm_l8;
                    {
                        {
                            gm_tb31k5l794t7p t112 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t109) + (uintptr_t)t111 * 16));
                            gm_l9 = t112;
                            uint32_t t113 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                            uint8_t t114 = (!(t113 == ((uint32_t)4294967295ULL)));
                            if (t114) {
                                void * t115 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint32_t t117 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                if ((uintptr_t)t117 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t117, t116, gm_src7svim2n95chf, 44, 52);
                                GM_ST(uint8_t, (((uint8_t *)t115) + (uintptr_t)t117 * 1), ((uint8_t)1));
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 44, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t118 = gm_l8;
                uint64_t t119 = (uint64_t)((uint64_t)t118 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t119;
            }
        }
gm_lb6:;
    }
    {
        uint64_t t120 = gm_l2;
        gm_b16_8 t121 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t120, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ka4u36tp38m)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t121;
        gm_l11 = ((uint32_t)0ULL);
        gm_l13 = ((uint64_t)0ULL);
        uint64_t t122 = gm_l2;
        gm_l12 = t122;
        {
            for (;;) {
                uint64_t t124 = gm_l13;
                uint64_t t125 = gm_l12;
                uint8_t t126 = (t124 < t125);
                if (!t126) {
                    goto gm_lb11;
                }
                {
                    {
                        {
                            uint64_t t127 = gm_l13;
                            gm_l14 = t127;
                            void * t128 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t130 = gm_l14;
                            if ((uintptr_t)t130 >= (uintptr_t)(t129)) gm_trap_index((uintptr_t)t130, t129, gm_src7svim2n95chf, 48, 16);
                            uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)t128) + (uintptr_t)t130 * 1));
                            uint8_t t132 = (uint8_t)!t131;
                            if (t132) {
                                goto gm_lb13;
                            }
                            uint32_t t133 = gm_l11;
                            uint32_t r134; bool o135 = __builtin_add_overflow(t133, ((uint32_t)1ULL), &r134);
                            if (o135) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 49, 9);
                            uint32_t t136 = r134;
                            gm_l11 = t136;
                            void * t137 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t139 = gm_l14;
                            if ((uintptr_t)t139 >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)t139, t138, gm_src7svim2n95chf, 50, 9);
                            uint32_t t140 = gm_l11;
                            GM_ST(uint32_t, (((uint8_t *)t137) + (uintptr_t)t139 * 4), t140);
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 47, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t141 = gm_l13;
                uint64_t t142 = (uint64_t)((uint64_t)t141 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t142;
            }
        }
gm_lb11:;
        uint64_t t143 = gm_l2;
        gm_b16_8 t144 = gm_f_make_fill_e6rv4na_sso7d0d((void *)NULL, cx, NULL, t143, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k9ejei69efl)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t144;
        uint64_t t145 = gm_l2;
        gm_b16_8 t146 = gm_f_make_fill_e6rv4na_sso7d0d((void *)NULL, cx, NULL, t145, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k4gec7eqdhb)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t146;
        uint32_t t147 = gm_l11;
        uint64_t t148 = (uint64_t)t147;
        uint64_t r149; bool o150 = __builtin_mul_overflow(((uint64_t)80ULL), t148, &r149);
        if (o150) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 54, 18);
        uint64_t t151 = r149;
        uint64_t r152; bool o153 = __builtin_add_overflow(((uint64_t)72ULL), t151, &r152);
        if (o153) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t154 = r152;
        uint64_t r155; bool o156 = __builtin_add_overflow(t154, ((uint64_t)24ULL), &r155);
        if (o156) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t157 = r155;
        uint64_t r158; bool o159 = __builtin_add_overflow(t157, ((uint64_t)24ULL), &r158);
        if (o159) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t160 = r158;
        uint64_t r161; bool o162 = __builtin_add_overflow(t160, ((uint64_t)80ULL), &r161);
        if (o162) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t163 = r161;
        gm_l17 = t163;
        gm_l18 = ((uint64_t)0ULL);
    }
    {
        uint64_t t164 = gm_l17;
        uint64_t r165; bool o166 = __builtin_add_overflow(((uint64_t)32ULL), t164, &r165);
        if (o166) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 56, 15);
        uint64_t t167 = r165;
        uint64_t r168; bool o169 = __builtin_add_overflow(t167, ((uint64_t)15ULL), &r168);
        if (o169) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 56, 15);
        uint64_t t170 = r168;
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_src7svim2n95chf, 56, 14);
        uint64_t t171 = (uint64_t)(t170 / ((uint64_t)16ULL));
        uint64_t r172; bool o173 = __builtin_mul_overflow(t171, ((uint64_t)16ULL), &r172);
        if (o173) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 56, 14);
        uint64_t t174 = r172;
        gm_l19 = t174;
        gm_tqs5p4n2tq19v t175;
        GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t175 + 1), ((uint8_t)1));
        gm_l20 = t175;
        uint8_t t176 = GM_LD(uint8_t, ((uint8_t *)&gm_l20));
        uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 1));
        gm_t5liq177ejcou t178;
        GM_ST(uint8_t, ((uint8_t *)&t178 + 0), t176);
        GM_ST(uint8_t, ((uint8_t *)&t178 + 1), t177);
        gm_l21 = t178;
        void * t179 = (void *)((uint8_t *)&gm_l21);
        uint64_t t180 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t181;
        GM_ST(void *, (uint8_t *)&t181, (void *)(((uint8_t *)t179 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t181 + 8, (uintptr_t)(t180));
        gm_l22 = t181;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t183 = gm_l23;
                uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                uint8_t t185 = (t183 < t184);
                if (!t185) {
                    goto gm_lb16;
                }
                {
                    void * t186 = GM_LD(void *, ((uint8_t *)&gm_l22));
                    uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint64_t t188 = gm_l23;
                    {
                        {
                            uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)t186) + (uintptr_t)t188 * 1));
                            gm_l24 = t189;
                            gm_l26 = ((uint64_t)0ULL);
                            uint64_t t190 = gm_l2;
                            gm_l25 = t190;
                            {
                                for (;;) {
                                    uint64_t t192 = gm_l26;
                                    uint64_t t193 = gm_l25;
                                    uint8_t t194 = (t192 < t193);
                                    if (!t194) {
                                        goto gm_lb21;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t195 = gm_l26;
                                                gm_l27 = t195;
                                                uint64_t t196 = gm_l27;
                                                uint8_t t197 = gm_f_is_zero_o0op2en(t196);
                                                if (gm_unw.kind) {
                                                    goto gm_ll191;
                                                }
                                                uint8_t t198 = gm_l24;
                                                uint8_t t199 = (!(t197 == t198));
                                                if (t199) {
                                                    goto gm_lb23;
                                                }
                                                void * t200 = gm_l0;
                                                void * t201 = GM_LD(void *, (((uint8_t *)t200) + 8));
                                                uint64_t t202 = GM_LD(uint64_t, ((((uint8_t *)t200) + 8) + 8));
                                                uint64_t t203 = gm_l27;
                                                if ((uintptr_t)t203 >= (uintptr_t)(t202)) gm_trap_index((uintptr_t)t203, t202, gm_src7svim2n95chf, 61, 19);
                                                void * t204 = (void *)(((uint8_t *)t201) + (uintptr_t)t203 * 112);
                                                gm_l28 = t204;
                                                uint64_t t205 = gm_l18;
                                                void * t206 = gm_l28;
                                                uint64_t t207 = GM_LD(uint64_t, (((uint8_t *)t206) + 64));
                                                uint64_t r208; bool o209 = __builtin_add_overflow(t205, t207, &r208);
                                                if (o209) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 62, 19);
                                                uint64_t t210 = r208;
                                                uint64_t x213 = t210;
                                                uint64_t r211 = (uint64_t)(x213 - ((uint64_t)1ULL)); bool o212 = r211 > x213;
                                                if (o212) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 62, 19);
                                                uint64_t t214 = r211;
                                                void * t215 = gm_l28;
                                                uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)t215) + 64));
                                                if (t216 == 0) gm_trap("division by zero", gm_src7svim2n95chf, 62, 18);
                                                uint64_t t217 = (uint64_t)(t214 / t216);
                                                void * t218 = gm_l28;
                                                uint64_t t219 = GM_LD(uint64_t, (((uint8_t *)t218) + 64));
                                                uint64_t r220; bool o221 = __builtin_mul_overflow(t217, t219, &r220);
                                                if (o221) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 62, 18);
                                                uint64_t t222 = r220;
                                                gm_l18 = t222;
                                                void * t223 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                uint64_t t225 = gm_l27;
                                                if ((uintptr_t)t225 >= (uintptr_t)(t224)) gm_trap_index((uintptr_t)t225, t224, gm_src7svim2n95chf, 63, 13);
                                                uint64_t t226 = gm_l18;
                                                GM_ST(uint64_t, (((uint8_t *)t223) + (uintptr_t)t225 * 8), t226);
                                                void * t227 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                uint64_t t229 = gm_l27;
                                                if ((uintptr_t)t229 >= (uintptr_t)(t228)) gm_trap_index((uintptr_t)t229, t228, gm_src7svim2n95chf, 64, 13);
                                                uint8_t t230 = gm_l24;
                                                if (t230) {
                                                    gm_l75 = ((uint64_t)0ULL);
                                                } else {
                                                    uint64_t t231 = gm_l19;
                                                    uint64_t t232 = gm_l18;
                                                    uint64_t r233; bool o234 = __builtin_add_overflow(t231, t232, &r233);
                                                    if (o234) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 64, 41);
                                                    uint64_t t235 = r233;
                                                    gm_l75 = t235;
                                                }
                                                uint64_t t236 = gm_l75;
                                                GM_ST(uint64_t, (((uint8_t *)t227) + (uintptr_t)t229 * 8), t236);
                                                uint64_t t237 = gm_l18;
                                                void * t238 = gm_l28;
                                                uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)t238) + 56));
                                                void * t240 = gm_l28;
                                                uint64_t t241 = GM_LD(uint64_t, ((((uint8_t *)t240) + 16) + 8));
                                                uint64_t t242 = (uint64_t)t241;
                                                uint64_t t243 = (t239 > t242 ? t239 : t242);
                                                uint64_t r244; bool o245 = __builtin_add_overflow(t237, t243, &r244);
                                                if (o245) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 65, 13);
                                                uint64_t t246 = r244;
                                                gm_l18 = t246;
                                                goto gm_lb24;
                                            }
gm_lb25:;
                                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 59, 9);
                                        }
gm_lb24:;
                                    }
gm_lb23:;
                                    uint64_t t247 = gm_l26;
                                    uint64_t t248 = (uint64_t)((uint64_t)t247 + (uint64_t)((uint64_t)1ULL));
                                    gm_l26 = t248;
                                }
                            }
                            goto gm_ls249;
gm_ll191:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb21; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                            }
                            goto gm_ll182;
gm_ls249:;
gm_lb21:;
                            goto gm_lb19;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 58, 5);
                    }
gm_lb19:;
                }
gm_lb18:;
                uint64_t t250 = gm_l23;
                uint64_t t251 = (uint64_t)((uint64_t)t250 + (uint64_t)((uint64_t)1ULL));
                gm_l23 = t251;
            }
        }
        goto gm_ls252;
gm_ll182:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        }
        goto gm_lad;
gm_ls252:;
gm_lb16:;
    }
    {
        uint64_t t253 = gm_l18;
        gm_l29 = t253;
        gm_l30 = ((uint64_t)0ULL);
        gm_l32 = ((uint64_t)0ULL);
        uint64_t t254 = gm_l2;
        gm_l31 = t254;
        {
            for (;;) {
                uint64_t t256 = gm_l32;
                uint64_t t257 = gm_l31;
                uint8_t t258 = (t256 < t257);
                if (!t258) {
                    goto gm_lb26;
                }
                {
                    {
                        {
                            uint64_t t259 = gm_l32;
                            gm_l33 = t259;
                            uint64_t t260 = gm_l33;
                            uint8_t t261 = gm_f_is_zero_o0op2en(t260);
                            if (gm_unw.kind) {
                                goto gm_ll255;
                            }
                            uint8_t t262 = (uint8_t)!t261;
                            if (t262) {
                                uint64_t t263 = gm_l30;
                                void * t264 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t266 = gm_l33;
                                if ((uintptr_t)t266 >= (uintptr_t)(t265)) gm_trap_index((uintptr_t)t266, t265, gm_src7svim2n95chf, 70, 59);
                                uint64_t t267 = GM_LD(uint64_t, (((uint8_t *)t264) + (uintptr_t)t266 * 8));
                                void * t268 = gm_l0;
                                void * t269 = GM_LD(void *, (((uint8_t *)t268) + 8));
                                uint64_t t270 = GM_LD(uint64_t, ((((uint8_t *)t268) + 8) + 8));
                                uint64_t t271 = gm_l33;
                                if ((uintptr_t)t271 >= (uintptr_t)(t270)) gm_trap_index((uintptr_t)t271, t270, gm_src7svim2n95chf, 70, 74);
                                uint64_t t272 = GM_LD(uint64_t, (((((uint8_t *)t269) + (uintptr_t)t271 * 112) + 16) + 8));
                                uint64_t t273 = (uint64_t)t272;
                                uint64_t r274; bool o275 = __builtin_add_overflow(t267, t273, &r274);
                                if (o275) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 70, 59);
                                uint64_t t276 = r274;
                                uint64_t t277 = (t263 > t276 ? t263 : t276);
                                gm_l30 = t277;
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 70, 5);
                    }
gm_lb29:;
                }
gm_lb28:;
                uint64_t t278 = gm_l32;
                uint64_t t279 = (uint64_t)((uint64_t)t278 + (uint64_t)((uint64_t)1ULL));
                gm_l32 = t279;
            }
        }
        goto gm_ls280;
gm_ll255:;
        if (gm_unw.frame == &F.h && gm_unw.label == 5) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb26; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb28; }
        }
        goto gm_lad;
gm_ls280:;
gm_lb26:;
        gm_trqfvmjtt4sij t281;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t281, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l34 = t281;
        gm_trqfvmjtt4sij t282;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t282, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l35 = t282;
        void * t283 = (void *)((uint8_t *)&F.l35);
        gm_b0_1 t284 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t283, ((uint8_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti1pf1a08scv7 t285;
        gm_f_hash_map_cuh4fs9_sso7d0d((void *)&t285, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l36 = t285;
        void * t286 = gm_l0;
        uint64_t t287 = GM_LD(uint64_t, ((((uint8_t *)t286) + 48) + 8));
        gm_b16_8 t288 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t287, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k9t763nmkvm)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l37 = t288;
        gm_l38 = ((uint32_t)0ULL);
        gm_tnvjvq9sj1ue3 t289;
        for (size_t i290 = 0; i290 < 3; i290++) GM_ST(uint32_t, (uint8_t *)&t289 + i290 * 4, ((uint32_t)0ULL));
        gm_l39 = t289;
        gm_l41 = ((uint64_t)0ULL);
        gm_l40 = ((uint64_t)3ULL);
        {
            for (;;) {
                uint64_t t292 = gm_l41;
                uint64_t t293 = gm_l40;
                uint8_t t294 = (t292 < t293);
                if (!t294) {
                    goto gm_lb31;
                }
                {
                    {
                        {
                            uint64_t t295 = gm_l41;
                            gm_l42 = t295;
                            void * t296 = gm_l0;
                            gm_b16_8 t297 = GM_LD(gm_b16_8, (((uint8_t *)t296) + 48));
                            gm_l43 = t297;
                            gm_l44 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t299 = gm_l44;
                                    uint64_t t300 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                    uint8_t t301 = (t299 < t300);
                                    if (!t301) {
                                        goto gm_lb36;
                                    }
                                    {
                                        {
                                            uint64_t t302 = gm_l44;
                                            void * t303 = GM_LD(void *, ((uint8_t *)&gm_l43));
                                            uint64_t t304 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                            uint64_t t305 = gm_l44;
                                            gm_t72botj6mlufl t306 = GM_LD(gm_t72botj6mlufl, (((uint8_t *)t303) + (uintptr_t)t305 * 56));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l76 + 0), t302);
                                            GM_ST(gm_t72botj6mlufl, ((uint8_t *)&gm_l76 + 8), t306);
                                        }
                                        {
                                            {
                                                uint64_t t307 = GM_LD(uint64_t, ((uint8_t *)&gm_l76));
                                                gm_l45 = t307;
                                                memmove(((uint8_t *)&F.l46), (((uint8_t *)&gm_l76) + 8), 56);
                                                void * t308 = gm_l0;
                                                void * t309 = GM_LD(void *, (((uint8_t *)t308) + 64));
                                                uint64_t t310 = GM_LD(uint64_t, ((((uint8_t *)t308) + 64) + 8));
                                                uint64_t t311 = gm_l45;
                                                if ((uintptr_t)t311 >= (uintptr_t)(t310)) gm_trap_index((uintptr_t)t311, t310, gm_src7svim2n95chf, 82, 18);
                                                gm_tb31k5l794t7p t312 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t309) + (uintptr_t)t311 * 16));
                                                gm_l47 = t312;
                                                uint32_t t313 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                uint8_t t314 = ((t313 == ((uint32_t)4294967295ULL)));
                                                if (t314) {
                                                    gm_l77 = ((uint64_t)2ULL);
                                                } else {
                                                    uint8_t t315 = GM_LD(uint8_t, (((uint8_t *)&F.l46) + 24));
                                                    if (t315) {
                                                        gm_l78 = ((uint64_t)1ULL);
                                                    } else {
                                                        gm_l78 = ((uint64_t)0ULL);
                                                    }
                                                    uint64_t t316 = gm_l78;
                                                    gm_l77 = t316;
                                                }
                                                uint64_t t317 = gm_l77;
                                                uint64_t t318 = gm_l42;
                                                uint8_t t319 = (!(t317 == t318));
                                                if (t319) {
                                                    goto gm_lb38;
                                                }
                                                void * t320 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t321 = GM_LD(uint64_t, (((uint8_t *)&F.l35) + 8));
                                                uint64_t t322 = (uint64_t)t321;
                                                gm_b0_1 t323 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t320, t322, ((uint64_t)4ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll298;
                                                }
                                                {
                                                    {
                                                        uint64_t t324 = gm_l42;
                                                        uint8_t t325 = ((t324 == ((uint64_t)0ULL)));
                                                        if (!t325) {
                                                            goto gm_lb42;
                                                        }
                                                        uint32_t t326 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                        uint8_t t327 = (!(t326 == ((uint32_t)0ULL)));
                                                        if (t327) {
                                                            gm_l79 = ((uint8_t)1);
                                                        } else {
                                                            uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)&F.l46) + 8));
                                                            uint8_t t329 = ((t328 == ((uint64_t)0ULL)));
                                                            gm_l79 = t329;
                                                        }
                                                        uint8_t t330 = gm_l79;
                                                        if (!t330) {
                                                            goto gm_lb42;
                                                        }
                                                        void * t331 = (void *)((uint8_t *)&F.l35);
                                                        uint64_t t332 = gm_l45;
                                                        gm_t4ce0jd3tdro4 t333;
                                                        GM_ST(uint64_t, ((uint8_t *)&t333 + 0), t332);
                                                        gm_b0_1 t334 = gm_f_write_45n6i3r_sso7d0d((void *)NULL, cx, NULL, t331, t333);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll298;
                                                        }
                                                        goto gm_lb41;
                                                    }
gm_lb42:;
                                                    void * t335 = (void *)((uint8_t *)&F.l35);
                                                    gm_b0_1 t336 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t335, ((uint8_t)95ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll298;
                                                    }
                                                    void * t337 = (void *)((uint8_t *)&F.l35);
                                                    gm_b16_8 t338 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                    gm_b0_1 t339 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t337, t338);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll298;
                                                    }
                                                    uint64_t t340 = gm_l42;
                                                    uint8_t t341 = ((t340 == ((uint64_t)0ULL)));
                                                    if (t341) {
                                                        void * t342 = (void *)((uint8_t *)&F.l36);
                                                        gm_b16_8 t343 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                        gm_tqs5p4n2tq19v t344 = gm_f_get_p217beu(t342, t343);
                                                        gm_l81 = t344;
                                                        {
                                                            {
                                                                uint8_t t345 = (uint8_t)((((uint8_t *)&gm_l81))[1] != 0);
                                                                if (t345) {
                                                                    goto gm_lb44;
                                                                }
                                                                gm_l80 = ((uint8_t)0);
                                                                goto gm_lb43;
                                                            }
gm_lb44:;
                                                            {
                                                                gm_l80 = ((uint8_t)1);
                                                                goto gm_lb43;
                                                            }
gm_lb45:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 90, 24);
                                                        }
gm_lb43:;
                                                        uint8_t t346 = gm_l80;
                                                        if (t346) {
                                                            void * t347 = (void *)((uint8_t *)&F.l35);
                                                            uint64_t t348 = gm_l45;
                                                            gm_t4ce0jd3tdro4 t349;
                                                            GM_ST(uint64_t, ((uint8_t *)&t349 + 0), t348);
                                                            gm_b0_1 t350 = gm_f_write_llnllse_sso7d0d((void *)NULL, cx, NULL, t347, t349);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll298;
                                                            }
                                                        }
                                                        void * t351 = (void *)((uint8_t *)&F.l36);
                                                        gm_b16_8 t352 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                        gm_b0_1 t353 = gm_f_put_5c6qgui_sso7d0d((void *)NULL, cx, NULL, t351, t352, ((uint8_t)1));
                                                        if (gm_unw.kind) {
                                                            goto gm_ll298;
                                                        }
                                                    }
                                                    void * t354 = (void *)((uint8_t *)&F.l35);
                                                    gm_b0_1 t355 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t354, ((uint8_t)0ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll298;
                                                    }
                                                }
gm_lb41:;
                                                void * t356 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t357 = gm_l42;
                                                uint8_t t358 = ((t357 == ((uint64_t)2ULL)));
                                                if (t358) {
                                                    gm_l82 = ((uint8_t)0ULL);
                                                } else {
                                                    gm_l82 = ((uint8_t)14ULL);
                                                }
                                                uint8_t t359 = gm_l82;
                                                uint64_t t360 = gm_l42;
                                                uint8_t t361 = ((t360 == ((uint64_t)0ULL)));
                                                if (t361) {
                                                    gm_l83 = ((uint8_t)0ULL);
                                                } else {
                                                    gm_l83 = ((uint8_t)1ULL);
                                                }
                                                uint8_t t362 = gm_l83;
                                                uint8_t t363 = (uint8_t)(t359 | t362);
                                                gm_b0_1 t364 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t356, t363);
                                                if (gm_unw.kind) {
                                                    goto gm_ll298;
                                                }
                                                void * t365 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t366 = gm_l42;
                                                uint8_t t367 = ((t366 == ((uint64_t)2ULL)));
                                                if (t367) {
                                                    gm_l84 = ((uint8_t)0ULL);
                                                } else {
                                                    void * t368 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                                    uint64_t t369 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                    uint32_t t370 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                    if ((uintptr_t)t370 >= (uintptr_t)(t369)) gm_trap_index((uintptr_t)t370, t369, gm_src7svim2n95chf, 96, 49);
                                                    uint32_t t371 = GM_LD(uint32_t, (((uint8_t *)t368) + (uintptr_t)t370 * 4));
                                                    if (!((uint64_t)(t371) <= 255ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 96, 49);
                                                    uint8_t t372 = (uint8_t)t371;
                                                    gm_l84 = t372;
                                                }
                                                uint8_t t373 = gm_l84;
                                                gm_b0_1 t374 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t365, t373);
                                                if (gm_unw.kind) {
                                                    goto gm_ll298;
                                                }
                                                void * t375 = (void *)((uint8_t *)&F.l34);
                                                gm_b0_1 t376 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t375, ((uint64_t)0ULL), ((uint64_t)2ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll298;
                                                }
                                                void * t377 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t378 = gm_l42;
                                                uint8_t t379 = ((t378 == ((uint64_t)2ULL)));
                                                if (t379) {
                                                    gm_l85 = ((uint64_t)0ULL);
                                                } else {
                                                    void * t380 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint32_t t382 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                    if ((uintptr_t)t382 >= (uintptr_t)(t381)) gm_trap_index((uintptr_t)t382, t381, gm_src7svim2n95chf, 98, 54);
                                                    uint64_t t383 = GM_LD(uint64_t, (((uint8_t *)t380) + (uintptr_t)t382 * 8));
                                                    uint64_t t384 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                                    uint64_t r385; bool o386 = __builtin_add_overflow(t383, t384, &r385);
                                                    if (o386) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 98, 54);
                                                    uint64_t t387 = r385;
                                                    gm_l85 = t387;
                                                }
                                                uint64_t t388 = gm_l85;
                                                gm_b0_1 t389 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t377, t388, ((uint64_t)8ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll298;
                                                }
                                                void * t390 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                uint64_t t391 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                uint64_t t392 = gm_l45;
                                                if ((uintptr_t)t392 >= (uintptr_t)(t391)) gm_trap_index((uintptr_t)t392, t391, gm_src7svim2n95chf, 99, 13);
                                                uint32_t t393 = gm_l38;
                                                GM_ST(uint32_t, (((uint8_t *)t390) + (uintptr_t)t392 * 4), t393);
                                                uint32_t t394 = gm_l38;
                                                uint32_t r395; bool o396 = __builtin_add_overflow(t394, ((uint32_t)1ULL), &r395);
                                                if (o396) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 100, 13);
                                                uint32_t t397 = r395;
                                                gm_l38 = t397;
                                                goto gm_lb39;
                                            }
gm_lb40:;
                                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 81, 9);
                                        }
gm_lb39:;
                                    }
gm_lb38:;
                                    uint64_t t398 = gm_l44;
                                    uint64_t t399 = (uint64_t)((uint64_t)t398 + (uint64_t)((uint64_t)1ULL));
                                    gm_l44 = t399;
                                }
                            }
                            goto gm_ls400;
gm_ll298:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb36; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb38; }
                            }
                            goto gm_ll291;
gm_ls400:;
gm_lb36:;
                            uint64_t t401 = gm_l42;
                            uint32_t t402 = gm_l38;
                            GM_ST(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)t401 * 4), t402);
                            goto gm_lb34;
                        }
gm_lb35:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 80, 5);
                    }
gm_lb34:;
                }
gm_lb33:;
                uint64_t t403 = gm_l41;
                uint64_t t404 = (uint64_t)((uint64_t)t403 + (uint64_t)((uint64_t)1ULL));
                gm_l41 = t404;
            }
        }
        goto gm_ls405;
gm_ll291:;
        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb31; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb33; }
        }
        goto gm_lad;
gm_ls405:;
gm_lb31:;
    }
    {
        gm_trqfvmjtt4sij t406;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t406, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l48 = t406;
        uint64_t t407 = gm_l2;
        gm_b16_8 t408 = gm_f_make_fill_e6rv4na_sso7d0d((void *)NULL, cx, NULL, t407, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_knq4uqgsr5j)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l49 = t408;
        uint64_t t409 = gm_l2;
        gm_b16_8 t410 = gm_f_make_fill_e6rv4na_sso7d0d((void *)NULL, cx, NULL, t409, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ksrcgic061n)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l50 = t410;
        uint64_t t411 = gm_l19;
        uint64_t t412 = gm_l30;
        uint64_t r413; bool o414 = __builtin_add_overflow(t411, t412, &r413);
        if (o414) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 108, 19);
        uint64_t t415 = r413;
        uint64_t r416; bool o417 = __builtin_add_overflow(t415, ((uint64_t)7ULL), &r416);
        if (o417) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 108, 19);
        uint64_t t418 = r416;
        if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_src7svim2n95chf, 108, 18);
        uint64_t t419 = (uint64_t)(t418 / ((uint64_t)8ULL));
        uint64_t r420; bool o421 = __builtin_mul_overflow(t419, ((uint64_t)8ULL), &r420);
        if (o421) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 108, 18);
        uint64_t t422 = r420;
        gm_l51 = t422;
        gm_l53 = ((uint64_t)0ULL);
        uint64_t t423 = gm_l2;
        gm_l52 = t423;
        {
            for (;;) {
                uint64_t t425 = gm_l53;
                uint64_t t426 = gm_l52;
                uint8_t t427 = (t425 < t426);
                if (!t427) {
                    goto gm_lb46;
                }
                {
                    {
                        {
                            uint64_t t428 = gm_l53;
                            F.l54 = t428;
                            void * t429 = gm_l0;
                            void * t430 = GM_LD(void *, (((uint8_t *)t429) + 8));
                            uint64_t t431 = GM_LD(uint64_t, ((((uint8_t *)t429) + 8) + 8));
                            uint64_t t432 = F.l54;
                            if ((uintptr_t)t432 >= (uintptr_t)(t431)) gm_trap_index((uintptr_t)t432, t431, gm_src7svim2n95chf, 110, 15);
                            void * t433 = (void *)(((uint8_t *)t430) + (uintptr_t)t432 * 112);
                            F.l55 = t433;
                            void * t434 = GM_LD(void *, ((uint8_t *)&gm_l49));
                            uint64_t t435 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                            uint64_t t436 = F.l54;
                            if ((uintptr_t)t436 >= (uintptr_t)(t435)) gm_trap_index((uintptr_t)t436, t435, gm_src7svim2n95chf, 111, 9);
                            uint64_t t437 = gm_l51;
                            uint64_t t438 = GM_LD(uint64_t, (((uint8_t *)&F.l48) + 8));
                            uint64_t t439 = (uint64_t)t438;
                            uint64_t r440; bool o441 = __builtin_add_overflow(t437, t439, &r440);
                            if (o441) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 111, 21);
                            uint64_t t442 = r440;
                            GM_ST(uint64_t, (((uint8_t *)t434) + (uintptr_t)t436 * 8), t442);
                            void * t443 = F.l55;
                            uint64_t t444 = GM_LD(uint64_t, ((((uint8_t *)t443) + 72) + 8));
                            gm_l56 = t444;
                            {
                                for (;;) {
                                    uint64_t t446 = gm_l56;
                                    uint8_t t447 = (t446 > ((uint64_t)0ULL));
                                    if (!t447) {
                                        goto gm_lb51;
                                    }
                                    {
                                        uint64_t t448 = gm_l56;
                                        uint64_t x451 = t448;
                                        uint64_t r449 = (uint64_t)(x451 - ((uint64_t)1ULL)); bool o450 = r449 > x451;
                                        if (o450) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 114, 13);
                                        uint64_t t452 = r449;
                                        gm_l56 = t452;
                                        void * t453 = F.l55;
                                        void * t454 = GM_LD(void *, (((uint8_t *)t453) + 72));
                                        uint64_t t455 = GM_LD(uint64_t, ((((uint8_t *)t453) + 72) + 8));
                                        uint64_t t456 = gm_l56;
                                        if ((uintptr_t)t456 >= (uintptr_t)(t455)) gm_trap_index((uintptr_t)t456, t455, gm_src7svim2n95chf, 115, 19);
                                        void * t457 = (void *)(((uint8_t *)t454) + (uintptr_t)t456 * 32);
                                        F.l57 = t457;
                                        gm_closure t458 = ((gm_closure){(void *)gm_f_put_reloc_mhutqsd, (void *)&F.h, cx});
                                        gm_l58 = t458;
                                        gm_closure t459 = ((gm_closure){(void *)gm_f_fill_hhnc55b, (void *)&F.h, cx});
                                        gm_l59 = t459;
                                        void * t460 = F.l57;
                                        gm_t9qkh0rsooc8d t461 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t460) + 8));
                                        uint8_t t462 = GM_LD(uint8_t, (((uint8_t *)&t461) + 0));
                                        uint8_t t463 = (uint8_t)((t462 == ((uint8_t)21ULL)));
                                        gm_t9qkh0rsooc8d t464;
                                        GM_ST(uint8_t, ((uint8_t *)&t464 + 0), ((uint8_t)21ULL));
                                        if (t463) {
                                            gm_closure t465 = gm_l59;
                                            void * t466 = F.l57;
                                            int64_t t467 = GM_LD(int64_t, (((uint8_t *)t466) + 24));
                                            gm_closure t468 = t465;
                                            gm_node *ccx469 = t468.cx;
                                            void * t470 = t468.code;
                                            gm_b0_1 t471;
                                            if (GM_PTR_TAGGED(t470)) {
                                                ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t470))(t467, ((uint64_t)4ULL));
                                            } else {
                                                t471 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t470)(t468.env, ccx469, NULL, t467, ((uint64_t)4ULL));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll445;
                                            }
                                            goto gm_lb53;
                                        }
                                        void * t472 = F.l57;
                                        gm_t9qkh0rsooc8d t473 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t472) + 8));
                                        void * t474 = gm_l0;
                                        gm_t9qkh0rsooc8d t475 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t474));
                                        gm_tm0qiisklbpmb t476 = gm_f_macho_reloc_vtdn52j(t473, t475);
                                        gm_l86 = t476;
                                        uint32_t t477 = GM_LD(uint32_t, ((uint8_t *)&gm_l86));
                                        gm_l60 = t477;
                                        uint8_t t478 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 4));
                                        gm_l61 = t478;
                                        uint32_t t479 = GM_LD(uint32_t, (((uint8_t *)&gm_l86) + 8));
                                        gm_l62 = t479;
                                        void * t480 = F.l57;
                                        uint8_t t481 = GM_LD(uint8_t, (((uint8_t *)t480) + 16));
                                        if (t481) {
                                            gm_closure t482 = gm_l59;
                                            void * t483 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                            uint64_t t484 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            void * t485 = F.l57;
                                            uint32_t t486 = GM_LD(uint32_t, (((uint8_t *)t485) + 12));
                                            if ((uintptr_t)t486 >= (uintptr_t)(t484)) gm_trap_index((uintptr_t)t486, t484, gm_src7svim2n95chf, 133, 22);
                                            uint64_t t487 = GM_LD(uint64_t, (((uint8_t *)t483) + (uintptr_t)t486 * 8));
                                            if (!((uint64_t)(t487) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 133, 22);
                                            int64_t t488 = (int64_t)t487;
                                            void * t489 = F.l57;
                                            int64_t t490 = GM_LD(int64_t, (((uint8_t *)t489) + 24));
                                            int64_t r491; bool o492 = __builtin_add_overflow(t488, t490, &r491);
                                            if (o492) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 133, 22);
                                            int64_t t493 = r491;
                                            gm_closure t494 = t482;
                                            gm_node *ccx495 = t494.cx;
                                            void * t496 = t494.code;
                                            gm_b0_1 t497;
                                            if (GM_PTR_TAGGED(t496)) {
                                                ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t496))(t493, ((uint64_t)8ULL));
                                            } else {
                                                t497 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t496)(t494.env, ccx495, NULL, t493, ((uint64_t)8ULL));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll445;
                                            }
                                            gm_closure t498 = gm_l58;
                                            void * t499 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                            uint64_t t500 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                            void * t501 = F.l57;
                                            uint32_t t502 = GM_LD(uint32_t, (((uint8_t *)t501) + 12));
                                            if ((uintptr_t)t502 >= (uintptr_t)(t500)) gm_trap_index((uintptr_t)t502, t500, gm_src7svim2n95chf, 134, 27);
                                            uint32_t t503 = GM_LD(uint32_t, (((uint8_t *)t499) + (uintptr_t)t502 * 4));
                                            uint32_t t504 = gm_l60;
                                            uint8_t t505 = gm_l61;
                                            uint32_t t506 = gm_l62;
                                            gm_closure t507 = t498;
                                            gm_node *ccx508 = t507.cx;
                                            gm_node cn509; { gm_node *f = gm_find(cx, 587034433); if (f) { cn509 = *f; cn509.next = ccx508; ccx508 = &cn509; } }
                                            void * t510 = t507.code;
                                            gm_b0_1 t511;
                                            if (GM_PTR_TAGGED(t510)) {
                                                ((void (*)(uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))GM_PTR_UNTAG(t510))(t503, t504, t505, t506, ((uint8_t)0));
                                            } else {
                                                t511 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))t510)(t507.env, ccx508, NULL, t503, t504, t505, t506, ((uint8_t)0));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll445;
                                            }
                                            goto gm_lb53;
                                        }
                                        void * t512 = F.l57;
                                        gm_t9qkh0rsooc8d t513 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t512) + 8));
                                        uint8_t t514 = GM_LD(uint8_t, (((uint8_t *)&t513) + 0));
                                        uint8_t t515 = (uint8_t)((t514 == ((uint8_t)20ULL)));
                                        gm_t9qkh0rsooc8d t516;
                                        GM_ST(uint8_t, ((uint8_t *)&t516 + 0), ((uint8_t)20ULL));
                                        if (t515) {
                                            gm_closure t517 = gm_l59;
                                            void * t518 = F.l57;
                                            int64_t t519 = GM_LD(int64_t, (((uint8_t *)t518) + 24));
                                            gm_closure t520 = t517;
                                            gm_node *ccx521 = t520.cx;
                                            void * t522 = t520.code;
                                            gm_b0_1 t523;
                                            if (GM_PTR_TAGGED(t522)) {
                                                ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t522))(t519, ((uint64_t)8ULL));
                                            } else {
                                                t523 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t522)(t520.env, ccx521, NULL, t519, ((uint64_t)8ULL));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll445;
                                            }
                                        } else {
                                            uint8_t t524 = gm_l1;
                                            uint8_t t525 = (uint8_t)!t524;
                                            if (t525) {
                                                gm_closure t526 = gm_l59;
                                                void * t527 = F.l57;
                                                int64_t t528 = GM_LD(int64_t, (((uint8_t *)t527) + 24));
                                                int64_t r529; bool o530 = __builtin_add_overflow(t528, ((int64_t)4LL), &r529);
                                                if (o530) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 137, 76);
                                                int64_t t531 = r529;
                                                gm_closure t532 = t526;
                                                gm_node *ccx533 = t532.cx;
                                                void * t534 = t532.code;
                                                gm_b0_1 t535;
                                                if (GM_PTR_TAGGED(t534)) {
                                                    ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t534))(t531, ((uint64_t)4ULL));
                                                } else {
                                                    t535 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t534)(t532.env, ccx533, NULL, t531, ((uint64_t)4ULL));
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll445;
                                                }
                                            }
                                        }
                                        {
                                            {
                                                uint8_t t536 = gm_l1;
                                                if (!t536) {
                                                    goto gm_lb55;
                                                }
                                                void * t537 = F.l57;
                                                gm_t9qkh0rsooc8d t538 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t537) + 8));
                                                uint8_t t539 = GM_LD(uint8_t, (((uint8_t *)&t538) + 0));
                                                uint8_t t540 = (uint8_t)(!(t539 == ((uint8_t)20ULL)));
                                                if (!t540) {
                                                    goto gm_lb55;
                                                }
                                                void * t541 = F.l57;
                                                int64_t t542 = GM_LD(int64_t, (((uint8_t *)t541) + 24));
                                                uint8_t t543 = (!(t542 == ((int64_t)0LL)));
                                                if (!t543) {
                                                    goto gm_lb55;
                                                }
                                                void * t544 = F.l57;
                                                int64_t t545 = GM_LD(int64_t, (((uint8_t *)t544) + 24));
                                                uint8_t t546 = (t545 >= ((int64_t)-8388608LL));
                                                gm_t9qkh0rsooc8d t547;
                                                GM_ST(uint8_t, ((uint8_t *)&t547 + 0), ((uint8_t)20ULL));
                                                if (t546) {
                                                    void * t548 = F.l57;
                                                    int64_t t549 = GM_LD(int64_t, (((uint8_t *)t548) + 24));
                                                    uint8_t t550 = (t549 < ((int64_t)8388608LL));
                                                    gm_l87 = t550;
                                                } else {
                                                    gm_l87 = ((uint8_t)0);
                                                }
                                                uint8_t t551 = gm_l87;
                                                gm_f_insist_vokri9m(t551);
                                                gm_closure t552 = gm_l58;
                                                void * t553 = F.l57;
                                                int64_t t554 = GM_LD(int64_t, (((uint8_t *)t553) + 24));
                                                uint64_t t555;
                                                memset(&t555, 0, sizeof t555); memcpy(&t555, ((uint8_t *)&t554), sizeof t555 < 8 ? sizeof t555 : 8);
                                                uint64_t t556 = (uint64_t)(t555 & ((uint64_t)16777215ULL));
                                                if (!((uint64_t)(t556) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 140, 27);
                                                uint32_t t557 = (uint32_t)t556;
                                                gm_closure t558 = t552;
                                                gm_node *ccx559 = t558.cx;
                                                gm_node cn560; { gm_node *f = gm_find(cx, 587034433); if (f) { cn560 = *f; cn560.next = ccx559; ccx559 = &cn560; } }
                                                void * t561 = t558.code;
                                                gm_b0_1 t562;
                                                if (GM_PTR_TAGGED(t561)) {
                                                    ((void (*)(uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))GM_PTR_UNTAG(t561))(t557, ((uint32_t)10ULL), ((uint8_t)0), ((uint32_t)2ULL), ((uint8_t)0));
                                                } else {
                                                    t562 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))t561)(t558.env, ccx559, NULL, t557, ((uint32_t)10ULL), ((uint8_t)0), ((uint32_t)2ULL), ((uint8_t)0));
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll445;
                                                }
                                                goto gm_lb54;
                                            }
gm_lb55:;
                                        }
gm_lb54:;
                                        gm_closure t563 = gm_l58;
                                        void * t564 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                        uint64_t t565 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                        void * t566 = F.l57;
                                        uint32_t t567 = GM_LD(uint32_t, (((uint8_t *)t566) + 12));
                                        if ((uintptr_t)t567 >= (uintptr_t)(t565)) gm_trap_index((uintptr_t)t567, t565, gm_src7svim2n95chf, 142, 23);
                                        uint32_t t568 = GM_LD(uint32_t, (((uint8_t *)t564) + (uintptr_t)t567 * 4));
                                        uint32_t t569 = gm_l60;
                                        uint8_t t570 = gm_l61;
                                        uint32_t t571 = gm_l62;
                                        gm_closure t572 = t563;
                                        gm_node *ccx573 = t572.cx;
                                        gm_node cn574; { gm_node *f = gm_find(cx, 587034433); if (f) { cn574 = *f; cn574.next = ccx573; ccx573 = &cn574; } }
                                        void * t575 = t572.code;
                                        gm_b0_1 t576;
                                        if (GM_PTR_TAGGED(t575)) {
                                            ((void (*)(uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))GM_PTR_UNTAG(t575))(t568, t569, t570, t571, ((uint8_t)1));
                                        } else {
                                            t576 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))t575)(t572.env, ccx573, NULL, t568, t569, t570, t571, ((uint8_t)1));
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll445;
                                        }
                                    }
gm_lb53:;
                                }
                            }
                            goto gm_ls577;
gm_ll445:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb51; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb53; }
                            }
                            goto gm_ll424;
gm_ls577:;
gm_lb51:;
                            goto gm_lb49;
                        }
gm_lb50:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 109, 5);
                    }
gm_lb49:;
                }
gm_lb48:;
                uint64_t t578 = gm_l53;
                uint64_t t579 = (uint64_t)((uint64_t)t578 + (uint64_t)((uint64_t)1ULL));
                gm_l53 = t579;
            }
        }
        goto gm_ls580;
gm_ll424:;
        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb46; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb48; }
        }
        goto gm_lad;
gm_ls580:;
gm_lb46:;
    }
    {
        uint64_t t581 = gm_l51;
        uint64_t t582 = GM_LD(uint64_t, (((uint8_t *)&F.l48) + 8));
        uint64_t t583 = (uint64_t)t582;
        uint64_t r584; bool o585 = __builtin_add_overflow(t581, t583, &r584);
        if (o585) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 145, 15);
        uint64_t t586 = r584;
        gm_l63 = t586;
        gm_trqfvmjtt4sij t587;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t587, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l64 = t587;
        gm_closure t588 = ((gm_closure){(void *)gm_f_word_i4e59fq, (void *)&F.h, cx});
        gm_l65 = t588;
        gm_closure t589 = ((gm_closure){(void *)gm_f_long_c9h8d87, (void *)&F.h, cx});
        gm_l66 = t589;
        gm_closure t590 = ((gm_closure){(void *)gm_f_name_6oibfav, (void *)&F.h, cx});
        gm_l67 = t590;
        gm_closure t591 = gm_l65;
        gm_closure t592 = t591;
        gm_node *ccx593 = t592.cx;
        gm_node cn594; { gm_node *f = gm_find(cx, 587034433); if (f) { cn594 = *f; cn594.next = ccx593; ccx593 = &cn594; } }
        void * t595 = t592.code;
        gm_b0_1 t596;
        if (GM_PTR_TAGGED(t595)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t595))(((uint64_t)4277009103ULL));
        } else {
            t596 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t595)(t592.env, ccx593, NULL, ((uint64_t)4277009103ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t597 = gm_l65;
        uint8_t t598 = gm_l1;
        if (t598) {
            gm_l88 = ((uint64_t)16777228ULL);
        } else {
            gm_l88 = ((uint64_t)16777223ULL);
        }
        uint64_t t599 = gm_l88;
        gm_closure t600 = t597;
        gm_node *ccx601 = t600.cx;
        gm_node cn602; { gm_node *f = gm_find(cx, 587034433); if (f) { cn602 = *f; cn602.next = ccx601; ccx601 = &cn602; } }
        void * t603 = t600.code;
        gm_b0_1 t604;
        if (GM_PTR_TAGGED(t603)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t603))(t599);
        } else {
            t604 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t603)(t600.env, ccx601, NULL, t599);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t605 = gm_l65;
        uint8_t t606 = gm_l1;
        if (t606) {
            gm_l89 = ((uint64_t)0ULL);
        } else {
            gm_l89 = ((uint64_t)3ULL);
        }
        uint64_t t607 = gm_l89;
        gm_closure t608 = t605;
        gm_node *ccx609 = t608.cx;
        gm_node cn610; { gm_node *f = gm_find(cx, 587034433); if (f) { cn610 = *f; cn610.next = ccx609; ccx609 = &cn610; } }
        void * t611 = t608.code;
        gm_b0_1 t612;
        if (GM_PTR_TAGGED(t611)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t611))(t607);
        } else {
            t612 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t611)(t608.env, ccx609, NULL, t607);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t613 = gm_l65;
        gm_closure t614 = t613;
        gm_node *ccx615 = t614.cx;
        gm_node cn616; { gm_node *f = gm_find(cx, 587034433); if (f) { cn616 = *f; cn616.next = ccx615; ccx615 = &cn616; } }
        void * t617 = t614.code;
        gm_b0_1 t618;
        if (GM_PTR_TAGGED(t617)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t617))(((uint64_t)1ULL));
        } else {
            t618 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t617)(t614.env, ccx615, NULL, ((uint64_t)1ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t619 = gm_l65;
        gm_closure t620 = t619;
        gm_node *ccx621 = t620.cx;
        gm_node cn622; { gm_node *f = gm_find(cx, 587034433); if (f) { cn622 = *f; cn622.next = ccx621; ccx621 = &cn622; } }
        void * t623 = t620.code;
        gm_b0_1 t624;
        if (GM_PTR_TAGGED(t623)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t623))(((uint64_t)4ULL));
        } else {
            t624 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t623)(t620.env, ccx621, NULL, ((uint64_t)4ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t625 = gm_l65;
        uint64_t t626 = gm_l17;
        gm_closure t627 = t625;
        gm_node *ccx628 = t627.cx;
        gm_node cn629; { gm_node *f = gm_find(cx, 587034433); if (f) { cn629 = *f; cn629.next = ccx628; ccx628 = &cn629; } }
        void * t630 = t627.code;
        gm_b0_1 t631;
        if (GM_PTR_TAGGED(t630)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t630))(t626);
        } else {
            t631 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t630)(t627.env, ccx628, NULL, t626);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t632 = gm_l65;
        gm_closure t633 = t632;
        gm_node *ccx634 = t633.cx;
        gm_node cn635; { gm_node *f = gm_find(cx, 587034433); if (f) { cn635 = *f; cn635.next = ccx634; ccx634 = &cn635; } }
        void * t636 = t633.code;
        gm_b0_1 t637;
        if (GM_PTR_TAGGED(t636)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t636))(((uint64_t)0ULL));
        } else {
            t637 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t636)(t633.env, ccx634, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t638 = gm_l65;
        gm_closure t639 = t638;
        gm_node *ccx640 = t639.cx;
        gm_node cn641; { gm_node *f = gm_find(cx, 587034433); if (f) { cn641 = *f; cn641.next = ccx640; ccx640 = &cn641; } }
        void * t642 = t639.code;
        gm_b0_1 t643;
        if (GM_PTR_TAGGED(t642)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t642))(((uint64_t)0ULL));
        } else {
            t643 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t642)(t639.env, ccx640, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t644 = gm_l65;
        gm_closure t645 = t644;
        gm_node *ccx646 = t645.cx;
        gm_node cn647; { gm_node *f = gm_find(cx, 587034433); if (f) { cn647 = *f; cn647.next = ccx646; ccx646 = &cn647; } }
        void * t648 = t645.code;
        gm_b0_1 t649;
        if (GM_PTR_TAGGED(t648)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t648))(((uint64_t)25ULL));
        } else {
            t649 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t648)(t645.env, ccx646, NULL, ((uint64_t)25ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t650 = gm_l65;
        uint32_t t651 = gm_l11;
        uint64_t t652 = (uint64_t)t651;
        uint64_t r653; bool o654 = __builtin_mul_overflow(((uint64_t)80ULL), t652, &r653);
        if (o654) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 164, 15);
        uint64_t t655 = r653;
        uint64_t r656; bool o657 = __builtin_add_overflow(((uint64_t)72ULL), t655, &r656);
        if (o657) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 164, 10);
        uint64_t t658 = r656;
        gm_closure t659 = t650;
        gm_node *ccx660 = t659.cx;
        gm_node cn661; { gm_node *f = gm_find(cx, 587034433); if (f) { cn661 = *f; cn661.next = ccx660; ccx660 = &cn661; } }
        void * t662 = t659.code;
        gm_b0_1 t663;
        if (GM_PTR_TAGGED(t662)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t662))(t658);
        } else {
            t663 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t662)(t659.env, ccx660, NULL, t658);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t664 = gm_l67;
        gm_b16_8 t665;
        GM_ST(void *, (uint8_t *)&t665, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t665 + 8, (uintptr_t)(0));
        gm_closure t666 = t664;
        gm_node *ccx667 = t666.cx;
        gm_node cn668; { gm_node *f = gm_find(cx, 587034433); if (f) { cn668 = *f; cn668.next = ccx667; ccx667 = &cn668; } }
        void * t669 = t666.code;
        gm_b0_1 t670;
        if (GM_PTR_TAGGED(t669)) {
            ((void (*)(gm_b16_8))GM_PTR_UNTAG(t669))(t665);
        } else {
            t670 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t669)(t666.env, ccx667, NULL, t665);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t671 = gm_l66;
        gm_closure t672 = t671;
        gm_node *ccx673 = t672.cx;
        gm_node cn674; { gm_node *f = gm_find(cx, 587034433); if (f) { cn674 = *f; cn674.next = ccx673; ccx673 = &cn674; } }
        void * t675 = t672.code;
        gm_b0_1 t676;
        if (GM_PTR_TAGGED(t675)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t675))(((uint64_t)0ULL));
        } else {
            t676 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t675)(t672.env, ccx673, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t677 = gm_l66;
        uint64_t t678 = gm_l29;
        gm_closure t679 = t677;
        gm_node *ccx680 = t679.cx;
        gm_node cn681; { gm_node *f = gm_find(cx, 587034433); if (f) { cn681 = *f; cn681.next = ccx680; ccx680 = &cn681; } }
        void * t682 = t679.code;
        gm_b0_1 t683;
        if (GM_PTR_TAGGED(t682)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t682))(t678);
        } else {
            t683 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t682)(t679.env, ccx680, NULL, t678);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t684 = gm_l66;
        uint64_t t685 = gm_l19;
        gm_closure t686 = t684;
        gm_node *ccx687 = t686.cx;
        gm_node cn688; { gm_node *f = gm_find(cx, 587034433); if (f) { cn688 = *f; cn688.next = ccx687; ccx687 = &cn688; } }
        void * t689 = t686.code;
        gm_b0_1 t690;
        if (GM_PTR_TAGGED(t689)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t689))(t685);
        } else {
            t690 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t689)(t686.env, ccx687, NULL, t685);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t691 = gm_l66;
        uint64_t t692 = gm_l30;
        gm_closure t693 = t691;
        gm_node *ccx694 = t693.cx;
        gm_node cn695; { gm_node *f = gm_find(cx, 587034433); if (f) { cn695 = *f; cn695.next = ccx694; ccx694 = &cn695; } }
        void * t696 = t693.code;
        gm_b0_1 t697;
        if (GM_PTR_TAGGED(t696)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t696))(t692);
        } else {
            t697 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t696)(t693.env, ccx694, NULL, t692);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t698 = gm_l65;
        gm_closure t699 = t698;
        gm_node *ccx700 = t699.cx;
        gm_node cn701; { gm_node *f = gm_find(cx, 587034433); if (f) { cn701 = *f; cn701.next = ccx700; ccx700 = &cn701; } }
        void * t702 = t699.code;
        gm_b0_1 t703;
        if (GM_PTR_TAGGED(t702)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t702))(((uint64_t)7ULL));
        } else {
            t703 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t702)(t699.env, ccx700, NULL, ((uint64_t)7ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_closure t704 = gm_l65;
        gm_closure t705 = t704;
        gm_node *ccx706 = t705.cx;
        gm_node cn707; { gm_node *f = gm_find(cx, 587034433); if (f) { cn707 = *f; cn707.next = ccx706; ccx706 = &cn707; } }
        void * t708 = t705.code;
        gm_b0_1 t709;
        if (GM_PTR_TAGGED(t708)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t708))(((uint64_t)7ULL));
        } else {
            t709 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t708)(t705.env, ccx706, NULL, ((uint64_t)7ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t710 = gm_l65;
        uint32_t t711 = gm_l11;
        uint64_t t712 = (uint64_t)t711;
        gm_closure t713 = t710;
        gm_node *ccx714 = t713.cx;
        gm_node cn715; { gm_node *f = gm_find(cx, 587034433); if (f) { cn715 = *f; cn715.next = ccx714; ccx714 = &cn715; } }
        void * t716 = t713.code;
        gm_b0_1 t717;
        if (GM_PTR_TAGGED(t716)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t716))(t712);
        } else {
            t717 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t716)(t713.env, ccx714, NULL, t712);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t718 = gm_l65;
        gm_closure t719 = t718;
        gm_node *ccx720 = t719.cx;
        gm_node cn721; { gm_node *f = gm_find(cx, 587034433); if (f) { cn721 = *f; cn721.next = ccx720; ccx720 = &cn721; } }
        void * t722 = t719.code;
        gm_b0_1 t723;
        if (GM_PTR_TAGGED(t722)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t722))(((uint64_t)0ULL));
        } else {
            t723 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t722)(t719.env, ccx720, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l69 = ((uint64_t)0ULL);
        uint64_t t724 = gm_l2;
        gm_l68 = t724;
        {
            for (;;) {
                uint64_t t726 = gm_l69;
                uint64_t t727 = gm_l68;
                uint8_t t728 = (t726 < t727);
                if (!t728) {
                    goto gm_lb56;
                }
                {
                    {
                        {
                            uint64_t t729 = gm_l69;
                            gm_l70 = t729;
                            void * t730 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t731 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t732 = gm_l70;
                            if ((uintptr_t)t732 >= (uintptr_t)(t731)) gm_trap_index((uintptr_t)t732, t731, gm_src7svim2n95chf, 175, 16);
                            uint8_t t733 = GM_LD(uint8_t, (((uint8_t *)t730) + (uintptr_t)t732 * 1));
                            uint8_t t734 = (uint8_t)!t733;
                            if (t734) {
                                goto gm_lb58;
                            }
                            void * t735 = gm_l0;
                            void * t736 = GM_LD(void *, (((uint8_t *)t735) + 8));
                            uint64_t t737 = GM_LD(uint64_t, ((((uint8_t *)t735) + 8) + 8));
                            uint64_t t738 = gm_l70;
                            if ((uintptr_t)t738 >= (uintptr_t)(t737)) gm_trap_index((uintptr_t)t738, t737, gm_src7svim2n95chf, 176, 15);
                            void * t739 = (void *)(((uint8_t *)t736) + (uintptr_t)t738 * 112);
                            gm_l71 = t739;
                            uint64_t t740 = gm_l70;
                            uint8_t t741 = (t740 < ((uint64_t)8ULL));
                            if (t741) {
                                gm_closure t742 = gm_l67;
                                uint64_t t743 = gm_l70;
                                gm_b16_8 t744 = GM_LD(gm_b16_8, (((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t743 * 40));
                                gm_closure t745 = t742;
                                gm_node *ccx746 = t745.cx;
                                gm_node cn747; { gm_node *f = gm_find(cx, 587034433); if (f) { cn747 = *f; cn747.next = ccx746; ccx746 = &cn747; } }
                                void * t748 = t745.code;
                                gm_b0_1 t749;
                                if (GM_PTR_TAGGED(t748)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t748))(t744);
                                } else {
                                    t749 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t748)(t745.env, ccx746, NULL, t744);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll725;
                                }
                                gm_closure t750 = gm_l67;
                                uint64_t t751 = gm_l70;
                                gm_b16_8 t752 = GM_LD(gm_b16_8, ((((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t751 * 40) + 16));
                                gm_closure t753 = t750;
                                gm_node *ccx754 = t753.cx;
                                gm_node cn755; { gm_node *f = gm_find(cx, 587034433); if (f) { cn755 = *f; cn755.next = ccx754; ccx754 = &cn755; } }
                                void * t756 = t753.code;
                                gm_b0_1 t757;
                                if (GM_PTR_TAGGED(t756)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t756))(t752);
                                } else {
                                    t757 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t756)(t753.env, ccx754, NULL, t752);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll725;
                                }
                            } else {
                                gm_closure t758 = gm_l67;
                                void * t759 = gm_l71;
                                void * t760 = GM_LD(void *, ((uint8_t *)t759));
                                uint64_t t761 = GM_LD(uint64_t, (((uint8_t *)t759) + 8));
                                uint64_t t762 = (uintptr_t)((uint64_t)1ULL);
                                uint64_t t763 = (uintptr_t)t761;
                                if (t762 > t763 || t763 > (uintptr_t)t761) gm_trap_slice(t762, t763, t761, gm_src7svim2n95chf, 182, 37);
                                uint64_t t764 = ((uintptr_t)t761) - (uintptr_t)((uint64_t)1ULL);
                                gm_b16_8 t765;
                                GM_ST(void *, (uint8_t *)&t765, (void *)(((uint8_t *)t760 + (uintptr_t)((uint64_t)1ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t765 + 8, (uintptr_t)(t764));
                                gm_tnpifv20irnph t766;
                                GM_ST(gm_b16_8, ((uint8_t *)&t766 + 0), t765);
                                gm_b16_8 t767 = gm_f_format_sdtql8r_sso7d0d((void *)NULL, cx, NULL, t766);
                                if (gm_unw.kind) {
                                    goto gm_ll725;
                                }
                                gm_b16_8 t768 = GM_LD(gm_b16_8, ((uint8_t *)&t767));
                                gm_closure t769 = t758;
                                gm_node *ccx770 = t769.cx;
                                gm_node cn771; { gm_node *f = gm_find(cx, 587034433); if (f) { cn771 = *f; cn771.next = ccx770; ccx770 = &cn771; } }
                                void * t772 = t769.code;
                                gm_b0_1 t773;
                                if (GM_PTR_TAGGED(t772)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t772))(t768);
                                } else {
                                    t773 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t772)(t769.env, ccx770, NULL, t768);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll725;
                                }
                                gm_closure t774 = gm_l67;
                                gm_b16_8 t775;
                                GM_ST(void *, (uint8_t *)&t775, (void *)(gm_s288c9ppq3g1d));
                                GM_ST(uintptr_t, (uint8_t *)&t775 + 8, (uintptr_t)(7));
                                gm_closure t776 = t774;
                                gm_node *ccx777 = t776.cx;
                                gm_node cn778; { gm_node *f = gm_find(cx, 587034433); if (f) { cn778 = *f; cn778.next = ccx777; ccx777 = &cn778; } }
                                void * t779 = t776.code;
                                gm_b0_1 t780;
                                if (GM_PTR_TAGGED(t779)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t779))(t775);
                                } else {
                                    t780 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t779)(t776.env, ccx777, NULL, t775);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll725;
                                }
                            }
                            gm_closure t781 = gm_l66;
                            void * t782 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t783 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t784 = gm_l70;
                            if ((uintptr_t)t784 >= (uintptr_t)(t783)) gm_trap_index((uintptr_t)t784, t783, gm_src7svim2n95chf, 185, 14);
                            uint64_t t785 = GM_LD(uint64_t, (((uint8_t *)t782) + (uintptr_t)t784 * 8));
                            gm_closure t786 = t781;
                            gm_node *ccx787 = t786.cx;
                            gm_node cn788; { gm_node *f = gm_find(cx, 587034433); if (f) { cn788 = *f; cn788.next = ccx787; ccx787 = &cn788; } }
                            void * t789 = t786.code;
                            gm_b0_1 t790;
                            if (GM_PTR_TAGGED(t789)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t789))(t785);
                            } else {
                                t790 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t789)(t786.env, ccx787, NULL, t785);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t791 = gm_l66;
                            void * t792 = gm_l71;
                            uint64_t t793 = GM_LD(uint64_t, (((uint8_t *)t792) + 56));
                            void * t794 = gm_l71;
                            uint64_t t795 = GM_LD(uint64_t, ((((uint8_t *)t794) + 16) + 8));
                            uint64_t t796 = (uint64_t)t795;
                            uint64_t t797 = (t793 > t796 ? t793 : t796);
                            gm_closure t798 = t791;
                            gm_node *ccx799 = t798.cx;
                            gm_node cn800; { gm_node *f = gm_find(cx, 587034433); if (f) { cn800 = *f; cn800.next = ccx799; ccx799 = &cn800; } }
                            void * t801 = t798.code;
                            gm_b0_1 t802;
                            if (GM_PTR_TAGGED(t801)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t801))(t797);
                            } else {
                                t802 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t801)(t798.env, ccx799, NULL, t797);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t803 = gm_l65;
                            void * t804 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t805 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint64_t t806 = gm_l70;
                            if ((uintptr_t)t806 >= (uintptr_t)(t805)) gm_trap_index((uintptr_t)t806, t805, gm_src7svim2n95chf, 187, 14);
                            uint64_t t807 = GM_LD(uint64_t, (((uint8_t *)t804) + (uintptr_t)t806 * 8));
                            gm_closure t808 = t803;
                            gm_node *ccx809 = t808.cx;
                            gm_node cn810; { gm_node *f = gm_find(cx, 587034433); if (f) { cn810 = *f; cn810.next = ccx809; ccx809 = &cn810; } }
                            void * t811 = t808.code;
                            gm_b0_1 t812;
                            if (GM_PTR_TAGGED(t811)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t811))(t807);
                            } else {
                                t812 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t811)(t808.env, ccx809, NULL, t807);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t813 = gm_l65;
                            void * t814 = gm_l71;
                            uint64_t t815 = GM_LD(uint64_t, (((uint8_t *)t814) + 64));
                            uint32_t t816 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t815) & (((unsigned __int128)1 << 64) - 1)), 64);
                            uint64_t t817 = (uint64_t)t816;
                            gm_closure t818 = t813;
                            gm_node *ccx819 = t818.cx;
                            gm_node cn820; { gm_node *f = gm_find(cx, 587034433); if (f) { cn820 = *f; cn820.next = ccx819; ccx819 = &cn820; } }
                            void * t821 = t818.code;
                            gm_b0_1 t822;
                            if (GM_PTR_TAGGED(t821)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t821))(t817);
                            } else {
                                t822 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t821)(t818.env, ccx819, NULL, t817);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t823 = gm_l65;
                            void * t824 = GM_LD(void *, ((uint8_t *)&F.l50));
                            uint64_t t825 = GM_LD(uint64_t, (((uint8_t *)&F.l50) + 8));
                            uint64_t t826 = gm_l70;
                            if ((uintptr_t)t826 >= (uintptr_t)(t825)) gm_trap_index((uintptr_t)t826, t825, gm_src7svim2n95chf, 189, 17);
                            uint64_t t827 = GM_LD(uint64_t, (((uint8_t *)t824) + (uintptr_t)t826 * 8));
                            uint8_t t828 = ((t827 == ((uint64_t)0ULL)));
                            if (t828) {
                                gm_l90 = ((uint64_t)0ULL);
                            } else {
                                void * t829 = GM_LD(void *, ((uint8_t *)&gm_l49));
                                uint64_t t830 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                                uint64_t t831 = gm_l70;
                                if ((uintptr_t)t831 >= (uintptr_t)(t830)) gm_trap_index((uintptr_t)t831, t830, gm_src7svim2n95chf, 189, 41);
                                uint64_t t832 = GM_LD(uint64_t, (((uint8_t *)t829) + (uintptr_t)t831 * 8));
                                gm_l90 = t832;
                            }
                            uint64_t t833 = gm_l90;
                            gm_closure t834 = t823;
                            gm_node *ccx835 = t834.cx;
                            gm_node cn836; { gm_node *f = gm_find(cx, 587034433); if (f) { cn836 = *f; cn836.next = ccx835; ccx835 = &cn836; } }
                            void * t837 = t834.code;
                            gm_b0_1 t838;
                            if (GM_PTR_TAGGED(t837)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t837))(t833);
                            } else {
                                t838 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t837)(t834.env, ccx835, NULL, t833);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t839 = gm_l65;
                            void * t840 = GM_LD(void *, ((uint8_t *)&F.l50));
                            uint64_t t841 = GM_LD(uint64_t, (((uint8_t *)&F.l50) + 8));
                            uint64_t t842 = gm_l70;
                            if ((uintptr_t)t842 >= (uintptr_t)(t841)) gm_trap_index((uintptr_t)t842, t841, gm_src7svim2n95chf, 190, 14);
                            uint64_t t843 = GM_LD(uint64_t, (((uint8_t *)t840) + (uintptr_t)t842 * 8));
                            gm_closure t844 = t839;
                            gm_node *ccx845 = t844.cx;
                            gm_node cn846; { gm_node *f = gm_find(cx, 587034433); if (f) { cn846 = *f; cn846.next = ccx845; ccx845 = &cn846; } }
                            void * t847 = t844.code;
                            gm_b0_1 t848;
                            if (GM_PTR_TAGGED(t847)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t847))(t843);
                            } else {
                                t848 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t847)(t844.env, ccx845, NULL, t843);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t849 = gm_l65;
                            uint64_t t850 = gm_l70;
                            uint8_t t851 = (t850 < ((uint64_t)8ULL));
                            if (t851) {
                                uint64_t t852 = gm_l70;
                                uint32_t t853 = GM_LD(uint32_t, ((((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t852 * 40) + 32));
                                gm_l91 = t853;
                            } else {
                                gm_l91 = ((uint32_t)33554432ULL);
                            }
                            uint32_t t854 = gm_l91;
                            uint64_t t855 = (uint64_t)t854;
                            gm_closure t856 = t849;
                            gm_node *ccx857 = t856.cx;
                            gm_node cn858; { gm_node *f = gm_find(cx, 587034433); if (f) { cn858 = *f; cn858.next = ccx857; ccx857 = &cn858; } }
                            void * t859 = t856.code;
                            gm_b0_1 t860;
                            if (GM_PTR_TAGGED(t859)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t859))(t855);
                            } else {
                                t860 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t859)(t856.env, ccx857, NULL, t855);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t861 = gm_l65;
                            gm_closure t862 = t861;
                            gm_node *ccx863 = t862.cx;
                            gm_node cn864; { gm_node *f = gm_find(cx, 587034433); if (f) { cn864 = *f; cn864.next = ccx863; ccx863 = &cn864; } }
                            void * t865 = t862.code;
                            gm_b0_1 t866;
                            if (GM_PTR_TAGGED(t865)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t865))(((uint64_t)0ULL));
                            } else {
                                t866 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t865)(t862.env, ccx863, NULL, ((uint64_t)0ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t867 = gm_l65;
                            gm_closure t868 = t867;
                            gm_node *ccx869 = t868.cx;
                            gm_node cn870; { gm_node *f = gm_find(cx, 587034433); if (f) { cn870 = *f; cn870.next = ccx869; ccx869 = &cn870; } }
                            void * t871 = t868.code;
                            gm_b0_1 t872;
                            if (GM_PTR_TAGGED(t871)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t871))(((uint64_t)0ULL));
                            } else {
                                t872 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t871)(t868.env, ccx869, NULL, ((uint64_t)0ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            gm_closure t873 = gm_l65;
                            gm_closure t874 = t873;
                            gm_node *ccx875 = t874.cx;
                            gm_node cn876; { gm_node *f = gm_find(cx, 587034433); if (f) { cn876 = *f; cn876.next = ccx875; ccx875 = &cn876; } }
                            void * t877 = t874.code;
                            gm_b0_1 t878;
                            if (GM_PTR_TAGGED(t877)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t877))(((uint64_t)0ULL));
                            } else {
                                t878 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t877)(t874.env, ccx875, NULL, ((uint64_t)0ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll725;
                            }
                            goto gm_lb59;
                        }
gm_lb60:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 174, 5);
                    }
gm_lb59:;
                }
gm_lb58:;
                uint64_t t879 = gm_l69;
                uint64_t t880 = (uint64_t)((uint64_t)t879 + (uint64_t)((uint64_t)1ULL));
                gm_l69 = t880;
            }
        }
        goto gm_ls881;
gm_ll725:;
        if (gm_unw.frame == &F.h && gm_unw.label == 10) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb56; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb58; }
        }
        goto gm_lad;
gm_ls881:;
gm_lb56:;
    }
    {
        gm_closure t882 = gm_l65;
        gm_closure t883 = t882;
        gm_node *ccx884 = t883.cx;
        gm_node cn885; { gm_node *f = gm_find(cx, 587034433); if (f) { cn885 = *f; cn885.next = ccx884; ccx884 = &cn885; } }
        void * t886 = t883.code;
        gm_b0_1 t887;
        if (GM_PTR_TAGGED(t886)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t886))(((uint64_t)50ULL));
        } else {
            t887 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t886)(t883.env, ccx884, NULL, ((uint64_t)50ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t888 = gm_l65;
        gm_closure t889 = t888;
        gm_node *ccx890 = t889.cx;
        gm_node cn891; { gm_node *f = gm_find(cx, 587034433); if (f) { cn891 = *f; cn891.next = ccx890; ccx890 = &cn891; } }
        void * t892 = t889.code;
        gm_b0_1 t893;
        if (GM_PTR_TAGGED(t892)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t892))(((uint64_t)24ULL));
        } else {
            t893 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t892)(t889.env, ccx890, NULL, ((uint64_t)24ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t894 = gm_l65;
        gm_closure t895 = t894;
        gm_node *ccx896 = t895.cx;
        gm_node cn897; { gm_node *f = gm_find(cx, 587034433); if (f) { cn897 = *f; cn897.next = ccx896; ccx896 = &cn897; } }
        void * t898 = t895.code;
        gm_b0_1 t899;
        if (GM_PTR_TAGGED(t898)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t898))(((uint64_t)1ULL));
        } else {
            t899 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t898)(t895.env, ccx896, NULL, ((uint64_t)1ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t900 = gm_l65;
        gm_closure t901 = t900;
        gm_node *ccx902 = t901.cx;
        gm_node cn903; { gm_node *f = gm_find(cx, 587034433); if (f) { cn903 = *f; cn903.next = ccx902; ccx902 = &cn903; } }
        void * t904 = t901.code;
        gm_b0_1 t905;
        if (GM_PTR_TAGGED(t904)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t904))(((uint64_t)720896ULL));
        } else {
            t905 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t904)(t901.env, ccx902, NULL, ((uint64_t)720896ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t906 = gm_l65;
        gm_closure t907 = t906;
        gm_node *ccx908 = t907.cx;
        gm_node cn909; { gm_node *f = gm_find(cx, 587034433); if (f) { cn909 = *f; cn909.next = ccx908; ccx908 = &cn909; } }
        void * t910 = t907.code;
        gm_b0_1 t911;
        if (GM_PTR_TAGGED(t910)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t910))(((uint64_t)720896ULL));
        } else {
            t911 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t910)(t907.env, ccx908, NULL, ((uint64_t)720896ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t912 = gm_l65;
        gm_closure t913 = t912;
        gm_node *ccx914 = t913.cx;
        gm_node cn915; { gm_node *f = gm_find(cx, 587034433); if (f) { cn915 = *f; cn915.next = ccx914; ccx914 = &cn915; } }
        void * t916 = t913.code;
        gm_b0_1 t917;
        if (GM_PTR_TAGGED(t916)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t916))(((uint64_t)0ULL));
        } else {
            t917 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t916)(t913.env, ccx914, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t918 = gm_l65;
        gm_closure t919 = t918;
        gm_node *ccx920 = t919.cx;
        gm_node cn921; { gm_node *f = gm_find(cx, 587034433); if (f) { cn921 = *f; cn921.next = ccx920; ccx920 = &cn921; } }
        void * t922 = t919.code;
        gm_b0_1 t923;
        if (GM_PTR_TAGGED(t922)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t922))(((uint64_t)2ULL));
        } else {
            t923 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t922)(t919.env, ccx920, NULL, ((uint64_t)2ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t924 = gm_l65;
        gm_closure t925 = t924;
        gm_node *ccx926 = t925.cx;
        gm_node cn927; { gm_node *f = gm_find(cx, 587034433); if (f) { cn927 = *f; cn927.next = ccx926; ccx926 = &cn927; } }
        void * t928 = t925.code;
        gm_b0_1 t929;
        if (GM_PTR_TAGGED(t928)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t928))(((uint64_t)24ULL));
        } else {
            t929 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t928)(t925.env, ccx926, NULL, ((uint64_t)24ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t930 = gm_l65;
        uint64_t t931 = gm_l63;
        gm_closure t932 = t930;
        gm_node *ccx933 = t932.cx;
        gm_node cn934; { gm_node *f = gm_find(cx, 587034433); if (f) { cn934 = *f; cn934.next = ccx933; ccx933 = &cn934; } }
        void * t935 = t932.code;
        gm_b0_1 t936;
        if (GM_PTR_TAGGED(t935)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t935))(t931);
        } else {
            t936 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t935)(t932.env, ccx933, NULL, t931);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t937 = gm_l65;
        uint32_t t938 = gm_l38;
        uint64_t t939 = (uint64_t)t938;
        gm_closure t940 = t937;
        gm_node *ccx941 = t940.cx;
        gm_node cn942; { gm_node *f = gm_find(cx, 587034433); if (f) { cn942 = *f; cn942.next = ccx941; ccx941 = &cn942; } }
        void * t943 = t940.code;
        gm_b0_1 t944;
        if (GM_PTR_TAGGED(t943)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t943))(t939);
        } else {
            t944 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t943)(t940.env, ccx941, NULL, t939);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t945 = gm_l65;
        uint64_t t946 = gm_l63;
        uint64_t t947 = GM_LD(uint64_t, (((uint8_t *)&F.l34) + 8));
        uint64_t t948 = (uint64_t)t947;
        uint64_t r949; bool o950 = __builtin_add_overflow(t946, t948, &r949);
        if (o950) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 208, 10);
        uint64_t t951 = r949;
        gm_closure t952 = t945;
        gm_node *ccx953 = t952.cx;
        gm_node cn954; { gm_node *f = gm_find(cx, 587034433); if (f) { cn954 = *f; cn954.next = ccx953; ccx953 = &cn954; } }
        void * t955 = t952.code;
        gm_b0_1 t956;
        if (GM_PTR_TAGGED(t955)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t955))(t951);
        } else {
            t956 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t955)(t952.env, ccx953, NULL, t951);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t957 = gm_l65;
        uint64_t t958 = GM_LD(uint64_t, (((uint8_t *)&F.l35) + 8));
        uint64_t t959 = (uint64_t)t958;
        gm_closure t960 = t957;
        gm_node *ccx961 = t960.cx;
        gm_node cn962; { gm_node *f = gm_find(cx, 587034433); if (f) { cn962 = *f; cn962.next = ccx961; ccx961 = &cn962; } }
        void * t963 = t960.code;
        gm_b0_1 t964;
        if (GM_PTR_TAGGED(t963)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t963))(t959);
        } else {
            t964 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t963)(t960.env, ccx961, NULL, t959);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t965 = gm_l65;
        gm_closure t966 = t965;
        gm_node *ccx967 = t966.cx;
        gm_node cn968; { gm_node *f = gm_find(cx, 587034433); if (f) { cn968 = *f; cn968.next = ccx967; ccx967 = &cn968; } }
        void * t969 = t966.code;
        gm_b0_1 t970;
        if (GM_PTR_TAGGED(t969)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t969))(((uint64_t)11ULL));
        } else {
            t970 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t969)(t966.env, ccx967, NULL, ((uint64_t)11ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t971 = gm_l65;
        gm_closure t972 = t971;
        gm_node *ccx973 = t972.cx;
        gm_node cn974; { gm_node *f = gm_find(cx, 587034433); if (f) { cn974 = *f; cn974.next = ccx973; ccx973 = &cn974; } }
        void * t975 = t972.code;
        gm_b0_1 t976;
        if (GM_PTR_TAGGED(t975)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t975))(((uint64_t)80ULL));
        } else {
            t976 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t975)(t972.env, ccx973, NULL, ((uint64_t)80ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t977 = gm_l65;
        gm_closure t978 = t977;
        gm_node *ccx979 = t978.cx;
        gm_node cn980; { gm_node *f = gm_find(cx, 587034433); if (f) { cn980 = *f; cn980.next = ccx979; ccx979 = &cn980; } }
        void * t981 = t978.code;
        gm_b0_1 t982;
        if (GM_PTR_TAGGED(t981)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t981))(((uint64_t)0ULL));
        } else {
            t982 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t981)(t978.env, ccx979, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t983 = gm_l65;
        uint32_t t984 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint64_t t985 = (uint64_t)t984;
        gm_closure t986 = t983;
        gm_node *ccx987 = t986.cx;
        gm_node cn988; { gm_node *f = gm_find(cx, 587034433); if (f) { cn988 = *f; cn988.next = ccx987; ccx987 = &cn988; } }
        void * t989 = t986.code;
        gm_b0_1 t990;
        if (GM_PTR_TAGGED(t989)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t989))(t985);
        } else {
            t990 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t989)(t986.env, ccx987, NULL, t985);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t991 = gm_l65;
        uint32_t t992 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint64_t t993 = (uint64_t)t992;
        gm_closure t994 = t991;
        gm_node *ccx995 = t994.cx;
        gm_node cn996; { gm_node *f = gm_find(cx, 587034433); if (f) { cn996 = *f; cn996.next = ccx995; ccx995 = &cn996; } }
        void * t997 = t994.code;
        gm_b0_1 t998;
        if (GM_PTR_TAGGED(t997)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t997))(t993);
        } else {
            t998 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t997)(t994.env, ccx995, NULL, t993);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t999 = gm_l65;
        uint32_t t1000 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)1ULL) * 4));
        uint32_t t1001 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint32_t x1004 = t1000;
        uint32_t r1002 = (uint32_t)(x1004 - t1001); bool o1003 = r1002 > x1004;
        if (o1003) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 216, 14);
        uint32_t t1005 = r1002;
        uint64_t t1006 = (uint64_t)t1005;
        gm_closure t1007 = t999;
        gm_node *ccx1008 = t1007.cx;
        gm_node cn1009; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1009 = *f; cn1009.next = ccx1008; ccx1008 = &cn1009; } }
        void * t1010 = t1007.code;
        gm_b0_1 t1011;
        if (GM_PTR_TAGGED(t1010)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1010))(t1006);
        } else {
            t1011 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1010)(t1007.env, ccx1008, NULL, t1006);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1012 = gm_l65;
        uint32_t t1013 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)1ULL) * 4));
        uint64_t t1014 = (uint64_t)t1013;
        gm_closure t1015 = t1012;
        gm_node *ccx1016 = t1015.cx;
        gm_node cn1017; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1017 = *f; cn1017.next = ccx1016; ccx1016 = &cn1017; } }
        void * t1018 = t1015.code;
        gm_b0_1 t1019;
        if (GM_PTR_TAGGED(t1018)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1018))(t1014);
        } else {
            t1019 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1018)(t1015.env, ccx1016, NULL, t1014);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1020 = gm_l65;
        uint32_t t1021 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)2ULL) * 4));
        uint32_t t1022 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)1ULL) * 4));
        uint32_t x1025 = t1021;
        uint32_t r1023 = (uint32_t)(x1025 - t1022); bool o1024 = r1023 > x1025;
        if (o1024) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 218, 14);
        uint32_t t1026 = r1023;
        uint64_t t1027 = (uint64_t)t1026;
        gm_closure t1028 = t1020;
        gm_node *ccx1029 = t1028.cx;
        gm_node cn1030; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1030 = *f; cn1030.next = ccx1029; ccx1029 = &cn1030; } }
        void * t1031 = t1028.code;
        gm_b0_1 t1032;
        if (GM_PTR_TAGGED(t1031)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1031))(t1027);
        } else {
            t1032 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1031)(t1028.env, ccx1029, NULL, t1027);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1033 = (void *)((uint8_t *)&F.l64);
        gm_b0_1 t1034 = gm_f_pad_bqroem3_sso7d0d((void *)NULL, cx, NULL, t1033, ((uint64_t)48ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t1035 = (void *)((uint8_t *)&F.l64);
        gm_b0_1 t1036 = gm_f_pad_to_jsqssjv_sso7d0d((void *)NULL, cx, NULL, t1035, ((uint64_t)16ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t1037 = GM_LD(uint64_t, (((uint8_t *)&F.l64) + 8));
        uint64_t t1038 = (uint64_t)t1037;
        uint64_t t1039 = gm_l19;
        uint8_t t1040 = ((t1038 == t1039));
        gm_f_insist_vokri9m(t1040);
        gm_l73 = ((uint64_t)0ULL);
        uint64_t t1041 = gm_l2;
        gm_l72 = t1041;
        {
            for (;;) {
                uint64_t t1043 = gm_l73;
                uint64_t t1044 = gm_l72;
                uint8_t t1045 = (t1043 < t1044);
                if (!t1045) {
                    goto gm_lb61;
                }
                {
                    {
                        {
                            uint64_t t1046 = gm_l73;
                            gm_l74 = t1046;
                            uint64_t t1047 = gm_l74;
                            uint8_t t1048 = gm_f_is_zero_o0op2en(t1047);
                            if (gm_unw.kind) {
                                goto gm_ll1042;
                            }
                            if (t1048) {
                                goto gm_lb63;
                            }
                            {
                                for (;;) {
                                    uint64_t t1050 = GM_LD(uint64_t, (((uint8_t *)&F.l64) + 8));
                                    uint64_t t1051 = (uint64_t)t1050;
                                    void * t1052 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                    uint64_t t1053 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint64_t t1054 = gm_l74;
                                    if ((uintptr_t)t1054 >= (uintptr_t)(t1053)) gm_trap_index((uintptr_t)t1054, t1053, gm_src7svim2n95chf, 224, 30);
                                    uint64_t t1055 = GM_LD(uint64_t, (((uint8_t *)t1052) + (uintptr_t)t1054 * 8));
                                    uint8_t t1056 = (t1051 < t1055);
                                    if (!t1056) {
                                        goto gm_lb66;
                                    }
                                    {
                                        void * t1057 = (void *)((uint8_t *)&F.l64);
                                        gm_b0_1 t1058 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t1057, ((uint8_t)0ULL));
                                        if (gm_unw.kind) {
                                            goto gm_ll1049;
                                        }
                                    }
gm_lb68:;
                                }
                            }
                            goto gm_ls1059;
gm_ll1049:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 12) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb66; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb68; }
                            }
                            goto gm_ll1042;
gm_ls1059:;
gm_lb66:;
                            void * t1060 = (void *)((uint8_t *)&F.l64);
                            void * t1061 = gm_l0;
                            void * t1062 = GM_LD(void *, (((uint8_t *)t1061) + 8));
                            uint64_t t1063 = GM_LD(uint64_t, ((((uint8_t *)t1061) + 8) + 8));
                            uint64_t t1064 = gm_l74;
                            if ((uintptr_t)t1064 >= (uintptr_t)(t1063)) gm_trap_index((uintptr_t)t1064, t1063, gm_src7svim2n95chf, 225, 20);
                            gm_b16_8 t1065 = GM_LD(gm_b16_8, ((((uint8_t *)t1062) + (uintptr_t)t1064 * 112) + 16));
                            gm_b16_8 t1066 = GM_LD(gm_b16_8, ((uint8_t *)&t1065));
                            gm_b0_1 t1067 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t1060, t1066);
                            if (gm_unw.kind) {
                                goto gm_ll1042;
                            }
                            goto gm_lb64;
                        }
gm_lb65:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 222, 5);
                    }
gm_lb64:;
                }
gm_lb63:;
                uint64_t t1068 = gm_l73;
                uint64_t t1069 = (uint64_t)((uint64_t)t1068 + (uint64_t)((uint64_t)1ULL));
                gm_l73 = t1069;
            }
        }
        goto gm_ls1070;
gm_ll1042:;
        if (gm_unw.frame == &F.h && gm_unw.label == 11) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb61; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb63; }
        }
        goto gm_lad;
gm_ls1070:;
gm_lb61:;
        void * t1071 = (void *)((uint8_t *)&F.l64);
        gm_b0_1 t1072 = gm_f_pad_to_jsqssjv_sso7d0d((void *)NULL, cx, NULL, t1071, ((uint64_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1073 = (void *)((uint8_t *)&F.l64);
        gm_b16_8 t1074 = GM_LD(gm_b16_8, ((uint8_t *)&F.l48));
        gm_b16_8 t1075 = GM_LD(gm_b16_8, ((uint8_t *)&t1074));
        gm_b0_1 t1076 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t1073, t1075);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1077 = (void *)((uint8_t *)&F.l64);
        gm_b16_8 t1078 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
        gm_b16_8 t1079 = GM_LD(gm_b16_8, ((uint8_t *)&t1078));
        gm_b0_1 t1080 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t1077, t1079);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1081 = (void *)((uint8_t *)&F.l64);
        gm_b16_8 t1082 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
        gm_b16_8 t1083 = GM_LD(gm_b16_8, ((uint8_t *)&t1082));
        gm_b0_1 t1084 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t1081, t1083);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l64), 40);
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
