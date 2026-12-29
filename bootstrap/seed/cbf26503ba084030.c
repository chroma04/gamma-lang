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
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; } gm_tkpb4kplftgaa;
typedef struct { __int128 f0; } gm_tpl3q6e8s9qo1;
typedef struct { __int128 f0; uint64_t f1; uint8_t pe[8]; } gm_ttu8kivjo4d63;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; uint64_t f5; } gm_t0n038639lfeq;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { gm_b16_8 f0; uint64_t f1; int64_t f2; } gm_t2u4qamcbbgu0;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint32_t f2; uint8_t pe[4]; } gm_t5g5vgung6h6s;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint64_t f0; uint8_t f1; uint8_t p2[7]; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; uint8_t f5; uint8_t p6[7]; gm_b16_8 f6; } gm_tb240l3vp384j;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_b16_8 f0; double f1; uint64_t f2; uint64_t f3; } gm_tcir0vf4307lp;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; gm_b16_8 f6; uint64_t f7; gm_b16_8 f8; } gm_tftk845adsq6p;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; gm_b16_8 f6; } gm_th2d9c7aju8hp;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; } gm_thognv9odov03;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; uint64_t f5; } gm_tjftu5su6fh8e;
_Static_assert(sizeof(gm_tkpb4kplftgaa) == 24 && _Alignof(gm_tkpb4kplftgaa) == 8 && offsetof(gm_tkpb4kplftgaa, f0) == 0 && offsetof(gm_tkpb4kplftgaa, f1) == 8 && offsetof(gm_tkpb4kplftgaa, f2) == 16, "layout of `(u64, u64, u64)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; gm_b16_8 f3; } gm_tmr5oep1578tb;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 f0; uint32_t f1; uint8_t pe[4]; } gm_tommf4j9upomc;
_Static_assert(sizeof(gm_tpl3q6e8s9qo1) == 16 && _Alignof(gm_tpl3q6e8s9qo1) == 16 && offsetof(gm_tpl3q6e8s9qo1, f0) == 0, "layout of `(i128,)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; } gm_tq3m5qgvkpje8;
typedef struct { uint64_t f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_tqf6mlug120km;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_ttu8kivjo4d63) == 32 && _Alignof(gm_ttu8kivjo4d63) == 16 && offsetof(gm_ttu8kivjo4d63, f0) == 0 && offsetof(gm_ttu8kivjo4d63, f1) == 16, "layout of `(i128, u64)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
_Static_assert(sizeof(gm_t0n038639lfeq) == 80 && _Alignof(gm_t0n038639lfeq) == 8 && offsetof(gm_t0n038639lfeq, f0) == 0 && offsetof(gm_t0n038639lfeq, f1) == 8 && offsetof(gm_t0n038639lfeq, f2) == 24 && offsetof(gm_t0n038639lfeq, f3) == 40 && offsetof(gm_t0n038639lfeq, f4) == 56 && offsetof(gm_t0n038639lfeq, f5) == 72, "layout of `(u32, string, string, string, string, u64)`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `(string, string, string, string)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t2u4qamcbbgu0) == 32 && _Alignof(gm_t2u4qamcbbgu0) == 8 && offsetof(gm_t2u4qamcbbgu0, f0) == 0 && offsetof(gm_t2u4qamcbbgu0, f1) == 16 && offsetof(gm_t2u4qamcbbgu0, f2) == 24, "layout of `(string, u64, i64)`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t5g5vgung6h6s) == 32 && _Alignof(gm_t5g5vgung6h6s) == 8 && offsetof(gm_t5g5vgung6h6s, f0) == 0 && offsetof(gm_t5g5vgung6h6s, f1) == 8 && offsetof(gm_t5g5vgung6h6s, f2) == 24, "layout of `(u32, []u8, u32)`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { gm_t15hmfia7l7vj f0; } gm_t9qn66h8f0ski;
_Static_assert(sizeof(gm_tb240l3vp384j) == 80 && _Alignof(gm_tb240l3vp384j) == 8 && offsetof(gm_tb240l3vp384j, f0) == 0 && offsetof(gm_tb240l3vp384j, f1) == 8 && offsetof(gm_tb240l3vp384j, f2) == 16 && offsetof(gm_tb240l3vp384j, f3) == 24 && offsetof(gm_tb240l3vp384j, f4) == 40 && offsetof(gm_tb240l3vp384j, f5) == 56 && offsetof(gm_tb240l3vp384j, f6) == 64, "layout of `(u64, bool, u64, string, string, bool, string)`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
_Static_assert(sizeof(gm_tcir0vf4307lp) == 40 && _Alignof(gm_tcir0vf4307lp) == 8 && offsetof(gm_tcir0vf4307lp, f0) == 0 && offsetof(gm_tcir0vf4307lp, f1) == 16 && offsetof(gm_tcir0vf4307lp, f2) == 24 && offsetof(gm_tcir0vf4307lp, f3) == 32, "layout of `(string, f64, usize, u64)`");
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tftk845adsq6p) == 128 && _Alignof(gm_tftk845adsq6p) == 8 && offsetof(gm_tftk845adsq6p, f0) == 0 && offsetof(gm_tftk845adsq6p, f1) == 16 && offsetof(gm_tftk845adsq6p, f2) == 32 && offsetof(gm_tftk845adsq6p, f3) == 40 && offsetof(gm_tftk845adsq6p, f4) == 56 && offsetof(gm_tftk845adsq6p, f5) == 72 && offsetof(gm_tftk845adsq6p, f6) == 88 && offsetof(gm_tftk845adsq6p, f7) == 104 && offsetof(gm_tftk845adsq6p, f8) == 112, "layout of `(string, string, u64, string, string, string, string, u64, string)`");
_Static_assert(sizeof(gm_th2d9c7aju8hp) == 112 && _Alignof(gm_th2d9c7aju8hp) == 8 && offsetof(gm_th2d9c7aju8hp, f0) == 0 && offsetof(gm_th2d9c7aju8hp, f1) == 16 && offsetof(gm_th2d9c7aju8hp, f2) == 32 && offsetof(gm_th2d9c7aju8hp, f3) == 48 && offsetof(gm_th2d9c7aju8hp, f4) == 64 && offsetof(gm_th2d9c7aju8hp, f5) == 80 && offsetof(gm_th2d9c7aju8hp, f6) == 96, "layout of `(string, string, string, string, string, string, string)`");
_Static_assert(sizeof(gm_thognv9odov03) == 40 && _Alignof(gm_thognv9odov03) == 8 && offsetof(gm_thognv9odov03, f0) == 0 && offsetof(gm_thognv9odov03, f1) == 8 && offsetof(gm_thognv9odov03, f2) == 24, "layout of `ForeignFn`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tjftu5su6fh8e) == 88 && _Alignof(gm_tjftu5su6fh8e) == 8 && offsetof(gm_tjftu5su6fh8e, f0) == 0 && offsetof(gm_tjftu5su6fh8e, f1) == 16 && offsetof(gm_tjftu5su6fh8e, f2) == 32 && offsetof(gm_tjftu5su6fh8e, f3) == 48 && offsetof(gm_tjftu5su6fh8e, f4) == 64 && offsetof(gm_tjftu5su6fh8e, f5) == 80, "layout of `(string, string, string, string, string, u64)`");
_Static_assert(sizeof(gm_tmr5oep1578tb) == 56 && _Alignof(gm_tmr5oep1578tb) == 8 && offsetof(gm_tmr5oep1578tb, f0) == 0 && offsetof(gm_tmr5oep1578tb, f1) == 16 && offsetof(gm_tmr5oep1578tb, f2) == 32 && offsetof(gm_tmr5oep1578tb, f3) == 40, "layout of `(string, []u8, usize, []u8)`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tommf4j9upomc) == 24 && _Alignof(gm_tommf4j9upomc) == 8 && offsetof(gm_tommf4j9upomc, f0) == 0 && offsetof(gm_tommf4j9upomc, f1) == 16, "layout of `(string, u32)`");
_Static_assert(sizeof(gm_tq3m5qgvkpje8) == 40 && _Alignof(gm_tq3m5qgvkpje8) == 8 && offsetof(gm_tq3m5qgvkpje8, f0) == 0 && offsetof(gm_tq3m5qgvkpje8, f1) == 16 && offsetof(gm_tq3m5qgvkpje8, f2) == 24, "layout of `(string, usize, string)`");
_Static_assert(sizeof(gm_tqf6mlug120km) == 56 && _Alignof(gm_tqf6mlug120km) == 8 && offsetof(gm_tqf6mlug120km, f0) == 0 && offsetof(gm_tqf6mlug120km, f1) == 8 && offsetof(gm_tqf6mlug120km, f2) == 24 && offsetof(gm_tqf6mlug120km, f3) == 40, "layout of `(u64, string, string, string)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
_Static_assert(sizeof(gm_t9qn66h8f0ski) == 12 && _Alignof(gm_t9qn66h8f0ski) == 4 && offsetof(gm_t9qn66h8f0ski, f0) == 0, "layout of `(Builtin,)`");
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deinit_r70pji5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_0cdgot2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_1rjpbcm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_4afisuh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_7pqs7ja {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_8b1nai0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_ajc9dso {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_g7jrrjf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_kgnn0ne {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_l516bmv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_poodd38 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_90sorfv {
    gm_frame h;
    gm_tmr5oep1578tb l0; /* args */
    gm_trqfvmjtt4sij l1; /* l */
    gm_tmr5oep1578tb l2; /* <tmp> */
    gm_b16_8 ret;
};
struct gm_fr_format_9117rt8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_91p2vd2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9221qv6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_92fech4 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* l */
    gm_b16_8 ret;
};
struct gm_fr_format_9453blg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_954a9tt {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_95e0vi0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_97a06cr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_97caksn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_97etovl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_97n5glo {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_9811271 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_985clkf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_99gc605 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_99io0r6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9brtl91 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9bu8r25 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9c0uitb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9c3j64r {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9d8u2dd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9dhbtp7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9di2rrs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9ebsfc3 {
    gm_frame h;
    gm_t0n038639lfeq l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_9g4m5fi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9g7fct9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9h7i0ht {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9hc1bpq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9hpfisf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9i45r57 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9i81nmj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9ihba55 {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_9ijbt7j {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_9ildf4e {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9it6for {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9jq6spt {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9kev2a6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9lchiud {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9m5qmr2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9mi733s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9n2qn66 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9nalvct {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9ndqnou {
    gm_frame h;
    gm_tud7oovfvnf43 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_9nduket {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9nnk75h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9nv39ua {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9ogibc9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9ppmdmn {
    gm_frame h;
    gm_tqf6mlug120km l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_9pumrco {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9qajkj8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9qnvnsd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9qvncot {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9r6mq5d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9rhpk5t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9s56ahi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9t9dukb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9tg469g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9u3jvus {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9u9ohk5 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_trqfvmjtt4sij l1; /* l */
    gm_tfeab279c16rr l2; /* <tmp> */
    gm_b16_8 ret;
};
struct gm_fr_format_9ug250p {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_p0av4j5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p0ej7hu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p0j9lf7 {
    gm_frame h;
    gm_tud7oovfvnf43 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_p0ke1h1 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_p144a0o {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p16u9uu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p19pl6n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p1ca3i8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p2bh4bb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p3vnl30 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p453i5r {
    gm_frame h;
    gm_tjftu5su6fh8e l0; /* args */
    gm_trqfvmjtt4sij l1; /* l */
    gm_tjftu5su6fh8e l2; /* <tmp> */
    gm_b16_8 ret;
};
struct gm_fr_format_p4urhue {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p5cs5qn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p6429rr {
    gm_frame h;
    gm_t0n038639lfeq l0; /* args */
    gm_trqfvmjtt4sij l1; /* l */
    gm_t0n038639lfeq l2; /* <tmp> */
    gm_b16_8 ret;
};
struct gm_fr_format_p66k75v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p73hfi0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p746ttf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p79hah5 {
    gm_frame h;
    gm_th2d9c7aju8hp l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_p7hqke6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p7ogfqk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p7shig5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p7tc45u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p81u28b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p8e3d4v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p8g83hq {
    gm_frame h;
    gm_th2d9c7aju8hp l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_p8lglmo {
    gm_frame h;
    gm_tftk845adsq6p l0; /* args */
    gm_trqfvmjtt4sij l1; /* l */
    gm_tftk845adsq6p l2; /* <tmp> */
    gm_b16_8 ret;
};
struct gm_fr_format_p8qi5m3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p95juln {
    gm_frame h;
    gm_thognv9odov03 l0; /* args */
    gm_trqfvmjtt4sij l1; /* l */
    gm_thognv9odov03 l2; /* <tmp> */
    gm_b16_8 ret;
};
struct gm_fr_format_p9hcrrd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_padvetv {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_pah1p62 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_paoqjas {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_patlqq0 {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_pb6f6q3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pbl7gp4 {
    gm_frame h;
    gm_tb240l3vp384j l0; /* args */
    gm_trqfvmjtt4sij l1; /* l */
    gm_tb240l3vp384j l2; /* <tmp> */
    gm_b16_8 ret;
};
struct gm_fr_format_pbrbg1u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pc4vo4p {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pcmnhpk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pcosh30 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pdaa5kj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pdashts {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pdfq7vh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pe0ujmq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pe22rd6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_peglcgm {
    gm_frame h;
    gm_tud7oovfvnf43 l0; /* args */
    gm_trqfvmjtt4sij l1; /* l */
    gm_tud7oovfvnf43 l2; /* <tmp> */
    gm_b16_8 ret;
};
struct gm_fr_format_pepv3ej {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_pf7dqps {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pgi3jha {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_phh9f1s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pj28nou {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pkfb5m7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pkmkakl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pkralb0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pkrd613 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pl7hkg4 {
    gm_frame h;
    gm_tq3m5qgvkpje8 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_pp4eqa6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pplcoh0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ppsaaca {
    gm_frame h;
    gm_tcir0vf4307lp l0; /* args */
    gm_trqfvmjtt4sij l1; /* l */
    gm_tcir0vf4307lp l2; /* <tmp> */
    gm_b16_8 ret;
};
struct gm_fr_format_pra4lrk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ps8id4k {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_psa2gmp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pscs6r9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pskrfl8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pstpj8o {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pu04c4a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pugrsg9 {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_pv2p696 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pvddll3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reserve_d1qo8mf {
    gm_frame h;
    gm_b0_1 ret;
};
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_r70pji5(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_0cdgot2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_1rjpbcm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_4afisuh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_7pqs7ja(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_8b1nai0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ajc9dso(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_g7jrrjf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_kgnn0ne(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_l516bmv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_poodd38(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2avlv1h(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2avlv1h_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2avlv1h_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2bh0ost(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2bh0ost_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2kt92vg(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2kt92vg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_65ee4ra(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_65ee4ra_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_74pd3in(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_74pd3in_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_90sorfv(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_90sorfv_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9117rt8(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9117rt8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_91p2vd2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_91p2vd2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9221qv6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9221qv6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_92fech4(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_92fech4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9453blg(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9453blg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_954a9tt(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_954a9tt_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_95e0vi0(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_95e0vi0_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97a06cr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97a06cr_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97caksn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97caksn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97etovl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97etovl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97n5glo(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97n5glo_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9811271(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9811271_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_985clkf(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99gc605(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99gc605_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99io0r6(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99io0r6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9brtl91(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9brtl91_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9bu8r25(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9bu8r25_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c0uitb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c0uitb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c3j64r(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c3j64r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9d8u2dd(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9d8u2dd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9dhbtp7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9dhbtp7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ebsfc3(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ebsfc3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9g4m5fi(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9g4m5fi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9g7fct9(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9g7fct9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9h7i0ht(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9h7i0ht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9hc1bpq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9hc1bpq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9hpfisf(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9hpfisf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i45r57(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i45r57_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i81nmj(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i81nmj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ihba55(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ihba55_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ijbt7j(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ijbt7j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ildf4e(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ildf4e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9it6for(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9jq6spt(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9jq6spt_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9jq6spt_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9kev2a6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9kev2a6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9lchiud(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9lchiud_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9m5qmr2(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9m5qmr2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9mi733s(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9mi733s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9n2qn66(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9n2qn66_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nalvct(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nalvct_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ndqnou(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ndqnou_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nduket(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nduket_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nnk75h(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nnk75h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nv39ua(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nv39ua_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ogibc9(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ogibc9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ppmdmn(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ppmdmn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ppmdmn_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9pumrco(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9pumrco_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qajkj8(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qajkj8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qnvnsd(void *env, gm_node *cx, gm_node *inst, gm_tcc1rq4n1avb2 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qvncot(void *env, gm_node *cx, gm_node *inst, gm_tpl3q6e8s9qo1 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9r6mq5d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9r6mq5d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9rhpk5t(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9rhpk5t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9s56ahi(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9s56ahi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9t9dukb(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9t9dukb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9tg469g(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9tg469g_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9u3jvus(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9u3jvus_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ug250p(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_b3uc2q7(void *env, gm_node *cx, gm_node *inst, gm_tpl3q6e8s9qo1 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_b73b468(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_b73b468_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_bqgl4hq(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_bqgl4hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_c97t5s6(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_c97t5s6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_dq6oc41(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_dq6oc41_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_dq6oc41_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_dq6oc41_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_he6jnp0(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_hmhrs8a(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_j9cgp0l(void *env, gm_node *cx, gm_node *inst, gm_tcc1rq4n1avb2 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_jah3ip3(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_jah3ip3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_jfe99lk(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_jfe99lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0av4j5(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0av4j5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ej7hu(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0j9lf7(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0j9lf7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ke1h1(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ke1h1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p144a0o(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p144a0o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p16u9uu(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p16u9uu_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p19pl6n(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p19pl6n_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p1ca3i8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p1ca3i8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p2bh4bb(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p2bh4bb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p3vnl30(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p3vnl30_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_p453i5r(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_p453i5r_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p4urhue(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p4urhue_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p5cs5qn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p5cs5qn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_p6429rr(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_p6429rr_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p66k75v(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p66k75v_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p73hfi0(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p73hfi0_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p746ttf(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p746ttf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p746ttf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p79hah5(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p79hah5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7hqke6(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7hqke6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7ogfqk(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7ogfqk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7shig5(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7tc45u(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7tc45u_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p81u28b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p81u28b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8e3d4v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8e3d4v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8g83hq(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8g83hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_p8lglmo(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_p8lglmo_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8qi5m3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8qi5m3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_p95juln(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_p95juln_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p9hcrrd(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p9hcrrd_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_padvetv(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_padvetv_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pah1p62(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pah1p62_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_paoqjas(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_paoqjas_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_patlqq0(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_patlqq0_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pb6f6q3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pb6f6q3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_pbl7gp4(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_pbl7gp4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pbrbg1u(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pbrbg1u_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pc4vo4p(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pc4vo4p_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcmnhpk(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcmnhpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcosh30(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcosh30_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdaa5kj(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdaa5kj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdashts(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdashts_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdfq7vh(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdfq7vh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pe0ujmq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pe22rd6(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pe22rd6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_peglcgm(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_peglcgm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pepv3ej(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pepv3ej_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pf7dqps(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pf7dqps_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pgi3jha(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pgi3jha_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_phh9f1s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_phh9f1s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pj28nou(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pj28nou_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkfb5m7(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkmkakl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkmkakl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkralb0(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkralb0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkrd613(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkrd613_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pl7hkg4(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pl7hkg4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pp4eqa6(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pplcoh0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pplcoh0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ppsaaca(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ppsaaca_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pra4lrk(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pra4lrk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ps8id4k(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ps8id4k_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_psa2gmp(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_psa2gmp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pskrfl8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pskrfl8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pstpj8o(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pstpj8o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pu04c4a(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pu04c4a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pugrsg9(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pugrsg9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pv2p696(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pv2p696_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pvddll3(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pvddll3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_q33vns6(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rc5a5cm(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rc5a5cm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rjku2j1(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rjku2j1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rkil4k4(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rkil4k4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_sgbmjoc(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_sgbmjoc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_tvv8ue7(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_tvv8ue7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_v38mj3a(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_v38mj3a_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_v81ckql(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_v81ckql_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_v81ckql_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
GM_NOINLINE bool gm_pf0aqhubr4up(void *code, void *env, gm_node *cx, const void *d, uintptr_t n);
GM_NOINLINE bool gm_pfk8csn7us23(void *code, void *env, gm_node *cx, const gm_type *t, const void *v, const gm_spec *s);
extern const uint8_t gm_s0814i1l1mghr[13];
extern const uint8_t gm_s0ri8hi6r25m8[37];
extern const uint8_t gm_s0s3f0v5p7674[27];
extern const uint8_t gm_s108thc59vc7u[37];
extern const uint8_t gm_s129bqtq598qj[54];
extern const uint8_t gm_s1eo6mkdbgh2b[38];
extern const uint8_t gm_s1fgdl7ip6gho[48];
extern const uint8_t gm_s1jdtclvlju06[9];
extern const uint8_t gm_s1ovafc1al0fu[58];
extern const uint8_t gm_s1pandl18hjn0[61];
extern const uint8_t gm_s22cd6dihn1b9[11];
extern const uint8_t gm_s23ifilt9knnp[18];
extern const uint8_t gm_s25vte7651epu[81];
extern const uint8_t gm_s2bl27qev8o2g[47];
extern const uint8_t gm_s2gckjtbn826k[7];
extern const uint8_t gm_s2keeidsqic9l[41];
extern const uint8_t gm_s2lcii16lv48g[9];
extern const uint8_t gm_s3bddqij01brp[83];
extern const uint8_t gm_s3qo1c5fkeqfk[67];
extern const uint8_t gm_s40jlud5pi248[16];
extern const uint8_t gm_s419erk5rpblh[39];
extern const uint8_t gm_s4b7rupj9231c[111];
extern const uint8_t gm_s4bovq0eevpad[23];
extern const uint8_t gm_s4k7tmsh4glbh[77];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s4qk61iuf37tf[23];
extern const uint8_t gm_s504uhu5un9s8[18];
extern const uint8_t gm_s549ovfagm2jd[78];
extern const uint8_t gm_s5s65385he1ib[24];
extern const uint8_t gm_s5t5jm6ask6ip[15];
extern const uint8_t gm_s6tk7vj0njd3g[35];
extern const uint8_t gm_s7ennks0q0vis[51];
extern const uint8_t gm_s7lb197di7d72[37];
extern const uint8_t gm_s86s8nstj5qij[54];
extern const uint8_t gm_s8mre3qset1hp[60];
extern const uint8_t gm_s8mrl2natb3kq[162];
extern const uint8_t gm_s8ok287s0vtoq[38];
extern const uint8_t gm_s8ph5bt10ogvd[10];
extern const uint8_t gm_s90aivk1p6or5[16];
extern const uint8_t gm_s9abd2e9it4et[67];
extern const uint8_t gm_s9ijlf0rj4app[21];
extern const uint8_t gm_s9jd8cvhje3jm[26];
extern const uint8_t gm_s9vtro0rvol4u[17];
extern const uint8_t gm_sal52ei1j638k[17];
extern const uint8_t gm_sao8o4uk8stf6[4];
extern const uint8_t gm_sb3rojsgtqj4c[119];
extern const uint8_t gm_sbg03hl2obk72[10];
extern const uint8_t gm_sbgq7nu8h4cju[22];
extern const uint8_t gm_sbo7m36i0vhb6[78];
extern const uint8_t gm_scd34uli7vuuj[20];
extern const uint8_t gm_scvbgrionqh1g[75];
extern const uint8_t gm_scviua4g9o7rp[62];
extern const uint8_t gm_sdfl2t7s13ucr[12];
extern const uint8_t gm_sdinre9qvo2vq[28];
extern const uint8_t gm_sduaucpbcr6v5[69];
extern const uint8_t gm_sead5oitv3opu[39];
extern const uint8_t gm_seak1jbr9qmd1[9];
extern const uint8_t gm_sejjhtlr11ojd[60];
extern const uint8_t gm_sellfthspl9li[9];
extern const uint8_t gm_semec5mr3jo2t[73];
extern const uint8_t gm_sencmbgnvrve5[18];
extern const uint8_t gm_ser747td9jt8d[41];
extern const uint8_t gm_sescofr8m4g3o[5];
extern const uint8_t gm_sg21seebcl9q4[8];
extern const uint8_t gm_sg47f6qrh6jrs[32];
extern const uint8_t gm_sg5uvbf14q54s[21];
extern const uint8_t gm_sg972g96hnmsm[59];
extern const uint8_t gm_sg9g5p2e4brnh[62];
extern const uint8_t gm_sgb522dnrltds[37];
extern const uint8_t gm_sgekdmqbrecpp[9];
extern const uint8_t gm_sglth7tdmuslc[25];
extern const uint8_t gm_sgooul7ab8sa1[65];
extern const uint8_t gm_sh50kc23mi3vj[36];
extern const uint8_t gm_shpjv534b7s2h[159];
extern const uint8_t gm_sidnluipf6dvu[21];
extern const uint8_t gm_sivr8g8c8o0kq[13];
extern const uint8_t gm_sj9kuut55po7f[46];
extern const uint8_t gm_sjnu6spl5smv6[107];
extern const uint8_t gm_skeo8nnnc4o7f[40];
extern const uint8_t gm_skfdav0cuo9ri[14];
extern const uint8_t gm_sknpneumdgqfs[38];
extern const uint8_t gm_skr3v6bd9t3ir[59];
extern const uint8_t gm_sldehiepn7rta[6];
extern const uint8_t gm_slf586p66t9db[6];
extern const uint8_t gm_slhpgan94a7og[28];
extern const uint8_t gm_sm03uudimlmgi[59];
extern const uint8_t gm_sm2qh69a2gq0m[51];
extern const uint8_t gm_smhvmmegaur89[7];
extern const uint8_t gm_smlfucs8bng1c[38];
extern const uint8_t gm_smn8ri8lgliej[29];
extern const uint8_t gm_smrmke0a8tkf0[120];
extern const uint8_t gm_sncgl1t0uiqr4[17];
extern const uint8_t gm_sni0seheggmp0[30];
extern const uint8_t gm_snsdttqt02uug[12];
extern const uint8_t gm_so99jjk23jgg8[5];
extern const uint8_t gm_soaev64pou0k6[54];
extern const uint8_t gm_sodq0gu838ini[139];
extern const uint8_t gm_soh97sflbds87[11];
extern const uint8_t gm_sp89n0q56psee[36];
extern const uint8_t gm_spducfcn5c083[69];
extern const uint8_t gm_spsa2s2u3gd3f[5];
extern const uint8_t gm_spvk46905osdv[32];
extern const uint8_t gm_sq87o4fbigdsl[17];
extern const uint8_t gm_sq94cop5evc92[18];
extern const char gm_src3d0v42kavhv7[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srgstc3785gqh[21];
extern const uint8_t gm_ss0fg79bi9l5f[6];
extern const uint8_t gm_ssmrcd4t8h50s[7];
extern const uint8_t gm_st85s3r88gecq[14];
extern const uint8_t gm_stb6fe3d6kn09[79];
extern const uint8_t gm_stla84k0knhb0[12];
extern const uint8_t gm_su13ngtdjura3[15];
extern const uint8_t gm_sup9bfr0np428[9];
extern const uint8_t gm_suqogp9sflci8[12];
extern const uint8_t gm_suuom57a6mmi7[31];
extern const uint8_t gm_svd9icup57bmm[27];
extern const uint8_t gm_svkrgqfhch293[8];
extern const uint8_t gm_svmt0iljnadus[4];
extern const gm_tmpl gm_tpl04hr2npsr626;
extern const gm_tmpl gm_tpl0eumfheo3vtt;
extern const gm_tmpl gm_tpl1dleoebfmvhp;
extern const gm_tmpl gm_tpl1esj64hm706h;
extern const gm_tmpl gm_tpl1g1lh0kp24oa;
extern const gm_tmpl gm_tpl1okik3clcoee;
extern const gm_tmpl gm_tpl335dut97l9dl;
extern const gm_tmpl gm_tpl3dk57j0u1551;
extern const gm_tmpl gm_tpl3g6m615e5f14;
extern const gm_tmpl gm_tpl3ssq6hkk3qrj;
extern const gm_tmpl gm_tpl4524ekle00ud;
extern const gm_tmpl gm_tpl460itqvve0p4;
extern const gm_tmpl gm_tpl48fg75b976dc;
extern const gm_tmpl gm_tpl4clb07vpsm45;
extern const gm_tmpl gm_tpl4da5g6o10ghc;
extern const gm_tmpl gm_tpl4t11fkqh738f;
extern const gm_tmpl gm_tpl5d3ksa1ntdkn;
extern const gm_tmpl gm_tpl5g0hj2vn6uah;
extern const gm_tmpl gm_tpl5jffirbo3a3v;
extern const gm_tmpl gm_tpl5k9cbtln6m3f;
extern const gm_tmpl gm_tpl5s6q12qjusi2;
extern const gm_tmpl gm_tpl5sv1c5aseav3;
extern const gm_tmpl gm_tpl642cf7k81lop;
extern const gm_tmpl gm_tpl74dmth5ruhtv;
extern const gm_tmpl gm_tpl7aoj9fb7u714;
extern const gm_tmpl gm_tpl7ll3166bkl17;
extern const gm_tmpl gm_tpl7qfg883s3b97;
extern const gm_tmpl gm_tpl8mdj3nc4lpjv;
extern const gm_tmpl gm_tpl9jjhckj7f3cl;
extern const gm_tmpl gm_tpl9red218f96cc;
extern const gm_tmpl gm_tpl9v7lb7n4a602;
extern const gm_tmpl gm_tplbbb2359ajcoh;
extern const gm_tmpl gm_tplbj4npuroda3f;
extern const gm_tmpl gm_tplbmf4neusqbo5;
extern const gm_tmpl gm_tplbndaeg2jut2s;
extern const gm_tmpl gm_tplc65rc46hqohp;
extern const gm_tmpl gm_tplceemmmm7iuq6;
extern const gm_tmpl gm_tplcktokqd7n6fo;
extern const gm_tmpl gm_tplcseelhcfsg75;
extern const gm_tmpl gm_tpld7ebjjnpmsr0;
extern const gm_tmpl gm_tpldj14c3jgvlnb;
extern const gm_tmpl gm_tpldp3bk13rlc44;
extern const gm_tmpl gm_tple377dkn6pj7u;
extern const gm_tmpl gm_tple63p32c9sech;
extern const gm_tmpl gm_tplf11rsbkg9afs;
extern const gm_tmpl gm_tplf2ivserdf4ic;
extern const gm_tmpl gm_tplf3e41f3siie3;
extern const gm_tmpl gm_tplfbtlvu2isf2h;
extern const gm_tmpl gm_tplfjobpnodgc6e;
extern const gm_tmpl gm_tplfuin6hfnfo1c;
extern const gm_tmpl gm_tplgj9d3igk4i62;
extern const gm_tmpl gm_tplhdl77lh496h8;
extern const gm_tmpl gm_tplhen8m8tu01kk;
extern const gm_tmpl gm_tplhfdokrq767sh;
extern const gm_tmpl gm_tplhghj93ore8u2;
extern const gm_tmpl gm_tpli7hldrrhg7sr;
extern const gm_tmpl gm_tplibsdn3f4sfh0;
extern const gm_tmpl gm_tplicg84n3os024;
extern const gm_tmpl gm_tplicmhpq9e6sbc;
extern const gm_tmpl gm_tpliu52igp1lbt6;
extern const gm_tmpl gm_tplivckk5jvcluc;
extern const gm_tmpl gm_tplj2qf541fmi6f;
extern const gm_tmpl gm_tplj7a4hf9tva3v;
extern const gm_tmpl gm_tpljlq7g92vhf83;
extern const gm_tmpl gm_tpljpjg7sv41er0;
extern const gm_tmpl gm_tpljucl1tv02je2;
extern const gm_tmpl gm_tpljveu49ijrgsk;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplksrq9kcn68vt;
extern const gm_tmpl gm_tpll4f2ihchoe9c;
extern const gm_tmpl gm_tpllbu1ke0v3v7a;
extern const gm_tmpl gm_tplld08lp5kl07i;
extern const gm_tmpl gm_tplls1lesito750;
extern const gm_tmpl gm_tplm7tetbq1snr9;
extern const gm_tmpl gm_tplmdrqv39apuot;
extern const gm_tmpl gm_tplmf3sceb1v6sh;
extern const gm_tmpl gm_tplmiqlr2bu75gm;
extern const gm_tmpl gm_tplmo1fik79j6ea;
extern const gm_tmpl gm_tpln3pn1n1dh0up;
extern const gm_tmpl gm_tpln5ioe1q518f0;
extern const gm_tmpl gm_tplngknbnp9i821;
extern const gm_tmpl gm_tplnm352386bmep;
extern const gm_tmpl gm_tplnrt3ito76b2v;
extern const gm_tmpl gm_tplnutbsbls06ko;
extern const gm_tmpl gm_tplnv6l3ecgreid;
extern const gm_tmpl gm_tploh8l9phm91d3;
extern const gm_tmpl gm_tploi209478dqb1;
extern const gm_tmpl gm_tplos5garngkrde;
extern const gm_tmpl gm_tplp6jg18c6b0t9;
extern const gm_tmpl gm_tplp7srseh4nakh;
extern const gm_tmpl gm_tplp81h2rbu9gd2;
extern const gm_tmpl gm_tplp93m8c6u3nrp;
extern const gm_tmpl gm_tplpa4i214gb17v;
extern const gm_tmpl gm_tplplkqcb01ocrd;
extern const gm_tmpl gm_tplqd1jqet3gtu1;
extern const gm_tmpl gm_tplqhs9rq8p7che;
extern const gm_tmpl gm_tplr1l6j6lijfer;
extern const gm_tmpl gm_tplrlqq48dtu7p5;
extern const gm_tmpl gm_tplrtd64pk59l9s;
extern const gm_tmpl gm_tplsfkokuc5r1td;
extern const gm_tmpl gm_tplsfvmvc84j85p;
extern const gm_tmpl gm_tplsiiifs0eedvi;
extern const gm_tmpl gm_tplt1lu36t604pk;
extern const gm_tmpl gm_tplt8hcvvk31bg7;
extern const gm_tmpl gm_tpltm9r5n97je13;
extern const gm_tmpl gm_tplu2kaori4llai;
extern const gm_tmpl gm_tplubod389iot6h;
extern const gm_tmpl gm_tpluoji9akrnj9c;
extern const gm_tmpl gm_tplurkkmrij8g4f;
extern const gm_tmpl gm_tpluuj281d42vhc;
extern const gm_tmpl gm_tpluuksm24afvp0;
extern const gm_tmpl gm_tplv05t19d54qoj;
extern const gm_tmpl gm_tplv8ckuk7p1s8m;
extern const gm_tmpl gm_tplvkf7arb107q2;
extern const gm_tmpl gm_tplvqa9kv7qt4oc;
extern const gm_tmpl gm_tplvuahs93lrft8;
extern const gm_tmpl gm_tplvvic2bq8a97l;
extern const gm_type gm_ty0iqiubfm7e;
extern const gm_type gm_ty467d5cm1d5;
extern const gm_type gm_ty6groq37ram;
extern const gm_type gm_ty929lennfd3;
extern const gm_type gm_tyb2nno7n67r;
extern const gm_type gm_tybihgc69jv3;
extern const gm_type gm_tyqqajgod2bb;
extern const gm_type gm_tysqt22rph28;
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
inline __attribute__((aligned(4))) void gm_f_deinit_r70pji5(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_r70pji5 F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)1ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)1ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_ijtp9lo();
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_0cdgot2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_0cdgot2 F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_format_9u9ohk5 *)((&F.h)->up))->l1);
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_1rjpbcm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_1rjpbcm F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_format_p8lglmo *)((&F.h)->up))->l1);
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_4afisuh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_4afisuh F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_format_p6429rr *)((&F.h)->up))->l1);
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_7pqs7ja(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_7pqs7ja F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_format_90sorfv *)((&F.h)->up))->l1);
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_8b1nai0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_8b1nai0 F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_format_ppsaaca *)((&F.h)->up))->l1);
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ajc9dso(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_ajc9dso F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_format_peglcgm *)((&F.h)->up))->l1);
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_g7jrrjf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_g7jrrjf F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_format_p95juln *)((&F.h)->up))->l1);
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_kgnn0ne(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_kgnn0ne F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_format_92fech4 *)((&F.h)->up))->l1);
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_l516bmv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_l516bmv F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_format_p453i5r *)((&F.h)->up))->l1);
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_poodd38(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_poodd38 F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_format_pbl7gp4 *)((&F.h)->up))->l1);
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9117rt8(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_9117rt8 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9vtro0rvol4u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplivckk5jvcluc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9117rt8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_9117rt8 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9vtro0rvol4u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_n3u30k9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplivckk5jvcluc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_91p2vd2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_91p2vd2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1fgdl7ip6gho));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(47));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9jjhckj7f3cl), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_91p2vd2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_91p2vd2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1fgdl7ip6gho));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(47));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9jjhckj7f3cl), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9221qv6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9221qv6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sivr8g8c8o0kq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplplkqcb01ocrd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9221qv6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9221qv6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sivr8g8c8o0kq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplplkqcb01ocrd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9453blg(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9453blg F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soaev64pou0k6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl48fg75b976dc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9453blg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9453blg F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soaev64pou0k6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl48fg75b976dc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_954a9tt(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_954a9tt F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9jd8cvhje3jm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tpluuj281d42vhc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_954a9tt_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_954a9tt F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9jd8cvhje3jm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpluuj281d42vhc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_95e0vi0(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_95e0vi0 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sm2qh69a2gq0m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(50));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplu2kaori4llai), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_95e0vi0_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_95e0vi0 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sm2qh69a2gq0m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(50));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplu2kaori4llai), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97a06cr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_97a06cr F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sp89n0q56psee));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljlq7g92vhf83), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97a06cr_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_97a06cr F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sp89n0q56psee));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljlq7g92vhf83), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97caksn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_97caksn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbgq7nu8h4cju));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(21));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbbb2359ajcoh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97caksn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_97caksn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbgq7nu8h4cju));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(21));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbbb2359ajcoh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97etovl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_97etovl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8ok287s0vtoq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplibsdn3f4sfh0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97etovl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_97etovl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8ok287s0vtoq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplibsdn3f4sfh0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97n5glo(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_97n5glo F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_scvbgrionqh1g));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(74));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplp6jg18c6b0t9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97n5glo_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_97n5glo F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_scvbgrionqh1g));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(74));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplp6jg18c6b0t9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9811271(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9811271 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sduaucpbcr6v5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(68));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tple377dkn6pj7u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9811271_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9811271 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sduaucpbcr6v5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(68));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tple377dkn6pj7u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_985clkf(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0) {
    struct gm_fr_format_985clkf F;
    gm_t9qn66h8f0ski gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qn66h8f0ski t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq87o4fbigdsl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_hmhrs8a((void *)NULL, cx, NULL, t2, ((void *)&gm_tplt1lu36t604pk), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99gc605(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_99gc605 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smhvmmegaur89));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_01lon97((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnv6l3ecgreid), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99gc605_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_99gc605 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smhvmmegaur89));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_01lon97_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnv6l3ecgreid), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99io0r6(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_99io0r6 F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sellfthspl9li));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_rc5a5cm((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tplf11rsbkg9afs), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99io0r6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_99io0r6 F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sellfthspl9li));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_rc5a5cm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tplf11rsbkg9afs), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9brtl91(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9brtl91 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbo7m36i0vhb6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(77));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmdrqv39apuot), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9brtl91_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9brtl91 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbo7m36i0vhb6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(77));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmdrqv39apuot), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9bu8r25(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9bu8r25 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4b7rupj9231c));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(110));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3dk57j0u1551), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9bu8r25_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9bu8r25 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4b7rupj9231c));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(110));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3dk57j0u1551), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c0uitb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9c0uitb F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s90aivk1p6or5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfuin6hfnfo1c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c0uitb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9c0uitb F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s90aivk1p6or5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfuin6hfnfo1c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c3j64r(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9c3j64r F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2keeidsqic9l));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpld7ebjjnpmsr0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c3j64r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9c3j64r F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2keeidsqic9l));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpld7ebjjnpmsr0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9d8u2dd(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9d8u2dd F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4k7tmsh4glbh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(76));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmo1fik79j6ea), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9d8u2dd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9d8u2dd F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4k7tmsh4glbh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(76));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmo1fik79j6ea), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9dhbtp7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9dhbtp7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7ennks0q0vis));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqhs9rq8p7che), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9dhbtp7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9dhbtp7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7ennks0q0vis));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqhs9rq8p7che), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9di2rrs F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8ph5bt10ogvd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsfkokuc5r1td), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9di2rrs F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8ph5bt10ogvd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsfkokuc5r1td), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ebsfc3(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ebsfc3 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_slhpgan94a7og));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_b16_8 t3 = gm_f_format_p6429rr((void *)NULL, cx, NULL, &(*(gm_t0n038639lfeq *)((uint8_t *)a0)), ((void *)&gm_tplfjobpnodgc6e), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ebsfc3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ebsfc3 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_slhpgan94a7og));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_b16_8 t3 = gm_f_format_p6429rr_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0n038639lfeq *)((uint8_t *)a0)), ((void *)&gm_tplfjobpnodgc6e), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9g4m5fi(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_9g4m5fi F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_su13ngtdjura3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(14));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplrlqq48dtu7p5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9g4m5fi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_9g4m5fi F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_su13ngtdjura3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(14));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplrlqq48dtu7p5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9g7fct9(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_9g7fct9 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sncgl1t0uiqr4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9red218f96cc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9g7fct9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_9g7fct9 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sncgl1t0uiqr4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9red218f96cc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9h7i0ht(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9h7i0ht F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3bddqij01brp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(82));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4clb07vpsm45), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9h7i0ht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9h7i0ht F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3bddqij01brp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(82));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4clb07vpsm45), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9hc1bpq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9hc1bpq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss0fg79bi9l5f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpln5ioe1q518f0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9hc1bpq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9hc1bpq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss0fg79bi9l5f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpln5ioe1q518f0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9hpfisf(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9hpfisf F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scviua4g9o7rp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplt8hcvvk31bg7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9hpfisf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9hpfisf F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scviua4g9o7rp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplt8hcvvk31bg7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i45r57(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9i45r57 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s86s8nstj5qij));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpljucl1tv02je2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i45r57_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9i45r57 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s86s8nstj5qij));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpljucl1tv02je2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i81nmj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9i81nmj F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_ser747td9jt8d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(40));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1g1lh0kp24oa), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i81nmj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9i81nmj F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_ser747td9jt8d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(40));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1g1lh0kp24oa), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ihba55(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ihba55 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s129bqtq598qj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(53));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpldj14c3jgvlnb), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ihba55_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ihba55 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s129bqtq598qj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(53));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpldj14c3jgvlnb), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ijbt7j(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ijbt7j F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sodq0gu838ini));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(138));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpl335dut97l9dl), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ijbt7j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ijbt7j F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sodq0gu838ini));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(138));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpl335dut97l9dl), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ildf4e(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9ildf4e F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6tk7vj0njd3g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(34));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmiqlr2bu75gm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ildf4e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9ildf4e F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6tk7vj0njd3g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(34));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmiqlr2bu75gm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9it6for(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9it6for F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb3rojsgtqj4c));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(118));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1esj64hm706h), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9jq6spt(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9jq6spt F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snsdttqt02uug));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl460itqvve0p4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9jq6spt_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9jq6spt F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snsdttqt02uug));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl460itqvve0p4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9jq6spt_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9jq6spt F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snsdttqt02uug));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl460itqvve0p4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9kev2a6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9kev2a6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slf586p66t9db));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplp81h2rbu9gd2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9kev2a6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9kev2a6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slf586p66t9db));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplp81h2rbu9gd2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9lchiud(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_9lchiud F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8mre3qset1hp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(59));
    gm_b16_8 t4 = gm_f_format_2bh0ost((void *)NULL, cx, NULL, t2, ((void *)&gm_tplp93m8c6u3nrp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9lchiud_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_9lchiud F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8mre3qset1hp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(59));
    gm_b16_8 t4 = gm_f_format_2bh0ost_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplp93m8c6u3nrp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9m5qmr2(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9m5qmr2 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svkrgqfhch293));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsfvmvc84j85p), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9m5qmr2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9m5qmr2 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svkrgqfhch293));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsfvmvc84j85p), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9mi733s(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9mi733s F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_shpjv534b7s2h));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(158));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5sv1c5aseav3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9mi733s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9mi733s F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_shpjv534b7s2h));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(158));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5sv1c5aseav3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9n2qn66(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9n2qn66 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg47f6qrh6jrs));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(31));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5g0hj2vn6uah), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9n2qn66_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9n2qn66 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg47f6qrh6jrs));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(31));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5g0hj2vn6uah), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nalvct(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9nalvct F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgb522dnrltds));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_2kt92vg((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplceemmmm7iuq6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nalvct_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9nalvct F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgb522dnrltds));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_2kt92vg_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplceemmmm7iuq6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ndqnou(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ndqnou F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s23ifilt9knnp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(17));
    gm_b16_8 t3 = gm_f_format_jfe99lk((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tpl5s6q12qjusi2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ndqnou_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ndqnou F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s23ifilt9knnp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(17));
    gm_b16_8 t3 = gm_f_format_jfe99lk_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tpl5s6q12qjusi2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nduket(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9nduket F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s25vte7651epu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(80));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl74dmth5ruhtv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nduket_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9nduket F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s25vte7651epu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(80));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl74dmth5ruhtv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nnk75h(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_9nnk75h F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssmrcd4t8h50s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tploh8l9phm91d3), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nnk75h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_9nnk75h F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssmrcd4t8h50s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tploh8l9phm91d3), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nv39ua(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9nv39ua F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1jdtclvlju06));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplfbtlvu2isf2h), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nv39ua_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9nv39ua F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1jdtclvlju06));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplfbtlvu2isf2h), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ogibc9(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ogibc9 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1ovafc1al0fu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(57));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplos5garngkrde), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ogibc9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ogibc9 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1ovafc1al0fu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(57));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplos5garngkrde), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ppmdmn(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ppmdmn F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sidnluipf6dvu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_v81ckql((void *)NULL, cx, NULL, &(*(gm_tqf6mlug120km *)((uint8_t *)a0)), ((void *)&gm_tpliu52igp1lbt6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ppmdmn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ppmdmn F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sidnluipf6dvu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_v81ckql_s8bq5vr((void *)NULL, cx, NULL, &(*(gm_tqf6mlug120km *)((uint8_t *)a0)), ((void *)&gm_tpliu52igp1lbt6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ppmdmn_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ppmdmn F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sidnluipf6dvu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_v81ckql_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tqf6mlug120km *)((uint8_t *)a0)), ((void *)&gm_tpliu52igp1lbt6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9pumrco(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_9pumrco F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sal52ei1j638k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tplc65rc46hqohp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9pumrco_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_9pumrco F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sal52ei1j638k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplc65rc46hqohp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qajkj8(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9qajkj8 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_st85s3r88gecq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl7ll3166bkl17), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qajkj8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9qajkj8 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_st85s3r88gecq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl7ll3166bkl17), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qnvnsd(void *env, gm_node *cx, gm_node *inst, gm_tcc1rq4n1avb2 a0) {
    struct gm_fr_format_9qnvnsd F;
    gm_tcc1rq4n1avb2 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tcc1rq4n1avb2 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smn8ri8lgliej));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_j9cgp0l((void *)NULL, cx, NULL, t2, ((void *)&gm_tplr1l6j6lijfer), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qvncot(void *env, gm_node *cx, gm_node *inst, gm_tpl3q6e8s9qo1 a0) {
    struct gm_fr_format_9qvncot F;
    gm_tpl3q6e8s9qo1 gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tpl3q6e8s9qo1 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_b3uc2q7((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9r6mq5d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_9r6mq5d F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s40jlud5pi248));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnrt3ito76b2v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9r6mq5d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_9r6mq5d F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s40jlud5pi248));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnrt3ito76b2v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9s56ahi(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_9s56ahi F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sescofr8m4g3o));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl642cf7k81lop), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9s56ahi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_9s56ahi F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sescofr8m4g3o));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl642cf7k81lop), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9t9dukb(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_9t9dukb F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sldehiepn7rta));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplld08lp5kl07i), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9t9dukb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_9t9dukb F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sldehiepn7rta));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_n3u30k9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplld08lp5kl07i), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9tg469g(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9tg469g F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sknpneumdgqfs));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldp3bk13rlc44), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9tg469g_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9tg469g F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sknpneumdgqfs));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldp3bk13rlc44), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9u3jvus(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0) {
    struct gm_fr_format_9u3jvus F;
    gm_t9qkh0rsooc8d gm_l0; /* args */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_c97t5s6((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9u3jvus_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0) {
    struct gm_fr_format_9u3jvus F;
    gm_t9qkh0rsooc8d gm_l0; /* args */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_c97t5s6_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ug250p(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ug250p F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgekdmqbrecpp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_he6jnp0((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplrtd64pk59l9s), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0av4j5(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p0av4j5 F;
    gm_tbccvikg6b96e gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4qk61iuf37tf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_2avlv1h((void *)NULL, cx, NULL, &(*(gm_tbccvikg6b96e *)((uint8_t *)a0)), ((void *)&gm_tpljveu49ijrgsk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0av4j5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p0av4j5 F;
    gm_tbccvikg6b96e gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4qk61iuf37tf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_2avlv1h_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbccvikg6b96e *)((uint8_t *)a0)), ((void *)&gm_tpljveu49ijrgsk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ej7hu(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p0ej7hu F;
    gm_tkpb4kplftgaa gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgooul7ab8sa1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(64));
    gm_b16_8 t3 = gm_f_format_q33vns6((void *)NULL, cx, NULL, &(*(gm_tkpb4kplftgaa *)((uint8_t *)a0)), ((void *)&gm_tplf3e41f3siie3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0j9lf7(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p0j9lf7 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s7lb197di7d72));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_65ee4ra((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tpl1okik3clcoee), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0j9lf7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p0j9lf7 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s7lb197di7d72));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_65ee4ra_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tpl1okik3clcoee), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ke1h1(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p0ke1h1 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s504uhu5un9s8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(17));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplbj4npuroda3f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ke1h1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p0ke1h1 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s504uhu5un9s8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(17));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplbj4npuroda3f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p144a0o(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_p144a0o F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg5uvbf14q54s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplls1lesito750), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p144a0o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_p144a0o F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg5uvbf14q54s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplls1lesito750), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p16u9uu(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p16u9uu F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3qo1c5fkeqfk));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(66));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplvuahs93lrft8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p16u9uu_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p16u9uu F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3qo1c5fkeqfk));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(66));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplvuahs93lrft8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p19pl6n(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p19pl6n F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_soh97sflbds87));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_01lon97((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplv8ckuk7p1s8m), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p19pl6n_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p19pl6n F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_soh97sflbds87));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_01lon97_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplv8ckuk7p1s8m), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p1ca3i8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_p1ca3i8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_suqogp9sflci8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpltm9r5n97je13), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p1ca3i8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_p1ca3i8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_suqogp9sflci8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpltm9r5n97je13), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p2bh4bb(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p2bh4bb F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sup9bfr0np428));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_74pd3in((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9v7lb7n4a602), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p2bh4bb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p2bh4bb F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sup9bfr0np428));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_74pd3in_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9v7lb7n4a602), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p3vnl30(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p3vnl30 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s549ovfagm2jd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(77));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5k9cbtln6m3f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p3vnl30_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p3vnl30 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s549ovfagm2jd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(77));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5k9cbtln6m3f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p4urhue(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_p4urhue F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spsa2s2u3gd3f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tple63p32c9sech), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p4urhue_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_p4urhue F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spsa2s2u3gd3f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tple63p32c9sech), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p5cs5qn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_p5cs5qn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stb6fe3d6kn09));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(78));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplj7a4hf9tva3v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p5cs5qn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_p5cs5qn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stb6fe3d6kn09));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(78));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplj7a4hf9tva3v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p66k75v(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p66k75v F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_semec5mr3jo2t));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(72));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplm7tetbq1snr9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p66k75v_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p66k75v F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_semec5mr3jo2t));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(72));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplm7tetbq1snr9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p73hfi0(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p73hfi0 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s419erk5rpblh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplf2ivserdf4ic), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p73hfi0_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p73hfi0 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s419erk5rpblh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplf2ivserdf4ic), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p746ttf(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p746ttf F;
    gm_tbccvikg6b96e gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbg03hl2obk72));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_2avlv1h((void *)NULL, cx, NULL, &(*(gm_tbccvikg6b96e *)((uint8_t *)a0)), ((void *)&gm_tplbmf4neusqbo5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p746ttf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p746ttf F;
    gm_tbccvikg6b96e gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbg03hl2obk72));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_2avlv1h_s8bq5vr((void *)NULL, cx, NULL, &(*(gm_tbccvikg6b96e *)((uint8_t *)a0)), ((void *)&gm_tplbmf4neusqbo5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p746ttf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p746ttf F;
    gm_tbccvikg6b96e gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbg03hl2obk72));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_2avlv1h_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbccvikg6b96e *)((uint8_t *)a0)), ((void *)&gm_tplbmf4neusqbo5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p79hah5(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p79hah5 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_suuom57a6mmi7));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_sgbmjoc((void *)NULL, cx, NULL, &(*(gm_th2d9c7aju8hp *)((uint8_t *)a0)), ((void *)&gm_tplnutbsbls06ko), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p79hah5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p79hah5 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_suuom57a6mmi7));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_sgbmjoc_sso7d0d((void *)NULL, cx, NULL, &(*(gm_th2d9c7aju8hp *)((uint8_t *)a0)), ((void *)&gm_tplnutbsbls06ko), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7hqke6(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_p7hqke6 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0s3f0v5p7674));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(26));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5jffirbo3a3v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7hqke6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_p7hqke6 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0s3f0v5p7674));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(26));
    gm_b16_8 t4 = gm_f_format_n3u30k9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5jffirbo3a3v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7ogfqk(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p7ogfqk F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_scd34uli7vuuj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_rc5a5cm((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tplhen8m8tu01kk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7ogfqk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p7ogfqk F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_scd34uli7vuuj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_rc5a5cm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tplhen8m8tu01kk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7shig5(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_p7shig5 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq94cop5evc92));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7qfg883s3b97), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7tc45u(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p7tc45u F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5s65385he1ib));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplicmhpq9e6sbc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7tc45u_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p7tc45u F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5s65385he1ib));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplicmhpq9e6sbc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p81u28b(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p81u28b F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spvk46905osdv));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(31));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4t11fkqh738f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p81u28b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p81u28b F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spvk46905osdv));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(31));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4t11fkqh738f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8e3d4v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_p8e3d4v F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9abd2e9it4et));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(66));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpljpjg7sv41er0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8e3d4v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_p8e3d4v F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9abd2e9it4et));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(66));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpljpjg7sv41er0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8g83hq(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p8g83hq F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sh50kc23mi3vj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_jah3ip3((void *)NULL, cx, NULL, &(*(gm_th2d9c7aju8hp *)((uint8_t *)a0)), ((void *)&gm_tplvqa9kv7qt4oc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8g83hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p8g83hq F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sh50kc23mi3vj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_jah3ip3_sso7d0d((void *)NULL, cx, NULL, &(*(gm_th2d9c7aju8hp *)((uint8_t *)a0)), ((void *)&gm_tplvqa9kv7qt4oc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8qi5m3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_p8qi5m3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skeo8nnnc4o7f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhghj93ore8u2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8qi5m3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_p8qi5m3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skeo8nnnc4o7f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhghj93ore8u2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p9hcrrd(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p9hcrrd F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1eo6mkdbgh2b));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(37));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqd1jqet3gtu1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p9hcrrd_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p9hcrrd F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1eo6mkdbgh2b));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(37));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqd1jqet3gtu1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_padvetv(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_padvetv F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg21seebcl9q4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplmf3sceb1v6sh), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_padvetv_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_padvetv F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg21seebcl9q4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplmf3sceb1v6sh), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pah1p62(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pah1p62 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0ri8hi6r25m8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1dleoebfmvhp), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pah1p62_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pah1p62 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0ri8hi6r25m8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1dleoebfmvhp), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_paoqjas(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_paoqjas F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg972g96hnmsm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tploi209478dqb1), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_paoqjas_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_paoqjas F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg972g96hnmsm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tploi209478dqb1), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_patlqq0(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_patlqq0 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5t5jm6ask6ip));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_v38mj3a((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplp7srseh4nakh), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_patlqq0_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_patlqq0 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5t5jm6ask6ip));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_v38mj3a_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplp7srseh4nakh), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pb6f6q3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pb6f6q3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1pandl18hjn0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(60));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3ssq6hkk3qrj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pb6f6q3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pb6f6q3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1pandl18hjn0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(60));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3ssq6hkk3qrj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pbrbg1u(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pbrbg1u F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sj9kuut55po7f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli7hldrrhg7sr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pbrbg1u_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pbrbg1u F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sj9kuut55po7f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli7hldrrhg7sr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pc4vo4p(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pc4vo4p F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sao8o4uk8stf6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplpa4i214gb17v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pc4vo4p_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pc4vo4p F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sao8o4uk8stf6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplpa4i214gb17v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcmnhpk(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pcmnhpk F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdfl2t7s13ucr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplksrq9kcn68vt), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcmnhpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pcmnhpk F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdfl2t7s13ucr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplksrq9kcn68vt), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcosh30(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pcosh30 F;
    gm_t5g5vgung6h6s gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9ijlf0rj4app));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_tvv8ue7((void *)NULL, cx, NULL, &(*(gm_t5g5vgung6h6s *)((uint8_t *)a0)), ((void *)&gm_tpluoji9akrnj9c), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcosh30_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pcosh30 F;
    gm_t5g5vgung6h6s gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9ijlf0rj4app));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_tvv8ue7_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5g5vgung6h6s *)((uint8_t *)a0)), ((void *)&gm_tpluoji9akrnj9c), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdaa5kj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pdaa5kj F;
    gm_ttu8kivjo4d63 gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s108thc59vc7u));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_rjku2j1((void *)NULL, cx, NULL, &(*(gm_ttu8kivjo4d63 *)((uint8_t *)a0)), ((void *)&gm_tplv05t19d54qoj), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdaa5kj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pdaa5kj F;
    gm_ttu8kivjo4d63 gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s108thc59vc7u));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_rjku2j1_sso7d0d((void *)NULL, cx, NULL, &(*(gm_ttu8kivjo4d63 *)((uint8_t *)a0)), ((void *)&gm_tplv05t19d54qoj), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdfq7vh(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pdfq7vh F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8mrl2natb3kq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(161));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl3g6m615e5f14), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdfq7vh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pdfq7vh F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8mrl2natb3kq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(161));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl3g6m615e5f14), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pe0ujmq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pe0ujmq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4bovq0eevpad));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplcktokqd7n6fo), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pe22rd6(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pe22rd6 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spducfcn5c083));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(68));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplcseelhcfsg75), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pe22rd6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pe22rd6 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spducfcn5c083));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(68));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplcseelhcfsg75), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pf7dqps(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pf7dqps F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so99jjk23jgg8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0eumfheo3vtt), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pf7dqps_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pf7dqps F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so99jjk23jgg8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0eumfheo3vtt), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pgi3jha(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_pgi3jha F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svmt0iljnadus));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplj2qf541fmi6f), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pgi3jha_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_pgi3jha F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svmt0iljnadus));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplj2qf541fmi6f), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_phh9f1s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_phh9f1s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sead5oitv3opu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvkf7arb107q2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_phh9f1s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_phh9f1s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sead5oitv3opu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvkf7arb107q2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkfb5m7(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pkfb5m7 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smlfucs8bng1c));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(37));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpll4f2ihchoe9c), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkmkakl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pkmkakl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skr3v6bd9t3ir));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplubod389iot6h), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkmkakl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pkmkakl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skr3v6bd9t3ir));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplubod389iot6h), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkralb0(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_pkralb0 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2gckjtbn826k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4da5g6o10ghc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkralb0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_pkralb0 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2gckjtbn826k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_n3u30k9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4da5g6o10ghc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkrd613(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pkrd613 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_seak1jbr9qmd1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_01lon97((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnm352386bmep), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkrd613_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pkrd613 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_seak1jbr9qmd1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_01lon97_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnm352386bmep), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pl7hkg4(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pl7hkg4 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg9g5p2e4brnh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(61));
    gm_b16_8 t3 = gm_f_format_b73b468((void *)NULL, cx, NULL, &(*(gm_tq3m5qgvkpje8 *)((uint8_t *)a0)), ((void *)&gm_tpl5d3ksa1ntdkn), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pl7hkg4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pl7hkg4 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg9g5p2e4brnh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(61));
    gm_b16_8 t3 = gm_f_format_b73b468_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tq3m5qgvkpje8 *)((uint8_t *)a0)), ((void *)&gm_tpl5d3ksa1ntdkn), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pp4eqa6(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pp4eqa6 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2lcii16lv48g));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_74pd3in((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplngknbnp9i821), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pplcoh0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pplcoh0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sencmbgnvrve5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhfdokrq767sh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pplcoh0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pplcoh0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sencmbgnvrve5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhfdokrq767sh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pra4lrk(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_pra4lrk F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0814i1l1mghr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhdl77lh496h8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pra4lrk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_pra4lrk F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0814i1l1mghr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhdl77lh496h8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ps8id4k(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ps8id4k F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2bl27qev8o2g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(46));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpluuksm24afvp0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ps8id4k_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ps8id4k F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2bl27qev8o2g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(46));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpluuksm24afvp0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_psa2gmp(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_psa2gmp F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s22cd6dihn1b9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl7aoj9fb7u714), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_psa2gmp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_psa2gmp F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s22cd6dihn1b9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl7aoj9fb7u714), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pscs6r9 F;
    gm_tommf4j9upomc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smrmke0a8tkf0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(119));
    gm_b16_8 t3 = gm_f_format_dq6oc41((void *)NULL, cx, NULL, &(*(gm_tommf4j9upomc *)((uint8_t *)a0)), ((void *)&gm_tplvvic2bq8a97l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pscs6r9 F;
    gm_tommf4j9upomc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smrmke0a8tkf0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(119));
    gm_b16_8 t3 = gm_f_format_dq6oc41_s3ehn79((void *)NULL, cx, NULL, &(*(gm_tommf4j9upomc *)((uint8_t *)a0)), ((void *)&gm_tplvvic2bq8a97l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pscs6r9 F;
    gm_tommf4j9upomc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smrmke0a8tkf0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(119));
    gm_b16_8 t3 = gm_f_format_dq6oc41_s8bq5vr((void *)NULL, cx, NULL, &(*(gm_tommf4j9upomc *)((uint8_t *)a0)), ((void *)&gm_tplvvic2bq8a97l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pscs6r9 F;
    gm_tommf4j9upomc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smrmke0a8tkf0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(119));
    gm_b16_8 t3 = gm_f_format_dq6oc41_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tommf4j9upomc *)((uint8_t *)a0)), ((void *)&gm_tplvvic2bq8a97l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pskrfl8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pskrfl8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjnu6spl5smv6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(106));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl04hr2npsr626), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pskrfl8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pskrfl8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjnu6spl5smv6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(106));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl04hr2npsr626), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pstpj8o(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_pstpj8o F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srgstc3785gqh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpln3pn1n1dh0up), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pstpj8o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_pstpj8o F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srgstc3785gqh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpln3pn1n1dh0up), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pu04c4a(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pu04c4a F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sni0seheggmp0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl8mdj3nc4lpjv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pu04c4a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pu04c4a F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sni0seheggmp0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl8mdj3nc4lpjv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pugrsg9(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pugrsg9 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sglth7tdmuslc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplbndaeg2jut2s), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pugrsg9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pugrsg9 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sglth7tdmuslc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplbndaeg2jut2s), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pv2p696(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pv2p696 F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stla84k0knhb0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_rkil4k4((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tpllbu1ke0v3v7a), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pv2p696_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pv2p696 F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stla84k0knhb0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_rkil4k4_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tpllbu1ke0v3v7a), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pvddll3(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pvddll3 F;
    gm_tommf4j9upomc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skfdav0cuo9ri));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_dq6oc41((void *)NULL, cx, NULL, &(*(gm_tommf4j9upomc *)((uint8_t *)a0)), ((void *)&gm_tplicg84n3os024), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pvddll3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pvddll3 F;
    gm_tommf4j9upomc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skfdav0cuo9ri));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_dq6oc41_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tommf4j9upomc *)((uint8_t *)a0)), ((void *)&gm_tplicg84n3os024), t2);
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
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)1ULL), ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_d1qo8mf F;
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
    gm_b16_8 t15 = gm_f_empty_slice_ijtp9lo();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_3cp9o8d((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_d1qo8mf F;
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
    gm_b16_8 t15 = gm_f_empty_slice_ijtp9lo();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_3cp9o8d_s3ehn79((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_d1qo8mf F;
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
    gm_b16_8 t15 = gm_f_empty_slice_ijtp9lo();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_3cp9o8d_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_d1qo8mf F;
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
    gm_b16_8 t15 = gm_f_empty_slice_ijtp9lo();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_3cp9o8d_sso7d0d((void *)NULL, cx, NULL, t13, t14, t16);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_0cdgot2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_1rjpbcm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_4afisuh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_7pqs7ja(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_8b1nai0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ajc9dso(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_g7jrrjf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_kgnn0ne(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_l516bmv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_poodd38(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_90sorfv(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_90sorfv F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 296u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)56ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 56);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_7pqs7ja, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 32));
        gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 40));
        const gm_tmpl *tp17 = (const gm_tmpl *)(t12);
        const void * vp17[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15)), (const void *)(((uint8_t *)&t16))};
        const gm_type *vd17[] = {&gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_tyb2nno7n67r, &gm_ty0iqiubfm7e};
        static const uint8_t vs17[] = {1, 1, 0, 1};
        gm_closure t18 = t11;
        gm_node *ccx19 = t18.cx;
        for (uint32_t k17 = 0;; k17++) {
            if ((tp17->text[k17].len != 0 && gm_pf0aqhubr4up(t18.code, t18.env, ccx19, tp17->text[k17].ptr, tp17->text[k17].len))) {
                goto gm_ld3_1;
            }
            if (k17 == tp17->n) break;
            uint32_t j17 = tp17->arg[k17];
            if (((!tp17->fmt[k17] && vs17[j17]) ? (GM_LD(uintptr_t, (const uint8_t *)vp17[j17] + 8) != 0 && gm_pf0aqhubr4up(t18.code, t18.env, ccx19, GM_LD(void *, vp17[j17]), GM_LD(uintptr_t, (const uint8_t *)vp17[j17] + 8))) : gm_pfk8csn7us23(t18.code, t18.env, ccx19, vd17[j17], vp17[j17], tp17->fmt[k17]))) {
                goto gm_ld3_1;
            }
        }
        void * t20 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t21 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t20);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t21;
    }
    goto gm_ls22;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t24 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t24);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls22:;
gm_lb1:;
    gm_b16_8 t25 = gm_l5;
    F.ret = t25;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_90sorfv_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_90sorfv F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 296u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)56ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 56);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_7pqs7ja, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 32));
        gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 40));
        const gm_tmpl *tp17 = (const gm_tmpl *)(t12);
        const void * vp17[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15)), (const void *)(((uint8_t *)&t16))};
        const gm_type *vd17[] = {&gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_tyb2nno7n67r, &gm_ty0iqiubfm7e};
        static const uint8_t vs17[] = {1, 1, 0, 1};
        gm_closure t18 = t11;
        gm_node *ccx19 = t18.cx;
        for (uint32_t k17 = 0;; k17++) {
            if ((tp17->text[k17].len != 0 && gm_pf0aqhubr4up(t18.code, t18.env, ccx19, tp17->text[k17].ptr, tp17->text[k17].len))) {
                goto gm_ld3_1;
            }
            if (k17 == tp17->n) break;
            uint32_t j17 = tp17->arg[k17];
            if (((!tp17->fmt[k17] && vs17[j17]) ? (GM_LD(uintptr_t, (const uint8_t *)vp17[j17] + 8) != 0 && gm_pf0aqhubr4up(t18.code, t18.env, ccx19, GM_LD(void *, vp17[j17]), GM_LD(uintptr_t, (const uint8_t *)vp17[j17] + 8))) : gm_pfk8csn7us23(t18.code, t18.env, ccx19, vd17[j17], vp17[j17], tp17->fmt[k17]))) {
                goto gm_ld3_1;
            }
        }
        void * t20 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t21 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t20);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t21;
    }
    goto gm_ls22;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t24 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t24);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls22:;
gm_lb1:;
    gm_b16_8 t25 = gm_l5;
    F.ret = t25;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9117rt8(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9117rt8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_91p2vd2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_91p2vd2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9221qv6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9221qv6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_92fech4(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_92fech4 F;
    gm_t2u4qamcbbgu0 gm_l0; /* args */
    gm_t2u4qamcbbgu0 gm_l2; /* <tmp> */
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 336u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)32ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)a0), 32);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_kgnn0ne, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 16));
        int64_t t15 = GM_LD(int64_t, (((uint8_t *)&gm_l2) + 24));
        const gm_tmpl *tp16 = (const gm_tmpl *)(t12);
        const void * vp16[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15))};
        const gm_type *vd16[] = {&gm_ty0iqiubfm7e, &gm_tyb2nno7n67r, &gm_tysqt22rph28};
        static const uint8_t vs16[] = {1, 0, 0};
        gm_closure t17 = t11;
        gm_node *ccx18 = t17.cx;
        for (uint32_t k16 = 0;; k16++) {
            if ((tp16->text[k16].len != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, tp16->text[k16].ptr, tp16->text[k16].len))) {
                goto gm_ld3_1;
            }
            if (k16 == tp16->n) break;
            uint32_t j16 = tp16->arg[k16];
            if (((!tp16->fmt[k16] && vs16[j16]) ? (GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8) != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, GM_LD(void *, vp16[j16]), GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8))) : gm_pfk8csn7us23(t17.code, t17.env, ccx18, vd16[j16], vp16[j16], tp16->fmt[k16]))) {
                goto gm_ld3_1;
            }
        }
        void * t19 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t20 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t20;
    }
    goto gm_ls21;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t23 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t23);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls21:;
gm_lb1:;
    gm_b16_8 t24 = gm_l5;
    F.ret = t24;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_92fech4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_92fech4 F;
    gm_t2u4qamcbbgu0 gm_l0; /* args */
    gm_t2u4qamcbbgu0 gm_l2; /* <tmp> */
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 336u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)32ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)a0), 32);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_kgnn0ne, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 16));
        int64_t t15 = GM_LD(int64_t, (((uint8_t *)&gm_l2) + 24));
        const gm_tmpl *tp16 = (const gm_tmpl *)(t12);
        const void * vp16[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15))};
        const gm_type *vd16[] = {&gm_ty0iqiubfm7e, &gm_tyb2nno7n67r, &gm_tysqt22rph28};
        static const uint8_t vs16[] = {1, 0, 0};
        gm_closure t17 = t11;
        gm_node *ccx18 = t17.cx;
        for (uint32_t k16 = 0;; k16++) {
            if ((tp16->text[k16].len != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, tp16->text[k16].ptr, tp16->text[k16].len))) {
                goto gm_ld3_1;
            }
            if (k16 == tp16->n) break;
            uint32_t j16 = tp16->arg[k16];
            if (((!tp16->fmt[k16] && vs16[j16]) ? (GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8) != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, GM_LD(void *, vp16[j16]), GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8))) : gm_pfk8csn7us23(t17.code, t17.env, ccx18, vd16[j16], vp16[j16], tp16->fmt[k16]))) {
                goto gm_ld3_1;
            }
        }
        void * t19 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t20 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t20;
    }
    goto gm_ls21;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t23 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t23);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls21:;
gm_lb1:;
    gm_b16_8 t24 = gm_l5;
    F.ret = t24;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9453blg(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9453blg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_954a9tt(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_954a9tt_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_95e0vi0(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_95e0vi0_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_97a06cr(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_97a06cr_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_97caksn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_97caksn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_97etovl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_97etovl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_97n5glo(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_97n5glo_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9811271(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9811271_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_985clkf(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_99gc605(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_99gc605_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_99io0r6(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_99io0r6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9brtl91(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9brtl91_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9bu8r25(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9bu8r25_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c0uitb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c0uitb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c3j64r(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c3j64r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9d8u2dd(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9d8u2dd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9dhbtp7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9dhbtp7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ebsfc3(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ebsfc3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9g4m5fi(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9g4m5fi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9g7fct9(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9g7fct9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9h7i0ht(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9h7i0ht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9hc1bpq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9hc1bpq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9hpfisf(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9hpfisf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i45r57(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i45r57_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i81nmj(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i81nmj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ihba55(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ihba55_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ijbt7j(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ijbt7j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ildf4e(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ildf4e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9it6for(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9jq6spt(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9jq6spt_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9jq6spt_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9kev2a6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9kev2a6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9lchiud(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9lchiud_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9m5qmr2(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9m5qmr2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9mi733s(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9mi733s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9n2qn66(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9n2qn66_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nalvct(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nalvct_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ndqnou(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ndqnou_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nduket(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nduket_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nnk75h(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nnk75h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nv39ua(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nv39ua_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ogibc9(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ogibc9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ppmdmn(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ppmdmn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ppmdmn_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9pumrco(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9pumrco_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qajkj8(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qajkj8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qnvnsd(void *env, gm_node *cx, gm_node *inst, gm_tcc1rq4n1avb2 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qvncot(void *env, gm_node *cx, gm_node *inst, gm_tpl3q6e8s9qo1 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9r6mq5d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9r6mq5d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9rhpk5t(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9rhpk5t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9s56ahi(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9s56ahi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9t9dukb(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9t9dukb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9tg469g(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9tg469g_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9u3jvus(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9u3jvus_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_9u9ohk5 F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)48ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 48);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_0cdgot2, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 32));
        const gm_tmpl *tp16 = (const gm_tmpl *)(t12);
        const void * vp16[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15))};
        const gm_type *vd16[] = {&gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e};
        static const uint8_t vs16[] = {1, 1, 1};
        gm_closure t17 = t11;
        gm_node *ccx18 = t17.cx;
        for (uint32_t k16 = 0;; k16++) {
            if ((tp16->text[k16].len != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, tp16->text[k16].ptr, tp16->text[k16].len))) {
                goto gm_ld3_1;
            }
            if (k16 == tp16->n) break;
            uint32_t j16 = tp16->arg[k16];
            if (((!tp16->fmt[k16] && vs16[j16]) ? (GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8) != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, GM_LD(void *, vp16[j16]), GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8))) : gm_pfk8csn7us23(t17.code, t17.env, ccx18, vd16[j16], vp16[j16], tp16->fmt[k16]))) {
                goto gm_ld3_1;
            }
        }
        void * t19 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t20 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t20;
    }
    goto gm_ls21;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t23 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t23);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls21:;
gm_lb1:;
    gm_b16_8 t24 = gm_l5;
    F.ret = t24;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_9u9ohk5 F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1_s3ehn79((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)48ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf_s3ehn79((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 48);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_0cdgot2, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 32));
        const gm_tmpl *tp16 = (const gm_tmpl *)(t12);
        const void * vp16[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15))};
        const gm_type *vd16[] = {&gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e};
        static const uint8_t vs16[] = {1, 1, 1};
        gm_closure t17 = t11;
        gm_node *ccx18 = t17.cx;
        for (uint32_t k16 = 0;; k16++) {
            if ((tp16->text[k16].len != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, tp16->text[k16].ptr, tp16->text[k16].len))) {
                goto gm_ld3_1;
            }
            if (k16 == tp16->n) break;
            uint32_t j16 = tp16->arg[k16];
            if (((!tp16->fmt[k16] && vs16[j16]) ? (GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8) != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, GM_LD(void *, vp16[j16]), GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8))) : gm_pfk8csn7us23(t17.code, t17.env, ccx18, vd16[j16], vp16[j16], tp16->fmt[k16]))) {
                goto gm_ld3_1;
            }
        }
        void * t19 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t20 = gm_f_into_slice_hq0te56_s3ehn79((void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t20;
    }
    goto gm_ls21;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t23 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t23);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls21:;
gm_lb1:;
    gm_b16_8 t24 = gm_l5;
    F.ret = t24;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_9u9ohk5 F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1_s8bq5vr((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)48ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf_s8bq5vr((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 48);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_0cdgot2, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 32));
        const gm_tmpl *tp16 = (const gm_tmpl *)(t12);
        const void * vp16[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15))};
        const gm_type *vd16[] = {&gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e};
        static const uint8_t vs16[] = {1, 1, 1};
        gm_closure t17 = t11;
        gm_node *ccx18 = t17.cx;
        for (uint32_t k16 = 0;; k16++) {
            if ((tp16->text[k16].len != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, tp16->text[k16].ptr, tp16->text[k16].len))) {
                goto gm_ld3_1;
            }
            if (k16 == tp16->n) break;
            uint32_t j16 = tp16->arg[k16];
            if (((!tp16->fmt[k16] && vs16[j16]) ? (GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8) != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, GM_LD(void *, vp16[j16]), GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8))) : gm_pfk8csn7us23(t17.code, t17.env, ccx18, vd16[j16], vp16[j16], tp16->fmt[k16]))) {
                goto gm_ld3_1;
            }
        }
        void * t19 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t20 = gm_f_into_slice_hq0te56_s8bq5vr((void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t20;
    }
    goto gm_ls21;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t23 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t23);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls21:;
gm_lb1:;
    gm_b16_8 t24 = gm_l5;
    F.ret = t24;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_9u9ohk5 F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)48ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 48);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_0cdgot2, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 32));
        const gm_tmpl *tp16 = (const gm_tmpl *)(t12);
        const void * vp16[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15))};
        const gm_type *vd16[] = {&gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e};
        static const uint8_t vs16[] = {1, 1, 1};
        gm_closure t17 = t11;
        gm_node *ccx18 = t17.cx;
        for (uint32_t k16 = 0;; k16++) {
            if ((tp16->text[k16].len != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, tp16->text[k16].ptr, tp16->text[k16].len))) {
                goto gm_ld3_1;
            }
            if (k16 == tp16->n) break;
            uint32_t j16 = tp16->arg[k16];
            if (((!tp16->fmt[k16] && vs16[j16]) ? (GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8) != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, GM_LD(void *, vp16[j16]), GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8))) : gm_pfk8csn7us23(t17.code, t17.env, ccx18, vd16[j16], vp16[j16], tp16->fmt[k16]))) {
                goto gm_ld3_1;
            }
        }
        void * t19 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t20 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t20;
    }
    goto gm_ls21;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t23 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t23);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls21:;
gm_lb1:;
    gm_b16_8 t24 = gm_l5;
    F.ret = t24;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ug250p(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0av4j5(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0av4j5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ej7hu(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0j9lf7(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0j9lf7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ke1h1(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ke1h1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p144a0o(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p144a0o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p16u9uu(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p16u9uu_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p19pl6n(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p19pl6n_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p1ca3i8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p1ca3i8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p2bh4bb(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p2bh4bb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p3vnl30(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p3vnl30_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p453i5r(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_p453i5r F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 328u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)88ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 88);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_l516bmv, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 32));
        gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 48));
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 64));
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 80));
        const gm_tmpl *tp19 = (const gm_tmpl *)(t12);
        const void * vp19[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15)), (const void *)(((uint8_t *)&t16)), (const void *)(((uint8_t *)&t17)), (const void *)(((uint8_t *)&t18))};
        const gm_type *vd19[] = {&gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_tyb2nno7n67r};
        static const uint8_t vs19[] = {1, 1, 1, 1, 1, 0};
        gm_closure t20 = t11;
        gm_node *ccx21 = t20.cx;
        for (uint32_t k19 = 0;; k19++) {
            if ((tp19->text[k19].len != 0 && gm_pf0aqhubr4up(t20.code, t20.env, ccx21, tp19->text[k19].ptr, tp19->text[k19].len))) {
                goto gm_ld3_1;
            }
            if (k19 == tp19->n) break;
            uint32_t j19 = tp19->arg[k19];
            if (((!tp19->fmt[k19] && vs19[j19]) ? (GM_LD(uintptr_t, (const uint8_t *)vp19[j19] + 8) != 0 && gm_pf0aqhubr4up(t20.code, t20.env, ccx21, GM_LD(void *, vp19[j19]), GM_LD(uintptr_t, (const uint8_t *)vp19[j19] + 8))) : gm_pfk8csn7us23(t20.code, t20.env, ccx21, vd19[j19], vp19[j19], tp19->fmt[k19]))) {
                goto gm_ld3_1;
            }
        }
        void * t22 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t23 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t23;
    }
    goto gm_ls24;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t26 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t26);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls24:;
gm_lb1:;
    gm_b16_8 t27 = gm_l5;
    F.ret = t27;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p453i5r_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_p453i5r F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 328u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)88ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 88);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_l516bmv, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 32));
        gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 48));
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 64));
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 80));
        const gm_tmpl *tp19 = (const gm_tmpl *)(t12);
        const void * vp19[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15)), (const void *)(((uint8_t *)&t16)), (const void *)(((uint8_t *)&t17)), (const void *)(((uint8_t *)&t18))};
        const gm_type *vd19[] = {&gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_tyb2nno7n67r};
        static const uint8_t vs19[] = {1, 1, 1, 1, 1, 0};
        gm_closure t20 = t11;
        gm_node *ccx21 = t20.cx;
        for (uint32_t k19 = 0;; k19++) {
            if ((tp19->text[k19].len != 0 && gm_pf0aqhubr4up(t20.code, t20.env, ccx21, tp19->text[k19].ptr, tp19->text[k19].len))) {
                goto gm_ld3_1;
            }
            if (k19 == tp19->n) break;
            uint32_t j19 = tp19->arg[k19];
            if (((!tp19->fmt[k19] && vs19[j19]) ? (GM_LD(uintptr_t, (const uint8_t *)vp19[j19] + 8) != 0 && gm_pf0aqhubr4up(t20.code, t20.env, ccx21, GM_LD(void *, vp19[j19]), GM_LD(uintptr_t, (const uint8_t *)vp19[j19] + 8))) : gm_pfk8csn7us23(t20.code, t20.env, ccx21, vd19[j19], vp19[j19], tp19->fmt[k19]))) {
                goto gm_ld3_1;
            }
        }
        void * t22 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t23 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t23;
    }
    goto gm_ls24;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t26 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t26);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls24:;
gm_lb1:;
    gm_b16_8 t27 = gm_l5;
    F.ret = t27;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p4urhue(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p4urhue_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p5cs5qn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p5cs5qn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p6429rr(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_p6429rr F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 316u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)80ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 80);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_4afisuh, (void *)&F.h, cx});
        void * t12 = gm_l3;
        uint32_t t13 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 8));
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 24));
        gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 40));
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 56));
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 72));
        const gm_tmpl *tp19 = (const gm_tmpl *)(t12);
        const void * vp19[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15)), (const void *)(((uint8_t *)&t16)), (const void *)(((uint8_t *)&t17)), (const void *)(((uint8_t *)&t18))};
        const gm_type *vd19[] = {&gm_ty467d5cm1d5, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_tyb2nno7n67r};
        static const uint8_t vs19[] = {0, 1, 1, 1, 1, 0};
        gm_closure t20 = t11;
        gm_node *ccx21 = t20.cx;
        for (uint32_t k19 = 0;; k19++) {
            if ((tp19->text[k19].len != 0 && gm_pf0aqhubr4up(t20.code, t20.env, ccx21, tp19->text[k19].ptr, tp19->text[k19].len))) {
                goto gm_ld3_1;
            }
            if (k19 == tp19->n) break;
            uint32_t j19 = tp19->arg[k19];
            if (((!tp19->fmt[k19] && vs19[j19]) ? (GM_LD(uintptr_t, (const uint8_t *)vp19[j19] + 8) != 0 && gm_pf0aqhubr4up(t20.code, t20.env, ccx21, GM_LD(void *, vp19[j19]), GM_LD(uintptr_t, (const uint8_t *)vp19[j19] + 8))) : gm_pfk8csn7us23(t20.code, t20.env, ccx21, vd19[j19], vp19[j19], tp19->fmt[k19]))) {
                goto gm_ld3_1;
            }
        }
        void * t22 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t23 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t23;
    }
    goto gm_ls24;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t26 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t26);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls24:;
gm_lb1:;
    gm_b16_8 t27 = gm_l5;
    F.ret = t27;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p6429rr_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_p6429rr F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 316u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)80ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 80);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_4afisuh, (void *)&F.h, cx});
        void * t12 = gm_l3;
        uint32_t t13 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 8));
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 24));
        gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 40));
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 56));
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 72));
        const gm_tmpl *tp19 = (const gm_tmpl *)(t12);
        const void * vp19[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15)), (const void *)(((uint8_t *)&t16)), (const void *)(((uint8_t *)&t17)), (const void *)(((uint8_t *)&t18))};
        const gm_type *vd19[] = {&gm_ty467d5cm1d5, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_tyb2nno7n67r};
        static const uint8_t vs19[] = {0, 1, 1, 1, 1, 0};
        gm_closure t20 = t11;
        gm_node *ccx21 = t20.cx;
        for (uint32_t k19 = 0;; k19++) {
            if ((tp19->text[k19].len != 0 && gm_pf0aqhubr4up(t20.code, t20.env, ccx21, tp19->text[k19].ptr, tp19->text[k19].len))) {
                goto gm_ld3_1;
            }
            if (k19 == tp19->n) break;
            uint32_t j19 = tp19->arg[k19];
            if (((!tp19->fmt[k19] && vs19[j19]) ? (GM_LD(uintptr_t, (const uint8_t *)vp19[j19] + 8) != 0 && gm_pf0aqhubr4up(t20.code, t20.env, ccx21, GM_LD(void *, vp19[j19]), GM_LD(uintptr_t, (const uint8_t *)vp19[j19] + 8))) : gm_pfk8csn7us23(t20.code, t20.env, ccx21, vd19[j19], vp19[j19], tp19->fmt[k19]))) {
                goto gm_ld3_1;
            }
        }
        void * t22 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t23 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t23;
    }
    goto gm_ls24;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t26 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t26);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls24:;
gm_lb1:;
    gm_b16_8 t27 = gm_l5;
    F.ret = t27;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p66k75v(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p66k75v_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p73hfi0(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p73hfi0_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p746ttf(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p746ttf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p746ttf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p79hah5(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p79hah5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7hqke6(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7hqke6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7ogfqk(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7ogfqk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7shig5(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7tc45u(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p7tc45u_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p81u28b(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p81u28b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8e3d4v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8e3d4v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8g83hq(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8g83hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8lglmo(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_p8lglmo F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 368u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)128ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 128);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_1rjpbcm, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 32));
        gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 40));
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 56));
        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 72));
        gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 88));
        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 104));
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 112));
        const gm_tmpl *tp22 = (const gm_tmpl *)(t12);
        const void * vp22[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15)), (const void *)(((uint8_t *)&t16)), (const void *)(((uint8_t *)&t17)), (const void *)(((uint8_t *)&t18)), (const void *)(((uint8_t *)&t19)), (const void *)(((uint8_t *)&t20)), (const void *)(((uint8_t *)&t21))};
        const gm_type *vd22[] = {&gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_tyb2nno7n67r, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_tyb2nno7n67r, &gm_ty0iqiubfm7e};
        static const uint8_t vs22[] = {1, 1, 0, 1, 1, 1, 1, 0, 1};
        gm_closure t23 = t11;
        gm_node *ccx24 = t23.cx;
        for (uint32_t k22 = 0;; k22++) {
            if ((tp22->text[k22].len != 0 && gm_pf0aqhubr4up(t23.code, t23.env, ccx24, tp22->text[k22].ptr, tp22->text[k22].len))) {
                goto gm_ld3_1;
            }
            if (k22 == tp22->n) break;
            uint32_t j22 = tp22->arg[k22];
            if (((!tp22->fmt[k22] && vs22[j22]) ? (GM_LD(uintptr_t, (const uint8_t *)vp22[j22] + 8) != 0 && gm_pf0aqhubr4up(t23.code, t23.env, ccx24, GM_LD(void *, vp22[j22]), GM_LD(uintptr_t, (const uint8_t *)vp22[j22] + 8))) : gm_pfk8csn7us23(t23.code, t23.env, ccx24, vd22[j22], vp22[j22], tp22->fmt[k22]))) {
                goto gm_ld3_1;
            }
        }
        void * t25 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t26 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t25);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t26;
    }
    goto gm_ls27;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t29 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t29);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls27:;
gm_lb1:;
    gm_b16_8 t30 = gm_l5;
    F.ret = t30;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8lglmo_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_p8lglmo F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 368u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)128ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 128);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_1rjpbcm, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 32));
        gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 40));
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 56));
        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 72));
        gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 88));
        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 104));
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 112));
        const gm_tmpl *tp22 = (const gm_tmpl *)(t12);
        const void * vp22[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15)), (const void *)(((uint8_t *)&t16)), (const void *)(((uint8_t *)&t17)), (const void *)(((uint8_t *)&t18)), (const void *)(((uint8_t *)&t19)), (const void *)(((uint8_t *)&t20)), (const void *)(((uint8_t *)&t21))};
        const gm_type *vd22[] = {&gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_tyb2nno7n67r, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_tyb2nno7n67r, &gm_ty0iqiubfm7e};
        static const uint8_t vs22[] = {1, 1, 0, 1, 1, 1, 1, 0, 1};
        gm_closure t23 = t11;
        gm_node *ccx24 = t23.cx;
        for (uint32_t k22 = 0;; k22++) {
            if ((tp22->text[k22].len != 0 && gm_pf0aqhubr4up(t23.code, t23.env, ccx24, tp22->text[k22].ptr, tp22->text[k22].len))) {
                goto gm_ld3_1;
            }
            if (k22 == tp22->n) break;
            uint32_t j22 = tp22->arg[k22];
            if (((!tp22->fmt[k22] && vs22[j22]) ? (GM_LD(uintptr_t, (const uint8_t *)vp22[j22] + 8) != 0 && gm_pf0aqhubr4up(t23.code, t23.env, ccx24, GM_LD(void *, vp22[j22]), GM_LD(uintptr_t, (const uint8_t *)vp22[j22] + 8))) : gm_pfk8csn7us23(t23.code, t23.env, ccx24, vd22[j22], vp22[j22], tp22->fmt[k22]))) {
                goto gm_ld3_1;
            }
        }
        void * t25 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t26 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t25);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t26;
    }
    goto gm_ls27;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t29 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t29);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls27:;
gm_lb1:;
    gm_b16_8 t30 = gm_l5;
    F.ret = t30;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8qi5m3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8qi5m3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p95juln(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_p95juln F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 276u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)40ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 40);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_g7jrrjf, (void *)&F.h, cx});
        void * t12 = gm_l3;
        uint32_t t13 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 8));
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 24));
        const gm_tmpl *tp16 = (const gm_tmpl *)(t12);
        const void * vp16[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15))};
        const gm_type *vd16[] = {&gm_ty467d5cm1d5, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e};
        static const uint8_t vs16[] = {0, 1, 1};
        gm_closure t17 = t11;
        gm_node *ccx18 = t17.cx;
        for (uint32_t k16 = 0;; k16++) {
            if ((tp16->text[k16].len != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, tp16->text[k16].ptr, tp16->text[k16].len))) {
                goto gm_ld3_1;
            }
            if (k16 == tp16->n) break;
            uint32_t j16 = tp16->arg[k16];
            if (((!tp16->fmt[k16] && vs16[j16]) ? (GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8) != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, GM_LD(void *, vp16[j16]), GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8))) : gm_pfk8csn7us23(t17.code, t17.env, ccx18, vd16[j16], vp16[j16], tp16->fmt[k16]))) {
                goto gm_ld3_1;
            }
        }
        void * t19 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t20 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t20;
    }
    goto gm_ls21;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t23 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t23);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls21:;
gm_lb1:;
    gm_b16_8 t24 = gm_l5;
    F.ret = t24;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p95juln_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_p95juln F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 276u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)40ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 40);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_g7jrrjf, (void *)&F.h, cx});
        void * t12 = gm_l3;
        uint32_t t13 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 8));
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 24));
        const gm_tmpl *tp16 = (const gm_tmpl *)(t12);
        const void * vp16[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15))};
        const gm_type *vd16[] = {&gm_ty467d5cm1d5, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e};
        static const uint8_t vs16[] = {0, 1, 1};
        gm_closure t17 = t11;
        gm_node *ccx18 = t17.cx;
        for (uint32_t k16 = 0;; k16++) {
            if ((tp16->text[k16].len != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, tp16->text[k16].ptr, tp16->text[k16].len))) {
                goto gm_ld3_1;
            }
            if (k16 == tp16->n) break;
            uint32_t j16 = tp16->arg[k16];
            if (((!tp16->fmt[k16] && vs16[j16]) ? (GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8) != 0 && gm_pf0aqhubr4up(t17.code, t17.env, ccx18, GM_LD(void *, vp16[j16]), GM_LD(uintptr_t, (const uint8_t *)vp16[j16] + 8))) : gm_pfk8csn7us23(t17.code, t17.env, ccx18, vd16[j16], vp16[j16], tp16->fmt[k16]))) {
                goto gm_ld3_1;
            }
        }
        void * t19 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t20 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t20;
    }
    goto gm_ls21;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t23 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t23);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls21:;
gm_lb1:;
    gm_b16_8 t24 = gm_l5;
    F.ret = t24;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p9hcrrd(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_p9hcrrd_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_padvetv(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_padvetv_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pah1p62(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pah1p62_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_paoqjas(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_paoqjas_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_patlqq0(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_patlqq0_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pb6f6q3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pb6f6q3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pbl7gp4(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_pbl7gp4 F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 306u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)80ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 80);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_poodd38, (void *)&F.h, cx});
        void * t12 = gm_l3;
        uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&F.l2));
        uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 8));
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 24));
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 40));
        uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 56));
        gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 64));
        const gm_tmpl *tp20 = (const gm_tmpl *)(t12);
        const void * vp20[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15)), (const void *)(((uint8_t *)&t16)), (const void *)(((uint8_t *)&t17)), (const void *)(((uint8_t *)&t18)), (const void *)(((uint8_t *)&t19))};
        const gm_type *vd20[] = {&gm_tyb2nno7n67r, &gm_ty929lennfd3, &gm_tyb2nno7n67r, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty929lennfd3, &gm_ty0iqiubfm7e};
        static const uint8_t vs20[] = {0, 0, 0, 1, 1, 0, 1};
        gm_closure t21 = t11;
        gm_node *ccx22 = t21.cx;
        for (uint32_t k20 = 0;; k20++) {
            if ((tp20->text[k20].len != 0 && gm_pf0aqhubr4up(t21.code, t21.env, ccx22, tp20->text[k20].ptr, tp20->text[k20].len))) {
                goto gm_ld3_1;
            }
            if (k20 == tp20->n) break;
            uint32_t j20 = tp20->arg[k20];
            if (((!tp20->fmt[k20] && vs20[j20]) ? (GM_LD(uintptr_t, (const uint8_t *)vp20[j20] + 8) != 0 && gm_pf0aqhubr4up(t21.code, t21.env, ccx22, GM_LD(void *, vp20[j20]), GM_LD(uintptr_t, (const uint8_t *)vp20[j20] + 8))) : gm_pfk8csn7us23(t21.code, t21.env, ccx22, vd20[j20], vp20[j20], tp20->fmt[k20]))) {
                goto gm_ld3_1;
            }
        }
        void * t23 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t24 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t23);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t24;
    }
    goto gm_ls25;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t27 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t27);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls25:;
gm_lb1:;
    gm_b16_8 t28 = gm_l5;
    F.ret = t28;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pbl7gp4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_pbl7gp4 F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 306u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)80ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 80);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_poodd38, (void *)&F.h, cx});
        void * t12 = gm_l3;
        uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&F.l2));
        uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 8));
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 24));
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 40));
        uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 56));
        gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 64));
        const gm_tmpl *tp20 = (const gm_tmpl *)(t12);
        const void * vp20[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15)), (const void *)(((uint8_t *)&t16)), (const void *)(((uint8_t *)&t17)), (const void *)(((uint8_t *)&t18)), (const void *)(((uint8_t *)&t19))};
        const gm_type *vd20[] = {&gm_tyb2nno7n67r, &gm_ty929lennfd3, &gm_tyb2nno7n67r, &gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_ty929lennfd3, &gm_ty0iqiubfm7e};
        static const uint8_t vs20[] = {0, 0, 0, 1, 1, 0, 1};
        gm_closure t21 = t11;
        gm_node *ccx22 = t21.cx;
        for (uint32_t k20 = 0;; k20++) {
            if ((tp20->text[k20].len != 0 && gm_pf0aqhubr4up(t21.code, t21.env, ccx22, tp20->text[k20].ptr, tp20->text[k20].len))) {
                goto gm_ld3_1;
            }
            if (k20 == tp20->n) break;
            uint32_t j20 = tp20->arg[k20];
            if (((!tp20->fmt[k20] && vs20[j20]) ? (GM_LD(uintptr_t, (const uint8_t *)vp20[j20] + 8) != 0 && gm_pf0aqhubr4up(t21.code, t21.env, ccx22, GM_LD(void *, vp20[j20]), GM_LD(uintptr_t, (const uint8_t *)vp20[j20] + 8))) : gm_pfk8csn7us23(t21.code, t21.env, ccx22, vd20[j20], vp20[j20], tp20->fmt[k20]))) {
                goto gm_ld3_1;
            }
        }
        void * t23 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t24 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t23);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t24;
    }
    goto gm_ls25;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t27 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t27);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls25:;
gm_lb1:;
    gm_b16_8 t28 = gm_l5;
    F.ret = t28;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pbrbg1u(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pbrbg1u_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pc4vo4p(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pc4vo4p_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcmnhpk(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcmnhpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcosh30(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcosh30_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdaa5kj(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdaa5kj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdashts(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdashts_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdfq7vh(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdfq7vh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pe0ujmq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pe22rd6(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pe22rd6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_peglcgm(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_peglcgm F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 320u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)80ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 80);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_ajc9dso, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 32));
        gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 48));
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 64));
        const gm_tmpl *tp18 = (const gm_tmpl *)(t12);
        const void * vp18[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15)), (const void *)(((uint8_t *)&t16)), (const void *)(((uint8_t *)&t17))};
        const gm_type *vd18[] = {&gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_tybihgc69jv3, &gm_ty0iqiubfm7e, &gm_tybihgc69jv3};
        static const uint8_t vs18[] = {1, 1, 0, 1, 0};
        gm_closure t19 = t11;
        gm_node *ccx20 = t19.cx;
        for (uint32_t k18 = 0;; k18++) {
            if ((tp18->text[k18].len != 0 && gm_pf0aqhubr4up(t19.code, t19.env, ccx20, tp18->text[k18].ptr, tp18->text[k18].len))) {
                goto gm_ld3_1;
            }
            if (k18 == tp18->n) break;
            uint32_t j18 = tp18->arg[k18];
            if (((!tp18->fmt[k18] && vs18[j18]) ? (GM_LD(uintptr_t, (const uint8_t *)vp18[j18] + 8) != 0 && gm_pf0aqhubr4up(t19.code, t19.env, ccx20, GM_LD(void *, vp18[j18]), GM_LD(uintptr_t, (const uint8_t *)vp18[j18] + 8))) : gm_pfk8csn7us23(t19.code, t19.env, ccx20, vd18[j18], vp18[j18], tp18->fmt[k18]))) {
                goto gm_ld3_1;
            }
        }
        void * t21 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t22 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t21);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t22;
    }
    goto gm_ls23;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t25 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t25);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls23:;
gm_lb1:;
    gm_b16_8 t26 = gm_l5;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_peglcgm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_peglcgm F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 320u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)80ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 80);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_ajc9dso, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 32));
        gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 48));
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 64));
        const gm_tmpl *tp18 = (const gm_tmpl *)(t12);
        const void * vp18[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15)), (const void *)(((uint8_t *)&t16)), (const void *)(((uint8_t *)&t17))};
        const gm_type *vd18[] = {&gm_ty0iqiubfm7e, &gm_ty0iqiubfm7e, &gm_tybihgc69jv3, &gm_ty0iqiubfm7e, &gm_tybihgc69jv3};
        static const uint8_t vs18[] = {1, 1, 0, 1, 0};
        gm_closure t19 = t11;
        gm_node *ccx20 = t19.cx;
        for (uint32_t k18 = 0;; k18++) {
            if ((tp18->text[k18].len != 0 && gm_pf0aqhubr4up(t19.code, t19.env, ccx20, tp18->text[k18].ptr, tp18->text[k18].len))) {
                goto gm_ld3_1;
            }
            if (k18 == tp18->n) break;
            uint32_t j18 = tp18->arg[k18];
            if (((!tp18->fmt[k18] && vs18[j18]) ? (GM_LD(uintptr_t, (const uint8_t *)vp18[j18] + 8) != 0 && gm_pf0aqhubr4up(t19.code, t19.env, ccx20, GM_LD(void *, vp18[j18]), GM_LD(uintptr_t, (const uint8_t *)vp18[j18] + 8))) : gm_pfk8csn7us23(t19.code, t19.env, ccx20, vd18[j18], vp18[j18], tp18->fmt[k18]))) {
                goto gm_ld3_1;
            }
        }
        void * t21 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t22 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t21);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t22;
    }
    goto gm_ls23;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t25 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t25);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls23:;
gm_lb1:;
    gm_b16_8 t26 = gm_l5;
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pepv3ej(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pepv3ej_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pf7dqps(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pf7dqps_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pgi3jha(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pgi3jha_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_phh9f1s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_phh9f1s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pj28nou(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pj28nou_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkfb5m7(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkmkakl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkmkakl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkralb0(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkralb0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkrd613(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkrd613_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pl7hkg4(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pl7hkg4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pp4eqa6(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pplcoh0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pplcoh0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ppsaaca(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_ppsaaca F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 280u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)40ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 40);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_8b1nai0, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        double t14 = GM_LD(double, (((uint8_t *)&F.l2) + 16));
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 24));
        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 32));
        const gm_tmpl *tp17 = (const gm_tmpl *)(t12);
        const void * vp17[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15)), (const void *)(((uint8_t *)&t16))};
        const gm_type *vd17[] = {&gm_ty0iqiubfm7e, &gm_tyqqajgod2bb, &gm_ty6groq37ram, &gm_tyb2nno7n67r};
        static const uint8_t vs17[] = {1, 0, 0, 0};
        gm_closure t18 = t11;
        gm_node *ccx19 = t18.cx;
        for (uint32_t k17 = 0;; k17++) {
            if ((tp17->text[k17].len != 0 && gm_pf0aqhubr4up(t18.code, t18.env, ccx19, tp17->text[k17].ptr, tp17->text[k17].len))) {
                goto gm_ld3_1;
            }
            if (k17 == tp17->n) break;
            uint32_t j17 = tp17->arg[k17];
            if (((!tp17->fmt[k17] && vs17[j17]) ? (GM_LD(uintptr_t, (const uint8_t *)vp17[j17] + 8) != 0 && gm_pf0aqhubr4up(t18.code, t18.env, ccx19, GM_LD(void *, vp17[j17]), GM_LD(uintptr_t, (const uint8_t *)vp17[j17] + 8))) : gm_pfk8csn7us23(t18.code, t18.env, ccx19, vd17[j17], vp17[j17], tp17->fmt[k17]))) {
                goto gm_ld3_1;
            }
        }
        void * t20 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t21 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t20);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t21;
    }
    goto gm_ls22;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t24 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t24);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls22:;
gm_lb1:;
    gm_b16_8 t25 = gm_l5;
    F.ret = t25;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ppsaaca_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_format_ppsaaca F;
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 280u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l3 = a1;
    gm_l4 = a2;
    gm_b16_8 gm_l5;
    {
        {
            gm_trqfvmjtt4sij t4;
            gm_f_list_uvfu1k1_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)40ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 394, 15);
        uint64_t t9 = r7;
        gm_b0_1 t10 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)a0), 40);
        }
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_8b1nai0, (void *)&F.h, cx});
        void * t12 = gm_l3;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        double t14 = GM_LD(double, (((uint8_t *)&F.l2) + 16));
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 24));
        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 32));
        const gm_tmpl *tp17 = (const gm_tmpl *)(t12);
        const void * vp17[] = {(const void *)(((uint8_t *)&t13)), (const void *)(((uint8_t *)&t14)), (const void *)(((uint8_t *)&t15)), (const void *)(((uint8_t *)&t16))};
        const gm_type *vd17[] = {&gm_ty0iqiubfm7e, &gm_tyqqajgod2bb, &gm_ty6groq37ram, &gm_tyb2nno7n67r};
        static const uint8_t vs17[] = {1, 0, 0, 0};
        gm_closure t18 = t11;
        gm_node *ccx19 = t18.cx;
        for (uint32_t k17 = 0;; k17++) {
            if ((tp17->text[k17].len != 0 && gm_pf0aqhubr4up(t18.code, t18.env, ccx19, tp17->text[k17].ptr, tp17->text[k17].len))) {
                goto gm_ld3_1;
            }
            if (k17 == tp17->n) break;
            uint32_t j17 = tp17->arg[k17];
            if (((!tp17->fmt[k17] && vs17[j17]) ? (GM_LD(uintptr_t, (const uint8_t *)vp17[j17] + 8) != 0 && gm_pf0aqhubr4up(t18.code, t18.env, ccx19, GM_LD(void *, vp17[j17]), GM_LD(uintptr_t, (const uint8_t *)vp17[j17] + 8))) : gm_pfk8csn7us23(t18.code, t18.env, ccx19, vd17[j17], vp17[j17], tp17->fmt[k17]))) {
                goto gm_ld3_1;
            }
        }
        void * t20 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t21 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t20);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_l5 = t21;
    }
    goto gm_ls22;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t24 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_r70pji5(t24);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls22:;
gm_lb1:;
    gm_b16_8 t25 = gm_l5;
    F.ret = t25;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pra4lrk(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pra4lrk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_ps8id4k(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_ps8id4k_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_psa2gmp(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_psa2gmp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pskrfl8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pskrfl8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pstpj8o(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pstpj8o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pu04c4a(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pu04c4a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pugrsg9(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pugrsg9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pv2p696(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pv2p696_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pvddll3(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_format_pvddll3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
