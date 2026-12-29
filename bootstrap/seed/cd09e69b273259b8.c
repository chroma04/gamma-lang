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
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kh32t1gv3ed_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kk1slciupfb_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km7q0ie45th_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kosnoascdlb_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { void * a[2]; } gm_t5fru0lp11n7t;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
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
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; } gm_t2i8ne5ibd7v4;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t5fru0lp11n7t) == 16 && _Alignof(gm_t5fru0lp11n7t) == 8 && offsetof(gm_t5fru0lp11n7t, a) == 0, "layout of `[2]?^Expr`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; gm_b16_8 f2; uint8_t f3; uint8_t f4; uint8_t pe[6]; } gm_t91vm1g0k2rpm;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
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
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tgabaikr08mjg;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; } gm_thsh8t5u55gps;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tf5srh4mp4b3i f1; uint8_t f2; uint8_t pe[7]; } gm_tjpqvfd72o62u;
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_t3mf58gv9kf3n v1; } f1; } gm_tlr9dp305htm7;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_t88rcucg1b7uk a[1]; } gm_tnqk2qt7j42o9;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_t88rcucg1b7uk a[2]; } gm_tqsk8dt6ib3qq;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; gm_t9qkh0rsooc8d f2; uint8_t pe[7]; } gm_tt4r691cqg1rd;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t2i8ne5ibd7v4) == 16 && _Alignof(gm_t2i8ne5ibd7v4) == 4 && offsetof(gm_t2i8ne5ibd7v4, f0) == 0 && offsetof(gm_t2i8ne5ibd7v4, f1) == 4, "layout of `(ty: Ty, span: Span)`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
typedef struct { gm_tjpqvfd72o62u f0; uint8_t f1; uint8_t pe[7]; } gm_t8cc1mtbrhlpt;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_t91vm1g0k2rpm) == 40 && _Alignof(gm_t91vm1g0k2rpm) == 8 && offsetof(gm_t91vm1g0k2rpm, f0) == 0 && offsetof(gm_t91vm1g0k2rpm, f1) == 4 && offsetof(gm_t91vm1g0k2rpm, f2) == 16 && offsetof(gm_t91vm1g0k2rpm, f3) == 32 && offsetof(gm_t91vm1g0k2rpm, f4) == 33, "layout of `NumericObligation`");
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; } gm_t9ldr1q5hn9fq;
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { gm_tlcm4lvu3g1a8 f0; uint8_t f1; uint8_t pe[7]; } gm_tb7u19loo3j87;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_tbngattl1fo51 f0; uint8_t f1; uint8_t pe[3]; } gm_thetuhtouve7f;
typedef struct { gm_tt4r691cqg1rd f0; uint8_t f1; uint8_t pe[7]; } gm_thse1r6jqgtrb;
_Static_assert(sizeof(gm_thsh8t5u55gps) == 20 && _Alignof(gm_thsh8t5u55gps) == 4 && offsetof(gm_thsh8t5u55gps, f0) == 0 && offsetof(gm_thsh8t5u55gps, f1) == 4 && offsetof(gm_thsh8t5u55gps, f2) == 8, "layout of `(from: Ty, to: Ty, span: Span)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tjpqvfd72o62u) == 32 && _Alignof(gm_tjpqvfd72o62u) == 8 && offsetof(gm_tjpqvfd72o62u, f0) == 0 && offsetof(gm_tjpqvfd72o62u, f1) == 8 && offsetof(gm_tjpqvfd72o62u, f2) == 24, "layout of `SoaInfo`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; gm_ts6oqppjh0ba3 f2; } gm_tl2e7spmb4osd;
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tnqk2qt7j42o9) == 4 && _Alignof(gm_tnqk2qt7j42o9) == 4 && offsetof(gm_tnqk2qt7j42o9, a) == 0, "layout of `[1]Ty`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2i8ne5ibd7v4 v0; gm_thsh8t5u55gps v1; gm_t2i8ne5ibd7v4 v2; gm_t91vm1g0k2rpm v3; } f1; } gm_tpm220j5qhjke;
_Static_assert(sizeof(gm_tqsk8dt6ib3qq) == 8 && _Alignof(gm_tqsk8dt6ib3qq) == 4 && offsetof(gm_tqsk8dt6ib3qq, a) == 0, "layout of `[2]Ty`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tt4r691cqg1rd) == 32 && _Alignof(gm_tt4r691cqg1rd) == 8 && offsetof(gm_tt4r691cqg1rd, f0) == 0 && offsetof(gm_tt4r691cqg1rd, f1) == 8 && offsetof(gm_tt4r691cqg1rd, f2) == 24, "layout of `HiddenField`");
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; gm_ts6oqppjh0ba3 f2; gm_ts6oqppjh0ba3 f3; gm_ts6oqppjh0ba3 f4; gm_ts6oqppjh0ba3 f5; gm_ts6oqppjh0ba3 f6; gm_ts6oqppjh0ba3 f7; } gm_tv78bma7gi894;
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; void * v1; gm_tlcl4u558l6p5 v2; void * v3; void * v4; void * v5; gm_tagc77imt2chm v6; gm_b16_8 v7; } f1; } gm_t672h5ilhuiqu;
_Static_assert(sizeof(gm_t8cc1mtbrhlpt) == 40 && _Alignof(gm_t8cc1mtbrhlpt) == 8 && offsetof(gm_t8cc1mtbrhlpt, f0) == 0 && offsetof(gm_t8cc1mtbrhlpt, f1) == 32, "layout of `?SoaInfo`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9ldr1q5hn9fq) == 4 && _Alignof(gm_t9ldr1q5hn9fq) == 1 && offsetof(gm_t9ldr1q5hn9fq, f0) == 0 && offsetof(gm_t9ldr1q5hn9fq, f1) == 2, "layout of `(BinOp, BinOp)`");
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tb7u19loo3j87) == 24 && _Alignof(gm_tb7u19loo3j87) == 8 && offsetof(gm_tb7u19loo3j87, f0) == 0 && offsetof(gm_tb7u19loo3j87, f1) == 16, "layout of `?(len: u64, elem: Ty)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_thetuhtouve7f) == 12 && _Alignof(gm_thetuhtouve7f) == 4 && offsetof(gm_thetuhtouve7f, f0) == 0 && offsetof(gm_thetuhtouve7f, f1) == 8, "layout of `?(inclusive: bool, elem: Ty)`");
_Static_assert(sizeof(gm_thse1r6jqgtrb) == 40 && _Alignof(gm_thse1r6jqgtrb) == 8 && offsetof(gm_thse1r6jqgtrb, f0) == 0 && offsetof(gm_thse1r6jqgtrb, f1) == 32, "layout of `?HiddenField`");
_Static_assert(sizeof(gm_tl2e7spmb4osd) == 6 && _Alignof(gm_tl2e7spmb4osd) == 1 && offsetof(gm_tl2e7spmb4osd, f0) == 0 && offsetof(gm_tl2e7spmb4osd, f1) == 2 && offsetof(gm_tl2e7spmb4osd, f2) == 4, "layout of `(BinOp, BinOp, BinOp)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tpm220j5qhjke) == 48 && _Alignof(gm_tpm220j5qhjke) == 8 && offsetof(gm_tpm220j5qhjke, f0) == 0 && offsetof(gm_tpm220j5qhjke, f1) == 8, "layout of `Obligation`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_tv78bma7gi894) == 16 && _Alignof(gm_tv78bma7gi894) == 1 && offsetof(gm_tv78bma7gi894, f0) == 0 && offsetof(gm_tv78bma7gi894, f1) == 2 && offsetof(gm_tv78bma7gi894, f2) == 4 && offsetof(gm_tv78bma7gi894, f3) == 6 && offsetof(gm_tv78bma7gi894, f4) == 8 && offsetof(gm_tv78bma7gi894, f5) == 10 && offsetof(gm_tv78bma7gi894, f6) == 12 && offsetof(gm_tv78bma7gi894, f7) == 14, "layout of `(BinOp, BinOp, BinOp, BinOp, BinOp, BinOp, BinOp, BinOp)`");
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_t672h5ilhuiqu) == 40 && _Alignof(gm_t672h5ilhuiqu) == 8 && offsetof(gm_t672h5ilhuiqu, f0) == 0 && offsetof(gm_t672h5ilhuiqu, f1) == 8, "layout of `PatternKind`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t672h5ilhuiqu f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tchftectkig9o;
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; uint8_t f2; uint8_t pe[7]; } gm_tj632li0vm9id;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { gm_tbil905j7kv47 f0; uint8_t f1; uint8_t pe[7]; } gm_tttf9il9dihkp;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
_Static_assert(sizeof(gm_tchftectkig9o) == 64 && _Alignof(gm_tchftectkig9o) == 8 && offsetof(gm_tchftectkig9o, f0) == 0 && offsetof(gm_tchftectkig9o, f1) == 8 && offsetof(gm_tchftectkig9o, f2) == 48, "layout of `Pattern`");
_Static_assert(sizeof(gm_tj632li0vm9id) == 104 && _Alignof(gm_tj632li0vm9id) == 8 && offsetof(gm_tj632li0vm9id, f0) == 0 && offsetof(gm_tj632li0vm9id, f1) == 48 && offsetof(gm_tj632li0vm9id, f2) == 96, "layout of `(lo: Int, hi: Int, inclusive: bool)`");
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_tttf9il9dihkp) == 56 && _Alignof(gm_tttf9il9dihkp) == 8 && offsetof(gm_tttf9il9dihkp, f0) == 0 && offsetof(gm_tttf9il9dihkp, f1) == 48, "layout of `?Int`");
typedef struct { gm_tchftectkig9o f0; uint8_t f1; uint8_t pe[7]; } gm_tvsta7bc9agmp;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; void * v1; gm_tj632li0vm9id v2; void * v3; void * v4; void * v5; gm_ttggq7ng4kp3p v6; gm_b16_8 v7; gm_b16_8 v8; } f1; } gm_tvuahu231phf3;
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tvuahu231phf3 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_teod1ak6paval;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
_Static_assert(sizeof(gm_tvsta7bc9agmp) == 72 && _Alignof(gm_tvsta7bc9agmp) == 8 && offsetof(gm_tvsta7bc9agmp, f0) == 0 && offsetof(gm_tvsta7bc9agmp, f1) == 64, "layout of `?Pattern`");
_Static_assert(sizeof(gm_tvuahu231phf3) == 112 && _Alignof(gm_tvuahu231phf3) == 8 && offsetof(gm_tvuahu231phf3, f0) == 0 && offsetof(gm_tvuahu231phf3, f1) == 8, "layout of `PatKind`");
_Static_assert(sizeof(gm_teod1ak6paval) == 136 && _Alignof(gm_teod1ak6paval) == 8 && offsetof(gm_teod1ak6paval, f0) == 0 && offsetof(gm_teod1ak6paval, f1) == 8 && offsetof(gm_teod1ak6paval, f2) == 120, "layout of `Pat`");
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_addr_of_expr_ffg7r6j {
    gm_frame h;
    void * ret;
};
struct gm_fr_arith_op_hsstk43 {
    gm_frame h;
    void * ret;
};
struct gm_fr_binary_op_7ocdl4v {
    gm_frame h;
    gm_tlehlk3mrhb8h l8; /* lk */
    gm_t4gut2c9fj1kt l13; /* d */
    gm_tchftectkig9o l14; /* p */
    void * ret;
};
struct gm_fr_bit_or_5u47fhg {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_b0_1 ret;
};
struct gm_fr_bit_or_j1tdrhl {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_bits_convert_8rcef5o {
    gm_frame h;
    void * ret;
};
struct gm_fr_bits_operand_d1ppvrt {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_bits_padding_mask_d4bk9a4 {
    gm_frame h;
    gm_tbil905j7kv47 l4; /* mask */
    gm_t0mglksrkfa5e l8; /* f */
    gm_tbil905j7kv47 l10; /* inner */
    gm_tttf9il9dihkp ret;
};
struct gm_fr_block_typed_e7svg7n {
    gm_frame h;
    void * ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_chained_opt_op_nnt3ijn {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* stmts */
    gm_trqfvmjtt4sij l7; /* cond */
    gm_trqfvmjtt4sij l8; /* operands */
    void * ret;
};
struct gm_fr_coercion_steps_ibqvhta {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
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
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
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
struct gm_fr_empty_slice_fv6i5s8 {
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
struct gm_fr_empty_slice_lmbdkhb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qm5tp1g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_equalize_ni1r5ra {
    gm_frame h;
    void * l4; /* tys */
    gm_t3mf58gv9kf3n ret;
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
struct gm_fr_format_32qgu0c {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_33edc64 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_535vc4d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8oppoek {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_a612q5e {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_aku4vu2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e79cvtl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ko5t8rr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_md1u4fd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_nr4fg5q {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_pdashts {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_sfq90nb {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_v8tq09p {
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
struct gm_fr_has_infer_3o82a0b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_has_optional_operand_279ro7i {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_compound_number_kbipjl5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_literal_tif53t0 {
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
struct gm_fr_is_zero_5aept6u {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    uint8_t ret;
};
struct gm_fr_is_zero_8tcct9o {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    uint8_t ret;
};
struct gm_fr_is_zero_clc4rna {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_ir0h3tc_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s1kpkpr {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_v5d1o9b_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_many_ptr_l4v11f8 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_mk_pat_hr2l6c4 {
    gm_frame h;
    gm_tvuahu231phf3 l1; /* kind */
    void * ret;
};
struct gm_fr_neg_0u9uqg6 {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    gm_t5sshbe29di0m ret;
};
struct gm_fr_neg_agd5c5k {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_neg_expr_p72q1ni {
    gm_frame h;
    gm_tbil905j7kv47 l6; /* i */
    void * ret;
};
struct gm_fr_neg_qphmfdv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_nested_padding_mask_0t1gu5q {
    gm_frame h;
    gm_tttf9il9dihkp ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_one_expr_q6kn0hn {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* l */
    gm_b16_8 ret;
};
struct gm_fr_optional_rh6okj3 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_pointer_arith_abqsrkl {
    gm_frame h;
    void * ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_ptr_t1h2m2d {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_7koe9lk {
    gm_frame h;
    gm_tpm220j5qhjke l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d6c76ud_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_tu9od693vb52r l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_eb7kbhp_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_pf02nv6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_range_template_dbt7218 {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_range_value_b02g2v9 {
    gm_frame h;
    gm_trqfvmjtt4sij l16; /* parts */
    void * ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_4bta8ne_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5719f1b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_emnjbt3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h08har5_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_shl_qqecl81 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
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
struct gm_fr_temp_ilbvj8q {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_unary_asf0eot {
    gm_frame h;
    gm_tbil905j7kv47 l10; /* mask */
    void * ret;
};
struct gm_fr_unify_operands_5sp7j1j {
    gm_frame h;
    gm_t4gut2c9fj1kt l7; /* d */
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unsupported_r3r7qdh {
    gm_frame h;
    void * ret;
};
struct gm_fr_unsupported_t7lgvp9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_untyped_float_m6lbr0g {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    gm_t2utdmquh0c0o ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_wraps_v23gro7 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbqb4gb1d92(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_addr_of_expr_ffg7r6j(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_addr_of_expr_ffg7r6j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) uint8_t gm_f_any_bits_valid_r8jue54(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void * gm_f_arith_op_hsstk43(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_arith_op_hsstk43_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_binary_op_7ocdl4v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_binary_op_7ocdl4v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_binop_text_0ljfc0r(gm_ts6oqppjh0ba3 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_or_5u47fhg(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_or_5u47fhg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_bit_or_j1tdrhl(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_bit_or_j1tdrhl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_bit_width_b7ofh2h(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void * gm_f_bits_convert_8rcef5o(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_bits_convert_8rcef5o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_operand_d1ppvrt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_operand_d1ppvrt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_bits_padding_mask_d4bk9a4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_bits_padding_mask_d4bk9a4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_struct_ty_l1kjtap(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_bitwise_9qoc7d8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_bitwise_9qoc7d8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, const void * a2);
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_builtin_a7cjd7d(void *env, gm_node *cx, gm_node *inst, gm_t15hmfia7l7vj a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_builtin_a7cjd7d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t15hmfia7l7vj a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_chained_opt_op_nnt3ijn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_chained_opt_op_nnt3ijn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_compound_number_binary_p7eerjs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_compound_number_binary_p7eerjs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_compound_number_unary_4h478fs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_compound_number_unary_4h478fs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fv6i5s8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qm5tp1g(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
__attribute__((aligned(4))) uint8_t gm_f_eq_allowed_d841u9b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_eq_allowed_d841u9b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_equalize_ni1r5ra(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_equalize_ni1r5ra_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_tl874t2atnlh3 a3);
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
__attribute__((aligned(4))) void * gm_f_expect_bool_cdo5g1q(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_expect_bool_cdo5g1q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32qgu0c(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32qgu0c_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_33edc64(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_33edc64_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_535vc4d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_535vc4d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8oppoek(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8oppoek_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a612q5e(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a612q5e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aku4vu2(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aku4vu2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ko5t8rr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ko5t8rr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_md1u4fd(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_md1u4fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nr4fg5q(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nr4fg5q_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdashts(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdashts_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sfq90nb(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sfq90nb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v8tq09p(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v8tq09p_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_has_optional_operand_279ro7i(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_has_optional_operand_279ro7i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_hidden_inside_k60ikil(void *gm_out, void * a0, gm_csguankko4lmhd a1, uint64_t a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_hidden_message_48cfpan(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_hidden_message_48cfpan_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) void * gm_f_in_expr_su8ofmp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_in_expr_su8ofmp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_instantiate_adt_lbjcui1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_instantiate_adt_lbjcui1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_compound_number_kbipjl5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_compound_number_kbipjl5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_literal_tif53t0(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_math_vector_09mtuao(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_is_pattern_operand_p51tban(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_is_pattern_operand_p51tban_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_is_pattern_test_kdd7cfh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_is_pattern_test_kdd7cfh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint8_t a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) uint8_t gm_f_is_vector_gkq6b88(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_5aept6u(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_8tcct9o(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_clc4rna(const void * a0);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_make_err_expr_6arm2q7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_make_err_expr_6arm2q7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_many_ptr_l4v11f8(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_many_ptr_l4v11f8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_math_vector_parts_49c7865(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_neg_0u9uqg6(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_0u9uqg6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void * gm_f_neg_expr_p72q1ni(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_neg_expr_p72q1ni_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) void gm_f_neg_qphmfdv(void * a0);
inline __attribute__((aligned(4))) void gm_f_nested_padding_mask_0t1gu5q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_nested_padding_mask_0t1gu5q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_new_1b2khgi(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_1b2khgi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_new_u1gvj7k(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_u1gvj7k_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_norm_2c73j8u(void * a0);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_expr_q6kn0hn(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_expr_q6kn0hn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_optional_rh6okj3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_optional_rh6okj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_place_mutability_0tlm4g8(void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_pointer_arith_abqsrkl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_pointer_arith_abqsrkl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_prelude_template_7s9nsp0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_prelude_template_7s9nsp0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_ptr_t1h2m2d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_ptr_t1h2m2d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7koe9lk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7koe9lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_thetuhtouve7f gm_f_range_of_dmmo768(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_thetuhtouve7f gm_f_range_of_dmmo768_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_range_template_dbt7218(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_range_template_dbt7218_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void * gm_f_range_value_b02g2v9(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, void * a2, void * a3, gm_tkn42u7na3t81 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_range_value_b02g2v9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, void * a2, void * a3, gm_tkn42u7na3t81 a4, gm_tl874t2atnlh3 a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emnjbt3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emnjbt3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) uint8_t gm_f_reject_second_class_c561fm5(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_reject_second_class_c561fm5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_require_unsigned_0fhlknt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) uint8_t gm_f_require_unsigned_0fhlknt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_shallow_8ur803a(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_shallow_8ur803a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_soa_eq_ho8ji9t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, const void * a3, uint8_t a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_soa_eq_ho8ji9t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, const void * a3, uint8_t a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_soa_of_jufdcj2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_soa_of_jufdcj2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
__attribute__((aligned(4))) void gm_f_struct_fields_chqu3it(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_try_expr_ntgm5mj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_try_expr_ntgm5mj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_unary_asf0eot(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tkn42u7na3t81 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_unary_asf0eot_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tkn42u7na3t81 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unify_operands_5sp7j1j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unify_operands_5sp7j1j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) void * gm_f_unsupported_r3r7qdh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_unsupported_r3r7qdh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_vector_binary_bicu7u0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_vector_binary_bicu7u0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_vector_parts_crrfopm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void * gm_f_vector_unary_2mbe97t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_vector_unary_2mbe97t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) uint8_t gm_f_wraps_v23gro7(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern const gm_c3t36dlh4g5_t gm_c3t36dlh4g5[1] __attribute__((aligned(8)));
extern const gm_kh32t1gv3ed_t gm_kh32t1gv3ed[1] __attribute__((aligned(8)));
extern const gm_kk1slciupfb_t gm_kk1slciupfb[1] __attribute__((aligned(8)));
extern const gm_km7q0ie45th_t gm_km7q0ie45th[1] __attribute__((aligned(8)));
extern const gm_kosnoascdlb_t gm_kosnoascdlb[1] __attribute__((aligned(8)));
extern const uint8_t gm_s0pm20lshv21u[21];
extern const uint8_t gm_s15g40fmv51gv[59];
extern const uint8_t gm_s1k6hjlk39gcr[77];
extern const uint8_t gm_s2svafu2na27p[17];
extern const uint8_t gm_s43cq4krigs2b[10];
extern const uint8_t gm_s4o70d89183c2[4];
extern const uint8_t gm_s5j2jdmako4im[37];
extern const uint8_t gm_s709tdhiijp4r[78];
extern const uint8_t gm_s7i2mni64durc[18];
extern const uint8_t gm_s920dpvvv6cej[4];
extern const uint8_t gm_sa7q2bqmn8lgb[9];
extern const uint8_t gm_sa831sfid0hf3[2];
extern const uint8_t gm_sbbre965bpo5f[77];
extern const uint8_t gm_sbngfgv31nmur[61];
extern const uint8_t gm_scfl995gsjrop[58];
extern const uint8_t gm_scuaf7ud4smlt[123];
extern const uint8_t gm_se1o86tfofp2j[72];
extern const uint8_t gm_se62v1mjbig2r[21];
extern const uint8_t gm_sejjhtlr11ojd[60];
extern const uint8_t gm_seue7mq07v0oc[6];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfeo7g7huf2q1[17];
extern const uint8_t gm_sgjci31f2rs96[49];
extern const uint8_t gm_shnmjdmsj431f[17];
extern const uint8_t gm_shtf7adqk4241[37];
extern const uint8_t gm_shv1k5m05egbe[6];
extern const uint8_t gm_sie1pq1m4mo8b[29];
extern const uint8_t gm_sig8ahbvm8eb8[10];
extern const uint8_t gm_sje5p1r4d76uk[57];
extern const uint8_t gm_skaimjkudbui9[39];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_sn0n6sp04joni[82];
extern const uint8_t gm_sp6ona76fn0di[13];
extern const uint8_t gm_spbqvmg1179vc[24];
extern const uint8_t gm_spi47lg4tr80j[3];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcb5hu9mujsjvv[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srck5orfpjti60c[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_stpspajee50on[83];
extern const uint8_t gm_sv397f5vej3g7[30];
extern const uint8_t gm_svm0rfaqk3b2q[4];
extern const gm_tmpl gm_tpl4s6jv60d1ova;
extern const gm_tmpl gm_tplep2l66hmuvrc;
extern const gm_tmpl gm_tplff85tslj1ph5;
extern const gm_tmpl gm_tplgj9d3igk4i62;
extern const gm_tmpl gm_tplhos3sjrj7v9v;
extern const gm_tmpl gm_tplie81jau63n6g;
extern const gm_tmpl gm_tpll8q455cp9mhi;
extern const gm_tmpl gm_tplopbg40ai4id4;
extern const gm_tmpl gm_tplpuv9c7er9lrc;
extern const gm_tmpl gm_tplsb0p88vlp4a0;
extern const gm_tmpl gm_tplupuvr4efpn1v;
extern const gm_tmpl gm_tplvajlmotjd2qr;
extern const gm_tmpl gm_tplvqtc1muq8317;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eqbqb4gb1d92(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)1) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)2) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)3) return gm_eqehhdtpeti1(a + 1, b + 1);
    return true;
}
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_or_5u47fhg(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_bit_or_5u47fhg F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 17u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)1ULL));
    gm_b0_1 t4 = gm_f_bitwise_9qoc7d8((void *)NULL, cx, NULL, t2, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bit_or_5u47fhg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_bit_or_5u47fhg F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 17u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)1ULL));
    gm_b0_1 t4 = gm_f_bitwise_9qoc7d8_sso7d0d((void *)NULL, cx, NULL, t2, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) void gm_f_bit_or_j1tdrhl(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_bit_or_j1tdrhl F;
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
        gm_b0_1 t4 = gm_f_bit_or_5u47fhg((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) void gm_f_bit_or_j1tdrhl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_bit_or_j1tdrhl F;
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
        gm_b0_1 t4 = gm_f_bit_or_5u47fhg_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_coercion_steps_ibqvhta F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_f_steps_for_768gb3b((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1));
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
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_coercion_steps_ibqvhta F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_f_steps_for_768gb3b_sso7d0d((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fv6i5s8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fv6i5s8 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lmbdkhb_2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qm5tp1g(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qm5tp1g F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32qgu0c(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_32qgu0c F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skaimjkudbui9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplep2l66hmuvrc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32qgu0c_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_32qgu0c F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skaimjkudbui9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplep2l66hmuvrc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_33edc64(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_33edc64 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s15g40fmv51gv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplupuvr4efpn1v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_33edc64_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_33edc64 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s15g40fmv51gv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplupuvr4efpn1v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_535vc4d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_535vc4d F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5j2jdmako4im));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(36));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplopbg40ai4id4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_535vc4d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_535vc4d F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5j2jdmako4im));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(36));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplopbg40ai4id4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8oppoek(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8oppoek F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbngfgv31nmur));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(60));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhos3sjrj7v9v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8oppoek_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8oppoek F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbngfgv31nmur));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(60));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhos3sjrj7v9v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a612q5e(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_a612q5e F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbbre965bpo5f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(76));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplie81jau63n6g), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a612q5e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_a612q5e F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbbre965bpo5f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(76));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplie81jau63n6g), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aku4vu2(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_aku4vu2 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stpspajee50on));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(82));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplvqtc1muq8317), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aku4vu2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_aku4vu2 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stpspajee50on));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(82));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplvqtc1muq8317), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ko5t8rr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ko5t8rr F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_se62v1mjbig2r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplff85tslj1ph5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ko5t8rr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ko5t8rr F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_se62v1mjbig2r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplff85tslj1ph5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_md1u4fd(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_md1u4fd F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sv397f5vej3g7));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplvajlmotjd2qr), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_md1u4fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_md1u4fd F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sv397f5vej3g7));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplvajlmotjd2qr), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nr4fg5q(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_nr4fg5q F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_shtf7adqk4241));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplsb0p88vlp4a0), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nr4fg5q_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_nr4fg5q F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_shtf7adqk4241));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplsb0p88vlp4a0), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sfq90nb(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_sfq90nb F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spbqvmg1179vc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl4s6jv60d1ova), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sfq90nb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_sfq90nb F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spbqvmg1179vc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl4s6jv60d1ova), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v8tq09p(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_v8tq09p F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_se1o86tfofp2j));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(71));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplpuv9c7er9lrc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v8tq09p_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_v8tq09p F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_se1o86tfofp2j));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(71));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplpuv9c7er9lrc), t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_infer_3o82a0b F;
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 320, 57);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    uint8_t t7 = (uint8_t)(t6 & ((uint8_t)2ULL));
    uint8_t t8 = (!(t7 == ((uint8_t)0ULL)));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_compound_number_kbipjl5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_is_compound_number_kbipjl5 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t0 */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 87u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 440);
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_t88rcucg1b7uk t7 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t3, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t7;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 384));
    void * t10 = (void *)(((uint8_t *)t9) + 8);
    gm_t88rcucg1b7uk t11 = gm_l2;
    uint8_t t12 = gm_f_is_math_vector_09mtuao(t10, GM_CONV(gm_csguankko4lmhd, t11));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_compound_number_kbipjl5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_is_compound_number_kbipjl5 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t0 */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 87u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 440);
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_t88rcucg1b7uk t7 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t3, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t7;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 384));
    void * t10 = (void *)(((uint8_t *)t9) + 8);
    gm_t88rcucg1b7uk t11 = gm_l2;
    uint8_t t12 = gm_f_is_math_vector_09mtuao(t10, GM_CONV(gm_csguankko4lmhd, t11));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_5aept6u(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_zero_5aept6u F;
    GM_STACK_CHECK_SHALLOW(&F, 3u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = gm_f_is_zero_8tcct9o(&(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_8tcct9o(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_zero_8tcct9o F;
    GM_STACK_CHECK_SHALLOW(&F, 3u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = gm_f_is_zero_clc4rna(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_clc4rna(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_zero_clc4rna F;
    GM_STACK_CHECK_SHALLOW(&F, 11u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    F.ret = t3;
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
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s1kpkpr F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fv6i5s8();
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
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s1kpkpr F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fv6i5s8();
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
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_v5d1o9b_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lmbdkhb_2();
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
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_v5d1o9b_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lmbdkhb_2();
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_many_ptr_l4v11f8(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_many_ptr_l4v11f8 F;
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
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)9ULL));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_many_ptr_l4v11f8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_many_ptr_l4v11f8 F;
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
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)9ULL));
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
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_pat_hr2l6c4 F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 304u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_tvuahu231phf3 t4 = GM_LD(gm_tvuahu231phf3, ((uint8_t *)&F.l1));
    gm_teod1ak6paval t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 132, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_tvuahu231phf3, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 120), t3);
    void * t6 = gm_f_new_1b2khgi((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kosnoascdlb)));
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
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_pat_hr2l6c4 F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 304u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_tvuahu231phf3 t4 = GM_LD(gm_tvuahu231phf3, ((uint8_t *)&F.l1));
    gm_teod1ak6paval t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 132, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_tvuahu231phf3, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 120), t3);
    void * t6 = gm_f_new_1b2khgi_sso7d0d((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kosnoascdlb)));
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
inline __attribute__((aligned(4))) void gm_f_neg_0u9uqg6(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_0u9uqg6 F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2;
    gm_f_neg_agd5c5k((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l0) + 48));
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
inline __attribute__((aligned(4))) void gm_f_neg_0u9uqg6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_0u9uqg6 F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2;
    gm_f_neg_agd5c5k_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l0) + 48));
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
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_agd5c5k F;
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
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_f_neg_qphmfdv(t3);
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
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_agd5c5k F;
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
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_f_neg_qphmfdv(t3);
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
inline __attribute__((aligned(4))) void gm_f_neg_qphmfdv(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_neg_qphmfdv F;
    void * gm_l0; /* z */
    GM_STACK_CHECK_SHALLOW(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)t3));
    uint8_t t5 = (uint8_t)!t4;
    GM_ST(uint8_t, ((uint8_t *)t2), t5);
    void * t6 = gm_l0;
    gm_f_norm_2c73j8u(t6);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_nested_padding_mask_0t1gu5q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_nested_padding_mask_0t1gu5q F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 73u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t88rcucg1b7uk gm_l2;
    gm_tkn42u7na3t81 gm_l3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tkn42u7na3t81 t5 = gm_f_bits_struct_ty_l1kjtap(t3, GM_CONV(gm_csguankko4lmhd, t4));
    gm_l3 = t5;
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
    if (t6) {
        gm_t88rcucg1b7uk t7 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
        gm_l2 = t7;
    } else {
        memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
        goto gm_fdone;
    }
    gm_t88rcucg1b7uk t8 = gm_l2;
    void * t9 = gm_l0;
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_f_bits_padding_mask_d4bk9a4((void *)&(*(gm_tttf9il9dihkp *)gm_out), (void *)NULL, cx, NULL, t9, t10);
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
inline __attribute__((aligned(4))) void gm_f_nested_padding_mask_0t1gu5q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_nested_padding_mask_0t1gu5q F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 73u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t88rcucg1b7uk gm_l2;
    gm_tkn42u7na3t81 gm_l3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tkn42u7na3t81 t5 = gm_f_bits_struct_ty_l1kjtap(t3, GM_CONV(gm_csguankko4lmhd, t4));
    gm_l3 = t5;
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
    if (t6) {
        gm_t88rcucg1b7uk t7 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
        gm_l2 = t7;
    } else {
        memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
        goto gm_fdone;
    }
    gm_t88rcucg1b7uk t8 = gm_l2;
    void * t9 = gm_l0;
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_f_bits_padding_mask_d4bk9a4_sso7d0d((void *)&(*(gm_tttf9il9dihkp *)gm_out), (void *)NULL, cx, NULL, t9, t10);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_ptr_t1h2m2d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_ptr_t1h2m2d F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* is_const */
    gm_t88rcucg1b7uk gm_l2; /* pointee */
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
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)8ULL));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_ptr_t1h2m2d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_ptr_t1h2m2d F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* is_const */
    gm_t88rcucg1b7uk gm_l2; /* pointee */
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
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)8ULL));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7koe9lk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7koe9lk F;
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
        gm_b16_8 t9 = gm_f_empty_slice_qm5tp1g();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_emnjbt3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7koe9lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7koe9lk F;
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
        gm_b16_8 t9 = gm_f_empty_slice_qm5tp1g();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_emnjbt3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud_2 F;
    void * gm_l0; /* l */
    gm_trcmmd12cefb1 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h08har5_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud_2 F;
    void * gm_l0; /* l */
    gm_trcmmd12cefb1 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h08har5_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_eb7kbhp_2 F;
    void * gm_l0; /* l */
    gm_tlr9dp305htm7 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_lmbdkhb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4bta8ne_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_eb7kbhp_2 F;
    void * gm_l0; /* l */
    gm_tlr9dp305htm7 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_lmbdkhb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4bta8ne_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_pf02nv6 F;
    void * gm_l0; /* l */
    void * gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_fv6i5s8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5719f1b((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    void * t15 = gm_l1;
    GM_ST(void *, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_pf02nv6 F;
    void * gm_l0; /* l */
    void * gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_fv6i5s8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5719f1b_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    void * t15 = gm_l1;
    GM_ST(void *, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_range_template_dbt7218(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_range_template_dbt7218 F;
    void * gm_l0; /* s */
    uint8_t gm_l1; /* inclusive */
    GM_STACK_CHECK(&F, 106u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    if (t3) {
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s43cq4krigs2b));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
        gm_l2 = t4;
    } else {
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_seue7mq07v0oc));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(5));
        gm_l2 = t5;
    }
    gm_b16_8 t6 = gm_l2;
    gm_t9805qtonbsag t7 = gm_f_prelude_template_7s9nsp0((void *)NULL, cx, NULL, t2, t6);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_range_template_dbt7218_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_range_template_dbt7218 F;
    void * gm_l0; /* s */
    uint8_t gm_l1; /* inclusive */
    GM_STACK_CHECK(&F, 106u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    if (t3) {
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s43cq4krigs2b));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
        gm_l2 = t4;
    } else {
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_seue7mq07v0oc));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(5));
        gm_l2 = t5;
    }
    gm_b16_8 t6 = gm_l2;
    gm_t9805qtonbsag t7 = gm_f_prelude_template_7s9nsp0_sso7d0d((void *)NULL, cx, NULL, t2, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4bta8ne_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4bta8ne_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5719f1b F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5719f1b F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emnjbt3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_emnjbt3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emnjbt3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_emnjbt3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h08har5_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h08har5_2 F;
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
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_shl_qqecl81 F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    uint64_t t4 = gm_l1;
    uint64_t t5 = (uint64_t)t4;
    gm_b0_1 t6 = gm_f_shl_c49pt9m((void *)NULL, cx, NULL, t3, t5);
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
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_shl_qqecl81 F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    uint64_t t4 = gm_l1;
    uint64_t t5 = (uint64_t)t4;
    gm_b0_1 t6 = gm_f_shl_c49pt9m_sso7d0d((void *)NULL, cx, NULL, t3, t5);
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
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_temp_ilbvj8q F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shv1k5m05egbe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tl874t2atnlh3 t5 = gm_l2;
    uint32_t t6 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1), t5);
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
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_temp_ilbvj8q F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shv1k5m05egbe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tl874t2atnlh3 t5 = gm_l2;
    uint32_t t6 = gm_f_new_local_003h9es_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1), t5);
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
inline __attribute__((aligned(4))) void * gm_f_unsupported_r3r7qdh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_r3r7qdh F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 132u);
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
    gm_b0_1 t6 = gm_f_unsupported_t7lgvp9((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 384));
    gm_tl874t2atnlh3 t9 = gm_l1;
    void * t10 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t8, t9);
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
inline __attribute__((aligned(4))) void * gm_f_unsupported_r3r7qdh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_r3r7qdh F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 132u);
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
    gm_b0_1 t6 = gm_f_unsupported_t7lgvp9_sso7d0d((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 384));
    gm_tl874t2atnlh3 t9 = gm_l1;
    void * t10 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t8, t9);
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
inline __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_untyped_float_m6lbr0g F;
    GM_STACK_CHECK(&F, 8u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t2 = gm_f_new_u1gvj7k((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kk1slciupfb)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t2utdmquh0c0o *)gm_out), 0, sizeof (*(gm_t2utdmquh0c0o *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t2utdmquh0c0o *)gm_out) + 0), ((uint8_t)2ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_t2utdmquh0c0o *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_untyped_float_m6lbr0g F;
    GM_STACK_CHECK(&F, 8u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t2 = gm_f_new_u1gvj7k_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kk1slciupfb)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t2utdmquh0c0o *)gm_out), 0, sizeof (*(gm_t2utdmquh0c0o *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t2utdmquh0c0o *)gm_out) + 0), ((uint8_t)2ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_t2utdmquh0c0o *)gm_out) + 8), t2);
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
__attribute__((aligned(4))) void * gm_f_addr_of_expr_ffg7r6j(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_addr_of_expr_ffg7r6j F;
    void * gm_l0; /* cx */
    void * gm_l1; /* operand */
    gm_tkn42u7na3t81 gm_l2; /* expect */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint8_t gm_l4; /* temp_ok */
    gm_tkn42u7na3t81 gm_l5; /* hint */
    gm_t88rcucg1b7uk gm_l6; /* t */
    gm_t88rcucg1b7uk gm_l7; /* pointee */
    void * gm_l8; /* v */
    void * gm_l9; /* base */
    GM_STACK_CHECK(&F, 1137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tlehlk3mrhb8h gm_l10;
    uint8_t gm_l11;
    gm_tkn42u7na3t81 gm_l12;
    void * gm_l13;
    gm_tqs5p4n2tq19v gm_l14;
    void * t13 = gm_l0;
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + 720));
    gm_l4 = t14;
    void * t15 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t15) + 720), ((uint8_t)0));
    gm_tkn42u7na3t81 t16;
    memset(&t16, 0, sizeof t16);
    gm_l5 = t16;
    {
        {
            uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l2))[4] != 0);
            if (!t17) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l2));
            gm_l6 = t18;
            void * t19 = gm_l0;
            void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
            void * t21 = (void *)(((uint8_t *)t20) + 8);
            void * t22 = gm_l0;
            void * t23 = (void *)(((uint8_t *)t22) + 440);
            void * t24 = gm_l0;
            void * t25 = GM_LD(void *, (((uint8_t *)t24) + 384));
            void * t26 = (void *)(((uint8_t *)t25) + 8);
            gm_t88rcucg1b7uk t27 = gm_l6;
            gm_t88rcucg1b7uk t28 = gm_f_shallow_8ur803a((void *)NULL, cx, NULL, t23, t26, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_f_kind_jcnt4hm((void *)&gm_l10, t21, GM_CONV(gm_csguankko4lmhd, t28));
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)8ULL));
            if (!t30) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l10) + 8) + 4));
            gm_l7 = t31;
            gm_t88rcucg1b7uk t32 = gm_l7;
            gm_tkn42u7na3t81 t33;
            GM_ST(uint8_t, (uint8_t *)&t33 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t33 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t33), t32);
            ((uint8_t *)&t33)[4] = 1;
            gm_l5 = t33;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t34 = gm_l0;
    void * t35 = gm_l1;
    gm_tkn42u7na3t81 t36 = gm_l5;
    void * t37 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t34, t35, t36);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t37;
    void * t38 = gm_l0;
    void * t39 = gm_l8;
    gm_b16_8 t40;
    GM_ST(void *, (uint8_t *)&t40, (void *)(gm_s7i2mni64durc));
    GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(17));
    uint8_t t41 = gm_f_reject_second_class_c561fm5((void *)NULL, cx, NULL, t38, t39, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t41) {
        void * t42 = gm_l0;
        void * t43 = GM_LD(void *, (((uint8_t *)t42) + 384));
        gm_tl874t2atnlh3 t44 = gm_l3;
        void * t45 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t43, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t45;
        goto gm_fret;
    }
    void * t46 = gm_l8;
    gm_tl874t2atnlh3 t47 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t46) + 72));
    void * t48 = gm_l0;
    void * t49 = GM_LD(void *, (((uint8_t *)t48) + 384));
    gm_b16_8 t50 = GM_LD(gm_b16_8, (((uint8_t *)t49) + 3264));
    uint8_t t51 = 0;
    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t50) + 8)); i++) if (gm_eqff85ac10o3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t50))) + i * 12, ((uint8_t *)&t47))) { t51 = 1; break; }
    uint8_t t52 = (uint8_t)(t51);
    if (t52) {
        void * t53 = gm_l0;
        gm_tl874t2atnlh3 t54 = gm_l3;
        gm_b16_8 t55;
        GM_ST(void *, (uint8_t *)&t55, (void *)(gm_scuaf7ud4smlt));
        GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(122));
        gm_b0_1 t56 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t53, t54, t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t57 = gm_l0;
        void * t58 = GM_LD(void *, (((uint8_t *)t57) + 384));
        gm_tl874t2atnlh3 t59 = gm_l3;
        void * t60 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t58, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t60;
        goto gm_fret;
    }
    {
        {
            void * t61 = gm_l8;
            uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t61) + 8) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)19ULL));
            if (!t63) {
                goto gm_lb4;
            }
            void * t64 = GM_LD(void *, ((((uint8_t *)t61) + 8) + 8));
            gm_l9 = t64;
            void * t65 = gm_l0;
            void * t66 = GM_LD(void *, (((uint8_t *)t65) + 384));
            void * t67 = gm_l9;
            gm_t88rcucg1b7uk t68 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t67));
            gm_tkn42u7na3t81 t69 = gm_f_bits_struct_ty_l1kjtap(t66, GM_CONV(gm_csguankko4lmhd, t68));
            gm_l12 = t69;
            {
                {
                    uint8_t t70 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                    if (t70) {
                        goto gm_lb6;
                    }
                    gm_l11 = ((uint8_t)0);
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    gm_l11 = ((uint8_t)1);
                    goto gm_lb5;
                }
gm_lb7:;
                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 88, 37);
            }
gm_lb5:;
            uint8_t t71 = gm_l11;
            if (!t71) {
                goto gm_lb4;
            }
            void * t72 = gm_l0;
            gm_tl874t2atnlh3 t73 = gm_l3;
            gm_b16_8 t74;
            GM_ST(void *, (uint8_t *)&t74, (void *)(gm_scfl995gsjrop));
            GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(57));
            gm_b0_1 t75 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t72, t73, t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t76 = gm_l0;
            void * t77 = GM_LD(void *, (((uint8_t *)t76) + 384));
            gm_tl874t2atnlh3 t78 = gm_l3;
            void * t79 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t77, t78);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t79;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t80 = gm_l0;
    void * t81 = gm_l8;
    gm_tqs5p4n2tq19v t82 = gm_f_place_mutability_0tlm4g8(t80, t81);
    gm_l14 = t82;
    {
        {
            uint8_t t83 = (uint8_t)((((uint8_t *)&gm_l14))[1] != 0);
            if (!t83) {
                goto gm_lb9;
            }
            uint8_t t84 = GM_LD(uint8_t, ((uint8_t *)&gm_l14));
            uint8_t t85 = ((t84 == ((uint8_t)1)));
            if (!t85) {
                goto gm_lb9;
            }
            void * t86 = gm_l0;
            void * t87 = GM_LD(void *, (((uint8_t *)t86) + 384));
            void * t88 = (void *)(((uint8_t *)t87) + 8);
            void * t89 = gm_l8;
            gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t89));
            gm_t88rcucg1b7uk t91 = gm_f_ptr_t1h2m2d((void *)NULL, cx, NULL, t88, ((uint8_t)0), t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t92 = gm_l8;
            gm_tl874t2atnlh3 t93 = gm_l3;
            gm_t2utdmquh0c0o t94;
            memset(&t94, 0, sizeof t94);
            GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)24ULL));
            GM_ST(void *, ((uint8_t *)&t94 + 8), t92);
            void * t95 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t91, &t94, t93);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t95;
            goto gm_lb8;
        }
gm_lb9:;
        {
            uint8_t t96 = (uint8_t)((((uint8_t *)&gm_l14))[1] != 0);
            if (!t96) {
                goto gm_lb10;
            }
            uint8_t t97 = GM_LD(uint8_t, ((uint8_t *)&gm_l14));
            uint8_t t98 = ((t97 == ((uint8_t)0)));
            if (!t98) {
                goto gm_lb10;
            }
            void * t99 = gm_l0;
            void * t100 = GM_LD(void *, (((uint8_t *)t99) + 384));
            void * t101 = (void *)(((uint8_t *)t100) + 8);
            void * t102 = gm_l8;
            gm_t88rcucg1b7uk t103 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t102));
            gm_t88rcucg1b7uk t104 = gm_f_ptr_t1h2m2d((void *)NULL, cx, NULL, t101, ((uint8_t)1), t103);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t105 = gm_l8;
            gm_tl874t2atnlh3 t106 = gm_l3;
            gm_t2utdmquh0c0o t107;
            memset(&t107, 0, sizeof t107);
            GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)24ULL));
            GM_ST(void *, ((uint8_t *)&t107 + 8), t105);
            void * t108 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t104, &t107, t106);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t108;
            goto gm_lb8;
        }
gm_lb10:;
        {
            uint8_t t109 = (uint8_t)((((uint8_t *)&gm_l14))[1] != 0);
            if (t109) {
                goto gm_lb11;
            }
            uint8_t t110 = gm_l4;
            if (t110) {
                void * t111 = gm_l0;
                void * t112 = GM_LD(void *, (((uint8_t *)t111) + 384));
                void * t113 = (void *)(((uint8_t *)t112) + 8);
                void * t114 = gm_l8;
                gm_t88rcucg1b7uk t115 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t114));
                gm_t88rcucg1b7uk t116 = gm_f_ptr_t1h2m2d((void *)NULL, cx, NULL, t113, ((uint8_t)1), t115);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t117 = gm_l8;
                gm_tl874t2atnlh3 t118 = gm_l3;
                gm_t2utdmquh0c0o t119;
                memset(&t119, 0, sizeof t119);
                GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)25ULL));
                GM_ST(void *, ((uint8_t *)&t119 + 8), t117);
                void * t120 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t116, &t119, t118);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t120;
                goto gm_fret;
            }
            void * t121 = gm_l0;
            gm_tl874t2atnlh3 t122 = gm_l3;
            gm_b16_8 t123;
            GM_ST(void *, (uint8_t *)&t123, (void *)(gm_s709tdhiijp4r));
            GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(77));
            gm_b0_1 t124 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t121, t122, t123);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t125 = gm_l0;
            void * t126 = GM_LD(void *, (((uint8_t *)t125) + 384));
            gm_tl874t2atnlh3 t127 = gm_l3;
            void * t128 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t126, t127);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t128;
            goto gm_lb8;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 92, 5);
    }
gm_lb8:;
    void * t129 = gm_l13;
    F.ret = t129;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_addr_of_expr_ffg7r6j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_addr_of_expr_ffg7r6j F;
    void * gm_l0; /* cx */
    void * gm_l1; /* operand */
    gm_tkn42u7na3t81 gm_l2; /* expect */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint8_t gm_l4; /* temp_ok */
    gm_tkn42u7na3t81 gm_l5; /* hint */
    gm_t88rcucg1b7uk gm_l6; /* t */
    gm_t88rcucg1b7uk gm_l7; /* pointee */
    void * gm_l8; /* v */
    void * gm_l9; /* base */
    GM_STACK_CHECK(&F, 1137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tlehlk3mrhb8h gm_l10;
    uint8_t gm_l11;
    gm_tkn42u7na3t81 gm_l12;
    void * gm_l13;
    gm_tqs5p4n2tq19v gm_l14;
    void * t13 = gm_l0;
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + 720));
    gm_l4 = t14;
    void * t15 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t15) + 720), ((uint8_t)0));
    gm_tkn42u7na3t81 t16;
    memset(&t16, 0, sizeof t16);
    gm_l5 = t16;
    {
        {
            uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l2))[4] != 0);
            if (!t17) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l2));
            gm_l6 = t18;
            void * t19 = gm_l0;
            void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
            void * t21 = (void *)(((uint8_t *)t20) + 8);
            void * t22 = gm_l0;
            void * t23 = (void *)(((uint8_t *)t22) + 440);
            void * t24 = gm_l0;
            void * t25 = GM_LD(void *, (((uint8_t *)t24) + 384));
            void * t26 = (void *)(((uint8_t *)t25) + 8);
            gm_t88rcucg1b7uk t27 = gm_l6;
            gm_t88rcucg1b7uk t28 = gm_f_shallow_8ur803a_sso7d0d((void *)NULL, cx, NULL, t23, t26, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_f_kind_jcnt4hm((void *)&gm_l10, t21, GM_CONV(gm_csguankko4lmhd, t28));
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)8ULL));
            if (!t30) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l10) + 8) + 4));
            gm_l7 = t31;
            gm_t88rcucg1b7uk t32 = gm_l7;
            gm_tkn42u7na3t81 t33;
            GM_ST(uint8_t, (uint8_t *)&t33 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t33 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t33), t32);
            ((uint8_t *)&t33)[4] = 1;
            gm_l5 = t33;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t34 = gm_l0;
    void * t35 = gm_l1;
    gm_tkn42u7na3t81 t36 = gm_l5;
    void * t37 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t34, t35, t36);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t37;
    void * t38 = gm_l0;
    void * t39 = gm_l8;
    gm_b16_8 t40;
    GM_ST(void *, (uint8_t *)&t40, (void *)(gm_s7i2mni64durc));
    GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(17));
    uint8_t t41 = gm_f_reject_second_class_c561fm5_sso7d0d((void *)NULL, cx, NULL, t38, t39, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t41) {
        void * t42 = gm_l0;
        void * t43 = GM_LD(void *, (((uint8_t *)t42) + 384));
        gm_tl874t2atnlh3 t44 = gm_l3;
        void * t45 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t43, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t45;
        goto gm_fret;
    }
    void * t46 = gm_l8;
    gm_tl874t2atnlh3 t47 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t46) + 72));
    void * t48 = gm_l0;
    void * t49 = GM_LD(void *, (((uint8_t *)t48) + 384));
    gm_b16_8 t50 = GM_LD(gm_b16_8, (((uint8_t *)t49) + 3264));
    uint8_t t51 = 0;
    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t50) + 8)); i++) if (gm_eqff85ac10o3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t50))) + i * 12, ((uint8_t *)&t47))) { t51 = 1; break; }
    uint8_t t52 = (uint8_t)(t51);
    if (t52) {
        void * t53 = gm_l0;
        gm_tl874t2atnlh3 t54 = gm_l3;
        gm_b16_8 t55;
        GM_ST(void *, (uint8_t *)&t55, (void *)(gm_scuaf7ud4smlt));
        GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(122));
        gm_b0_1 t56 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t53, t54, t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t57 = gm_l0;
        void * t58 = GM_LD(void *, (((uint8_t *)t57) + 384));
        gm_tl874t2atnlh3 t59 = gm_l3;
        void * t60 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t58, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t60;
        goto gm_fret;
    }
    {
        {
            void * t61 = gm_l8;
            uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t61) + 8) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)19ULL));
            if (!t63) {
                goto gm_lb4;
            }
            void * t64 = GM_LD(void *, ((((uint8_t *)t61) + 8) + 8));
            gm_l9 = t64;
            void * t65 = gm_l0;
            void * t66 = GM_LD(void *, (((uint8_t *)t65) + 384));
            void * t67 = gm_l9;
            gm_t88rcucg1b7uk t68 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t67));
            gm_tkn42u7na3t81 t69 = gm_f_bits_struct_ty_l1kjtap(t66, GM_CONV(gm_csguankko4lmhd, t68));
            gm_l12 = t69;
            {
                {
                    uint8_t t70 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                    if (t70) {
                        goto gm_lb6;
                    }
                    gm_l11 = ((uint8_t)0);
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    gm_l11 = ((uint8_t)1);
                    goto gm_lb5;
                }
gm_lb7:;
                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 88, 37);
            }
gm_lb5:;
            uint8_t t71 = gm_l11;
            if (!t71) {
                goto gm_lb4;
            }
            void * t72 = gm_l0;
            gm_tl874t2atnlh3 t73 = gm_l3;
            gm_b16_8 t74;
            GM_ST(void *, (uint8_t *)&t74, (void *)(gm_scfl995gsjrop));
            GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(57));
            gm_b0_1 t75 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t72, t73, t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t76 = gm_l0;
            void * t77 = GM_LD(void *, (((uint8_t *)t76) + 384));
            gm_tl874t2atnlh3 t78 = gm_l3;
            void * t79 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t77, t78);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t79;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t80 = gm_l0;
    void * t81 = gm_l8;
    gm_tqs5p4n2tq19v t82 = gm_f_place_mutability_0tlm4g8(t80, t81);
    gm_l14 = t82;
    {
        {
            uint8_t t83 = (uint8_t)((((uint8_t *)&gm_l14))[1] != 0);
            if (!t83) {
                goto gm_lb9;
            }
            uint8_t t84 = GM_LD(uint8_t, ((uint8_t *)&gm_l14));
            uint8_t t85 = ((t84 == ((uint8_t)1)));
            if (!t85) {
                goto gm_lb9;
            }
            void * t86 = gm_l0;
            void * t87 = GM_LD(void *, (((uint8_t *)t86) + 384));
            void * t88 = (void *)(((uint8_t *)t87) + 8);
            void * t89 = gm_l8;
            gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t89));
            gm_t88rcucg1b7uk t91 = gm_f_ptr_t1h2m2d_sso7d0d((void *)NULL, cx, NULL, t88, ((uint8_t)0), t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t92 = gm_l8;
            gm_tl874t2atnlh3 t93 = gm_l3;
            gm_t2utdmquh0c0o t94;
            memset(&t94, 0, sizeof t94);
            GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)24ULL));
            GM_ST(void *, ((uint8_t *)&t94 + 8), t92);
            void * t95 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t91, &t94, t93);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t95;
            goto gm_lb8;
        }
gm_lb9:;
        {
            uint8_t t96 = (uint8_t)((((uint8_t *)&gm_l14))[1] != 0);
            if (!t96) {
                goto gm_lb10;
            }
            uint8_t t97 = GM_LD(uint8_t, ((uint8_t *)&gm_l14));
            uint8_t t98 = ((t97 == ((uint8_t)0)));
            if (!t98) {
                goto gm_lb10;
            }
            void * t99 = gm_l0;
            void * t100 = GM_LD(void *, (((uint8_t *)t99) + 384));
            void * t101 = (void *)(((uint8_t *)t100) + 8);
            void * t102 = gm_l8;
            gm_t88rcucg1b7uk t103 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t102));
            gm_t88rcucg1b7uk t104 = gm_f_ptr_t1h2m2d_sso7d0d((void *)NULL, cx, NULL, t101, ((uint8_t)1), t103);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t105 = gm_l8;
            gm_tl874t2atnlh3 t106 = gm_l3;
            gm_t2utdmquh0c0o t107;
            memset(&t107, 0, sizeof t107);
            GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)24ULL));
            GM_ST(void *, ((uint8_t *)&t107 + 8), t105);
            void * t108 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t104, &t107, t106);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t108;
            goto gm_lb8;
        }
gm_lb10:;
        {
            uint8_t t109 = (uint8_t)((((uint8_t *)&gm_l14))[1] != 0);
            if (t109) {
                goto gm_lb11;
            }
            uint8_t t110 = gm_l4;
            if (t110) {
                void * t111 = gm_l0;
                void * t112 = GM_LD(void *, (((uint8_t *)t111) + 384));
                void * t113 = (void *)(((uint8_t *)t112) + 8);
                void * t114 = gm_l8;
                gm_t88rcucg1b7uk t115 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t114));
                gm_t88rcucg1b7uk t116 = gm_f_ptr_t1h2m2d_sso7d0d((void *)NULL, cx, NULL, t113, ((uint8_t)1), t115);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t117 = gm_l8;
                gm_tl874t2atnlh3 t118 = gm_l3;
                gm_t2utdmquh0c0o t119;
                memset(&t119, 0, sizeof t119);
                GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)25ULL));
                GM_ST(void *, ((uint8_t *)&t119 + 8), t117);
                void * t120 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t116, &t119, t118);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t120;
                goto gm_fret;
            }
            void * t121 = gm_l0;
            gm_tl874t2atnlh3 t122 = gm_l3;
            gm_b16_8 t123;
            GM_ST(void *, (uint8_t *)&t123, (void *)(gm_s709tdhiijp4r));
            GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(77));
            gm_b0_1 t124 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t121, t122, t123);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t125 = gm_l0;
            void * t126 = GM_LD(void *, (((uint8_t *)t125) + 384));
            gm_tl874t2atnlh3 t127 = gm_l3;
            void * t128 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t126, t127);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t128;
            goto gm_lb8;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 92, 5);
    }
gm_lb8:;
    void * t129 = gm_l13;
    F.ret = t129;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_arith_op_hsstk43(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_arith_op_hsstk43 F;
    void * gm_l0; /* cx */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    void * gm_l2; /* lhs */
    void * gm_l3; /* r */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_b16_8 gm_l5; /* what */
    gm_t9qkh0rsooc8d gm_l6; /* f */
    gm_t9qkh0rsooc8d gm_l7; /* f */
    gm_t9qkh0rsooc8d gm_l8; /* f */
    gm_t88rcucg1b7uk gm_l9; /* ty */
    gm_ts6oqppjh0ba3 gm_l10; /* top */
    gm_t88rcucg1b7uk gm_l11; /* rty */
    gm_t88rcucg1b7uk gm_l12; /* ty */
    gm_t88rcucg1b7uk gm_l13; /* st */
    gm_t88rcucg1b7uk gm_l14; /* u */
    gm_ts6oqppjh0ba3 gm_l15; /* top */
    void * gm_l16; /* n */
    gm_ts6oqppjh0ba3 gm_l17; /* top */
    GM_STACK_CHECK(&F, 1348u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l18;
    gm_tkn42u7na3t81 gm_l19;
    gm_ts6oqppjh0ba3 t29 = gm_l1;
    gm_b16_8 t30 = gm_f_binop_text_0ljfc0r(t29);
    gm_tnpifv20irnph t31;
    GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t30);
    gm_b16_8 t32 = gm_f_format_ko5t8rr((void *)NULL, cx, NULL, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t32;
    {
        {
            gm_ts6oqppjh0ba3 t33 = gm_l1;
            gm_t9qkh0rsooc8d t34;
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)3ULL));
            gm_t9qkh0rsooc8d t35;
            GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)3ULL));
            gm_t9qkh0rsooc8d t36;
            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)3ULL));
            gm_ts6oqppjh0ba3 t37;
            GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t37 + 1), t34);
            gm_ts6oqppjh0ba3 t38;
            GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t38 + 1), t35);
            gm_ts6oqppjh0ba3 t39;
            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t39 + 1), t36);
            gm_tl2e7spmb4osd t40;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t40 + 0), t37);
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t40 + 2), t38);
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t40 + 4), t39);
            uint8_t t41 = 0;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t40) + 0, ((uint8_t *)&t33))) t41 = 1;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t40) + 2, ((uint8_t *)&t33))) t41 = 1;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t40) + 4, ((uint8_t *)&t33))) t41 = 1;
            uint8_t t42 = (uint8_t)(t41);
            if (!t42) {
                goto gm_lb2;
            }
            void * t43 = gm_l0;
            void * t44 = gm_l2;
            void * t45 = gm_l3;
            uint8_t t46 = gm_f_has_optional_operand_279ro7i((void *)NULL, cx, NULL, t43, t44, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t46) {
                goto gm_lb2;
            }
            void * t47 = gm_l0;
            gm_ts6oqppjh0ba3 t48 = gm_l1;
            void * t49 = gm_l2;
            void * t50 = gm_l3;
            gm_tl874t2atnlh3 t51 = gm_l4;
            void * t52 = gm_f_chained_opt_op_nnt3ijn((void *)NULL, cx, NULL, t47, t48, t49, t50, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t52;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            {
                {
                    uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t54 = (uint8_t)(t53 == ((uint8_t)0ULL));
                    if (!t54) {
                        goto gm_lb6;
                    }
                    gm_t9qkh0rsooc8d t55 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                    gm_l6 = t55;
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t57 = (uint8_t)(t56 == ((uint8_t)1ULL));
                    if (!t57) {
                        goto gm_lb7;
                    }
                    gm_t9qkh0rsooc8d t58 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                    gm_l6 = t58;
                    goto gm_lb5;
                }
gm_lb7:;
                {
                    uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t60 = (uint8_t)(t59 == ((uint8_t)2ULL));
                    if (!t60) {
                        goto gm_lb8;
                    }
                    gm_t9qkh0rsooc8d t61 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                    gm_l6 = t61;
                    goto gm_lb5;
                }
gm_lb8:;
                goto gm_lb4;
            }
gm_lb5:;
            void * t62 = gm_l0;
            void * t63 = gm_l2;
            gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t63));
            void * t65 = gm_l3;
            gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t65));
            gm_tl874t2atnlh3 t67 = gm_l4;
            gm_b16_8 t68 = gm_l5;
            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
            gm_t88rcucg1b7uk t70 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t62, t64, t66, t67, t69);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t70;
            {
                void * t71 = gm_l0;
                void * t72 = (void *)(((uint8_t *)t71) + 536);
                gm_t88rcucg1b7uk t73 = gm_l9;
                gm_tl874t2atnlh3 t74 = gm_l4;
                gm_ts6oqppjh0ba3 t75 = gm_l1;
                gm_b16_8 t76 = gm_f_binop_text_0ljfc0r(t75);
                gm_t9qkh0rsooc8d t77 = gm_l6;
                uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&t77) + 0));
                uint8_t t79 = (uint8_t)(!(t78 == ((uint8_t)0ULL)));
                gm_t91vm1g0k2rpm t80;
                GM_ST(uint16_t, (uint8_t *)&t80 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&t80 + 36, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t80 + 0), t73);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t80 + 4), t74);
                GM_ST(gm_b16_8, ((uint8_t *)&t80 + 16), t76);
                GM_ST(uint8_t, ((uint8_t *)&t80 + 32), t79);
                GM_ST(uint8_t, ((uint8_t *)&t80 + 33), ((uint8_t)0));
                gm_t9qkh0rsooc8d t81;
                GM_ST(uint8_t, ((uint8_t *)&t81 + 0), ((uint8_t)0ULL));
                gm_tpm220j5qhjke t82;
                GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t82 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)3ULL));
                GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t82 + 8), t80);
                gm_b0_1 t83 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t72, &t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t85 = (uint8_t)(t84 == ((uint8_t)0ULL));
                    if (!t85) {
                        goto gm_lb10;
                    }
                    gm_t9qkh0rsooc8d t86 = gm_l6;
                    gm_ts6oqppjh0ba3 t87;
                    GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t87 + 1), t86);
                    gm_l10 = t87;
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t89 = (uint8_t)(t88 == ((uint8_t)1ULL));
                    if (!t89) {
                        goto gm_lb11;
                    }
                    gm_t9qkh0rsooc8d t90 = gm_l6;
                    gm_ts6oqppjh0ba3 t91;
                    GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t91 + 1), t90);
                    gm_l10 = t91;
                    goto gm_lb9;
                }
gm_lb11:;
                {
                    gm_t9qkh0rsooc8d t92 = gm_l6;
                    gm_ts6oqppjh0ba3 t93;
                    GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t93 + 1), t92);
                    gm_l10 = t93;
                    goto gm_lb9;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 333, 30);
            }
gm_lb9:;
            gm_t9qkh0rsooc8d t94 = gm_l6;
            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&t94) + 0));
            uint8_t t96 = (uint8_t)((t95 == ((uint8_t)3ULL)));
            gm_t9qkh0rsooc8d t97;
            GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)3ULL));
            if (t96) {
                void * t98 = gm_l0;
                void * t99 = GM_LD(void *, (((uint8_t *)t98) + 384));
                void * t100 = (void *)(((uint8_t *)t99) + 8);
                gm_t88rcucg1b7uk t101 = gm_l9;
                gm_t88rcucg1b7uk t102 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t100, t101);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t102;
            } else {
                gm_t88rcucg1b7uk t103 = gm_l9;
                gm_l11 = t103;
            }
            {
                gm_t88rcucg1b7uk t104 = gm_l11;
                gm_ts6oqppjh0ba3 t105 = gm_l10;
                void * t106 = gm_l2;
                void * t107 = gm_l3;
                gm_trl9d7m1k5lbd t108;
                GM_ST(uint16_t, (uint8_t *)&t108 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t108 + 4, 0);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t108 + 0), t105);
                GM_ST(void *, ((uint8_t *)&t108 + 8), t106);
                GM_ST(void *, ((uint8_t *)&t108 + 16), t107);
                gm_tl874t2atnlh3 t109 = gm_l4;
                gm_t2utdmquh0c0o t110;
                memset(&t110, 0, sizeof t110);
                GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)31ULL));
                GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t110 + 8), t108);
                void * t111 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t104, &t110, t109);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l18 = t111;
            }
            goto gm_lb3;
        }
gm_lb4:;
        {
            void * t112 = gm_l0;
            void * t113 = gm_l2;
            gm_t88rcucg1b7uk t114 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t113));
            void * t115 = gm_l3;
            gm_t88rcucg1b7uk t116 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t115));
            gm_tl874t2atnlh3 t117 = gm_l4;
            gm_b16_8 t118 = gm_l5;
            gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&t118));
            gm_t88rcucg1b7uk t120 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t112, t114, t116, t117, t119);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l12 = t120;
            void * t121 = gm_l0;
            void * t122 = (void *)(((uint8_t *)t121) + 440);
            void * t123 = gm_l0;
            void * t124 = GM_LD(void *, (((uint8_t *)t123) + 384));
            gm_t88rcucg1b7uk t125 = gm_l12;
            gm_t88rcucg1b7uk t126 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t122, t124, t125);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t126;
            {
                {
                    gm_ts6oqppjh0ba3 t127 = gm_l1;
                    uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)&t127) + 0));
                    uint8_t t129 = (uint8_t)(!(t128 == ((uint8_t)4ULL)));
                    if (!t129) {
                        goto gm_lb15;
                    }
                    gm_ts6oqppjh0ba3 t130 = gm_l1;
                    uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)&t130) + 0));
                    uint8_t t132 = (uint8_t)(!(t131 == ((uint8_t)5ULL)));
                    if (!t132) {
                        goto gm_lb15;
                    }
                    gm_ts6oqppjh0ba3 t133;
                    GM_ST(uint8_t, (uint8_t *)&t133 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)4ULL));
                    gm_ts6oqppjh0ba3 t134;
                    GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)5ULL));
                    {
                        {
                            void * t135 = gm_l0;
                            gm_t88rcucg1b7uk t136 = gm_l13;
                            gm_ts6oqppjh0ba3 t137 = gm_l1;
                            gm_b16_8 t138 = gm_f_binop_text_0ljfc0r(t137);
                            gm_tl874t2atnlh3 t139 = gm_l4;
                            gm_tkn42u7na3t81 t140 = gm_f_bits_operand_d1ppvrt((void *)NULL, cx, NULL, t135, t136, t138, t139);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l19 = t140;
                            uint8_t t141 = (uint8_t)((((uint8_t *)&gm_l19))[4] != 0);
                            if (!t141) {
                                goto gm_lb17;
                            }
                            gm_t88rcucg1b7uk t142 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l19));
                            gm_l14 = t142;
                            {
                                {
                                    uint8_t t143 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t144 = (uint8_t)(t143 == ((uint8_t)7ULL));
                                    if (!t144) {
                                        goto gm_lb19;
                                    }
                                    gm_ts6oqppjh0ba3 t145;
                                    GM_ST(uint8_t, (uint8_t *)&t145 + 1, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)7ULL));
                                    gm_l15 = t145;
                                    goto gm_lb18;
                                }
gm_lb19:;
                                {
                                    uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t147 = (uint8_t)(t146 == ((uint8_t)8ULL));
                                    if (!t147) {
                                        goto gm_lb20;
                                    }
                                    gm_ts6oqppjh0ba3 t148;
                                    GM_ST(uint8_t, (uint8_t *)&t148 + 1, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)8ULL));
                                    gm_l15 = t148;
                                    goto gm_lb18;
                                }
gm_lb20:;
                                {
                                    gm_ts6oqppjh0ba3 t149;
                                    GM_ST(uint8_t, (uint8_t *)&t149 + 1, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)9ULL));
                                    gm_l15 = t149;
                                    goto gm_lb18;
                                }
gm_lb21:;
                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 346, 38);
                            }
gm_lb18:;
                            {
                                gm_t88rcucg1b7uk t150 = gm_l14;
                                gm_ts6oqppjh0ba3 t151 = gm_l15;
                                void * t152 = gm_l2;
                                gm_t88rcucg1b7uk t153 = gm_l14;
                                void * t154 = gm_f_bits_convert_8rcef5o((void *)NULL, cx, NULL, t152, t153);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t155 = gm_l3;
                                gm_t88rcucg1b7uk t156 = gm_l14;
                                void * t157 = gm_f_bits_convert_8rcef5o((void *)NULL, cx, NULL, t155, t156);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_trl9d7m1k5lbd t158;
                                GM_ST(uint16_t, (uint8_t *)&t158 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t158 + 4, 0);
                                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t158 + 0), t151);
                                GM_ST(void *, ((uint8_t *)&t158 + 8), t154);
                                GM_ST(void *, ((uint8_t *)&t158 + 16), t157);
                                gm_tl874t2atnlh3 t159 = gm_l4;
                                gm_t2utdmquh0c0o t160;
                                memset(&t160, 0, sizeof t160);
                                GM_ST(uint8_t, ((uint8_t *)&t160 + 0), ((uint8_t)31ULL));
                                GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t160 + 8), t158);
                                void * t161 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t150, &t160, t159);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l16 = t161;
                            }
                            void * t162 = gm_l16;
                            gm_t88rcucg1b7uk t163 = gm_l13;
                            void * t164 = gm_f_bits_convert_8rcef5o((void *)NULL, cx, NULL, t162, t163);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t164;
                            goto gm_fret;
                        }
gm_lb17:;
                    }
gm_lb16:;
                    goto gm_lb14;
                }
gm_lb15:;
            }
gm_lb14:;
            {
                void * t165 = gm_l0;
                void * t166 = (void *)(((uint8_t *)t165) + 536);
                gm_t88rcucg1b7uk t167 = gm_l12;
                gm_tl874t2atnlh3 t168 = gm_l4;
                gm_ts6oqppjh0ba3 t169 = gm_l1;
                gm_b16_8 t170 = gm_f_binop_text_0ljfc0r(t169);
                gm_ts6oqppjh0ba3 t171 = gm_l1;
                uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&t171) + 0));
                uint8_t t173 = (uint8_t)(!(t172 == ((uint8_t)4ULL)));
                gm_t91vm1g0k2rpm t174;
                GM_ST(uint16_t, (uint8_t *)&t174 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&t174 + 36, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t174 + 0), t167);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t174 + 4), t168);
                GM_ST(gm_b16_8, ((uint8_t *)&t174 + 16), t170);
                GM_ST(uint8_t, ((uint8_t *)&t174 + 32), t173);
                GM_ST(uint8_t, ((uint8_t *)&t174 + 33), ((uint8_t)0));
                gm_ts6oqppjh0ba3 t175;
                GM_ST(uint8_t, (uint8_t *)&t175 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)4ULL));
                gm_tpm220j5qhjke t176;
                GM_ST(uint8_t, (uint8_t *)&t176 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t176 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t176 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t176 + 0), ((uint8_t)3ULL));
                GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t176 + 8), t174);
                gm_b0_1 t177 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t166, &t176);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t179 = (uint8_t)(t178 == ((uint8_t)4ULL));
                    if (!t179) {
                        goto gm_lb23;
                    }
                    gm_ts6oqppjh0ba3 t180;
                    GM_ST(uint8_t, (uint8_t *)&t180 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t180 + 0), ((uint8_t)4ULL));
                    gm_l17 = t180;
                    goto gm_lb22;
                }
gm_lb23:;
                {
                    uint8_t t181 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t182 = (uint8_t)(t181 == ((uint8_t)5ULL));
                    if (!t182) {
                        goto gm_lb24;
                    }
                    gm_ts6oqppjh0ba3 t183;
                    GM_ST(uint8_t, (uint8_t *)&t183 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t183 + 0), ((uint8_t)5ULL));
                    gm_l17 = t183;
                    goto gm_lb22;
                }
gm_lb24:;
                {
                    uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t185 = (uint8_t)(t184 == ((uint8_t)7ULL));
                    if (!t185) {
                        goto gm_lb25;
                    }
                    gm_ts6oqppjh0ba3 t186;
                    GM_ST(uint8_t, (uint8_t *)&t186 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t186 + 0), ((uint8_t)7ULL));
                    gm_l17 = t186;
                    goto gm_lb22;
                }
gm_lb25:;
                {
                    uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t188 = (uint8_t)(t187 == ((uint8_t)8ULL));
                    if (!t188) {
                        goto gm_lb26;
                    }
                    gm_ts6oqppjh0ba3 t189;
                    GM_ST(uint8_t, (uint8_t *)&t189 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t189 + 0), ((uint8_t)8ULL));
                    gm_l17 = t189;
                    goto gm_lb22;
                }
gm_lb26:;
                {
                    gm_ts6oqppjh0ba3 t190;
                    GM_ST(uint8_t, (uint8_t *)&t190 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t190 + 0), ((uint8_t)9ULL));
                    gm_l17 = t190;
                    goto gm_lb22;
                }
gm_lb27:;
                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 356, 30);
            }
gm_lb22:;
            {
                gm_t88rcucg1b7uk t191 = gm_l12;
                gm_ts6oqppjh0ba3 t192 = gm_l17;
                void * t193 = gm_l2;
                void * t194 = gm_l3;
                gm_trl9d7m1k5lbd t195;
                GM_ST(uint16_t, (uint8_t *)&t195 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t195 + 4, 0);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t195 + 0), t192);
                GM_ST(void *, ((uint8_t *)&t195 + 8), t193);
                GM_ST(void *, ((uint8_t *)&t195 + 16), t194);
                gm_tl874t2atnlh3 t196 = gm_l4;
                gm_t2utdmquh0c0o t197;
                memset(&t197, 0, sizeof t197);
                GM_ST(uint8_t, ((uint8_t *)&t197 + 0), ((uint8_t)31ULL));
                GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t197 + 8), t195);
                void * t198 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t191, &t197, t196);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l18 = t198;
            }
            goto gm_lb3;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 329, 5);
    }
gm_lb3:;
    void * t199 = gm_l18;
    F.ret = t199;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_arith_op_hsstk43_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_arith_op_hsstk43 F;
    void * gm_l0; /* cx */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    void * gm_l2; /* lhs */
    void * gm_l3; /* r */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_b16_8 gm_l5; /* what */
    gm_t9qkh0rsooc8d gm_l6; /* f */
    gm_t9qkh0rsooc8d gm_l7; /* f */
    gm_t9qkh0rsooc8d gm_l8; /* f */
    gm_t88rcucg1b7uk gm_l9; /* ty */
    gm_ts6oqppjh0ba3 gm_l10; /* top */
    gm_t88rcucg1b7uk gm_l11; /* rty */
    gm_t88rcucg1b7uk gm_l12; /* ty */
    gm_t88rcucg1b7uk gm_l13; /* st */
    gm_t88rcucg1b7uk gm_l14; /* u */
    gm_ts6oqppjh0ba3 gm_l15; /* top */
    void * gm_l16; /* n */
    gm_ts6oqppjh0ba3 gm_l17; /* top */
    GM_STACK_CHECK(&F, 1348u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l18;
    gm_tkn42u7na3t81 gm_l19;
    gm_ts6oqppjh0ba3 t29 = gm_l1;
    gm_b16_8 t30 = gm_f_binop_text_0ljfc0r(t29);
    gm_tnpifv20irnph t31;
    GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t30);
    gm_b16_8 t32 = gm_f_format_ko5t8rr_sso7d0d((void *)NULL, cx, NULL, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t32;
    {
        {
            gm_ts6oqppjh0ba3 t33 = gm_l1;
            gm_t9qkh0rsooc8d t34;
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)3ULL));
            gm_t9qkh0rsooc8d t35;
            GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)3ULL));
            gm_t9qkh0rsooc8d t36;
            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)3ULL));
            gm_ts6oqppjh0ba3 t37;
            GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t37 + 1), t34);
            gm_ts6oqppjh0ba3 t38;
            GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t38 + 1), t35);
            gm_ts6oqppjh0ba3 t39;
            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t39 + 1), t36);
            gm_tl2e7spmb4osd t40;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t40 + 0), t37);
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t40 + 2), t38);
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t40 + 4), t39);
            uint8_t t41 = 0;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t40) + 0, ((uint8_t *)&t33))) t41 = 1;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t40) + 2, ((uint8_t *)&t33))) t41 = 1;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t40) + 4, ((uint8_t *)&t33))) t41 = 1;
            uint8_t t42 = (uint8_t)(t41);
            if (!t42) {
                goto gm_lb2;
            }
            void * t43 = gm_l0;
            void * t44 = gm_l2;
            void * t45 = gm_l3;
            uint8_t t46 = gm_f_has_optional_operand_279ro7i_sso7d0d((void *)NULL, cx, NULL, t43, t44, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t46) {
                goto gm_lb2;
            }
            void * t47 = gm_l0;
            gm_ts6oqppjh0ba3 t48 = gm_l1;
            void * t49 = gm_l2;
            void * t50 = gm_l3;
            gm_tl874t2atnlh3 t51 = gm_l4;
            void * t52 = gm_f_chained_opt_op_nnt3ijn_sso7d0d((void *)NULL, cx, NULL, t47, t48, t49, t50, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t52;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            {
                {
                    uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t54 = (uint8_t)(t53 == ((uint8_t)0ULL));
                    if (!t54) {
                        goto gm_lb6;
                    }
                    gm_t9qkh0rsooc8d t55 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                    gm_l6 = t55;
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t57 = (uint8_t)(t56 == ((uint8_t)1ULL));
                    if (!t57) {
                        goto gm_lb7;
                    }
                    gm_t9qkh0rsooc8d t58 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                    gm_l6 = t58;
                    goto gm_lb5;
                }
gm_lb7:;
                {
                    uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t60 = (uint8_t)(t59 == ((uint8_t)2ULL));
                    if (!t60) {
                        goto gm_lb8;
                    }
                    gm_t9qkh0rsooc8d t61 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                    gm_l6 = t61;
                    goto gm_lb5;
                }
gm_lb8:;
                goto gm_lb4;
            }
gm_lb5:;
            void * t62 = gm_l0;
            void * t63 = gm_l2;
            gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t63));
            void * t65 = gm_l3;
            gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t65));
            gm_tl874t2atnlh3 t67 = gm_l4;
            gm_b16_8 t68 = gm_l5;
            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
            gm_t88rcucg1b7uk t70 = gm_f_unify_operands_5sp7j1j_sso7d0d((void *)NULL, cx, NULL, t62, t64, t66, t67, t69);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t70;
            {
                void * t71 = gm_l0;
                void * t72 = (void *)(((uint8_t *)t71) + 536);
                gm_t88rcucg1b7uk t73 = gm_l9;
                gm_tl874t2atnlh3 t74 = gm_l4;
                gm_ts6oqppjh0ba3 t75 = gm_l1;
                gm_b16_8 t76 = gm_f_binop_text_0ljfc0r(t75);
                gm_t9qkh0rsooc8d t77 = gm_l6;
                uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&t77) + 0));
                uint8_t t79 = (uint8_t)(!(t78 == ((uint8_t)0ULL)));
                gm_t91vm1g0k2rpm t80;
                GM_ST(uint16_t, (uint8_t *)&t80 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&t80 + 36, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t80 + 0), t73);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t80 + 4), t74);
                GM_ST(gm_b16_8, ((uint8_t *)&t80 + 16), t76);
                GM_ST(uint8_t, ((uint8_t *)&t80 + 32), t79);
                GM_ST(uint8_t, ((uint8_t *)&t80 + 33), ((uint8_t)0));
                gm_t9qkh0rsooc8d t81;
                GM_ST(uint8_t, ((uint8_t *)&t81 + 0), ((uint8_t)0ULL));
                gm_tpm220j5qhjke t82;
                GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t82 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)3ULL));
                GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t82 + 8), t80);
                gm_b0_1 t83 = gm_f_push_7koe9lk_sso7d0d((void *)NULL, cx, NULL, t72, &t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t85 = (uint8_t)(t84 == ((uint8_t)0ULL));
                    if (!t85) {
                        goto gm_lb10;
                    }
                    gm_t9qkh0rsooc8d t86 = gm_l6;
                    gm_ts6oqppjh0ba3 t87;
                    GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t87 + 1), t86);
                    gm_l10 = t87;
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t89 = (uint8_t)(t88 == ((uint8_t)1ULL));
                    if (!t89) {
                        goto gm_lb11;
                    }
                    gm_t9qkh0rsooc8d t90 = gm_l6;
                    gm_ts6oqppjh0ba3 t91;
                    GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t91 + 1), t90);
                    gm_l10 = t91;
                    goto gm_lb9;
                }
gm_lb11:;
                {
                    gm_t9qkh0rsooc8d t92 = gm_l6;
                    gm_ts6oqppjh0ba3 t93;
                    GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t93 + 1), t92);
                    gm_l10 = t93;
                    goto gm_lb9;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 333, 30);
            }
gm_lb9:;
            gm_t9qkh0rsooc8d t94 = gm_l6;
            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&t94) + 0));
            uint8_t t96 = (uint8_t)((t95 == ((uint8_t)3ULL)));
            gm_t9qkh0rsooc8d t97;
            GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)3ULL));
            if (t96) {
                void * t98 = gm_l0;
                void * t99 = GM_LD(void *, (((uint8_t *)t98) + 384));
                void * t100 = (void *)(((uint8_t *)t99) + 8);
                gm_t88rcucg1b7uk t101 = gm_l9;
                gm_t88rcucg1b7uk t102 = gm_f_optional_rh6okj3_sso7d0d((void *)NULL, cx, NULL, t100, t101);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t102;
            } else {
                gm_t88rcucg1b7uk t103 = gm_l9;
                gm_l11 = t103;
            }
            {
                gm_t88rcucg1b7uk t104 = gm_l11;
                gm_ts6oqppjh0ba3 t105 = gm_l10;
                void * t106 = gm_l2;
                void * t107 = gm_l3;
                gm_trl9d7m1k5lbd t108;
                GM_ST(uint16_t, (uint8_t *)&t108 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t108 + 4, 0);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t108 + 0), t105);
                GM_ST(void *, ((uint8_t *)&t108 + 8), t106);
                GM_ST(void *, ((uint8_t *)&t108 + 16), t107);
                gm_tl874t2atnlh3 t109 = gm_l4;
                gm_t2utdmquh0c0o t110;
                memset(&t110, 0, sizeof t110);
                GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)31ULL));
                GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t110 + 8), t108);
                void * t111 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t104, &t110, t109);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l18 = t111;
            }
            goto gm_lb3;
        }
gm_lb4:;
        {
            void * t112 = gm_l0;
            void * t113 = gm_l2;
            gm_t88rcucg1b7uk t114 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t113));
            void * t115 = gm_l3;
            gm_t88rcucg1b7uk t116 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t115));
            gm_tl874t2atnlh3 t117 = gm_l4;
            gm_b16_8 t118 = gm_l5;
            gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&t118));
            gm_t88rcucg1b7uk t120 = gm_f_unify_operands_5sp7j1j_sso7d0d((void *)NULL, cx, NULL, t112, t114, t116, t117, t119);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l12 = t120;
            void * t121 = gm_l0;
            void * t122 = (void *)(((uint8_t *)t121) + 440);
            void * t123 = gm_l0;
            void * t124 = GM_LD(void *, (((uint8_t *)t123) + 384));
            gm_t88rcucg1b7uk t125 = gm_l12;
            gm_t88rcucg1b7uk t126 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t122, t124, t125);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t126;
            {
                {
                    gm_ts6oqppjh0ba3 t127 = gm_l1;
                    uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)&t127) + 0));
                    uint8_t t129 = (uint8_t)(!(t128 == ((uint8_t)4ULL)));
                    if (!t129) {
                        goto gm_lb15;
                    }
                    gm_ts6oqppjh0ba3 t130 = gm_l1;
                    uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)&t130) + 0));
                    uint8_t t132 = (uint8_t)(!(t131 == ((uint8_t)5ULL)));
                    if (!t132) {
                        goto gm_lb15;
                    }
                    gm_ts6oqppjh0ba3 t133;
                    GM_ST(uint8_t, (uint8_t *)&t133 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)4ULL));
                    gm_ts6oqppjh0ba3 t134;
                    GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)5ULL));
                    {
                        {
                            void * t135 = gm_l0;
                            gm_t88rcucg1b7uk t136 = gm_l13;
                            gm_ts6oqppjh0ba3 t137 = gm_l1;
                            gm_b16_8 t138 = gm_f_binop_text_0ljfc0r(t137);
                            gm_tl874t2atnlh3 t139 = gm_l4;
                            gm_tkn42u7na3t81 t140 = gm_f_bits_operand_d1ppvrt_sso7d0d((void *)NULL, cx, NULL, t135, t136, t138, t139);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l19 = t140;
                            uint8_t t141 = (uint8_t)((((uint8_t *)&gm_l19))[4] != 0);
                            if (!t141) {
                                goto gm_lb17;
                            }
                            gm_t88rcucg1b7uk t142 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l19));
                            gm_l14 = t142;
                            {
                                {
                                    uint8_t t143 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t144 = (uint8_t)(t143 == ((uint8_t)7ULL));
                                    if (!t144) {
                                        goto gm_lb19;
                                    }
                                    gm_ts6oqppjh0ba3 t145;
                                    GM_ST(uint8_t, (uint8_t *)&t145 + 1, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)7ULL));
                                    gm_l15 = t145;
                                    goto gm_lb18;
                                }
gm_lb19:;
                                {
                                    uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t147 = (uint8_t)(t146 == ((uint8_t)8ULL));
                                    if (!t147) {
                                        goto gm_lb20;
                                    }
                                    gm_ts6oqppjh0ba3 t148;
                                    GM_ST(uint8_t, (uint8_t *)&t148 + 1, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)8ULL));
                                    gm_l15 = t148;
                                    goto gm_lb18;
                                }
gm_lb20:;
                                {
                                    gm_ts6oqppjh0ba3 t149;
                                    GM_ST(uint8_t, (uint8_t *)&t149 + 1, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)9ULL));
                                    gm_l15 = t149;
                                    goto gm_lb18;
                                }
gm_lb21:;
                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 346, 38);
                            }
gm_lb18:;
                            {
                                gm_t88rcucg1b7uk t150 = gm_l14;
                                gm_ts6oqppjh0ba3 t151 = gm_l15;
                                void * t152 = gm_l2;
                                gm_t88rcucg1b7uk t153 = gm_l14;
                                void * t154 = gm_f_bits_convert_8rcef5o_sso7d0d((void *)NULL, cx, NULL, t152, t153);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t155 = gm_l3;
                                gm_t88rcucg1b7uk t156 = gm_l14;
                                void * t157 = gm_f_bits_convert_8rcef5o_sso7d0d((void *)NULL, cx, NULL, t155, t156);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_trl9d7m1k5lbd t158;
                                GM_ST(uint16_t, (uint8_t *)&t158 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t158 + 4, 0);
                                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t158 + 0), t151);
                                GM_ST(void *, ((uint8_t *)&t158 + 8), t154);
                                GM_ST(void *, ((uint8_t *)&t158 + 16), t157);
                                gm_tl874t2atnlh3 t159 = gm_l4;
                                gm_t2utdmquh0c0o t160;
                                memset(&t160, 0, sizeof t160);
                                GM_ST(uint8_t, ((uint8_t *)&t160 + 0), ((uint8_t)31ULL));
                                GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t160 + 8), t158);
                                void * t161 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t150, &t160, t159);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l16 = t161;
                            }
                            void * t162 = gm_l16;
                            gm_t88rcucg1b7uk t163 = gm_l13;
                            void * t164 = gm_f_bits_convert_8rcef5o_sso7d0d((void *)NULL, cx, NULL, t162, t163);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t164;
                            goto gm_fret;
                        }
gm_lb17:;
                    }
gm_lb16:;
                    goto gm_lb14;
                }
gm_lb15:;
            }
gm_lb14:;
            {
                void * t165 = gm_l0;
                void * t166 = (void *)(((uint8_t *)t165) + 536);
                gm_t88rcucg1b7uk t167 = gm_l12;
                gm_tl874t2atnlh3 t168 = gm_l4;
                gm_ts6oqppjh0ba3 t169 = gm_l1;
                gm_b16_8 t170 = gm_f_binop_text_0ljfc0r(t169);
                gm_ts6oqppjh0ba3 t171 = gm_l1;
                uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&t171) + 0));
                uint8_t t173 = (uint8_t)(!(t172 == ((uint8_t)4ULL)));
                gm_t91vm1g0k2rpm t174;
                GM_ST(uint16_t, (uint8_t *)&t174 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&t174 + 36, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t174 + 0), t167);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t174 + 4), t168);
                GM_ST(gm_b16_8, ((uint8_t *)&t174 + 16), t170);
                GM_ST(uint8_t, ((uint8_t *)&t174 + 32), t173);
                GM_ST(uint8_t, ((uint8_t *)&t174 + 33), ((uint8_t)0));
                gm_ts6oqppjh0ba3 t175;
                GM_ST(uint8_t, (uint8_t *)&t175 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)4ULL));
                gm_tpm220j5qhjke t176;
                GM_ST(uint8_t, (uint8_t *)&t176 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t176 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t176 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t176 + 0), ((uint8_t)3ULL));
                GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t176 + 8), t174);
                gm_b0_1 t177 = gm_f_push_7koe9lk_sso7d0d((void *)NULL, cx, NULL, t166, &t176);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t179 = (uint8_t)(t178 == ((uint8_t)4ULL));
                    if (!t179) {
                        goto gm_lb23;
                    }
                    gm_ts6oqppjh0ba3 t180;
                    GM_ST(uint8_t, (uint8_t *)&t180 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t180 + 0), ((uint8_t)4ULL));
                    gm_l17 = t180;
                    goto gm_lb22;
                }
gm_lb23:;
                {
                    uint8_t t181 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t182 = (uint8_t)(t181 == ((uint8_t)5ULL));
                    if (!t182) {
                        goto gm_lb24;
                    }
                    gm_ts6oqppjh0ba3 t183;
                    GM_ST(uint8_t, (uint8_t *)&t183 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t183 + 0), ((uint8_t)5ULL));
                    gm_l17 = t183;
                    goto gm_lb22;
                }
gm_lb24:;
                {
                    uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t185 = (uint8_t)(t184 == ((uint8_t)7ULL));
                    if (!t185) {
                        goto gm_lb25;
                    }
                    gm_ts6oqppjh0ba3 t186;
                    GM_ST(uint8_t, (uint8_t *)&t186 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t186 + 0), ((uint8_t)7ULL));
                    gm_l17 = t186;
                    goto gm_lb22;
                }
gm_lb25:;
                {
                    uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t188 = (uint8_t)(t187 == ((uint8_t)8ULL));
                    if (!t188) {
                        goto gm_lb26;
                    }
                    gm_ts6oqppjh0ba3 t189;
                    GM_ST(uint8_t, (uint8_t *)&t189 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t189 + 0), ((uint8_t)8ULL));
                    gm_l17 = t189;
                    goto gm_lb22;
                }
gm_lb26:;
                {
                    gm_ts6oqppjh0ba3 t190;
                    GM_ST(uint8_t, (uint8_t *)&t190 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t190 + 0), ((uint8_t)9ULL));
                    gm_l17 = t190;
                    goto gm_lb22;
                }
gm_lb27:;
                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 356, 30);
            }
gm_lb22:;
            {
                gm_t88rcucg1b7uk t191 = gm_l12;
                gm_ts6oqppjh0ba3 t192 = gm_l17;
                void * t193 = gm_l2;
                void * t194 = gm_l3;
                gm_trl9d7m1k5lbd t195;
                GM_ST(uint16_t, (uint8_t *)&t195 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t195 + 4, 0);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t195 + 0), t192);
                GM_ST(void *, ((uint8_t *)&t195 + 8), t193);
                GM_ST(void *, ((uint8_t *)&t195 + 16), t194);
                gm_tl874t2atnlh3 t196 = gm_l4;
                gm_t2utdmquh0c0o t197;
                memset(&t197, 0, sizeof t197);
                GM_ST(uint8_t, ((uint8_t *)&t197 + 0), ((uint8_t)31ULL));
                GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t197 + 8), t195);
                void * t198 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t191, &t197, t196);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l18 = t198;
            }
            goto gm_lb3;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 329, 5);
    }
gm_lb3:;
    void * t199 = gm_l18;
    F.ret = t199;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_binary_op_7ocdl4v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_binary_op_7ocdl4v F;
    void * gm_l0; /* cx */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    void * gm_l2; /* lhs */
    void * gm_l3; /* rhs */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* lt */
    void * gm_l7; /* r */
    gm_b16_8 gm_l9; /* word */
    void * gm_l10; /* l */
    void * gm_l11; /* r */
    gm_b16_8 gm_l12; /* word */
    void * gm_l15; /* r */
    gm_tjpqvfd72o62u gm_l16; /* li */
    gm_tjpqvfd72o62u gm_l17; /* ri */
    gm_t3mf58gv9kf3n gm_l18; /* eq */
    void * gm_l19; /* r */
    gm_t88rcucg1b7uk gm_l20; /* ty */
    gm_ts6oqppjh0ba3 gm_l21; /* top */
    void * gm_l22; /* r */
    gm_t88rcucg1b7uk gm_l23; /* t */
    gm_t9qkh0rsooc8d gm_l24; /* f */
    gm_ts6oqppjh0ba3 gm_l25; /* top */
    gm_t88rcucg1b7uk gm_l26; /* ty */
    gm_t88rcucg1b7uk gm_l27; /* expect */
    gm_t88rcucg1b7uk gm_l28; /* inner */
    void * gm_l29; /* r */
    GM_STACK_CHECK(&F, 4328u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    gm_tlehlk3mrhb8h gm_l33;
    gm_tvsta7bc9agmp gm_l34;
    gm_t8cc1mtbrhlpt gm_l35;
    gm_t8cc1mtbrhlpt gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    gm_tjpqvfd72o62u gm_l39;
    uint8_t gm_l40;
    gm_tlehlk3mrhb8h gm_l41;
    uint8_t gm_l42;
    gm_tlehlk3mrhb8h gm_l43;
    uint8_t gm_l44;
    uint8_t gm_l45;
    uint8_t gm_l46;
    gm_tlehlk3mrhb8h gm_l47;
    {
        void * t98 = gm_l0;
        void * t99 = GM_LD(void *, (((uint8_t *)t98) + 384));
        void * t100 = (void *)(((uint8_t *)t99) + 8);
        gm_l5 = t100;
        void * t101 = gm_l0;
        void * t102 = (void *)(((uint8_t *)t101) + 440);
        void * t103 = gm_l0;
        void * t104 = GM_LD(void *, (((uint8_t *)t103) + 384));
        void * t105 = gm_l2;
        gm_t88rcucg1b7uk t106 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t105));
        gm_t88rcucg1b7uk t107 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t102, t104, t106);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t107;
        {
            {
                void * t108 = gm_l0;
                void * t109 = GM_LD(void *, (((uint8_t *)t108) + 384));
                void * t110 = (void *)(((uint8_t *)t109) + 8);
                gm_t88rcucg1b7uk t111 = gm_l6;
                uint8_t t112 = gm_f_is_vector_gkq6b88(t110, GM_CONV(gm_csguankko4lmhd, t111));
                if (!t112) {
                    goto gm_lb2;
                }
                gm_ts6oqppjh0ba3 t113 = gm_l1;
                gm_ts6oqppjh0ba3 t114;
                GM_ST(uint8_t, (uint8_t *)&t114 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)12ULL));
                gm_ts6oqppjh0ba3 t115;
                GM_ST(uint8_t, (uint8_t *)&t115 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)13ULL));
                gm_t9ldr1q5hn9fq t116;
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t116 + 0), t114);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t116 + 2), t115);
                uint8_t t117 = 0;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t116) + 0, ((uint8_t *)&t113))) t117 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t116) + 2, ((uint8_t *)&t113))) t117 = 1;
                uint8_t t118 = (uint8_t)(!t117);
                if (!t118) {
                    goto gm_lb2;
                }
                void * t119 = gm_l0;
                gm_ts6oqppjh0ba3 t120 = gm_l1;
                void * t121 = gm_l2;
                void * t122 = gm_l3;
                gm_tl874t2atnlh3 t123 = gm_l4;
                void * t124 = gm_f_vector_binary_bicu7u0((void *)NULL, cx, NULL, t119, t120, t121, t122, t123);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t124;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                gm_ts6oqppjh0ba3 t125 = gm_l1;
                gm_ts6oqppjh0ba3 t126;
                GM_ST(uint8_t, (uint8_t *)&t126 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)12ULL));
                gm_ts6oqppjh0ba3 t127;
                GM_ST(uint8_t, (uint8_t *)&t127 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)13ULL));
                gm_ts6oqppjh0ba3 t128;
                GM_ST(uint8_t, (uint8_t *)&t128 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)20ULL));
                gm_ts6oqppjh0ba3 t129;
                GM_ST(uint8_t, (uint8_t *)&t129 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)21ULL));
                gm_ts6oqppjh0ba3 t130;
                GM_ST(uint8_t, (uint8_t *)&t130 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)14ULL));
                gm_ts6oqppjh0ba3 t131;
                GM_ST(uint8_t, (uint8_t *)&t131 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)15ULL));
                gm_ts6oqppjh0ba3 t132;
                GM_ST(uint8_t, (uint8_t *)&t132 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)10ULL));
                gm_ts6oqppjh0ba3 t133;
                GM_ST(uint8_t, (uint8_t *)&t133 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)11ULL));
                gm_tv78bma7gi894 t134;
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 0), t126);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 2), t127);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 4), t128);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 6), t129);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 8), t130);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 10), t131);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 12), t132);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 14), t133);
                uint8_t t135 = 0;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 0, ((uint8_t *)&t125))) t135 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 2, ((uint8_t *)&t125))) t135 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 4, ((uint8_t *)&t125))) t135 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 6, ((uint8_t *)&t125))) t135 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 8, ((uint8_t *)&t125))) t135 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 10, ((uint8_t *)&t125))) t135 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 12, ((uint8_t *)&t125))) t135 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 14, ((uint8_t *)&t125))) t135 = 1;
                uint8_t t136 = (uint8_t)(!t135);
                if (!t136) {
                    goto gm_lb4;
                }
                void * t137 = gm_l0;
                void * t138 = gm_l2;
                gm_t88rcucg1b7uk t139 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t138));
                uint8_t t140 = gm_f_is_compound_number_kbipjl5((void *)NULL, cx, NULL, t137, t139);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                if (!t140) {
                    goto gm_lb4;
                }
                void * t141 = gm_l0;
                void * t142 = gm_l3;
                gm_tkn42u7na3t81 t143;
                memset(&t143, 0, sizeof t143);
                void * t144 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t141, t142, t143);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t144;
                void * t145 = gm_l0;
                gm_ts6oqppjh0ba3 t146 = gm_l1;
                void * t147 = gm_l2;
                void * t148 = gm_l7;
                gm_tl874t2atnlh3 t149 = gm_l4;
                void * t150 = gm_f_compound_number_binary_p7eerjs((void *)NULL, cx, NULL, t145, t146, t147, t148, t149);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t150;
                goto gm_fret;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        {
            {
                {
                    {
                        {
                            uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t152 = (uint8_t)(t151 == ((uint8_t)20ULL));
                            if (!t152) {
                                goto gm_lb8;
                            }
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t154 = (uint8_t)(t153 == ((uint8_t)21ULL));
                            if (!t154) {
                                goto gm_lb9;
                            }
                            goto gm_lb7;
                        }
gm_lb9:;
                        goto gm_lb6;
                    }
gm_lb7:;
                    {
                        void * t155 = gm_l0;
                        void * t156 = GM_LD(void *, (((uint8_t *)t155) + 384));
                        void * t157 = (void *)(((uint8_t *)t156) + 8);
                        gm_t88rcucg1b7uk t158 = gm_l6;
                        gm_f_kind_jcnt4hm((void *)&F.l8, t157, GM_CONV(gm_csguankko4lmhd, t158));
                    }
                    {
                        {
                            {
                                gm_tlehlk3mrhb8h t159 = GM_LD(gm_tlehlk3mrhb8h, ((uint8_t *)&F.l8));
                                uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&t159) + 0));
                                uint8_t t161 = (uint8_t)(!(t160 == ((uint8_t)4ULL)));
                                if (!t161) {
                                    goto gm_lb11;
                                }
                            }
                            {
                                gm_tlehlk3mrhb8h t162 = GM_LD(gm_tlehlk3mrhb8h, ((uint8_t *)&F.l8));
                                uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&t162) + 0));
                                uint8_t t164 = (uint8_t)(!(t163 == ((uint8_t)5ULL)));
                                if (!t164) {
                                    goto gm_lb11;
                                }
                            }
                            {
                                gm_tlehlk3mrhb8h t165 = GM_LD(gm_tlehlk3mrhb8h, ((uint8_t *)&F.l8));
                                uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&t165) + 0));
                                uint8_t t167 = (uint8_t)(!(t166 == ((uint8_t)27ULL)));
                                if (!t167) {
                                    goto gm_lb11;
                                }
                            }
                            void * t168 = gm_l0;
                            void * t169 = GM_LD(void *, (((uint8_t *)t168) + 384));
                            void * t170 = (void *)(((uint8_t *)t169) + 8);
                            gm_t88rcucg1b7uk t171 = gm_l6;
                            uint8_t t172 = gm_f_is_vector_gkq6b88(t170, GM_CONV(gm_csguankko4lmhd, t171));
                            uint8_t t173 = (uint8_t)!t172;
                            if (!t173) {
                                goto gm_lb11;
                            }
                            {
                                {
                                    uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                    uint8_t t175 = (uint8_t)(t174 == ((uint8_t)24ULL));
                                    if (!t175) {
                                        goto gm_lb13;
                                    }
                                    gm_l31 = ((uint8_t)0);
                                    goto gm_lb12;
                                }
gm_lb13:;
                                {
                                    gm_l31 = ((uint8_t)1);
                                    goto gm_lb12;
                                }
gm_lb14:;
                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 136, 109);
                            }
gm_lb12:;
                            uint8_t t176 = gm_l31;
                            if (!t176) {
                                goto gm_lb11;
                            }
                            gm_ts6oqppjh0ba3 t177 = gm_l1;
                            uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&t177) + 0));
                            uint8_t t179 = (uint8_t)((t178 == ((uint8_t)20ULL)));
                            gm_ts6oqppjh0ba3 t180;
                            GM_ST(uint8_t, (uint8_t *)&t180 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t180 + 0), ((uint8_t)20ULL));
                            if (t179) {
                                gm_b16_8 t181;
                                GM_ST(void *, (uint8_t *)&t181, (void *)(gm_s920dpvvv6cej));
                                GM_ST(uintptr_t, (uint8_t *)&t181 + 8, (uintptr_t)(3));
                                gm_l9 = t181;
                            } else {
                                gm_b16_8 t182;
                                GM_ST(void *, (uint8_t *)&t182, (void *)(gm_spi47lg4tr80j));
                                GM_ST(uintptr_t, (uint8_t *)&t182 + 8, (uintptr_t)(2));
                                gm_l9 = t182;
                            }
                            {
                                void * t183 = gm_l0;
                                void * t184 = gm_l2;
                                gm_tl874t2atnlh3 t185 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t184) + 72));
                                gm_b16_8 t186 = gm_l9;
                                void * t187 = gm_l0;
                                gm_t88rcucg1b7uk t188 = gm_l6;
                                gm_b16_8 t189 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t187, t188);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t190;
                                GM_ST(gm_b16_8, ((uint8_t *)&t190 + 0), t186);
                                GM_ST(gm_b16_8, ((uint8_t *)&t190 + 16), t189);
                                gm_b16_8 t191 = gm_f_format_aku4vu2((void *)NULL, cx, NULL, &t190);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&t191));
                                gm_b0_1 t193 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t183, t185, t192);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t194 = gm_l0;
                            void * t195 = gm_l3;
                            gm_tkn42u7na3t81 t196;
                            memset(&t196, 0, sizeof t196);
                            void * t197 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t194, t195, t196);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t198 = gm_l0;
                            void * t199 = GM_LD(void *, (((uint8_t *)t198) + 384));
                            gm_tl874t2atnlh3 t200 = gm_l4;
                            void * t201 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t199, t200);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t201;
                            goto gm_fret;
                        }
gm_lb11:;
                    }
gm_lb10:;
                    void * t202 = gm_l0;
                    void * t203 = gm_l2;
                    void * t204 = gm_f_expect_bool_cdo5g1q((void *)NULL, cx, NULL, t202, t203);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t204;
                    void * t205 = gm_l0;
                    void * t206 = gm_l3;
                    void * t207 = gm_l5;
                    gm_t88rcucg1b7uk t208 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t207);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tkn42u7na3t81 t209;
                    GM_ST(uint8_t, (uint8_t *)&t209 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t209 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t209), t208);
                    ((uint8_t *)&t209)[4] = 1;
                    void * t210 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t205, t206, t209);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t210;
                    {
                        {
                            {
                                gm_tlehlk3mrhb8h t211 = GM_LD(gm_tlehlk3mrhb8h, ((uint8_t *)&F.l8));
                                uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&t211) + 0));
                                uint8_t t213 = (uint8_t)((t212 == ((uint8_t)4ULL)));
                                if (!t213) {
                                    goto gm_lb16;
                                }
                            }
                            {
                                void * t214 = gm_l0;
                                void * t215 = GM_LD(void *, (((uint8_t *)t214) + 384));
                                void * t216 = (void *)(((uint8_t *)t215) + 8);
                                void * t217 = gm_l0;
                                void * t218 = (void *)(((uint8_t *)t217) + 440);
                                void * t219 = gm_l0;
                                void * t220 = GM_LD(void *, (((uint8_t *)t219) + 384));
                                void * t221 = gm_l11;
                                gm_t88rcucg1b7uk t222 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t221));
                                gm_t88rcucg1b7uk t223 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t218, t220, t222);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_kind_jcnt4hm((void *)&gm_l33, t216, GM_CONV(gm_csguankko4lmhd, t223));
                            }
                            {
                                {
                                    uint8_t t224 = GM_LD(uint8_t, (((uint8_t *)&gm_l33) + 0));
                                    uint8_t t225 = (uint8_t)(t224 == ((uint8_t)13ULL));
                                    if (!t225) {
                                        goto gm_lb18;
                                    }
                                    gm_l32 = ((uint8_t)1);
                                    goto gm_lb17;
                                }
gm_lb18:;
                                {
                                    uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)&gm_l33) + 0));
                                    uint8_t t227 = (uint8_t)(t226 == ((uint8_t)14ULL));
                                    if (!t227) {
                                        goto gm_lb19;
                                    }
                                    gm_l32 = ((uint8_t)1);
                                    goto gm_lb17;
                                }
gm_lb19:;
                                {
                                    gm_l32 = ((uint8_t)0);
                                    goto gm_lb17;
                                }
gm_lb20:;
                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 145, 32);
                            }
gm_lb17:;
                            uint8_t t228 = gm_l32;
                            if (!t228) {
                                goto gm_lb16;
                            }
                            gm_ts6oqppjh0ba3 t229 = gm_l1;
                            uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)&t229) + 0));
                            uint8_t t231 = (uint8_t)((t230 == ((uint8_t)20ULL)));
                            gm_ts6oqppjh0ba3 t232;
                            GM_ST(uint8_t, (uint8_t *)&t232 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t232 + 0), ((uint8_t)20ULL));
                            if (t231) {
                                gm_b16_8 t233;
                                GM_ST(void *, (uint8_t *)&t233, (void *)(gm_s920dpvvv6cej));
                                GM_ST(uintptr_t, (uint8_t *)&t233 + 8, (uintptr_t)(3));
                                gm_l12 = t233;
                            } else {
                                gm_b16_8 t234;
                                GM_ST(void *, (uint8_t *)&t234, (void *)(gm_spi47lg4tr80j));
                                GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(2));
                                gm_l12 = t234;
                            }
                            {
                                void * t235 = gm_l3;
                                gm_tl874t2atnlh3 t236 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t235) + 80));
                                gm_b16_8 t237 = gm_l12;
                                void * t238 = gm_l0;
                                void * t239 = gm_l11;
                                gm_t88rcucg1b7uk t240 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t239));
                                gm_b16_8 t241 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t238, t240);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t242;
                                GM_ST(gm_b16_8, ((uint8_t *)&t242 + 0), t237);
                                GM_ST(gm_b16_8, ((uint8_t *)&t242 + 16), t241);
                                gm_b16_8 t243 = gm_f_format_v8tq09p((void *)NULL, cx, NULL, &t242);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t244 = GM_LD(gm_b16_8, ((uint8_t *)&t243));
                                gm_t4gut2c9fj1kt t245;
                                gm_f_error_s6hn871((void *)&t245, (void *)NULL, cx, NULL, t236, t244);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l13 = t245;
                            }
                            gm_ts6oqppjh0ba3 t246 = gm_l1;
                            uint8_t t247 = GM_LD(uint8_t, (((uint8_t *)&t246) + 0));
                            uint8_t t248 = (uint8_t)((t247 == ((uint8_t)20ULL)));
                            gm_ts6oqppjh0ba3 t249;
                            GM_ST(uint8_t, (uint8_t *)&t249 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t249 + 0), ((uint8_t)20ULL));
                            if (t248) {
                                void * t250 = (void *)((uint8_t *)&F.l13);
                                gm_b16_8 t251;
                                GM_ST(void *, (uint8_t *)&t251, (void *)(gm_s1k6hjlk39gcr));
                                GM_ST(uintptr_t, (uint8_t *)&t251 + 8, (uintptr_t)(76));
                                gm_b0_1 t252 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t250, t251);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t253 = gm_l0;
                                void * t254 = GM_LD(void *, (((uint8_t *)t253) + 384));
                                gm_b0_1 t255 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t254, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l13)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t256 = gm_l0;
                            void * t257 = GM_LD(void *, (((uint8_t *)t256) + 384));
                            gm_tl874t2atnlh3 t258 = gm_l4;
                            void * t259 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t257, t258);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t259;
                            goto gm_fret;
                        }
gm_lb16:;
                    }
gm_lb15:;
                    void * t260 = gm_l0;
                    void * t261 = gm_l11;
                    void * t262 = gm_f_expect_bool_cdo5g1q((void *)NULL, cx, NULL, t260, t261);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t262;
                    {
                        void * t263 = gm_l5;
                        gm_t88rcucg1b7uk t264 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t263);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_ts6oqppjh0ba3 t265 = gm_l1;
                        uint8_t t266 = GM_LD(uint8_t, (((uint8_t *)&t265) + 0));
                        uint8_t t267 = (uint8_t)((t266 == ((uint8_t)20ULL)));
                        void * t268 = gm_l10;
                        void * t269 = gm_l11;
                        gm_ta612fil812pm t270;
                        GM_ST(uint8_t, (uint8_t *)&t270 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t270 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t270 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t270 + 0), t267);
                        GM_ST(void *, ((uint8_t *)&t270 + 8), t268);
                        GM_ST(void *, ((uint8_t *)&t270 + 16), t269);
                        gm_tl874t2atnlh3 t271 = gm_l4;
                        gm_ts6oqppjh0ba3 t272;
                        GM_ST(uint8_t, (uint8_t *)&t272 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t272 + 0), ((uint8_t)20ULL));
                        gm_t2utdmquh0c0o t273;
                        memset(&t273, 0, sizeof t273);
                        GM_ST(uint8_t, ((uint8_t *)&t273 + 0), ((uint8_t)32ULL));
                        GM_ST(gm_ta612fil812pm, ((uint8_t *)&t273 + 8), t270);
                        void * t274 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t264, &t273, t271);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l30 = t274;
                    }
                    goto gm_lb5;
                }
gm_lb6:;
            }
            {
                {
                    {
                        {
                            uint8_t t275 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t276 = (uint8_t)(t275 == ((uint8_t)12ULL));
                            if (!t276) {
                                goto gm_lb23;
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                        {
                            uint8_t t277 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t278 = (uint8_t)(t277 == ((uint8_t)13ULL));
                            if (!t278) {
                                goto gm_lb24;
                            }
                            goto gm_lb22;
                        }
gm_lb24:;
                        goto gm_lb21;
                    }
gm_lb22:;
                    {
                        {
                            {
                                void * t279 = gm_l0;
                                void * t280 = gm_l3;
                                void * t281 = gm_l2;
                                gm_t88rcucg1b7uk t282 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t281));
                                gm_f_is_pattern_operand_p51tban((void *)&gm_l34, (void *)NULL, cx, NULL, t279, t280, t282);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t283 = (uint8_t)((((uint8_t *)&gm_l34))[64] != 0);
                            if (!t283) {
                                goto gm_lb26;
                            }
                            {
                                memmove(((uint8_t *)&F.l14), ((uint8_t *)&gm_l34), 64);
                            }
                            void * t284 = gm_l0;
                            void * t285 = gm_l2;
                            void * t286 = (void *)((uint8_t *)&F.l14);
                            gm_ts6oqppjh0ba3 t287 = gm_l1;
                            uint8_t t288 = GM_LD(uint8_t, (((uint8_t *)&t287) + 0));
                            uint8_t t289 = (uint8_t)((t288 == ((uint8_t)13ULL)));
                            gm_tl874t2atnlh3 t290 = gm_l4;
                            gm_ts6oqppjh0ba3 t291;
                            GM_ST(uint8_t, (uint8_t *)&t291 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t291 + 0), ((uint8_t)13ULL));
                            void * t292 = gm_f_is_pattern_test_kdd7cfh((void *)NULL, cx, NULL, t284, t285, t286, t289, t290);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t292;
                            goto gm_fret;
                        }
gm_lb26:;
                    }
gm_lb25:;
                    void * t293 = gm_l0;
                    void * t294 = gm_l3;
                    void * t295 = gm_l2;
                    gm_t88rcucg1b7uk t296 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t295));
                    gm_tkn42u7na3t81 t297;
                    GM_ST(uint8_t, (uint8_t *)&t297 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t297 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t297), t296);
                    ((uint8_t *)&t297)[4] = 1;
                    void * t298 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t293, t294, t297);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t298;
                    {
                        {
                            {
                                void * t299 = gm_l0;
                                void * t300 = gm_l2;
                                gm_f_soa_of_jufdcj2((void *)&gm_l35, (void *)NULL, cx, NULL, t299, t300);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t301 = (uint8_t)((((uint8_t *)&gm_l35))[32] != 0);
                            if (!t301) {
                                goto gm_lb28;
                            }
                            {
                                memmove(((uint8_t *)&gm_l16), ((uint8_t *)&gm_l35), 32);
                            }
                            {
                                {
                                    {
                                        void * t302 = gm_l0;
                                        void * t303 = gm_l15;
                                        gm_f_soa_of_jufdcj2((void *)&gm_l36, (void *)NULL, cx, NULL, t302, t303);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t304 = (uint8_t)((((uint8_t *)&gm_l36))[32] != 0);
                                    if (!t304) {
                                        goto gm_lb30;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l17), ((uint8_t *)&gm_l36), 32);
                                    }
                                    {
                                        {
                                            {
                                                {
                                                    uint8_t t305 = (uint8_t)(((((uint8_t *)&gm_l16) + 8))[8] != 0);
                                                    if (t305) {
                                                        goto gm_lb34;
                                                    }
                                                    gm_l37 = ((uint8_t)1);
                                                    goto gm_lb33;
                                                }
gm_lb34:;
                                                {
                                                    gm_l37 = ((uint8_t)0);
                                                    goto gm_lb33;
                                                }
gm_lb35:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 161, 24);
                                            }
gm_lb33:;
                                            uint8_t t306 = gm_l37;
                                            if (!t306) {
                                                goto gm_lb32;
                                            }
                                            {
                                                {
                                                    uint8_t t307 = (uint8_t)(((((uint8_t *)&gm_l17) + 8))[8] != 0);
                                                    if (t307) {
                                                        goto gm_lb37;
                                                    }
                                                    gm_l38 = ((uint8_t)1);
                                                    goto gm_lb36;
                                                }
gm_lb37:;
                                                {
                                                    gm_l38 = ((uint8_t)0);
                                                    goto gm_lb36;
                                                }
gm_lb38:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 161, 43);
                                            }
gm_lb36:;
                                            uint8_t t308 = gm_l38;
                                            if (!t308) {
                                                goto gm_lb32;
                                            }
                                            gm_t88rcucg1b7uk t309 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
                                            gm_t88rcucg1b7uk t310 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l16));
                                            uint8_t t311 = (gm_eq9m6mvtmgde(((uint8_t *)&t309), ((uint8_t *)&t310)));
                                            if (!t311) {
                                                goto gm_lb32;
                                            }
                                            void * t312 = gm_l0;
                                            void * t313 = gm_l2;
                                            void * t314 = gm_l15;
                                            uint8_t t315 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 24));
                                            if (t315) {
                                                memmove(((uint8_t *)&gm_l39), ((uint8_t *)&gm_l16), 32);
                                            } else {
                                                memmove(((uint8_t *)&gm_l39), ((uint8_t *)&gm_l17), 32);
                                            }
                                            gm_ts6oqppjh0ba3 t316 = gm_l1;
                                            uint8_t t317 = GM_LD(uint8_t, (((uint8_t *)&t316) + 0));
                                            uint8_t t318 = (uint8_t)((t317 == ((uint8_t)13ULL)));
                                            gm_tl874t2atnlh3 t319 = gm_l4;
                                            gm_ts6oqppjh0ba3 t320;
                                            GM_ST(uint8_t, (uint8_t *)&t320 + 1, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t320 + 0), ((uint8_t)13ULL));
                                            void * t321 = gm_f_soa_eq_ho8ji9t((void *)NULL, cx, NULL, t312, t313, t314, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l39)), t318, t319);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.ret = t321;
                                            goto gm_fret;
                                        }
gm_lb32:;
                                    }
gm_lb31:;
                                    goto gm_lb29;
                                }
gm_lb30:;
                            }
gm_lb29:;
                            goto gm_lb27;
                        }
gm_lb28:;
                    }
gm_lb27:;
                    void * t322 = gm_l0;
                    void * t323 = gm_l2;
                    void * t324 = gm_l15;
                    gm_tl874t2atnlh3 t325 = gm_l4;
                    gm_t3mf58gv9kf3n t326 = gm_f_equalize_ni1r5ra((void *)NULL, cx, NULL, t322, t323, t324, t325);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t326;
                    {
                        void * t327 = gm_l5;
                        gm_t88rcucg1b7uk t328 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t327);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t329 = GM_LD(void *, ((uint8_t *)&gm_l18));
                        void * t330 = GM_LD(void *, (((uint8_t *)&gm_l18) + 8));
                        gm_ts6oqppjh0ba3 t331 = gm_l1;
                        uint8_t t332 = GM_LD(uint8_t, (((uint8_t *)&t331) + 0));
                        uint8_t t333 = (uint8_t)((t332 == ((uint8_t)13ULL)));
                        gm_tlcl4u558l6p5 t334;
                        GM_ST(uint8_t, (uint8_t *)&t334 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t334 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t334 + 20, 0);
                        GM_ST(void *, ((uint8_t *)&t334 + 0), t329);
                        GM_ST(void *, ((uint8_t *)&t334 + 8), t330);
                        GM_ST(uint8_t, ((uint8_t *)&t334 + 16), t333);
                        gm_tl874t2atnlh3 t335 = gm_l4;
                        gm_ts6oqppjh0ba3 t336;
                        GM_ST(uint8_t, (uint8_t *)&t336 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t336 + 0), ((uint8_t)13ULL));
                        gm_t2utdmquh0c0o t337;
                        memset(&t337, 0, sizeof t337);
                        GM_ST(uint8_t, ((uint8_t *)&t337 + 0), ((uint8_t)44ULL));
                        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t337 + 8), t334);
                        void * t338 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t328, &t337, t335);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l30 = t338;
                    }
                    goto gm_lb5;
                }
gm_lb21:;
            }
            {
                {
                    {
                        {
                            uint8_t t339 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t340 = (uint8_t)(t339 == ((uint8_t)16ULL));
                            if (!t340) {
                                goto gm_lb41;
                            }
                            goto gm_lb40;
                        }
gm_lb41:;
                        {
                            uint8_t t341 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t342 = (uint8_t)(t341 == ((uint8_t)17ULL));
                            if (!t342) {
                                goto gm_lb42;
                            }
                            goto gm_lb40;
                        }
gm_lb42:;
                        {
                            uint8_t t343 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t344 = (uint8_t)(t343 == ((uint8_t)18ULL));
                            if (!t344) {
                                goto gm_lb43;
                            }
                            goto gm_lb40;
                        }
gm_lb43:;
                        {
                            uint8_t t345 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t346 = (uint8_t)(t345 == ((uint8_t)19ULL));
                            if (!t346) {
                                goto gm_lb44;
                            }
                            goto gm_lb40;
                        }
gm_lb44:;
                        goto gm_lb39;
                    }
gm_lb40:;
                    void * t347 = gm_l0;
                    void * t348 = gm_l3;
                    void * t349 = gm_l2;
                    gm_t88rcucg1b7uk t350 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t349));
                    gm_tkn42u7na3t81 t351;
                    GM_ST(uint8_t, (uint8_t *)&t351 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t351 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t351), t350);
                    ((uint8_t *)&t351)[4] = 1;
                    void * t352 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t347, t348, t351);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t352;
                    void * t353 = gm_l0;
                    void * t354 = gm_l2;
                    gm_t88rcucg1b7uk t355 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t354));
                    void * t356 = gm_l19;
                    gm_t88rcucg1b7uk t357 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t356));
                    gm_tl874t2atnlh3 t358 = gm_l4;
                    gm_b16_8 t359;
                    GM_ST(void *, (uint8_t *)&t359, (void *)(gm_sie1pq1m4mo8b));
                    GM_ST(uintptr_t, (uint8_t *)&t359 + 8, (uintptr_t)(28));
                    gm_t88rcucg1b7uk t360 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t353, t355, t357, t358, t359);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l20 = t360;
                    {
                        void * t361 = gm_l0;
                        void * t362 = (void *)(((uint8_t *)t361) + 536);
                        gm_t88rcucg1b7uk t363 = gm_l20;
                        gm_tl874t2atnlh3 t364 = gm_l4;
                        gm_t2i8ne5ibd7v4 t365;
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t365 + 0), t363);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t365 + 4), t364);
                        gm_tpm220j5qhjke t366;
                        GM_ST(uint8_t, (uint8_t *)&t366 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t366 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t366 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t366 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&t366 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t366 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t366 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t2i8ne5ibd7v4, ((uint8_t *)&t366 + 8), t365);
                        gm_b0_1 t367 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t362, &t366);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t368 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t369 = (uint8_t)(t368 == ((uint8_t)16ULL));
                            if (!t369) {
                                goto gm_lb46;
                            }
                            gm_ts6oqppjh0ba3 t370;
                            GM_ST(uint8_t, (uint8_t *)&t370 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t370 + 0), ((uint8_t)10ULL));
                            gm_l21 = t370;
                            goto gm_lb45;
                        }
gm_lb46:;
                        {
                            uint8_t t371 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t372 = (uint8_t)(t371 == ((uint8_t)17ULL));
                            if (!t372) {
                                goto gm_lb47;
                            }
                            gm_ts6oqppjh0ba3 t373;
                            GM_ST(uint8_t, (uint8_t *)&t373 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t373 + 0), ((uint8_t)11ULL));
                            gm_l21 = t373;
                            goto gm_lb45;
                        }
gm_lb47:;
                        {
                            uint8_t t374 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t375 = (uint8_t)(t374 == ((uint8_t)18ULL));
                            if (!t375) {
                                goto gm_lb48;
                            }
                            gm_ts6oqppjh0ba3 t376;
                            GM_ST(uint8_t, (uint8_t *)&t376 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t376 + 0), ((uint8_t)12ULL));
                            gm_l21 = t376;
                            goto gm_lb45;
                        }
gm_lb48:;
                        {
                            gm_ts6oqppjh0ba3 t377;
                            GM_ST(uint8_t, (uint8_t *)&t377 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t377 + 0), ((uint8_t)13ULL));
                            gm_l21 = t377;
                            goto gm_lb45;
                        }
gm_lb49:;
                        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 173, 30);
                    }
gm_lb45:;
                    {
                        void * t378 = gm_l5;
                        gm_t88rcucg1b7uk t379 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t378);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_ts6oqppjh0ba3 t380 = gm_l21;
                        void * t381 = gm_l2;
                        void * t382 = gm_l19;
                        gm_trl9d7m1k5lbd t383;
                        GM_ST(uint16_t, (uint8_t *)&t383 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t383 + 4, 0);
                        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t383 + 0), t380);
                        GM_ST(void *, ((uint8_t *)&t383 + 8), t381);
                        GM_ST(void *, ((uint8_t *)&t383 + 16), t382);
                        gm_tl874t2atnlh3 t384 = gm_l4;
                        gm_t2utdmquh0c0o t385;
                        memset(&t385, 0, sizeof t385);
                        GM_ST(uint8_t, ((uint8_t *)&t385 + 0), ((uint8_t)31ULL));
                        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t385 + 8), t383);
                        void * t386 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t379, &t385, t384);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l30 = t386;
                    }
                    goto gm_lb5;
                }
gm_lb39:;
            }
            {
                {
                    {
                        {
                            uint8_t t387 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t388 = (uint8_t)(t387 == ((uint8_t)3ULL));
                            if (!t388) {
                                goto gm_lb52;
                            }
                            goto gm_lb51;
                        }
gm_lb52:;
                        {
                            uint8_t t389 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t390 = (uint8_t)(t389 == ((uint8_t)6ULL));
                            if (!t390) {
                                goto gm_lb53;
                            }
                            goto gm_lb51;
                        }
gm_lb53:;
                        goto gm_lb50;
                    }
gm_lb51:;
                    void * t391 = gm_l0;
                    void * t392 = gm_l3;
                    gm_tkn42u7na3t81 t393;
                    memset(&t393, 0, sizeof t393);
                    void * t394 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t391, t392, t393);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t394;
                    {
                        {
                            void * t395 = gm_l0;
                            void * t396 = (void *)(((uint8_t *)t395) + 440);
                            void * t397 = gm_l5;
                            void * t398 = gm_l22;
                            gm_t88rcucg1b7uk t399 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t398));
                            gm_t9qkh0rsooc8d t400;
                            GM_ST(uint8_t, ((uint8_t *)&t400 + 0), ((uint8_t)1ULL));
                            uint8_t t401 = gm_f_require_unsigned_0fhlknt((void *)NULL, cx, NULL, t396, t397, t399, t400);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t402 = (uint8_t)!t401;
                            if (!t402) {
                                goto gm_lb55;
                            }
                            void * t403 = gm_l5;
                            void * t404 = gm_l22;
                            gm_t88rcucg1b7uk t405 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t404));
                            uint8_t t406 = gm_f_is_error_8k27gd1(t403, GM_CONV(gm_csguankko4lmhd, t405));
                            uint8_t t407 = (uint8_t)!t406;
                            if (!t407) {
                                goto gm_lb55;
                            }
                            void * t408 = gm_l0;
                            void * t409 = (void *)(((uint8_t *)t408) + 440);
                            void * t410 = gm_l0;
                            void * t411 = GM_LD(void *, (((uint8_t *)t410) + 384));
                            void * t412 = gm_l22;
                            gm_t88rcucg1b7uk t413 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t412));
                            gm_t88rcucg1b7uk t414 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t409, t411, t413);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l23 = t414;
                            void * t415 = gm_l0;
                            void * t416 = gm_l22;
                            gm_tl874t2atnlh3 t417 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t416) + 72));
                            void * t418 = gm_l0;
                            gm_t88rcucg1b7uk t419 = gm_l23;
                            gm_b16_8 t420 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t418, t419);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t421;
                            GM_ST(gm_b16_8, ((uint8_t *)&t421 + 0), t420);
                            gm_b16_8 t422 = gm_f_format_pdashts((void *)NULL, cx, NULL, t421);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t423 = GM_LD(gm_b16_8, ((uint8_t *)&t422));
                            gm_b0_1 t424 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t415, t417, t423);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb54;
                        }
gm_lb55:;
                    }
gm_lb54:;
                    {
                        {
                            gm_ts6oqppjh0ba3 t425 = gm_l1;
                            gm_t9qkh0rsooc8d t426;
                            GM_ST(uint8_t, ((uint8_t *)&t426 + 0), ((uint8_t)3ULL));
                            uint8_t t427 = GM_LD(uint8_t, (((uint8_t *)&t425) + 0));
                            uint8_t t428 = (uint8_t)(t427 == ((uint8_t)3ULL));
                            if (t428) {
                                gm_t9qkh0rsooc8d t429 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t425) + 1));
                                t428 = (uint8_t)gm_eqehhdtpeti1(((uint8_t *)&t429), ((uint8_t *)&t426));
                            }
                            uint8_t t430 = (uint8_t)(t428);
                            if (!t430) {
                                goto gm_lb57;
                            }
                            void * t431 = gm_l0;
                            void * t432 = gm_l2;
                            void * t433 = gm_l2;
                            gm_ts6oqppjh0ba3 t434;
                            GM_ST(uint8_t, ((uint8_t *)&t434 + 0), ((uint8_t)3ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t434 + 1), t426);
                            uint8_t t435 = gm_f_has_optional_operand_279ro7i((void *)NULL, cx, NULL, t431, t432, t433);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            if (!t435) {
                                goto gm_lb57;
                            }
                            void * t436 = gm_l0;
                            gm_ts6oqppjh0ba3 t437 = gm_l1;
                            void * t438 = gm_l2;
                            void * t439 = gm_l22;
                            gm_tl874t2atnlh3 t440 = gm_l4;
                            void * t441 = gm_f_chained_opt_op_nnt3ijn((void *)NULL, cx, NULL, t436, t437, t438, t439, t440);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t441;
                            goto gm_fret;
                        }
gm_lb57:;
                    }
gm_lb56:;
                    {
                        void * t442 = gm_l0;
                        void * t443 = (void *)(((uint8_t *)t442) + 536);
                        void * t444 = gm_l2;
                        gm_t88rcucg1b7uk t445 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t444));
                        gm_tl874t2atnlh3 t446 = gm_l4;
                        gm_ts6oqppjh0ba3 t447 = gm_l1;
                        gm_b16_8 t448 = gm_f_binop_text_0ljfc0r(t447);
                        gm_t91vm1g0k2rpm t449;
                        GM_ST(uint16_t, (uint8_t *)&t449 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&t449 + 36, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t449 + 0), t445);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t449 + 4), t446);
                        GM_ST(gm_b16_8, ((uint8_t *)&t449 + 16), t448);
                        GM_ST(uint8_t, ((uint8_t *)&t449 + 32), ((uint8_t)1));
                        GM_ST(uint8_t, ((uint8_t *)&t449 + 33), ((uint8_t)0));
                        gm_tpm220j5qhjke t450;
                        GM_ST(uint8_t, (uint8_t *)&t450 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t450 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t450 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t450 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t450 + 8), t449);
                        gm_b0_1 t451 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t443, &t450);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t452 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t453 = (uint8_t)(t452 == ((uint8_t)3ULL));
                            if (!t453) {
                                goto gm_lb59;
                            }
                            gm_t9qkh0rsooc8d t454 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                            gm_l24 = t454;
                            gm_t9qkh0rsooc8d t455 = gm_l24;
                            gm_ts6oqppjh0ba3 t456;
                            GM_ST(uint8_t, ((uint8_t *)&t456 + 0), ((uint8_t)3ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t456 + 1), t455);
                            gm_l25 = t456;
                            goto gm_lb58;
                        }
gm_lb59:;
                        gm_ts6oqppjh0ba3 t457;
                        GM_ST(uint8_t, (uint8_t *)&t457 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t457 + 0), ((uint8_t)6ULL));
                        gm_l25 = t457;
                    }
gm_lb58:;
                    gm_ts6oqppjh0ba3 t458 = gm_l1;
                    gm_t9qkh0rsooc8d t459;
                    GM_ST(uint8_t, ((uint8_t *)&t459 + 0), ((uint8_t)3ULL));
                    uint8_t t460 = GM_LD(uint8_t, (((uint8_t *)&t458) + 0));
                    uint8_t t461 = (uint8_t)(t460 == ((uint8_t)3ULL));
                    if (t461) {
                        gm_t9qkh0rsooc8d t462 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t458) + 1));
                        t461 = (uint8_t)gm_eqehhdtpeti1(((uint8_t *)&t462), ((uint8_t *)&t459));
                    }
                    uint8_t t463 = (uint8_t)(t461);
                    gm_ts6oqppjh0ba3 t464;
                    GM_ST(uint8_t, ((uint8_t *)&t464 + 0), ((uint8_t)3ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t464 + 1), t459);
                    if (t463) {
                        void * t465 = gm_l5;
                        void * t466 = gm_l2;
                        gm_t88rcucg1b7uk t467 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t466));
                        gm_t88rcucg1b7uk t468 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t465, t467);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l26 = t468;
                    } else {
                        void * t469 = gm_l2;
                        gm_t88rcucg1b7uk t470 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t469));
                        gm_l26 = t470;
                    }
                    {
                        gm_t88rcucg1b7uk t471 = gm_l26;
                        gm_ts6oqppjh0ba3 t472 = gm_l25;
                        void * t473 = gm_l2;
                        void * t474 = gm_l22;
                        gm_trl9d7m1k5lbd t475;
                        GM_ST(uint16_t, (uint8_t *)&t475 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t475 + 4, 0);
                        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t475 + 0), t472);
                        GM_ST(void *, ((uint8_t *)&t475 + 8), t473);
                        GM_ST(void *, ((uint8_t *)&t475 + 16), t474);
                        gm_tl874t2atnlh3 t476 = gm_l4;
                        gm_t2utdmquh0c0o t477;
                        memset(&t477, 0, sizeof t477);
                        GM_ST(uint8_t, ((uint8_t *)&t477 + 0), ((uint8_t)31ULL));
                        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t477 + 8), t475);
                        void * t478 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t471, &t477, t476);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l30 = t478;
                    }
                    goto gm_lb5;
                }
gm_lb50:;
            }
            {
                {
                    {
                        {
                            uint8_t t479 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t480 = (uint8_t)(t479 == ((uint8_t)0ULL));
                            if (!t480) {
                                goto gm_lb62;
                            }
                            goto gm_lb61;
                        }
gm_lb62:;
                        {
                            uint8_t t481 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t482 = (uint8_t)(t481 == ((uint8_t)1ULL));
                            if (!t482) {
                                goto gm_lb63;
                            }
                            goto gm_lb61;
                        }
gm_lb63:;
                        {
                            uint8_t t483 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t484 = (uint8_t)(t483 == ((uint8_t)2ULL));
                            if (!t484) {
                                goto gm_lb64;
                            }
                            goto gm_lb61;
                        }
gm_lb64:;
                        {
                            uint8_t t485 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t486 = (uint8_t)(t485 == ((uint8_t)4ULL));
                            if (!t486) {
                                goto gm_lb65;
                            }
                            goto gm_lb61;
                        }
gm_lb65:;
                        {
                            uint8_t t487 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t488 = (uint8_t)(t487 == ((uint8_t)5ULL));
                            if (!t488) {
                                goto gm_lb66;
                            }
                            goto gm_lb61;
                        }
gm_lb66:;
                        {
                            uint8_t t489 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t490 = (uint8_t)(t489 == ((uint8_t)7ULL));
                            if (!t490) {
                                goto gm_lb67;
                            }
                            goto gm_lb61;
                        }
gm_lb67:;
                        {
                            uint8_t t491 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t492 = (uint8_t)(t491 == ((uint8_t)8ULL));
                            if (!t492) {
                                goto gm_lb68;
                            }
                            goto gm_lb61;
                        }
gm_lb68:;
                        {
                            uint8_t t493 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t494 = (uint8_t)(t493 == ((uint8_t)9ULL));
                            if (!t494) {
                                goto gm_lb69;
                            }
                            goto gm_lb61;
                        }
gm_lb69:;
                        goto gm_lb60;
                    }
gm_lb61:;
                    {
                        {
                            void * t495 = gm_l5;
                            gm_t88rcucg1b7uk t496 = gm_l6;
                            gm_f_kind_jcnt4hm((void *)&gm_l41, t495, GM_CONV(gm_csguankko4lmhd, t496));
                            {
                                {
                                    uint8_t t497 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                                    uint8_t t498 = (uint8_t)(t497 == ((uint8_t)9ULL));
                                    if (!t498) {
                                        goto gm_lb73;
                                    }
                                    gm_l40 = ((uint8_t)1);
                                    goto gm_lb72;
                                }
gm_lb73:;
                                {
                                    gm_l40 = ((uint8_t)0);
                                    goto gm_lb72;
                                }
gm_lb74:;
                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 194, 16);
                            }
gm_lb72:;
                            uint8_t t499 = gm_l40;
                            if (!t499) {
                                goto gm_lb71;
                            }
                            gm_ts6oqppjh0ba3 t500 = gm_l1;
                            gm_t9qkh0rsooc8d t501;
                            GM_ST(uint8_t, ((uint8_t *)&t501 + 0), ((uint8_t)0ULL));
                            gm_t9qkh0rsooc8d t502;
                            GM_ST(uint8_t, ((uint8_t *)&t502 + 0), ((uint8_t)0ULL));
                            gm_ts6oqppjh0ba3 t503;
                            GM_ST(uint8_t, ((uint8_t *)&t503 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t503 + 1), t501);
                            gm_ts6oqppjh0ba3 t504;
                            GM_ST(uint8_t, ((uint8_t *)&t504 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t504 + 1), t502);
                            gm_t9ldr1q5hn9fq t505;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t505 + 0), t503);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t505 + 2), t504);
                            uint8_t t506 = 0;
                            if (gm_eqbqb4gb1d92(((uint8_t *)&t505) + 0, ((uint8_t *)&t500))) t506 = 1;
                            if (gm_eqbqb4gb1d92(((uint8_t *)&t505) + 2, ((uint8_t *)&t500))) t506 = 1;
                            uint8_t t507 = (uint8_t)(t506);
                            if (!t507) {
                                goto gm_lb71;
                            }
                            void * t508 = gm_l0;
                            gm_ts6oqppjh0ba3 t509 = gm_l1;
                            void * t510 = gm_l2;
                            void * t511 = gm_l3;
                            gm_tl874t2atnlh3 t512 = gm_l4;
                            void * t513 = gm_f_pointer_arith_abqsrkl((void *)NULL, cx, NULL, t508, t509, t510, t511, t512);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t513;
                            goto gm_fret;
                        }
gm_lb71:;
                    }
gm_lb70:;
                    {
                        {
                            void * t514 = gm_l5;
                            gm_t88rcucg1b7uk t515 = gm_l6;
                            gm_f_kind_jcnt4hm((void *)&gm_l43, t514, GM_CONV(gm_csguankko4lmhd, t515));
                            {
                                {
                                    uint8_t t516 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                    uint8_t t517 = (uint8_t)(t516 == ((uint8_t)8ULL));
                                    if (!t517) {
                                        goto gm_lb78;
                                    }
                                    gm_l42 = ((uint8_t)1);
                                    goto gm_lb77;
                                }
gm_lb78:;
                                {
                                    uint8_t t518 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                    uint8_t t519 = (uint8_t)(t518 == ((uint8_t)7ULL));
                                    if (!t519) {
                                        goto gm_lb79;
                                    }
                                    gm_l42 = ((uint8_t)1);
                                    goto gm_lb77;
                                }
gm_lb79:;
                                {
                                    gm_l42 = ((uint8_t)0);
                                    goto gm_lb77;
                                }
gm_lb80:;
                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 195, 16);
                            }
gm_lb77:;
                            uint8_t t520 = gm_l42;
                            if (!t520) {
                                goto gm_lb76;
                            }
                            {
                                {
                                    uint8_t t521 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t522 = (uint8_t)(t521 == ((uint8_t)0ULL));
                                    if (!t522) {
                                        goto gm_lb82;
                                    }
                                    gm_l45 = ((uint8_t)1);
                                    goto gm_lb81;
                                }
gm_lb82:;
                                {
                                    gm_l45 = ((uint8_t)0);
                                    goto gm_lb81;
                                }
gm_lb83:;
                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 195, 56);
                            }
gm_lb81:;
                            uint8_t t523 = gm_l45;
                            if (t523) {
                                gm_l44 = ((uint8_t)1);
                            } else {
                                {
                                    {
                                        uint8_t t524 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                        uint8_t t525 = (uint8_t)(t524 == ((uint8_t)1ULL));
                                        if (!t525) {
                                            goto gm_lb85;
                                        }
                                        gm_l46 = ((uint8_t)1);
                                        goto gm_lb84;
                                    }
gm_lb85:;
                                    {
                                        gm_l46 = ((uint8_t)0);
                                        goto gm_lb84;
                                    }
gm_lb86:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 195, 73);
                                }
gm_lb84:;
                                uint8_t t526 = gm_l46;
                                gm_l44 = t526;
                            }
                            uint8_t t527 = gm_l44;
                            if (!t527) {
                                goto gm_lb76;
                            }
                            void * t528 = gm_l0;
                            void * t529 = gm_l3;
                            gm_tkn42u7na3t81 t530;
                            memset(&t530, 0, sizeof t530);
                            void * t531 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t528, t529, t530);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t532 = gm_l0;
                            gm_tl874t2atnlh3 t533 = gm_l4;
                            void * t534 = gm_l0;
                            gm_t88rcucg1b7uk t535 = gm_l6;
                            gm_b16_8 t536 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t534, t535);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t537;
                            GM_ST(gm_b16_8, ((uint8_t *)&t537 + 0), t536);
                            gm_b16_8 t538 = gm_f_format_8oppoek((void *)NULL, cx, NULL, t537);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t539 = GM_LD(gm_b16_8, ((uint8_t *)&t538));
                            gm_b0_1 t540 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t532, t533, t539);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t541 = gm_l0;
                            void * t542 = GM_LD(void *, (((uint8_t *)t541) + 384));
                            gm_tl874t2atnlh3 t543 = gm_l4;
                            void * t544 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t542, t543);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t544;
                            goto gm_fret;
                        }
gm_lb76:;
                    }
gm_lb75:;
                    void * t545 = gm_l2;
                    gm_t88rcucg1b7uk t546 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t545));
                    gm_l27 = t546;
                    gm_ts6oqppjh0ba3 t547 = gm_l1;
                    gm_t9qkh0rsooc8d t548;
                    GM_ST(uint8_t, ((uint8_t *)&t548 + 0), ((uint8_t)3ULL));
                    gm_t9qkh0rsooc8d t549;
                    GM_ST(uint8_t, ((uint8_t *)&t549 + 0), ((uint8_t)3ULL));
                    gm_t9qkh0rsooc8d t550;
                    GM_ST(uint8_t, ((uint8_t *)&t550 + 0), ((uint8_t)3ULL));
                    gm_ts6oqppjh0ba3 t551;
                    GM_ST(uint8_t, ((uint8_t *)&t551 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t551 + 1), t548);
                    gm_ts6oqppjh0ba3 t552;
                    GM_ST(uint8_t, ((uint8_t *)&t552 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t552 + 1), t549);
                    gm_ts6oqppjh0ba3 t553;
                    GM_ST(uint8_t, ((uint8_t *)&t553 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t553 + 1), t550);
                    gm_tl2e7spmb4osd t554;
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t554 + 0), t551);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t554 + 2), t552);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t554 + 4), t553);
                    uint8_t t555 = 0;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t554) + 0, ((uint8_t *)&t547))) t555 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t554) + 2, ((uint8_t *)&t547))) t555 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t554) + 4, ((uint8_t *)&t547))) t555 = 1;
                    uint8_t t556 = (uint8_t)(t555);
                    if (t556) {
                        {
                            {
                                void * t557 = gm_l5;
                                gm_t88rcucg1b7uk t558 = gm_l6;
                                gm_f_kind_jcnt4hm((void *)&gm_l47, t557, GM_CONV(gm_csguankko4lmhd, t558));
                                uint8_t t559 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 0));
                                uint8_t t560 = (uint8_t)(t559 == ((uint8_t)13ULL));
                                if (!t560) {
                                    goto gm_lb88;
                                }
                                gm_t88rcucg1b7uk t561 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l47) + 8));
                                gm_l28 = t561;
                                gm_t88rcucg1b7uk t562 = gm_l28;
                                gm_l27 = t562;
                                goto gm_lb87;
                            }
gm_lb88:;
                        }
gm_lb87:;
                    }
                    void * t563 = gm_l0;
                    void * t564 = gm_l3;
                    gm_t88rcucg1b7uk t565 = gm_l27;
                    gm_tkn42u7na3t81 t566;
                    GM_ST(uint8_t, (uint8_t *)&t566 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t566 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t566), t565);
                    ((uint8_t *)&t566)[4] = 1;
                    void * t567 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t563, t564, t566);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t567;
                    void * t568 = gm_l0;
                    void * t569 = gm_l29;
                    gm_t88rcucg1b7uk t570 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t569));
                    uint8_t t571 = gm_f_is_compound_number_kbipjl5((void *)NULL, cx, NULL, t568, t570);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t571) {
                        void * t572 = gm_l0;
                        gm_ts6oqppjh0ba3 t573 = gm_l1;
                        void * t574 = gm_l2;
                        void * t575 = gm_l29;
                        gm_tl874t2atnlh3 t576 = gm_l4;
                        void * t577 = gm_f_compound_number_binary_p7eerjs((void *)NULL, cx, NULL, t572, t573, t574, t575, t576);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t577;
                        goto gm_fret;
                    }
                    void * t578 = gm_l0;
                    gm_ts6oqppjh0ba3 t579 = gm_l1;
                    void * t580 = gm_l2;
                    void * t581 = gm_l29;
                    gm_tl874t2atnlh3 t582 = gm_l4;
                    void * t583 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t578, t579, t580, t581, t582);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l30 = t583;
                    goto gm_lb5;
                }
gm_lb60:;
            }
            {
                {
                    {
                        {
                            uint8_t t584 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t585 = (uint8_t)(t584 == ((uint8_t)14ULL));
                            if (!t585) {
                                goto gm_lb91;
                            }
                            goto gm_lb90;
                        }
gm_lb91:;
                        {
                            uint8_t t586 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t587 = (uint8_t)(t586 == ((uint8_t)15ULL));
                            if (!t587) {
                                goto gm_lb92;
                            }
                            goto gm_lb90;
                        }
gm_lb92:;
                        goto gm_lb89;
                    }
gm_lb90:;
                    void * t588 = gm_l0;
                    void * t589 = gm_l2;
                    void * t590 = gm_l3;
                    gm_ts6oqppjh0ba3 t591 = gm_l1;
                    uint8_t t592 = GM_LD(uint8_t, (((uint8_t *)&t591) + 0));
                    uint8_t t593 = (uint8_t)((t592 == ((uint8_t)15ULL)));
                    gm_tl874t2atnlh3 t594 = gm_l4;
                    gm_ts6oqppjh0ba3 t595;
                    GM_ST(uint8_t, (uint8_t *)&t595 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t595 + 0), ((uint8_t)15ULL));
                    void * t596 = gm_f_in_expr_su8ofmp((void *)NULL, cx, NULL, t588, t589, t590, t593, t594);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l30 = t596;
                    goto gm_lb5;
                }
gm_lb89:;
                {
                    {
                        {
                            uint8_t t597 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t598 = (uint8_t)(t597 == ((uint8_t)10ULL));
                            if (!t598) {
                                goto gm_lb95;
                            }
                            goto gm_lb94;
                        }
gm_lb95:;
                        {
                            uint8_t t599 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t600 = (uint8_t)(t599 == ((uint8_t)11ULL));
                            if (!t600) {
                                goto gm_lb96;
                            }
                            goto gm_lb94;
                        }
gm_lb96:;
                        goto gm_lb93;
                    }
gm_lb94:;
                    void * t601 = gm_l0;
                    gm_tl874t2atnlh3 t602 = gm_l4;
                    gm_b16_8 t603;
                    GM_ST(void *, (uint8_t *)&t603, (void *)(gm_sje5p1r4d76uk));
                    GM_ST(uintptr_t, (uint8_t *)&t603 + 8, (uintptr_t)(56));
                    gm_b0_1 t604 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t601, t602, t603);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t605 = gm_l0;
                    void * t606 = GM_LD(void *, (((uint8_t *)t605) + 384));
                    gm_tl874t2atnlh3 t607 = gm_l4;
                    void * t608 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t606, t607);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l30 = t608;
                    goto gm_lb5;
                }
gm_lb93:;
                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 131, 5);
            }
        }
gm_lb5:;
    }
    {
        void * t609 = gm_l30;
        F.ret = t609;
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
__attribute__((aligned(4))) void * gm_f_binary_op_7ocdl4v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_binary_op_7ocdl4v F;
    void * gm_l0; /* cx */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    void * gm_l2; /* lhs */
    void * gm_l3; /* rhs */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* lt */
    void * gm_l7; /* r */
    gm_b16_8 gm_l9; /* word */
    void * gm_l10; /* l */
    void * gm_l11; /* r */
    gm_b16_8 gm_l12; /* word */
    void * gm_l15; /* r */
    gm_tjpqvfd72o62u gm_l16; /* li */
    gm_tjpqvfd72o62u gm_l17; /* ri */
    gm_t3mf58gv9kf3n gm_l18; /* eq */
    void * gm_l19; /* r */
    gm_t88rcucg1b7uk gm_l20; /* ty */
    gm_ts6oqppjh0ba3 gm_l21; /* top */
    void * gm_l22; /* r */
    gm_t88rcucg1b7uk gm_l23; /* t */
    gm_t9qkh0rsooc8d gm_l24; /* f */
    gm_ts6oqppjh0ba3 gm_l25; /* top */
    gm_t88rcucg1b7uk gm_l26; /* ty */
    gm_t88rcucg1b7uk gm_l27; /* expect */
    gm_t88rcucg1b7uk gm_l28; /* inner */
    void * gm_l29; /* r */
    GM_STACK_CHECK(&F, 4328u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    gm_tlehlk3mrhb8h gm_l33;
    gm_tvsta7bc9agmp gm_l34;
    gm_t8cc1mtbrhlpt gm_l35;
    gm_t8cc1mtbrhlpt gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    gm_tjpqvfd72o62u gm_l39;
    uint8_t gm_l40;
    gm_tlehlk3mrhb8h gm_l41;
    uint8_t gm_l42;
    gm_tlehlk3mrhb8h gm_l43;
    uint8_t gm_l44;
    uint8_t gm_l45;
    uint8_t gm_l46;
    gm_tlehlk3mrhb8h gm_l47;
    {
        void * t98 = gm_l0;
        void * t99 = GM_LD(void *, (((uint8_t *)t98) + 384));
        void * t100 = (void *)(((uint8_t *)t99) + 8);
        gm_l5 = t100;
        void * t101 = gm_l0;
        void * t102 = (void *)(((uint8_t *)t101) + 440);
        void * t103 = gm_l0;
        void * t104 = GM_LD(void *, (((uint8_t *)t103) + 384));
        void * t105 = gm_l2;
        gm_t88rcucg1b7uk t106 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t105));
        gm_t88rcucg1b7uk t107 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t102, t104, t106);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t107;
        {
            {
                void * t108 = gm_l0;
                void * t109 = GM_LD(void *, (((uint8_t *)t108) + 384));
                void * t110 = (void *)(((uint8_t *)t109) + 8);
                gm_t88rcucg1b7uk t111 = gm_l6;
                uint8_t t112 = gm_f_is_vector_gkq6b88(t110, GM_CONV(gm_csguankko4lmhd, t111));
                if (!t112) {
                    goto gm_lb2;
                }
                gm_ts6oqppjh0ba3 t113 = gm_l1;
                gm_ts6oqppjh0ba3 t114;
                GM_ST(uint8_t, (uint8_t *)&t114 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)12ULL));
                gm_ts6oqppjh0ba3 t115;
                GM_ST(uint8_t, (uint8_t *)&t115 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)13ULL));
                gm_t9ldr1q5hn9fq t116;
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t116 + 0), t114);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t116 + 2), t115);
                uint8_t t117 = 0;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t116) + 0, ((uint8_t *)&t113))) t117 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t116) + 2, ((uint8_t *)&t113))) t117 = 1;
                uint8_t t118 = (uint8_t)(!t117);
                if (!t118) {
                    goto gm_lb2;
                }
                void * t119 = gm_l0;
                gm_ts6oqppjh0ba3 t120 = gm_l1;
                void * t121 = gm_l2;
                void * t122 = gm_l3;
                gm_tl874t2atnlh3 t123 = gm_l4;
                void * t124 = gm_f_vector_binary_bicu7u0_sso7d0d((void *)NULL, cx, NULL, t119, t120, t121, t122, t123);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t124;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                gm_ts6oqppjh0ba3 t125 = gm_l1;
                gm_ts6oqppjh0ba3 t126;
                GM_ST(uint8_t, (uint8_t *)&t126 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)12ULL));
                gm_ts6oqppjh0ba3 t127;
                GM_ST(uint8_t, (uint8_t *)&t127 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)13ULL));
                gm_ts6oqppjh0ba3 t128;
                GM_ST(uint8_t, (uint8_t *)&t128 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)20ULL));
                gm_ts6oqppjh0ba3 t129;
                GM_ST(uint8_t, (uint8_t *)&t129 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)21ULL));
                gm_ts6oqppjh0ba3 t130;
                GM_ST(uint8_t, (uint8_t *)&t130 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)14ULL));
                gm_ts6oqppjh0ba3 t131;
                GM_ST(uint8_t, (uint8_t *)&t131 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)15ULL));
                gm_ts6oqppjh0ba3 t132;
                GM_ST(uint8_t, (uint8_t *)&t132 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)10ULL));
                gm_ts6oqppjh0ba3 t133;
                GM_ST(uint8_t, (uint8_t *)&t133 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)11ULL));
                gm_tv78bma7gi894 t134;
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 0), t126);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 2), t127);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 4), t128);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 6), t129);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 8), t130);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 10), t131);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 12), t132);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t134 + 14), t133);
                uint8_t t135 = 0;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 0, ((uint8_t *)&t125))) t135 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 2, ((uint8_t *)&t125))) t135 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 4, ((uint8_t *)&t125))) t135 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 6, ((uint8_t *)&t125))) t135 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 8, ((uint8_t *)&t125))) t135 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 10, ((uint8_t *)&t125))) t135 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 12, ((uint8_t *)&t125))) t135 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t134) + 14, ((uint8_t *)&t125))) t135 = 1;
                uint8_t t136 = (uint8_t)(!t135);
                if (!t136) {
                    goto gm_lb4;
                }
                void * t137 = gm_l0;
                void * t138 = gm_l2;
                gm_t88rcucg1b7uk t139 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t138));
                uint8_t t140 = gm_f_is_compound_number_kbipjl5_sso7d0d((void *)NULL, cx, NULL, t137, t139);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                if (!t140) {
                    goto gm_lb4;
                }
                void * t141 = gm_l0;
                void * t142 = gm_l3;
                gm_tkn42u7na3t81 t143;
                memset(&t143, 0, sizeof t143);
                void * t144 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t141, t142, t143);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t144;
                void * t145 = gm_l0;
                gm_ts6oqppjh0ba3 t146 = gm_l1;
                void * t147 = gm_l2;
                void * t148 = gm_l7;
                gm_tl874t2atnlh3 t149 = gm_l4;
                void * t150 = gm_f_compound_number_binary_p7eerjs_sso7d0d((void *)NULL, cx, NULL, t145, t146, t147, t148, t149);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t150;
                goto gm_fret;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        {
            {
                {
                    {
                        {
                            uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t152 = (uint8_t)(t151 == ((uint8_t)20ULL));
                            if (!t152) {
                                goto gm_lb8;
                            }
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t154 = (uint8_t)(t153 == ((uint8_t)21ULL));
                            if (!t154) {
                                goto gm_lb9;
                            }
                            goto gm_lb7;
                        }
gm_lb9:;
                        goto gm_lb6;
                    }
gm_lb7:;
                    {
                        void * t155 = gm_l0;
                        void * t156 = GM_LD(void *, (((uint8_t *)t155) + 384));
                        void * t157 = (void *)(((uint8_t *)t156) + 8);
                        gm_t88rcucg1b7uk t158 = gm_l6;
                        gm_f_kind_jcnt4hm((void *)&F.l8, t157, GM_CONV(gm_csguankko4lmhd, t158));
                    }
                    {
                        {
                            {
                                gm_tlehlk3mrhb8h t159 = GM_LD(gm_tlehlk3mrhb8h, ((uint8_t *)&F.l8));
                                uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&t159) + 0));
                                uint8_t t161 = (uint8_t)(!(t160 == ((uint8_t)4ULL)));
                                if (!t161) {
                                    goto gm_lb11;
                                }
                            }
                            {
                                gm_tlehlk3mrhb8h t162 = GM_LD(gm_tlehlk3mrhb8h, ((uint8_t *)&F.l8));
                                uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&t162) + 0));
                                uint8_t t164 = (uint8_t)(!(t163 == ((uint8_t)5ULL)));
                                if (!t164) {
                                    goto gm_lb11;
                                }
                            }
                            {
                                gm_tlehlk3mrhb8h t165 = GM_LD(gm_tlehlk3mrhb8h, ((uint8_t *)&F.l8));
                                uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&t165) + 0));
                                uint8_t t167 = (uint8_t)(!(t166 == ((uint8_t)27ULL)));
                                if (!t167) {
                                    goto gm_lb11;
                                }
                            }
                            void * t168 = gm_l0;
                            void * t169 = GM_LD(void *, (((uint8_t *)t168) + 384));
                            void * t170 = (void *)(((uint8_t *)t169) + 8);
                            gm_t88rcucg1b7uk t171 = gm_l6;
                            uint8_t t172 = gm_f_is_vector_gkq6b88(t170, GM_CONV(gm_csguankko4lmhd, t171));
                            uint8_t t173 = (uint8_t)!t172;
                            if (!t173) {
                                goto gm_lb11;
                            }
                            {
                                {
                                    uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                    uint8_t t175 = (uint8_t)(t174 == ((uint8_t)24ULL));
                                    if (!t175) {
                                        goto gm_lb13;
                                    }
                                    gm_l31 = ((uint8_t)0);
                                    goto gm_lb12;
                                }
gm_lb13:;
                                {
                                    gm_l31 = ((uint8_t)1);
                                    goto gm_lb12;
                                }
gm_lb14:;
                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 136, 109);
                            }
gm_lb12:;
                            uint8_t t176 = gm_l31;
                            if (!t176) {
                                goto gm_lb11;
                            }
                            gm_ts6oqppjh0ba3 t177 = gm_l1;
                            uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&t177) + 0));
                            uint8_t t179 = (uint8_t)((t178 == ((uint8_t)20ULL)));
                            gm_ts6oqppjh0ba3 t180;
                            GM_ST(uint8_t, (uint8_t *)&t180 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t180 + 0), ((uint8_t)20ULL));
                            if (t179) {
                                gm_b16_8 t181;
                                GM_ST(void *, (uint8_t *)&t181, (void *)(gm_s920dpvvv6cej));
                                GM_ST(uintptr_t, (uint8_t *)&t181 + 8, (uintptr_t)(3));
                                gm_l9 = t181;
                            } else {
                                gm_b16_8 t182;
                                GM_ST(void *, (uint8_t *)&t182, (void *)(gm_spi47lg4tr80j));
                                GM_ST(uintptr_t, (uint8_t *)&t182 + 8, (uintptr_t)(2));
                                gm_l9 = t182;
                            }
                            {
                                void * t183 = gm_l0;
                                void * t184 = gm_l2;
                                gm_tl874t2atnlh3 t185 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t184) + 72));
                                gm_b16_8 t186 = gm_l9;
                                void * t187 = gm_l0;
                                gm_t88rcucg1b7uk t188 = gm_l6;
                                gm_b16_8 t189 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t187, t188);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t190;
                                GM_ST(gm_b16_8, ((uint8_t *)&t190 + 0), t186);
                                GM_ST(gm_b16_8, ((uint8_t *)&t190 + 16), t189);
                                gm_b16_8 t191 = gm_f_format_aku4vu2_sso7d0d((void *)NULL, cx, NULL, &t190);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&t191));
                                gm_b0_1 t193 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t183, t185, t192);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t194 = gm_l0;
                            void * t195 = gm_l3;
                            gm_tkn42u7na3t81 t196;
                            memset(&t196, 0, sizeof t196);
                            void * t197 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t194, t195, t196);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t198 = gm_l0;
                            void * t199 = GM_LD(void *, (((uint8_t *)t198) + 384));
                            gm_tl874t2atnlh3 t200 = gm_l4;
                            void * t201 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t199, t200);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t201;
                            goto gm_fret;
                        }
gm_lb11:;
                    }
gm_lb10:;
                    void * t202 = gm_l0;
                    void * t203 = gm_l2;
                    void * t204 = gm_f_expect_bool_cdo5g1q_sso7d0d((void *)NULL, cx, NULL, t202, t203);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t204;
                    void * t205 = gm_l0;
                    void * t206 = gm_l3;
                    void * t207 = gm_l5;
                    gm_t88rcucg1b7uk t208 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t207);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tkn42u7na3t81 t209;
                    GM_ST(uint8_t, (uint8_t *)&t209 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t209 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t209), t208);
                    ((uint8_t *)&t209)[4] = 1;
                    void * t210 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t205, t206, t209);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t210;
                    {
                        {
                            {
                                gm_tlehlk3mrhb8h t211 = GM_LD(gm_tlehlk3mrhb8h, ((uint8_t *)&F.l8));
                                uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&t211) + 0));
                                uint8_t t213 = (uint8_t)((t212 == ((uint8_t)4ULL)));
                                if (!t213) {
                                    goto gm_lb16;
                                }
                            }
                            {
                                void * t214 = gm_l0;
                                void * t215 = GM_LD(void *, (((uint8_t *)t214) + 384));
                                void * t216 = (void *)(((uint8_t *)t215) + 8);
                                void * t217 = gm_l0;
                                void * t218 = (void *)(((uint8_t *)t217) + 440);
                                void * t219 = gm_l0;
                                void * t220 = GM_LD(void *, (((uint8_t *)t219) + 384));
                                void * t221 = gm_l11;
                                gm_t88rcucg1b7uk t222 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t221));
                                gm_t88rcucg1b7uk t223 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t218, t220, t222);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_kind_jcnt4hm((void *)&gm_l33, t216, GM_CONV(gm_csguankko4lmhd, t223));
                            }
                            {
                                {
                                    uint8_t t224 = GM_LD(uint8_t, (((uint8_t *)&gm_l33) + 0));
                                    uint8_t t225 = (uint8_t)(t224 == ((uint8_t)13ULL));
                                    if (!t225) {
                                        goto gm_lb18;
                                    }
                                    gm_l32 = ((uint8_t)1);
                                    goto gm_lb17;
                                }
gm_lb18:;
                                {
                                    uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)&gm_l33) + 0));
                                    uint8_t t227 = (uint8_t)(t226 == ((uint8_t)14ULL));
                                    if (!t227) {
                                        goto gm_lb19;
                                    }
                                    gm_l32 = ((uint8_t)1);
                                    goto gm_lb17;
                                }
gm_lb19:;
                                {
                                    gm_l32 = ((uint8_t)0);
                                    goto gm_lb17;
                                }
gm_lb20:;
                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 145, 32);
                            }
gm_lb17:;
                            uint8_t t228 = gm_l32;
                            if (!t228) {
                                goto gm_lb16;
                            }
                            gm_ts6oqppjh0ba3 t229 = gm_l1;
                            uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)&t229) + 0));
                            uint8_t t231 = (uint8_t)((t230 == ((uint8_t)20ULL)));
                            gm_ts6oqppjh0ba3 t232;
                            GM_ST(uint8_t, (uint8_t *)&t232 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t232 + 0), ((uint8_t)20ULL));
                            if (t231) {
                                gm_b16_8 t233;
                                GM_ST(void *, (uint8_t *)&t233, (void *)(gm_s920dpvvv6cej));
                                GM_ST(uintptr_t, (uint8_t *)&t233 + 8, (uintptr_t)(3));
                                gm_l12 = t233;
                            } else {
                                gm_b16_8 t234;
                                GM_ST(void *, (uint8_t *)&t234, (void *)(gm_spi47lg4tr80j));
                                GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(2));
                                gm_l12 = t234;
                            }
                            {
                                void * t235 = gm_l3;
                                gm_tl874t2atnlh3 t236 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t235) + 80));
                                gm_b16_8 t237 = gm_l12;
                                void * t238 = gm_l0;
                                void * t239 = gm_l11;
                                gm_t88rcucg1b7uk t240 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t239));
                                gm_b16_8 t241 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t238, t240);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t242;
                                GM_ST(gm_b16_8, ((uint8_t *)&t242 + 0), t237);
                                GM_ST(gm_b16_8, ((uint8_t *)&t242 + 16), t241);
                                gm_b16_8 t243 = gm_f_format_v8tq09p_sso7d0d((void *)NULL, cx, NULL, &t242);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t244 = GM_LD(gm_b16_8, ((uint8_t *)&t243));
                                gm_t4gut2c9fj1kt t245;
                                gm_f_error_s6hn871_sso7d0d((void *)&t245, (void *)NULL, cx, NULL, t236, t244);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l13 = t245;
                            }
                            gm_ts6oqppjh0ba3 t246 = gm_l1;
                            uint8_t t247 = GM_LD(uint8_t, (((uint8_t *)&t246) + 0));
                            uint8_t t248 = (uint8_t)((t247 == ((uint8_t)20ULL)));
                            gm_ts6oqppjh0ba3 t249;
                            GM_ST(uint8_t, (uint8_t *)&t249 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t249 + 0), ((uint8_t)20ULL));
                            if (t248) {
                                void * t250 = (void *)((uint8_t *)&F.l13);
                                gm_b16_8 t251;
                                GM_ST(void *, (uint8_t *)&t251, (void *)(gm_s1k6hjlk39gcr));
                                GM_ST(uintptr_t, (uint8_t *)&t251 + 8, (uintptr_t)(76));
                                gm_b0_1 t252 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t250, t251);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t253 = gm_l0;
                                void * t254 = GM_LD(void *, (((uint8_t *)t253) + 384));
                                gm_b0_1 t255 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t254, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l13)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t256 = gm_l0;
                            void * t257 = GM_LD(void *, (((uint8_t *)t256) + 384));
                            gm_tl874t2atnlh3 t258 = gm_l4;
                            void * t259 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t257, t258);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t259;
                            goto gm_fret;
                        }
gm_lb16:;
                    }
gm_lb15:;
                    void * t260 = gm_l0;
                    void * t261 = gm_l11;
                    void * t262 = gm_f_expect_bool_cdo5g1q_sso7d0d((void *)NULL, cx, NULL, t260, t261);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t262;
                    {
                        void * t263 = gm_l5;
                        gm_t88rcucg1b7uk t264 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t263);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_ts6oqppjh0ba3 t265 = gm_l1;
                        uint8_t t266 = GM_LD(uint8_t, (((uint8_t *)&t265) + 0));
                        uint8_t t267 = (uint8_t)((t266 == ((uint8_t)20ULL)));
                        void * t268 = gm_l10;
                        void * t269 = gm_l11;
                        gm_ta612fil812pm t270;
                        GM_ST(uint8_t, (uint8_t *)&t270 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t270 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t270 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t270 + 0), t267);
                        GM_ST(void *, ((uint8_t *)&t270 + 8), t268);
                        GM_ST(void *, ((uint8_t *)&t270 + 16), t269);
                        gm_tl874t2atnlh3 t271 = gm_l4;
                        gm_ts6oqppjh0ba3 t272;
                        GM_ST(uint8_t, (uint8_t *)&t272 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t272 + 0), ((uint8_t)20ULL));
                        gm_t2utdmquh0c0o t273;
                        memset(&t273, 0, sizeof t273);
                        GM_ST(uint8_t, ((uint8_t *)&t273 + 0), ((uint8_t)32ULL));
                        GM_ST(gm_ta612fil812pm, ((uint8_t *)&t273 + 8), t270);
                        void * t274 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t264, &t273, t271);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l30 = t274;
                    }
                    goto gm_lb5;
                }
gm_lb6:;
            }
            {
                {
                    {
                        {
                            uint8_t t275 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t276 = (uint8_t)(t275 == ((uint8_t)12ULL));
                            if (!t276) {
                                goto gm_lb23;
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                        {
                            uint8_t t277 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t278 = (uint8_t)(t277 == ((uint8_t)13ULL));
                            if (!t278) {
                                goto gm_lb24;
                            }
                            goto gm_lb22;
                        }
gm_lb24:;
                        goto gm_lb21;
                    }
gm_lb22:;
                    {
                        {
                            {
                                void * t279 = gm_l0;
                                void * t280 = gm_l3;
                                void * t281 = gm_l2;
                                gm_t88rcucg1b7uk t282 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t281));
                                gm_f_is_pattern_operand_p51tban_sso7d0d((void *)&gm_l34, (void *)NULL, cx, NULL, t279, t280, t282);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t283 = (uint8_t)((((uint8_t *)&gm_l34))[64] != 0);
                            if (!t283) {
                                goto gm_lb26;
                            }
                            {
                                memmove(((uint8_t *)&F.l14), ((uint8_t *)&gm_l34), 64);
                            }
                            void * t284 = gm_l0;
                            void * t285 = gm_l2;
                            void * t286 = (void *)((uint8_t *)&F.l14);
                            gm_ts6oqppjh0ba3 t287 = gm_l1;
                            uint8_t t288 = GM_LD(uint8_t, (((uint8_t *)&t287) + 0));
                            uint8_t t289 = (uint8_t)((t288 == ((uint8_t)13ULL)));
                            gm_tl874t2atnlh3 t290 = gm_l4;
                            gm_ts6oqppjh0ba3 t291;
                            GM_ST(uint8_t, (uint8_t *)&t291 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t291 + 0), ((uint8_t)13ULL));
                            void * t292 = gm_f_is_pattern_test_kdd7cfh_sso7d0d((void *)NULL, cx, NULL, t284, t285, t286, t289, t290);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t292;
                            goto gm_fret;
                        }
gm_lb26:;
                    }
gm_lb25:;
                    void * t293 = gm_l0;
                    void * t294 = gm_l3;
                    void * t295 = gm_l2;
                    gm_t88rcucg1b7uk t296 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t295));
                    gm_tkn42u7na3t81 t297;
                    GM_ST(uint8_t, (uint8_t *)&t297 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t297 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t297), t296);
                    ((uint8_t *)&t297)[4] = 1;
                    void * t298 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t293, t294, t297);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t298;
                    {
                        {
                            {
                                void * t299 = gm_l0;
                                void * t300 = gm_l2;
                                gm_f_soa_of_jufdcj2_sso7d0d((void *)&gm_l35, (void *)NULL, cx, NULL, t299, t300);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t301 = (uint8_t)((((uint8_t *)&gm_l35))[32] != 0);
                            if (!t301) {
                                goto gm_lb28;
                            }
                            {
                                memmove(((uint8_t *)&gm_l16), ((uint8_t *)&gm_l35), 32);
                            }
                            {
                                {
                                    {
                                        void * t302 = gm_l0;
                                        void * t303 = gm_l15;
                                        gm_f_soa_of_jufdcj2_sso7d0d((void *)&gm_l36, (void *)NULL, cx, NULL, t302, t303);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t304 = (uint8_t)((((uint8_t *)&gm_l36))[32] != 0);
                                    if (!t304) {
                                        goto gm_lb30;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l17), ((uint8_t *)&gm_l36), 32);
                                    }
                                    {
                                        {
                                            {
                                                {
                                                    uint8_t t305 = (uint8_t)(((((uint8_t *)&gm_l16) + 8))[8] != 0);
                                                    if (t305) {
                                                        goto gm_lb34;
                                                    }
                                                    gm_l37 = ((uint8_t)1);
                                                    goto gm_lb33;
                                                }
gm_lb34:;
                                                {
                                                    gm_l37 = ((uint8_t)0);
                                                    goto gm_lb33;
                                                }
gm_lb35:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 161, 24);
                                            }
gm_lb33:;
                                            uint8_t t306 = gm_l37;
                                            if (!t306) {
                                                goto gm_lb32;
                                            }
                                            {
                                                {
                                                    uint8_t t307 = (uint8_t)(((((uint8_t *)&gm_l17) + 8))[8] != 0);
                                                    if (t307) {
                                                        goto gm_lb37;
                                                    }
                                                    gm_l38 = ((uint8_t)1);
                                                    goto gm_lb36;
                                                }
gm_lb37:;
                                                {
                                                    gm_l38 = ((uint8_t)0);
                                                    goto gm_lb36;
                                                }
gm_lb38:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 161, 43);
                                            }
gm_lb36:;
                                            uint8_t t308 = gm_l38;
                                            if (!t308) {
                                                goto gm_lb32;
                                            }
                                            gm_t88rcucg1b7uk t309 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
                                            gm_t88rcucg1b7uk t310 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l16));
                                            uint8_t t311 = (gm_eq9m6mvtmgde(((uint8_t *)&t309), ((uint8_t *)&t310)));
                                            if (!t311) {
                                                goto gm_lb32;
                                            }
                                            void * t312 = gm_l0;
                                            void * t313 = gm_l2;
                                            void * t314 = gm_l15;
                                            uint8_t t315 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 24));
                                            if (t315) {
                                                memmove(((uint8_t *)&gm_l39), ((uint8_t *)&gm_l16), 32);
                                            } else {
                                                memmove(((uint8_t *)&gm_l39), ((uint8_t *)&gm_l17), 32);
                                            }
                                            gm_ts6oqppjh0ba3 t316 = gm_l1;
                                            uint8_t t317 = GM_LD(uint8_t, (((uint8_t *)&t316) + 0));
                                            uint8_t t318 = (uint8_t)((t317 == ((uint8_t)13ULL)));
                                            gm_tl874t2atnlh3 t319 = gm_l4;
                                            gm_ts6oqppjh0ba3 t320;
                                            GM_ST(uint8_t, (uint8_t *)&t320 + 1, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t320 + 0), ((uint8_t)13ULL));
                                            void * t321 = gm_f_soa_eq_ho8ji9t_sso7d0d((void *)NULL, cx, NULL, t312, t313, t314, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l39)), t318, t319);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.ret = t321;
                                            goto gm_fret;
                                        }
gm_lb32:;
                                    }
gm_lb31:;
                                    goto gm_lb29;
                                }
gm_lb30:;
                            }
gm_lb29:;
                            goto gm_lb27;
                        }
gm_lb28:;
                    }
gm_lb27:;
                    void * t322 = gm_l0;
                    void * t323 = gm_l2;
                    void * t324 = gm_l15;
                    gm_tl874t2atnlh3 t325 = gm_l4;
                    gm_t3mf58gv9kf3n t326 = gm_f_equalize_ni1r5ra_sso7d0d((void *)NULL, cx, NULL, t322, t323, t324, t325);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t326;
                    {
                        void * t327 = gm_l5;
                        gm_t88rcucg1b7uk t328 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t327);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t329 = GM_LD(void *, ((uint8_t *)&gm_l18));
                        void * t330 = GM_LD(void *, (((uint8_t *)&gm_l18) + 8));
                        gm_ts6oqppjh0ba3 t331 = gm_l1;
                        uint8_t t332 = GM_LD(uint8_t, (((uint8_t *)&t331) + 0));
                        uint8_t t333 = (uint8_t)((t332 == ((uint8_t)13ULL)));
                        gm_tlcl4u558l6p5 t334;
                        GM_ST(uint8_t, (uint8_t *)&t334 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t334 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t334 + 20, 0);
                        GM_ST(void *, ((uint8_t *)&t334 + 0), t329);
                        GM_ST(void *, ((uint8_t *)&t334 + 8), t330);
                        GM_ST(uint8_t, ((uint8_t *)&t334 + 16), t333);
                        gm_tl874t2atnlh3 t335 = gm_l4;
                        gm_ts6oqppjh0ba3 t336;
                        GM_ST(uint8_t, (uint8_t *)&t336 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t336 + 0), ((uint8_t)13ULL));
                        gm_t2utdmquh0c0o t337;
                        memset(&t337, 0, sizeof t337);
                        GM_ST(uint8_t, ((uint8_t *)&t337 + 0), ((uint8_t)44ULL));
                        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t337 + 8), t334);
                        void * t338 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t328, &t337, t335);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l30 = t338;
                    }
                    goto gm_lb5;
                }
gm_lb21:;
            }
            {
                {
                    {
                        {
                            uint8_t t339 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t340 = (uint8_t)(t339 == ((uint8_t)16ULL));
                            if (!t340) {
                                goto gm_lb41;
                            }
                            goto gm_lb40;
                        }
gm_lb41:;
                        {
                            uint8_t t341 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t342 = (uint8_t)(t341 == ((uint8_t)17ULL));
                            if (!t342) {
                                goto gm_lb42;
                            }
                            goto gm_lb40;
                        }
gm_lb42:;
                        {
                            uint8_t t343 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t344 = (uint8_t)(t343 == ((uint8_t)18ULL));
                            if (!t344) {
                                goto gm_lb43;
                            }
                            goto gm_lb40;
                        }
gm_lb43:;
                        {
                            uint8_t t345 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t346 = (uint8_t)(t345 == ((uint8_t)19ULL));
                            if (!t346) {
                                goto gm_lb44;
                            }
                            goto gm_lb40;
                        }
gm_lb44:;
                        goto gm_lb39;
                    }
gm_lb40:;
                    void * t347 = gm_l0;
                    void * t348 = gm_l3;
                    void * t349 = gm_l2;
                    gm_t88rcucg1b7uk t350 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t349));
                    gm_tkn42u7na3t81 t351;
                    GM_ST(uint8_t, (uint8_t *)&t351 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t351 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t351), t350);
                    ((uint8_t *)&t351)[4] = 1;
                    void * t352 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t347, t348, t351);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t352;
                    void * t353 = gm_l0;
                    void * t354 = gm_l2;
                    gm_t88rcucg1b7uk t355 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t354));
                    void * t356 = gm_l19;
                    gm_t88rcucg1b7uk t357 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t356));
                    gm_tl874t2atnlh3 t358 = gm_l4;
                    gm_b16_8 t359;
                    GM_ST(void *, (uint8_t *)&t359, (void *)(gm_sie1pq1m4mo8b));
                    GM_ST(uintptr_t, (uint8_t *)&t359 + 8, (uintptr_t)(28));
                    gm_t88rcucg1b7uk t360 = gm_f_unify_operands_5sp7j1j_sso7d0d((void *)NULL, cx, NULL, t353, t355, t357, t358, t359);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l20 = t360;
                    {
                        void * t361 = gm_l0;
                        void * t362 = (void *)(((uint8_t *)t361) + 536);
                        gm_t88rcucg1b7uk t363 = gm_l20;
                        gm_tl874t2atnlh3 t364 = gm_l4;
                        gm_t2i8ne5ibd7v4 t365;
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t365 + 0), t363);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t365 + 4), t364);
                        gm_tpm220j5qhjke t366;
                        GM_ST(uint8_t, (uint8_t *)&t366 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t366 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t366 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t366 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&t366 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t366 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t366 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t2i8ne5ibd7v4, ((uint8_t *)&t366 + 8), t365);
                        gm_b0_1 t367 = gm_f_push_7koe9lk_sso7d0d((void *)NULL, cx, NULL, t362, &t366);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t368 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t369 = (uint8_t)(t368 == ((uint8_t)16ULL));
                            if (!t369) {
                                goto gm_lb46;
                            }
                            gm_ts6oqppjh0ba3 t370;
                            GM_ST(uint8_t, (uint8_t *)&t370 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t370 + 0), ((uint8_t)10ULL));
                            gm_l21 = t370;
                            goto gm_lb45;
                        }
gm_lb46:;
                        {
                            uint8_t t371 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t372 = (uint8_t)(t371 == ((uint8_t)17ULL));
                            if (!t372) {
                                goto gm_lb47;
                            }
                            gm_ts6oqppjh0ba3 t373;
                            GM_ST(uint8_t, (uint8_t *)&t373 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t373 + 0), ((uint8_t)11ULL));
                            gm_l21 = t373;
                            goto gm_lb45;
                        }
gm_lb47:;
                        {
                            uint8_t t374 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t375 = (uint8_t)(t374 == ((uint8_t)18ULL));
                            if (!t375) {
                                goto gm_lb48;
                            }
                            gm_ts6oqppjh0ba3 t376;
                            GM_ST(uint8_t, (uint8_t *)&t376 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t376 + 0), ((uint8_t)12ULL));
                            gm_l21 = t376;
                            goto gm_lb45;
                        }
gm_lb48:;
                        {
                            gm_ts6oqppjh0ba3 t377;
                            GM_ST(uint8_t, (uint8_t *)&t377 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t377 + 0), ((uint8_t)13ULL));
                            gm_l21 = t377;
                            goto gm_lb45;
                        }
gm_lb49:;
                        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 173, 30);
                    }
gm_lb45:;
                    {
                        void * t378 = gm_l5;
                        gm_t88rcucg1b7uk t379 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t378);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_ts6oqppjh0ba3 t380 = gm_l21;
                        void * t381 = gm_l2;
                        void * t382 = gm_l19;
                        gm_trl9d7m1k5lbd t383;
                        GM_ST(uint16_t, (uint8_t *)&t383 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t383 + 4, 0);
                        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t383 + 0), t380);
                        GM_ST(void *, ((uint8_t *)&t383 + 8), t381);
                        GM_ST(void *, ((uint8_t *)&t383 + 16), t382);
                        gm_tl874t2atnlh3 t384 = gm_l4;
                        gm_t2utdmquh0c0o t385;
                        memset(&t385, 0, sizeof t385);
                        GM_ST(uint8_t, ((uint8_t *)&t385 + 0), ((uint8_t)31ULL));
                        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t385 + 8), t383);
                        void * t386 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t379, &t385, t384);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l30 = t386;
                    }
                    goto gm_lb5;
                }
gm_lb39:;
            }
            {
                {
                    {
                        {
                            uint8_t t387 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t388 = (uint8_t)(t387 == ((uint8_t)3ULL));
                            if (!t388) {
                                goto gm_lb52;
                            }
                            goto gm_lb51;
                        }
gm_lb52:;
                        {
                            uint8_t t389 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t390 = (uint8_t)(t389 == ((uint8_t)6ULL));
                            if (!t390) {
                                goto gm_lb53;
                            }
                            goto gm_lb51;
                        }
gm_lb53:;
                        goto gm_lb50;
                    }
gm_lb51:;
                    void * t391 = gm_l0;
                    void * t392 = gm_l3;
                    gm_tkn42u7na3t81 t393;
                    memset(&t393, 0, sizeof t393);
                    void * t394 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t391, t392, t393);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t394;
                    {
                        {
                            void * t395 = gm_l0;
                            void * t396 = (void *)(((uint8_t *)t395) + 440);
                            void * t397 = gm_l5;
                            void * t398 = gm_l22;
                            gm_t88rcucg1b7uk t399 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t398));
                            gm_t9qkh0rsooc8d t400;
                            GM_ST(uint8_t, ((uint8_t *)&t400 + 0), ((uint8_t)1ULL));
                            uint8_t t401 = gm_f_require_unsigned_0fhlknt_sso7d0d((void *)NULL, cx, NULL, t396, t397, t399, t400);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t402 = (uint8_t)!t401;
                            if (!t402) {
                                goto gm_lb55;
                            }
                            void * t403 = gm_l5;
                            void * t404 = gm_l22;
                            gm_t88rcucg1b7uk t405 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t404));
                            uint8_t t406 = gm_f_is_error_8k27gd1(t403, GM_CONV(gm_csguankko4lmhd, t405));
                            uint8_t t407 = (uint8_t)!t406;
                            if (!t407) {
                                goto gm_lb55;
                            }
                            void * t408 = gm_l0;
                            void * t409 = (void *)(((uint8_t *)t408) + 440);
                            void * t410 = gm_l0;
                            void * t411 = GM_LD(void *, (((uint8_t *)t410) + 384));
                            void * t412 = gm_l22;
                            gm_t88rcucg1b7uk t413 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t412));
                            gm_t88rcucg1b7uk t414 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t409, t411, t413);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l23 = t414;
                            void * t415 = gm_l0;
                            void * t416 = gm_l22;
                            gm_tl874t2atnlh3 t417 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t416) + 72));
                            void * t418 = gm_l0;
                            gm_t88rcucg1b7uk t419 = gm_l23;
                            gm_b16_8 t420 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t418, t419);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t421;
                            GM_ST(gm_b16_8, ((uint8_t *)&t421 + 0), t420);
                            gm_b16_8 t422 = gm_f_format_pdashts_sso7d0d((void *)NULL, cx, NULL, t421);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t423 = GM_LD(gm_b16_8, ((uint8_t *)&t422));
                            gm_b0_1 t424 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t415, t417, t423);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb54;
                        }
gm_lb55:;
                    }
gm_lb54:;
                    {
                        {
                            gm_ts6oqppjh0ba3 t425 = gm_l1;
                            gm_t9qkh0rsooc8d t426;
                            GM_ST(uint8_t, ((uint8_t *)&t426 + 0), ((uint8_t)3ULL));
                            uint8_t t427 = GM_LD(uint8_t, (((uint8_t *)&t425) + 0));
                            uint8_t t428 = (uint8_t)(t427 == ((uint8_t)3ULL));
                            if (t428) {
                                gm_t9qkh0rsooc8d t429 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t425) + 1));
                                t428 = (uint8_t)gm_eqehhdtpeti1(((uint8_t *)&t429), ((uint8_t *)&t426));
                            }
                            uint8_t t430 = (uint8_t)(t428);
                            if (!t430) {
                                goto gm_lb57;
                            }
                            void * t431 = gm_l0;
                            void * t432 = gm_l2;
                            void * t433 = gm_l2;
                            gm_ts6oqppjh0ba3 t434;
                            GM_ST(uint8_t, ((uint8_t *)&t434 + 0), ((uint8_t)3ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t434 + 1), t426);
                            uint8_t t435 = gm_f_has_optional_operand_279ro7i_sso7d0d((void *)NULL, cx, NULL, t431, t432, t433);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            if (!t435) {
                                goto gm_lb57;
                            }
                            void * t436 = gm_l0;
                            gm_ts6oqppjh0ba3 t437 = gm_l1;
                            void * t438 = gm_l2;
                            void * t439 = gm_l22;
                            gm_tl874t2atnlh3 t440 = gm_l4;
                            void * t441 = gm_f_chained_opt_op_nnt3ijn_sso7d0d((void *)NULL, cx, NULL, t436, t437, t438, t439, t440);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t441;
                            goto gm_fret;
                        }
gm_lb57:;
                    }
gm_lb56:;
                    {
                        void * t442 = gm_l0;
                        void * t443 = (void *)(((uint8_t *)t442) + 536);
                        void * t444 = gm_l2;
                        gm_t88rcucg1b7uk t445 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t444));
                        gm_tl874t2atnlh3 t446 = gm_l4;
                        gm_ts6oqppjh0ba3 t447 = gm_l1;
                        gm_b16_8 t448 = gm_f_binop_text_0ljfc0r(t447);
                        gm_t91vm1g0k2rpm t449;
                        GM_ST(uint16_t, (uint8_t *)&t449 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&t449 + 36, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t449 + 0), t445);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t449 + 4), t446);
                        GM_ST(gm_b16_8, ((uint8_t *)&t449 + 16), t448);
                        GM_ST(uint8_t, ((uint8_t *)&t449 + 32), ((uint8_t)1));
                        GM_ST(uint8_t, ((uint8_t *)&t449 + 33), ((uint8_t)0));
                        gm_tpm220j5qhjke t450;
                        GM_ST(uint8_t, (uint8_t *)&t450 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t450 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t450 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t450 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t450 + 8), t449);
                        gm_b0_1 t451 = gm_f_push_7koe9lk_sso7d0d((void *)NULL, cx, NULL, t443, &t450);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t452 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t453 = (uint8_t)(t452 == ((uint8_t)3ULL));
                            if (!t453) {
                                goto gm_lb59;
                            }
                            gm_t9qkh0rsooc8d t454 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                            gm_l24 = t454;
                            gm_t9qkh0rsooc8d t455 = gm_l24;
                            gm_ts6oqppjh0ba3 t456;
                            GM_ST(uint8_t, ((uint8_t *)&t456 + 0), ((uint8_t)3ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t456 + 1), t455);
                            gm_l25 = t456;
                            goto gm_lb58;
                        }
gm_lb59:;
                        gm_ts6oqppjh0ba3 t457;
                        GM_ST(uint8_t, (uint8_t *)&t457 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t457 + 0), ((uint8_t)6ULL));
                        gm_l25 = t457;
                    }
gm_lb58:;
                    gm_ts6oqppjh0ba3 t458 = gm_l1;
                    gm_t9qkh0rsooc8d t459;
                    GM_ST(uint8_t, ((uint8_t *)&t459 + 0), ((uint8_t)3ULL));
                    uint8_t t460 = GM_LD(uint8_t, (((uint8_t *)&t458) + 0));
                    uint8_t t461 = (uint8_t)(t460 == ((uint8_t)3ULL));
                    if (t461) {
                        gm_t9qkh0rsooc8d t462 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t458) + 1));
                        t461 = (uint8_t)gm_eqehhdtpeti1(((uint8_t *)&t462), ((uint8_t *)&t459));
                    }
                    uint8_t t463 = (uint8_t)(t461);
                    gm_ts6oqppjh0ba3 t464;
                    GM_ST(uint8_t, ((uint8_t *)&t464 + 0), ((uint8_t)3ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t464 + 1), t459);
                    if (t463) {
                        void * t465 = gm_l5;
                        void * t466 = gm_l2;
                        gm_t88rcucg1b7uk t467 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t466));
                        gm_t88rcucg1b7uk t468 = gm_f_optional_rh6okj3_sso7d0d((void *)NULL, cx, NULL, t465, t467);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l26 = t468;
                    } else {
                        void * t469 = gm_l2;
                        gm_t88rcucg1b7uk t470 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t469));
                        gm_l26 = t470;
                    }
                    {
                        gm_t88rcucg1b7uk t471 = gm_l26;
                        gm_ts6oqppjh0ba3 t472 = gm_l25;
                        void * t473 = gm_l2;
                        void * t474 = gm_l22;
                        gm_trl9d7m1k5lbd t475;
                        GM_ST(uint16_t, (uint8_t *)&t475 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t475 + 4, 0);
                        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t475 + 0), t472);
                        GM_ST(void *, ((uint8_t *)&t475 + 8), t473);
                        GM_ST(void *, ((uint8_t *)&t475 + 16), t474);
                        gm_tl874t2atnlh3 t476 = gm_l4;
                        gm_t2utdmquh0c0o t477;
                        memset(&t477, 0, sizeof t477);
                        GM_ST(uint8_t, ((uint8_t *)&t477 + 0), ((uint8_t)31ULL));
                        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t477 + 8), t475);
                        void * t478 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t471, &t477, t476);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l30 = t478;
                    }
                    goto gm_lb5;
                }
gm_lb50:;
            }
            {
                {
                    {
                        {
                            uint8_t t479 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t480 = (uint8_t)(t479 == ((uint8_t)0ULL));
                            if (!t480) {
                                goto gm_lb62;
                            }
                            goto gm_lb61;
                        }
gm_lb62:;
                        {
                            uint8_t t481 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t482 = (uint8_t)(t481 == ((uint8_t)1ULL));
                            if (!t482) {
                                goto gm_lb63;
                            }
                            goto gm_lb61;
                        }
gm_lb63:;
                        {
                            uint8_t t483 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t484 = (uint8_t)(t483 == ((uint8_t)2ULL));
                            if (!t484) {
                                goto gm_lb64;
                            }
                            goto gm_lb61;
                        }
gm_lb64:;
                        {
                            uint8_t t485 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t486 = (uint8_t)(t485 == ((uint8_t)4ULL));
                            if (!t486) {
                                goto gm_lb65;
                            }
                            goto gm_lb61;
                        }
gm_lb65:;
                        {
                            uint8_t t487 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t488 = (uint8_t)(t487 == ((uint8_t)5ULL));
                            if (!t488) {
                                goto gm_lb66;
                            }
                            goto gm_lb61;
                        }
gm_lb66:;
                        {
                            uint8_t t489 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t490 = (uint8_t)(t489 == ((uint8_t)7ULL));
                            if (!t490) {
                                goto gm_lb67;
                            }
                            goto gm_lb61;
                        }
gm_lb67:;
                        {
                            uint8_t t491 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t492 = (uint8_t)(t491 == ((uint8_t)8ULL));
                            if (!t492) {
                                goto gm_lb68;
                            }
                            goto gm_lb61;
                        }
gm_lb68:;
                        {
                            uint8_t t493 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t494 = (uint8_t)(t493 == ((uint8_t)9ULL));
                            if (!t494) {
                                goto gm_lb69;
                            }
                            goto gm_lb61;
                        }
gm_lb69:;
                        goto gm_lb60;
                    }
gm_lb61:;
                    {
                        {
                            void * t495 = gm_l5;
                            gm_t88rcucg1b7uk t496 = gm_l6;
                            gm_f_kind_jcnt4hm((void *)&gm_l41, t495, GM_CONV(gm_csguankko4lmhd, t496));
                            {
                                {
                                    uint8_t t497 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                                    uint8_t t498 = (uint8_t)(t497 == ((uint8_t)9ULL));
                                    if (!t498) {
                                        goto gm_lb73;
                                    }
                                    gm_l40 = ((uint8_t)1);
                                    goto gm_lb72;
                                }
gm_lb73:;
                                {
                                    gm_l40 = ((uint8_t)0);
                                    goto gm_lb72;
                                }
gm_lb74:;
                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 194, 16);
                            }
gm_lb72:;
                            uint8_t t499 = gm_l40;
                            if (!t499) {
                                goto gm_lb71;
                            }
                            gm_ts6oqppjh0ba3 t500 = gm_l1;
                            gm_t9qkh0rsooc8d t501;
                            GM_ST(uint8_t, ((uint8_t *)&t501 + 0), ((uint8_t)0ULL));
                            gm_t9qkh0rsooc8d t502;
                            GM_ST(uint8_t, ((uint8_t *)&t502 + 0), ((uint8_t)0ULL));
                            gm_ts6oqppjh0ba3 t503;
                            GM_ST(uint8_t, ((uint8_t *)&t503 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t503 + 1), t501);
                            gm_ts6oqppjh0ba3 t504;
                            GM_ST(uint8_t, ((uint8_t *)&t504 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t504 + 1), t502);
                            gm_t9ldr1q5hn9fq t505;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t505 + 0), t503);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t505 + 2), t504);
                            uint8_t t506 = 0;
                            if (gm_eqbqb4gb1d92(((uint8_t *)&t505) + 0, ((uint8_t *)&t500))) t506 = 1;
                            if (gm_eqbqb4gb1d92(((uint8_t *)&t505) + 2, ((uint8_t *)&t500))) t506 = 1;
                            uint8_t t507 = (uint8_t)(t506);
                            if (!t507) {
                                goto gm_lb71;
                            }
                            void * t508 = gm_l0;
                            gm_ts6oqppjh0ba3 t509 = gm_l1;
                            void * t510 = gm_l2;
                            void * t511 = gm_l3;
                            gm_tl874t2atnlh3 t512 = gm_l4;
                            void * t513 = gm_f_pointer_arith_abqsrkl_sso7d0d((void *)NULL, cx, NULL, t508, t509, t510, t511, t512);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t513;
                            goto gm_fret;
                        }
gm_lb71:;
                    }
gm_lb70:;
                    {
                        {
                            void * t514 = gm_l5;
                            gm_t88rcucg1b7uk t515 = gm_l6;
                            gm_f_kind_jcnt4hm((void *)&gm_l43, t514, GM_CONV(gm_csguankko4lmhd, t515));
                            {
                                {
                                    uint8_t t516 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                    uint8_t t517 = (uint8_t)(t516 == ((uint8_t)8ULL));
                                    if (!t517) {
                                        goto gm_lb78;
                                    }
                                    gm_l42 = ((uint8_t)1);
                                    goto gm_lb77;
                                }
gm_lb78:;
                                {
                                    uint8_t t518 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                    uint8_t t519 = (uint8_t)(t518 == ((uint8_t)7ULL));
                                    if (!t519) {
                                        goto gm_lb79;
                                    }
                                    gm_l42 = ((uint8_t)1);
                                    goto gm_lb77;
                                }
gm_lb79:;
                                {
                                    gm_l42 = ((uint8_t)0);
                                    goto gm_lb77;
                                }
gm_lb80:;
                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 195, 16);
                            }
gm_lb77:;
                            uint8_t t520 = gm_l42;
                            if (!t520) {
                                goto gm_lb76;
                            }
                            {
                                {
                                    uint8_t t521 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t522 = (uint8_t)(t521 == ((uint8_t)0ULL));
                                    if (!t522) {
                                        goto gm_lb82;
                                    }
                                    gm_l45 = ((uint8_t)1);
                                    goto gm_lb81;
                                }
gm_lb82:;
                                {
                                    gm_l45 = ((uint8_t)0);
                                    goto gm_lb81;
                                }
gm_lb83:;
                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 195, 56);
                            }
gm_lb81:;
                            uint8_t t523 = gm_l45;
                            if (t523) {
                                gm_l44 = ((uint8_t)1);
                            } else {
                                {
                                    {
                                        uint8_t t524 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                        uint8_t t525 = (uint8_t)(t524 == ((uint8_t)1ULL));
                                        if (!t525) {
                                            goto gm_lb85;
                                        }
                                        gm_l46 = ((uint8_t)1);
                                        goto gm_lb84;
                                    }
gm_lb85:;
                                    {
                                        gm_l46 = ((uint8_t)0);
                                        goto gm_lb84;
                                    }
gm_lb86:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 195, 73);
                                }
gm_lb84:;
                                uint8_t t526 = gm_l46;
                                gm_l44 = t526;
                            }
                            uint8_t t527 = gm_l44;
                            if (!t527) {
                                goto gm_lb76;
                            }
                            void * t528 = gm_l0;
                            void * t529 = gm_l3;
                            gm_tkn42u7na3t81 t530;
                            memset(&t530, 0, sizeof t530);
                            void * t531 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t528, t529, t530);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t532 = gm_l0;
                            gm_tl874t2atnlh3 t533 = gm_l4;
                            void * t534 = gm_l0;
                            gm_t88rcucg1b7uk t535 = gm_l6;
                            gm_b16_8 t536 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t534, t535);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t537;
                            GM_ST(gm_b16_8, ((uint8_t *)&t537 + 0), t536);
                            gm_b16_8 t538 = gm_f_format_8oppoek_sso7d0d((void *)NULL, cx, NULL, t537);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t539 = GM_LD(gm_b16_8, ((uint8_t *)&t538));
                            gm_b0_1 t540 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t532, t533, t539);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t541 = gm_l0;
                            void * t542 = GM_LD(void *, (((uint8_t *)t541) + 384));
                            gm_tl874t2atnlh3 t543 = gm_l4;
                            void * t544 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t542, t543);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t544;
                            goto gm_fret;
                        }
gm_lb76:;
                    }
gm_lb75:;
                    void * t545 = gm_l2;
                    gm_t88rcucg1b7uk t546 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t545));
                    gm_l27 = t546;
                    gm_ts6oqppjh0ba3 t547 = gm_l1;
                    gm_t9qkh0rsooc8d t548;
                    GM_ST(uint8_t, ((uint8_t *)&t548 + 0), ((uint8_t)3ULL));
                    gm_t9qkh0rsooc8d t549;
                    GM_ST(uint8_t, ((uint8_t *)&t549 + 0), ((uint8_t)3ULL));
                    gm_t9qkh0rsooc8d t550;
                    GM_ST(uint8_t, ((uint8_t *)&t550 + 0), ((uint8_t)3ULL));
                    gm_ts6oqppjh0ba3 t551;
                    GM_ST(uint8_t, ((uint8_t *)&t551 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t551 + 1), t548);
                    gm_ts6oqppjh0ba3 t552;
                    GM_ST(uint8_t, ((uint8_t *)&t552 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t552 + 1), t549);
                    gm_ts6oqppjh0ba3 t553;
                    GM_ST(uint8_t, ((uint8_t *)&t553 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t553 + 1), t550);
                    gm_tl2e7spmb4osd t554;
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t554 + 0), t551);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t554 + 2), t552);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t554 + 4), t553);
                    uint8_t t555 = 0;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t554) + 0, ((uint8_t *)&t547))) t555 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t554) + 2, ((uint8_t *)&t547))) t555 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t554) + 4, ((uint8_t *)&t547))) t555 = 1;
                    uint8_t t556 = (uint8_t)(t555);
                    if (t556) {
                        {
                            {
                                void * t557 = gm_l5;
                                gm_t88rcucg1b7uk t558 = gm_l6;
                                gm_f_kind_jcnt4hm((void *)&gm_l47, t557, GM_CONV(gm_csguankko4lmhd, t558));
                                uint8_t t559 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 0));
                                uint8_t t560 = (uint8_t)(t559 == ((uint8_t)13ULL));
                                if (!t560) {
                                    goto gm_lb88;
                                }
                                gm_t88rcucg1b7uk t561 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l47) + 8));
                                gm_l28 = t561;
                                gm_t88rcucg1b7uk t562 = gm_l28;
                                gm_l27 = t562;
                                goto gm_lb87;
                            }
gm_lb88:;
                        }
gm_lb87:;
                    }
                    void * t563 = gm_l0;
                    void * t564 = gm_l3;
                    gm_t88rcucg1b7uk t565 = gm_l27;
                    gm_tkn42u7na3t81 t566;
                    GM_ST(uint8_t, (uint8_t *)&t566 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t566 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t566), t565);
                    ((uint8_t *)&t566)[4] = 1;
                    void * t567 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t563, t564, t566);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t567;
                    void * t568 = gm_l0;
                    void * t569 = gm_l29;
                    gm_t88rcucg1b7uk t570 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t569));
                    uint8_t t571 = gm_f_is_compound_number_kbipjl5_sso7d0d((void *)NULL, cx, NULL, t568, t570);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t571) {
                        void * t572 = gm_l0;
                        gm_ts6oqppjh0ba3 t573 = gm_l1;
                        void * t574 = gm_l2;
                        void * t575 = gm_l29;
                        gm_tl874t2atnlh3 t576 = gm_l4;
                        void * t577 = gm_f_compound_number_binary_p7eerjs_sso7d0d((void *)NULL, cx, NULL, t572, t573, t574, t575, t576);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t577;
                        goto gm_fret;
                    }
                    void * t578 = gm_l0;
                    gm_ts6oqppjh0ba3 t579 = gm_l1;
                    void * t580 = gm_l2;
                    void * t581 = gm_l29;
                    gm_tl874t2atnlh3 t582 = gm_l4;
                    void * t583 = gm_f_arith_op_hsstk43_sso7d0d((void *)NULL, cx, NULL, t578, t579, t580, t581, t582);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l30 = t583;
                    goto gm_lb5;
                }
gm_lb60:;
            }
            {
                {
                    {
                        {
                            uint8_t t584 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t585 = (uint8_t)(t584 == ((uint8_t)14ULL));
                            if (!t585) {
                                goto gm_lb91;
                            }
                            goto gm_lb90;
                        }
gm_lb91:;
                        {
                            uint8_t t586 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t587 = (uint8_t)(t586 == ((uint8_t)15ULL));
                            if (!t587) {
                                goto gm_lb92;
                            }
                            goto gm_lb90;
                        }
gm_lb92:;
                        goto gm_lb89;
                    }
gm_lb90:;
                    void * t588 = gm_l0;
                    void * t589 = gm_l2;
                    void * t590 = gm_l3;
                    gm_ts6oqppjh0ba3 t591 = gm_l1;
                    uint8_t t592 = GM_LD(uint8_t, (((uint8_t *)&t591) + 0));
                    uint8_t t593 = (uint8_t)((t592 == ((uint8_t)15ULL)));
                    gm_tl874t2atnlh3 t594 = gm_l4;
                    gm_ts6oqppjh0ba3 t595;
                    GM_ST(uint8_t, (uint8_t *)&t595 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t595 + 0), ((uint8_t)15ULL));
                    void * t596 = gm_f_in_expr_su8ofmp_sso7d0d((void *)NULL, cx, NULL, t588, t589, t590, t593, t594);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l30 = t596;
                    goto gm_lb5;
                }
gm_lb89:;
                {
                    {
                        {
                            uint8_t t597 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t598 = (uint8_t)(t597 == ((uint8_t)10ULL));
                            if (!t598) {
                                goto gm_lb95;
                            }
                            goto gm_lb94;
                        }
gm_lb95:;
                        {
                            uint8_t t599 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t600 = (uint8_t)(t599 == ((uint8_t)11ULL));
                            if (!t600) {
                                goto gm_lb96;
                            }
                            goto gm_lb94;
                        }
gm_lb96:;
                        goto gm_lb93;
                    }
gm_lb94:;
                    void * t601 = gm_l0;
                    gm_tl874t2atnlh3 t602 = gm_l4;
                    gm_b16_8 t603;
                    GM_ST(void *, (uint8_t *)&t603, (void *)(gm_sje5p1r4d76uk));
                    GM_ST(uintptr_t, (uint8_t *)&t603 + 8, (uintptr_t)(56));
                    gm_b0_1 t604 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t601, t602, t603);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t605 = gm_l0;
                    void * t606 = GM_LD(void *, (((uint8_t *)t605) + 384));
                    gm_tl874t2atnlh3 t607 = gm_l4;
                    void * t608 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t606, t607);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l30 = t608;
                    goto gm_lb5;
                }
gm_lb93:;
                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 131, 5);
            }
        }
gm_lb5:;
    }
    {
        void * t609 = gm_l30;
        F.ret = t609;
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
inline __attribute__((aligned(4))) void * gm_f_bits_convert_8rcef5o(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_bits_convert_8rcef5o F;
    void * gm_l0; /* v */
    gm_t88rcucg1b7uk gm_l1; /* to */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t88rcucg1b7uk t2 = gm_l1;
    void * t3 = gm_l0;
    gm_t15hmfia7l7vj t4;
    GM_ST(uint8_t, (uint8_t *)&t4 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t4 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t4 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t4 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)0ULL));
    gm_b16_8 t5 = gm_f_one_expr_q6kn0hn((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tljc3t68rn7vt t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
    GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    void * t7 = gm_l0;
    gm_tl874t2atnlh3 t8 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t7) + 72));
    gm_t2utdmquh0c0o t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 40, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 48, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 56, 0);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)34ULL));
    GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t9 + 8), t6);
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
inline __attribute__((aligned(4))) void * gm_f_bits_convert_8rcef5o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_bits_convert_8rcef5o F;
    void * gm_l0; /* v */
    gm_t88rcucg1b7uk gm_l1; /* to */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t88rcucg1b7uk t2 = gm_l1;
    void * t3 = gm_l0;
    gm_t15hmfia7l7vj t4;
    GM_ST(uint8_t, (uint8_t *)&t4 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t4 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t4 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t4 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)0ULL));
    gm_b16_8 t5 = gm_f_one_expr_q6kn0hn_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tljc3t68rn7vt t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
    GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    void * t7 = gm_l0;
    gm_tl874t2atnlh3 t8 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t7) + 72));
    gm_t2utdmquh0c0o t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 40, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 48, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 56, 0);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)34ULL));
    GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t9 + 8), t6);
    void * t10 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t2, &t9, t8);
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
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_operand_d1ppvrt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_bits_operand_d1ppvrt F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* op */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_t88rcucg1b7uk gm_l4; /* u */
    gm_tt4r691cqg1rd gm_l5; /* h */
    GM_STACK_CHECK(&F, 532u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tkn42u7na3t81 gm_l6;
    gm_thse1r6jqgtrb gm_l7;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_tkn42u7na3t81 t7 = gm_f_bits_struct_ty_l1kjtap(t5, GM_CONV(gm_csguankko4lmhd, t6));
    gm_l6 = t7;
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
    if (t8) {
        gm_t88rcucg1b7uk t9 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l6));
        gm_l4 = t9;
    } else {
        gm_tkn42u7na3t81 t10;
        memset(&t10, 0, sizeof t10);
        F.ret = t10;
        goto gm_fret;
    }
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 384));
    gm_t88rcucg1b7uk t13 = gm_l1;
    uint8_t t14 = gm_f_any_bits_valid_r8jue54(t12, GM_CONV(gm_csguankko4lmhd, t13));
    if (t14) {
        {
            {
                {
                    void * t15 = gm_l0;
                    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
                    gm_t88rcucg1b7uk t17 = gm_l1;
                    void * t18 = gm_l0;
                    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t18) + 392));
                    gm_f_hidden_inside_k60ikil((void *)&gm_l7, t16, GM_CONV(gm_csguankko4lmhd, t17), t19);
                }
                uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l7))[32] != 0);
                if (!t20) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l7), 32);
                }
                {
                    void * t21 = gm_l0;
                    gm_tl874t2atnlh3 t22 = gm_l3;
                    gm_b16_8 t23 = gm_l2;
                    void * t24 = gm_l0;
                    gm_t88rcucg1b7uk t25 = gm_l1;
                    gm_b16_8 t26 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t24, t25);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t27 = gm_l0;
                    void * t28 = GM_LD(void *, (((uint8_t *)t27) + 384));
                    gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                    gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l5));
                    gm_t9qkh0rsooc8d t31 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l5) + 24));
                    gm_b16_8 t32 = gm_f_hidden_message_48cfpan((void *)NULL, cx, NULL, t28, t29, t30, t31);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tfeab279c16rr t33;
                    GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t23);
                    GM_ST(gm_b16_8, ((uint8_t *)&t33 + 16), t26);
                    GM_ST(gm_b16_8, ((uint8_t *)&t33 + 32), t32);
                    gm_b16_8 t34 = gm_f_format_nr4fg5q((void *)NULL, cx, NULL, &t33);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
                    gm_b0_1 t36 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t21, t22, t35);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    } else {
        void * t37 = gm_l0;
        gm_tl874t2atnlh3 t38 = gm_l3;
        gm_b16_8 t39 = gm_l2;
        gm_tnpifv20irnph t40;
        GM_ST(gm_b16_8, ((uint8_t *)&t40 + 0), t39);
        gm_b16_8 t41 = gm_f_format_a612q5e((void *)NULL, cx, NULL, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
        gm_b0_1 t43 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t37, t38, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t88rcucg1b7uk t44 = gm_l4;
    gm_tkn42u7na3t81 t45;
    GM_ST(uint8_t, (uint8_t *)&t45 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t45 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t45), t44);
    ((uint8_t *)&t45)[4] = 1;
    F.ret = t45;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_operand_d1ppvrt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_bits_operand_d1ppvrt F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* op */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_t88rcucg1b7uk gm_l4; /* u */
    gm_tt4r691cqg1rd gm_l5; /* h */
    GM_STACK_CHECK(&F, 532u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tkn42u7na3t81 gm_l6;
    gm_thse1r6jqgtrb gm_l7;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_tkn42u7na3t81 t7 = gm_f_bits_struct_ty_l1kjtap(t5, GM_CONV(gm_csguankko4lmhd, t6));
    gm_l6 = t7;
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
    if (t8) {
        gm_t88rcucg1b7uk t9 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l6));
        gm_l4 = t9;
    } else {
        gm_tkn42u7na3t81 t10;
        memset(&t10, 0, sizeof t10);
        F.ret = t10;
        goto gm_fret;
    }
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 384));
    gm_t88rcucg1b7uk t13 = gm_l1;
    uint8_t t14 = gm_f_any_bits_valid_r8jue54(t12, GM_CONV(gm_csguankko4lmhd, t13));
    if (t14) {
        {
            {
                {
                    void * t15 = gm_l0;
                    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
                    gm_t88rcucg1b7uk t17 = gm_l1;
                    void * t18 = gm_l0;
                    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t18) + 392));
                    gm_f_hidden_inside_k60ikil((void *)&gm_l7, t16, GM_CONV(gm_csguankko4lmhd, t17), t19);
                }
                uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l7))[32] != 0);
                if (!t20) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l7), 32);
                }
                {
                    void * t21 = gm_l0;
                    gm_tl874t2atnlh3 t22 = gm_l3;
                    gm_b16_8 t23 = gm_l2;
                    void * t24 = gm_l0;
                    gm_t88rcucg1b7uk t25 = gm_l1;
                    gm_b16_8 t26 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t24, t25);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t27 = gm_l0;
                    void * t28 = GM_LD(void *, (((uint8_t *)t27) + 384));
                    gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                    gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l5));
                    gm_t9qkh0rsooc8d t31 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l5) + 24));
                    gm_b16_8 t32 = gm_f_hidden_message_48cfpan_sso7d0d((void *)NULL, cx, NULL, t28, t29, t30, t31);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tfeab279c16rr t33;
                    GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t23);
                    GM_ST(gm_b16_8, ((uint8_t *)&t33 + 16), t26);
                    GM_ST(gm_b16_8, ((uint8_t *)&t33 + 32), t32);
                    gm_b16_8 t34 = gm_f_format_nr4fg5q_sso7d0d((void *)NULL, cx, NULL, &t33);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
                    gm_b0_1 t36 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t21, t22, t35);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    } else {
        void * t37 = gm_l0;
        gm_tl874t2atnlh3 t38 = gm_l3;
        gm_b16_8 t39 = gm_l2;
        gm_tnpifv20irnph t40;
        GM_ST(gm_b16_8, ((uint8_t *)&t40 + 0), t39);
        gm_b16_8 t41 = gm_f_format_a612q5e_sso7d0d((void *)NULL, cx, NULL, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
        gm_b0_1 t43 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t37, t38, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t88rcucg1b7uk t44 = gm_l4;
    gm_tkn42u7na3t81 t45;
    GM_ST(uint8_t, (uint8_t *)&t45 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t45 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t45), t44);
    ((uint8_t *)&t45)[4] = 1;
    F.ret = t45;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_bits_padding_mask_d4bk9a4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_bits_padding_mask_d4bk9a4 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* fields */
    uint8_t gm_l3; /* padded */
    uint64_t gm_l5; /* off */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint32_t gm_l9; /* w */
    GM_STACK_CHECK(&F, 887u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l11;
    gm_t9805qtonbsag gm_l12;
    gm_tttf9il9dihkp gm_l13;
    gm_tttf9il9dihkp gm_l14;
    {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 384));
        gm_t88rcucg1b7uk t11 = gm_l1;
        gm_f_struct_fields_chqu3it((void *)&gm_l11, t10, GM_CONV(gm_csguankko4lmhd, t11));
    }
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
    if (t12) {
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
        gm_l2 = t13;
    } else {
        memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
        goto gm_fdone;
    }
    gm_l3 = ((uint8_t)0);
    {
        gm_f_zero_s25l990((void *)&F.l4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l5 = ((uint64_t)0ULL);
    gm_b16_8 t14 = gm_l2;
    gm_l6 = t14;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l7;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t20 = gm_l7;
                {
                    {
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)t18) + (uintptr_t)t20 * 40), 40);
                        void * t21 = gm_l0;
                        void * t22 = GM_LD(void *, (((uint8_t *)t21) + 384));
                        gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l8) + 16));
                        gm_t9805qtonbsag t24 = gm_f_bit_width_b7ofh2h(t22, GM_CONV(gm_csguankko4lmhd, t23));
                        gm_l12 = t24;
                        uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                        if (t25) {
                            uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                            gm_l9 = t26;
                        } else {
                            memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
                            goto gm_fdone;
                        }
                        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                        gm_b16_8 t28;
                        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_sfdbfrv46lihd));
                        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(1));
                        uint8_t t29 = (gm_eq0iqiubfm7e(((uint8_t *)&t27), ((uint8_t *)&t28)));
                        if (t29) {
                            gm_l3 = ((uint8_t)1);
                        } else {
                            {
                                {
                                    {
                                        void * t30 = gm_l0;
                                        gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l8) + 16));
                                        gm_f_nested_padding_mask_0t1gu5q((void *)&gm_l13, (void *)NULL, cx, NULL, t30, t31);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t32 = (uint8_t)((((uint8_t *)&gm_l13))[48] != 0);
                                    if (!t32) {
                                        goto gm_lb7;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l13), 48);
                                    }
                                    gm_l3 = ((uint8_t)1);
                                    {
                                        uint64_t t33 = gm_l5;
                                        gm_tbil905j7kv47 t34 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l4));
                                        gm_tbil905j7kv47 t35;
                                        gm_f_shl_qqecl81((void *)&t35, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l10)), t33);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_f_bit_or_j1tdrhl((void *)&F.l4, (void *)NULL, cx, NULL, &t34, &t35);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    gm_tbil905j7kv47 t36 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l4));
                                    gm_tbil905j7kv47 t37;
                                    gm_f_one_08qg1op((void *)&t37, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint32_t t38 = gm_l9;
                                    uint64_t t39 = (uint64_t)t38;
                                    gm_tbil905j7kv47 t40;
                                    gm_f_shl_qqecl81((void *)&t40, (void *)NULL, cx, NULL, &t37, t39);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tbil905j7kv47 t41;
                                    gm_f_one_08qg1op((void *)&t41, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tbil905j7kv47 t42;
                                    gm_f_sub_pktm5cr((void *)&t42, (void *)NULL, cx, NULL, &t40, &t41);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t43 = gm_l5;
                                    gm_tbil905j7kv47 t44;
                                    gm_f_shl_qqecl81((void *)&t44, (void *)NULL, cx, NULL, &t42, t43);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_f_bit_or_j1tdrhl((void *)&F.l4, (void *)NULL, cx, NULL, &t36, &t44);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                            }
gm_lb6:;
                        }
                        uint64_t t45 = gm_l5;
                        uint32_t t46 = gm_l9;
                        uint64_t t47 = (uint64_t)t46;
                        uint64_t r48; bool o49 = __builtin_add_overflow(t45, t47, &r48);
                        if (o49) gm_trap("integer overflow in `+`", gm_srcb5hu9mujsjvv, 385, 9);
                        uint64_t t50 = r48;
                        gm_l5 = t50;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 375, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t51 = gm_l7;
            uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t52;
        }
    }
gm_lb1:;
    uint8_t t53 = gm_l3;
    if (t53) {
        gm_tbil905j7kv47 t54 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l4));
        GM_ST(uint8_t, (uint8_t *)&gm_l14 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l14 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l14 + 52, 0);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&gm_l14), t54);
        ((uint8_t *)&gm_l14)[48] = 1;
    } else {
        memset(&gm_l14, 0, sizeof gm_l14);
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l14), 56);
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
inline __attribute__((aligned(4))) void gm_f_bits_padding_mask_d4bk9a4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_bits_padding_mask_d4bk9a4 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* fields */
    uint8_t gm_l3; /* padded */
    uint64_t gm_l5; /* off */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint32_t gm_l9; /* w */
    GM_STACK_CHECK(&F, 887u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l11;
    gm_t9805qtonbsag gm_l12;
    gm_tttf9il9dihkp gm_l13;
    gm_tttf9il9dihkp gm_l14;
    {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 384));
        gm_t88rcucg1b7uk t11 = gm_l1;
        gm_f_struct_fields_chqu3it((void *)&gm_l11, t10, GM_CONV(gm_csguankko4lmhd, t11));
    }
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
    if (t12) {
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
        gm_l2 = t13;
    } else {
        memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
        goto gm_fdone;
    }
    gm_l3 = ((uint8_t)0);
    {
        gm_f_zero_s25l990_sso7d0d((void *)&F.l4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l5 = ((uint64_t)0ULL);
    gm_b16_8 t14 = gm_l2;
    gm_l6 = t14;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l7;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t20 = gm_l7;
                {
                    {
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)t18) + (uintptr_t)t20 * 40), 40);
                        void * t21 = gm_l0;
                        void * t22 = GM_LD(void *, (((uint8_t *)t21) + 384));
                        gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l8) + 16));
                        gm_t9805qtonbsag t24 = gm_f_bit_width_b7ofh2h(t22, GM_CONV(gm_csguankko4lmhd, t23));
                        gm_l12 = t24;
                        uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                        if (t25) {
                            uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                            gm_l9 = t26;
                        } else {
                            memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
                            goto gm_fdone;
                        }
                        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                        gm_b16_8 t28;
                        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_sfdbfrv46lihd));
                        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(1));
                        uint8_t t29 = (gm_eq0iqiubfm7e(((uint8_t *)&t27), ((uint8_t *)&t28)));
                        if (t29) {
                            gm_l3 = ((uint8_t)1);
                        } else {
                            {
                                {
                                    {
                                        void * t30 = gm_l0;
                                        gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l8) + 16));
                                        gm_f_nested_padding_mask_0t1gu5q_sso7d0d((void *)&gm_l13, (void *)NULL, cx, NULL, t30, t31);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t32 = (uint8_t)((((uint8_t *)&gm_l13))[48] != 0);
                                    if (!t32) {
                                        goto gm_lb7;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l13), 48);
                                    }
                                    gm_l3 = ((uint8_t)1);
                                    {
                                        uint64_t t33 = gm_l5;
                                        gm_tbil905j7kv47 t34 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l4));
                                        gm_tbil905j7kv47 t35;
                                        gm_f_shl_qqecl81_sso7d0d((void *)&t35, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l10)), t33);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_f_bit_or_j1tdrhl_sso7d0d((void *)&F.l4, (void *)NULL, cx, NULL, &t34, &t35);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    gm_tbil905j7kv47 t36 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l4));
                                    gm_tbil905j7kv47 t37;
                                    gm_f_one_08qg1op_sso7d0d((void *)&t37, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint32_t t38 = gm_l9;
                                    uint64_t t39 = (uint64_t)t38;
                                    gm_tbil905j7kv47 t40;
                                    gm_f_shl_qqecl81_sso7d0d((void *)&t40, (void *)NULL, cx, NULL, &t37, t39);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tbil905j7kv47 t41;
                                    gm_f_one_08qg1op_sso7d0d((void *)&t41, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tbil905j7kv47 t42;
                                    gm_f_sub_pktm5cr_sso7d0d((void *)&t42, (void *)NULL, cx, NULL, &t40, &t41);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t43 = gm_l5;
                                    gm_tbil905j7kv47 t44;
                                    gm_f_shl_qqecl81_sso7d0d((void *)&t44, (void *)NULL, cx, NULL, &t42, t43);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_f_bit_or_j1tdrhl_sso7d0d((void *)&F.l4, (void *)NULL, cx, NULL, &t36, &t44);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                            }
gm_lb6:;
                        }
                        uint64_t t45 = gm_l5;
                        uint32_t t46 = gm_l9;
                        uint64_t t47 = (uint64_t)t46;
                        uint64_t r48; bool o49 = __builtin_add_overflow(t45, t47, &r48);
                        if (o49) gm_trap("integer overflow in `+`", gm_srcb5hu9mujsjvv, 385, 9);
                        uint64_t t50 = r48;
                        gm_l5 = t50;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 375, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t51 = gm_l7;
            uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t52;
        }
    }
gm_lb1:;
    uint8_t t53 = gm_l3;
    if (t53) {
        gm_tbil905j7kv47 t54 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l4));
        GM_ST(uint8_t, (uint8_t *)&gm_l14 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l14 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l14 + 52, 0);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&gm_l14), t54);
        ((uint8_t *)&gm_l14)[48] = 1;
    } else {
        memset(&gm_l14, 0, sizeof gm_l14);
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l14), 56);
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
__attribute__((aligned(4))) void * gm_f_chained_opt_op_nnt3ijn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_chained_opt_op_nnt3ijn F;
    void * gm_l0; /* cx */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    void * gm_l2; /* lhs */
    void * gm_l3; /* r */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_t3mf58gv9kf3n gm_l9; /* <tmp> */
    gm_t5fru0lp11n7t gm_l10; /* <tmp> */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    void * gm_l13; /* e */
    gm_t88rcucg1b7uk gm_l14; /* t */
    uint32_t gm_l15; /* tmp */
    void * gm_l16; /* value */
    gm_t88rcucg1b7uk gm_l17; /* inner */
    uint32_t gm_l18; /* x */
    void * gm_l19; /* bind */
    void * gm_l20; /* l */
    void * gm_l21; /* rv */
    void * gm_l22; /* then */
    gm_t88rcucg1b7uk gm_l23; /* ty */
    void * gm_l24; /* test */
    GM_STACK_CHECK(&F, 2036u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tlehlk3mrhb8h gm_l25;
    uint8_t gm_l26;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 384));
    void * t14 = (void *)(((uint8_t *)t13) + 8);
    gm_l5 = t14;
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_ir0h3tc_2((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t15;
    }
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_v5d1o9b_2((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t16;
    }
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_s1kpkpr((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t17;
    }
    void * t18 = gm_l2;
    void * t19 = gm_l3;
    gm_t3mf58gv9kf3n t20;
    GM_ST(void *, ((uint8_t *)&t20 + 0), t18);
    GM_ST(void *, ((uint8_t *)&t20 + 8), t19);
    gm_l9 = t20;
    void * t21 = GM_LD(void *, ((uint8_t *)&gm_l9));
    void * t22 = GM_LD(void *, (((uint8_t *)&gm_l9) + 8));
    gm_t5fru0lp11n7t t23;
    GM_ST(void *, ((uint8_t *)&t23 + 0), t21);
    GM_ST(void *, ((uint8_t *)&t23 + 8), t22);
    gm_l10 = t23;
    void * t24 = (void *)((uint8_t *)&gm_l10);
    uint64_t t25 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t24 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    gm_l11 = t26;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t27 = gm_l12;
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t29 = (t27 < t28);
            if (!t29) {
                goto gm_lb1;
            }
            {
                void * t30 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t32 = gm_l12;
                {
                    {
                        void * t33 = GM_LD(void *, (((uint8_t *)t30) + (uintptr_t)t32 * 8));
                        gm_l13 = t33;
                        void * t34 = gm_l0;
                        void * t35 = (void *)(((uint8_t *)t34) + 440);
                        void * t36 = gm_l0;
                        void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
                        void * t38 = gm_l13;
                        gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t38));
                        gm_t88rcucg1b7uk t40 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t35, t37, t39);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l14 = t40;
                        void * t41 = gm_l0;
                        gm_t88rcucg1b7uk t42 = gm_l14;
                        void * t43 = gm_l13;
                        gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t43) + 72));
                        uint32_t t45 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t41, t42, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l15 = t45;
                        {
                            void * t46 = (void *)((uint8_t *)&F.l6);
                            uint32_t t47 = gm_l15;
                            void * t48 = gm_l13;
                            gm_ttggq7ng4kp3p t49;
                            GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t49 + 0), t47);
                            GM_ST(void *, ((uint8_t *)&t49 + 8), t48);
                            gm_trcmmd12cefb1 t50;
                            GM_ST(uint8_t, (uint8_t *)&t50 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t50 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t50 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t50 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t50 + 8), t49);
                            gm_b0_1 t51 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t46, &t50);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            gm_t88rcucg1b7uk t52 = gm_l14;
                            uint32_t t53 = gm_l15;
                            void * t54 = gm_l13;
                            gm_tl874t2atnlh3 t55 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t54) + 72));
                            gm_t2utdmquh0c0o t56;
                            memset(&t56, 0, sizeof t56);
                            GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)15ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t56 + 8), t53);
                            void * t57 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t52, &t56, t55);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l16 = t57;
                        }
                        {
                            {
                                {
                                    void * t58 = gm_l5;
                                    gm_t88rcucg1b7uk t59 = gm_l14;
                                    gm_f_kind_jcnt4hm((void *)&gm_l25, t58, GM_CONV(gm_csguankko4lmhd, t59));
                                }
                                uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                                uint8_t t61 = (uint8_t)(t60 == ((uint8_t)13ULL));
                                if (!t61) {
                                    goto gm_lb7;
                                }
                                gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l25) + 8));
                                gm_l17 = t62;
                                void * t63 = gm_l0;
                                gm_t88rcucg1b7uk t64 = gm_l17;
                                void * t65 = gm_l13;
                                gm_tl874t2atnlh3 t66 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t65) + 72));
                                uint32_t t67 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t63, t64, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l18 = t67;
                                {
                                    gm_t88rcucg1b7uk t68 = gm_l17;
                                    uint32_t t69 = gm_l18;
                                    void * t70 = gm_l13;
                                    gm_tl874t2atnlh3 t71 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t70) + 72));
                                    gm_tvuahu231phf3 t72;
                                    memset(&t72, 0, sizeof t72);
                                    GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)1ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t72 + 8), t69);
                                    void * t73 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t68, &t72, t71);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l19 = t73;
                                }
                                {
                                    void * t74 = (void *)((uint8_t *)&F.l7);
                                    gm_t88rcucg1b7uk t75 = gm_l14;
                                    void * t76 = gm_l19;
                                    void * t77 = gm_l13;
                                    gm_tl874t2atnlh3 t78 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t77) + 72));
                                    gm_tvuahu231phf3 t79;
                                    memset(&t79, 0, sizeof t79);
                                    GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)5ULL));
                                    GM_ST(void *, ((uint8_t *)&t79 + 8), t76);
                                    void * t80 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t75, &t79, t78);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t81 = gm_l16;
                                    gm_t3mf58gv9kf3n t82;
                                    GM_ST(void *, ((uint8_t *)&t82 + 0), t80);
                                    GM_ST(void *, ((uint8_t *)&t82 + 8), t81);
                                    gm_tlr9dp305htm7 t83;
                                    GM_ST(uint8_t, (uint8_t *)&t83 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t83 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t83 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)1ULL));
                                    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t83 + 8), t82);
                                    gm_b0_1 t84 = gm_f_push_eb7kbhp_2((void *)NULL, cx, NULL, t74, &t83);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    void * t85 = (void *)((uint8_t *)&F.l8);
                                    gm_t88rcucg1b7uk t86 = gm_l17;
                                    uint32_t t87 = gm_l18;
                                    void * t88 = gm_l13;
                                    gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t88) + 72));
                                    gm_t2utdmquh0c0o t90;
                                    memset(&t90, 0, sizeof t90);
                                    GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)15ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t90 + 8), t87);
                                    void * t91 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t86, &t90, t89);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t92 = gm_f_push_pf02nv6((void *)NULL, cx, NULL, t85, t91);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            void * t93 = (void *)((uint8_t *)&F.l8);
                            void * t94 = gm_l16;
                            gm_b0_1 t95 = gm_f_push_pf02nv6((void *)NULL, cx, NULL, t93, t94);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 297, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t96 = gm_l12;
            uint64_t t97 = (uint64_t)((uint64_t)t96 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t97;
        }
    }
gm_lb1:;
    void * t98 = GM_LD(void *, ((uint8_t *)&F.l8));
    uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t99, gm_srcb5hu9mujsjvv, 311, 10);
    void * t100 = GM_LD(void *, (((uint8_t *)t98) + (uintptr_t)((uint64_t)0ULL) * 8));
    gm_l20 = t100;
    void * t101 = GM_LD(void *, ((uint8_t *)&F.l8));
    uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t102)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t102, gm_srcb5hu9mujsjvv, 312, 11);
    void * t103 = GM_LD(void *, (((uint8_t *)t101) + (uintptr_t)((uint64_t)1ULL) * 8));
    gm_l21 = t103;
    void * t104 = gm_l21;
    gm_l22 = t104;
    {
        {
            uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t106 = (uint8_t)(t105 == ((uint8_t)3ULL));
            if (!t106) {
                goto gm_lb9;
            }
            gm_l26 = ((uint8_t)1);
            goto gm_lb8;
        }
gm_lb9:;
        {
            gm_l26 = ((uint8_t)0);
            goto gm_lb8;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 314, 8);
    }
gm_lb8:;
    uint8_t t107 = gm_l26;
    if (t107) {
        {
            void * t108 = gm_l0;
            void * t109 = (void *)(((uint8_t *)t108) + 536);
            void * t110 = gm_l20;
            gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t110));
            gm_tl874t2atnlh3 t112 = gm_l4;
            gm_ts6oqppjh0ba3 t113 = gm_l1;
            gm_b16_8 t114 = gm_f_binop_text_0ljfc0r(t113);
            gm_t91vm1g0k2rpm t115;
            GM_ST(uint16_t, (uint8_t *)&t115 + 34, 0);
            GM_ST(uint32_t, (uint8_t *)&t115 + 36, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t115 + 0), t111);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t115 + 4), t112);
            GM_ST(gm_b16_8, ((uint8_t *)&t115 + 16), t114);
            GM_ST(uint8_t, ((uint8_t *)&t115 + 32), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t115 + 33), ((uint8_t)0));
            gm_tpm220j5qhjke t116;
            GM_ST(uint8_t, (uint8_t *)&t116 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t116 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t116 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t116 + 8), t115);
            gm_b0_1 t117 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t109, &t116);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t118 = gm_l5;
            void * t119 = gm_l20;
            gm_t88rcucg1b7uk t120 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t119));
            gm_t88rcucg1b7uk t121 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t118, t120);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9qkh0rsooc8d t122;
            GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)3ULL));
            void * t123 = gm_l20;
            void * t124 = gm_l21;
            gm_ts6oqppjh0ba3 t125;
            GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t125 + 1), t122);
            gm_trl9d7m1k5lbd t126;
            GM_ST(uint16_t, (uint8_t *)&t126 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t126 + 4, 0);
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t126 + 0), t125);
            GM_ST(void *, ((uint8_t *)&t126 + 8), t123);
            GM_ST(void *, ((uint8_t *)&t126 + 16), t124);
            gm_tl874t2atnlh3 t127 = gm_l4;
            gm_t2utdmquh0c0o t128;
            memset(&t128, 0, sizeof t128);
            GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)31ULL));
            GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t128 + 8), t126);
            void * t129 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t121, &t128, t127);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l22 = t129;
        }
    } else {
        void * t130 = gm_l0;
        gm_ts6oqppjh0ba3 t131 = gm_l1;
        void * t132 = gm_l20;
        void * t133 = gm_l21;
        gm_tl874t2atnlh3 t134 = gm_l4;
        void * t135 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t130, t131, t132, t133, t134);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t135;
    }
    void * t136 = gm_l22;
    gm_t88rcucg1b7uk t137 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t136));
    gm_l23 = t137;
    {
        gm_t88rcucg1b7uk t138 = gm_l23;
        gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        void * t140 = gm_l22;
        gm_t88rcucg1b7uk t141 = gm_l23;
        gm_tl874t2atnlh3 t142 = gm_l4;
        gm_t2utdmquh0c0o t143;
        memset(&t143, 0, sizeof t143);
        GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)6ULL));
        void * t144 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t141, &t143, t142);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl2khmuphncd t145;
        GM_ST(gm_b16_8, ((uint8_t *)&t145 + 0), t139);
        GM_ST(void *, ((uint8_t *)&t145 + 16), t140);
        GM_ST(void *, ((uint8_t *)&t145 + 24), t144);
        gm_tl874t2atnlh3 t146 = gm_l4;
        gm_t2utdmquh0c0o t147;
        GM_ST(uint8_t, (uint8_t *)&t147 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t147 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t147 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t147 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t147 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t147 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)48ULL));
        GM_ST(gm_trl2khmuphncd, ((uint8_t *)&t147 + 8), t145);
        void * t148 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t138, &t147, t146);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l24 = t148;
    }
    gm_t88rcucg1b7uk t149 = gm_l23;
    gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    void * t151 = gm_l24;
    gm_tl874t2atnlh3 t152 = gm_l4;
    void * t153 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t149, t150, t151, t152);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t153;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_chained_opt_op_nnt3ijn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_chained_opt_op_nnt3ijn F;
    void * gm_l0; /* cx */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    void * gm_l2; /* lhs */
    void * gm_l3; /* r */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_t3mf58gv9kf3n gm_l9; /* <tmp> */
    gm_t5fru0lp11n7t gm_l10; /* <tmp> */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    void * gm_l13; /* e */
    gm_t88rcucg1b7uk gm_l14; /* t */
    uint32_t gm_l15; /* tmp */
    void * gm_l16; /* value */
    gm_t88rcucg1b7uk gm_l17; /* inner */
    uint32_t gm_l18; /* x */
    void * gm_l19; /* bind */
    void * gm_l20; /* l */
    void * gm_l21; /* rv */
    void * gm_l22; /* then */
    gm_t88rcucg1b7uk gm_l23; /* ty */
    void * gm_l24; /* test */
    GM_STACK_CHECK(&F, 2036u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tlehlk3mrhb8h gm_l25;
    uint8_t gm_l26;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 384));
    void * t14 = (void *)(((uint8_t *)t13) + 8);
    gm_l5 = t14;
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t15;
    }
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_v5d1o9b_2_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t16;
    }
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_s1kpkpr_sso7d0d((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t17;
    }
    void * t18 = gm_l2;
    void * t19 = gm_l3;
    gm_t3mf58gv9kf3n t20;
    GM_ST(void *, ((uint8_t *)&t20 + 0), t18);
    GM_ST(void *, ((uint8_t *)&t20 + 8), t19);
    gm_l9 = t20;
    void * t21 = GM_LD(void *, ((uint8_t *)&gm_l9));
    void * t22 = GM_LD(void *, (((uint8_t *)&gm_l9) + 8));
    gm_t5fru0lp11n7t t23;
    GM_ST(void *, ((uint8_t *)&t23 + 0), t21);
    GM_ST(void *, ((uint8_t *)&t23 + 8), t22);
    gm_l10 = t23;
    void * t24 = (void *)((uint8_t *)&gm_l10);
    uint64_t t25 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t24 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    gm_l11 = t26;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t27 = gm_l12;
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t29 = (t27 < t28);
            if (!t29) {
                goto gm_lb1;
            }
            {
                void * t30 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t32 = gm_l12;
                {
                    {
                        void * t33 = GM_LD(void *, (((uint8_t *)t30) + (uintptr_t)t32 * 8));
                        gm_l13 = t33;
                        void * t34 = gm_l0;
                        void * t35 = (void *)(((uint8_t *)t34) + 440);
                        void * t36 = gm_l0;
                        void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
                        void * t38 = gm_l13;
                        gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t38));
                        gm_t88rcucg1b7uk t40 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t35, t37, t39);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l14 = t40;
                        void * t41 = gm_l0;
                        gm_t88rcucg1b7uk t42 = gm_l14;
                        void * t43 = gm_l13;
                        gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t43) + 72));
                        uint32_t t45 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t41, t42, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l15 = t45;
                        {
                            void * t46 = (void *)((uint8_t *)&F.l6);
                            uint32_t t47 = gm_l15;
                            void * t48 = gm_l13;
                            gm_ttggq7ng4kp3p t49;
                            GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t49 + 0), t47);
                            GM_ST(void *, ((uint8_t *)&t49 + 8), t48);
                            gm_trcmmd12cefb1 t50;
                            GM_ST(uint8_t, (uint8_t *)&t50 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t50 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t50 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t50 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t50 + 8), t49);
                            gm_b0_1 t51 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t46, &t50);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            gm_t88rcucg1b7uk t52 = gm_l14;
                            uint32_t t53 = gm_l15;
                            void * t54 = gm_l13;
                            gm_tl874t2atnlh3 t55 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t54) + 72));
                            gm_t2utdmquh0c0o t56;
                            memset(&t56, 0, sizeof t56);
                            GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)15ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t56 + 8), t53);
                            void * t57 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t52, &t56, t55);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l16 = t57;
                        }
                        {
                            {
                                {
                                    void * t58 = gm_l5;
                                    gm_t88rcucg1b7uk t59 = gm_l14;
                                    gm_f_kind_jcnt4hm((void *)&gm_l25, t58, GM_CONV(gm_csguankko4lmhd, t59));
                                }
                                uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                                uint8_t t61 = (uint8_t)(t60 == ((uint8_t)13ULL));
                                if (!t61) {
                                    goto gm_lb7;
                                }
                                gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l25) + 8));
                                gm_l17 = t62;
                                void * t63 = gm_l0;
                                gm_t88rcucg1b7uk t64 = gm_l17;
                                void * t65 = gm_l13;
                                gm_tl874t2atnlh3 t66 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t65) + 72));
                                uint32_t t67 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t63, t64, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l18 = t67;
                                {
                                    gm_t88rcucg1b7uk t68 = gm_l17;
                                    uint32_t t69 = gm_l18;
                                    void * t70 = gm_l13;
                                    gm_tl874t2atnlh3 t71 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t70) + 72));
                                    gm_tvuahu231phf3 t72;
                                    memset(&t72, 0, sizeof t72);
                                    GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)1ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t72 + 8), t69);
                                    void * t73 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t68, &t72, t71);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l19 = t73;
                                }
                                {
                                    void * t74 = (void *)((uint8_t *)&F.l7);
                                    gm_t88rcucg1b7uk t75 = gm_l14;
                                    void * t76 = gm_l19;
                                    void * t77 = gm_l13;
                                    gm_tl874t2atnlh3 t78 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t77) + 72));
                                    gm_tvuahu231phf3 t79;
                                    memset(&t79, 0, sizeof t79);
                                    GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)5ULL));
                                    GM_ST(void *, ((uint8_t *)&t79 + 8), t76);
                                    void * t80 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t75, &t79, t78);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t81 = gm_l16;
                                    gm_t3mf58gv9kf3n t82;
                                    GM_ST(void *, ((uint8_t *)&t82 + 0), t80);
                                    GM_ST(void *, ((uint8_t *)&t82 + 8), t81);
                                    gm_tlr9dp305htm7 t83;
                                    GM_ST(uint8_t, (uint8_t *)&t83 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t83 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t83 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)1ULL));
                                    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t83 + 8), t82);
                                    gm_b0_1 t84 = gm_f_push_eb7kbhp_2_sso7d0d((void *)NULL, cx, NULL, t74, &t83);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    void * t85 = (void *)((uint8_t *)&F.l8);
                                    gm_t88rcucg1b7uk t86 = gm_l17;
                                    uint32_t t87 = gm_l18;
                                    void * t88 = gm_l13;
                                    gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t88) + 72));
                                    gm_t2utdmquh0c0o t90;
                                    memset(&t90, 0, sizeof t90);
                                    GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)15ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t90 + 8), t87);
                                    void * t91 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t86, &t90, t89);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t92 = gm_f_push_pf02nv6_sso7d0d((void *)NULL, cx, NULL, t85, t91);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            void * t93 = (void *)((uint8_t *)&F.l8);
                            void * t94 = gm_l16;
                            gm_b0_1 t95 = gm_f_push_pf02nv6_sso7d0d((void *)NULL, cx, NULL, t93, t94);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 297, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t96 = gm_l12;
            uint64_t t97 = (uint64_t)((uint64_t)t96 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t97;
        }
    }
gm_lb1:;
    void * t98 = GM_LD(void *, ((uint8_t *)&F.l8));
    uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t99, gm_srcb5hu9mujsjvv, 311, 10);
    void * t100 = GM_LD(void *, (((uint8_t *)t98) + (uintptr_t)((uint64_t)0ULL) * 8));
    gm_l20 = t100;
    void * t101 = GM_LD(void *, ((uint8_t *)&F.l8));
    uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t102)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t102, gm_srcb5hu9mujsjvv, 312, 11);
    void * t103 = GM_LD(void *, (((uint8_t *)t101) + (uintptr_t)((uint64_t)1ULL) * 8));
    gm_l21 = t103;
    void * t104 = gm_l21;
    gm_l22 = t104;
    {
        {
            uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t106 = (uint8_t)(t105 == ((uint8_t)3ULL));
            if (!t106) {
                goto gm_lb9;
            }
            gm_l26 = ((uint8_t)1);
            goto gm_lb8;
        }
gm_lb9:;
        {
            gm_l26 = ((uint8_t)0);
            goto gm_lb8;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 314, 8);
    }
gm_lb8:;
    uint8_t t107 = gm_l26;
    if (t107) {
        {
            void * t108 = gm_l0;
            void * t109 = (void *)(((uint8_t *)t108) + 536);
            void * t110 = gm_l20;
            gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t110));
            gm_tl874t2atnlh3 t112 = gm_l4;
            gm_ts6oqppjh0ba3 t113 = gm_l1;
            gm_b16_8 t114 = gm_f_binop_text_0ljfc0r(t113);
            gm_t91vm1g0k2rpm t115;
            GM_ST(uint16_t, (uint8_t *)&t115 + 34, 0);
            GM_ST(uint32_t, (uint8_t *)&t115 + 36, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t115 + 0), t111);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t115 + 4), t112);
            GM_ST(gm_b16_8, ((uint8_t *)&t115 + 16), t114);
            GM_ST(uint8_t, ((uint8_t *)&t115 + 32), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t115 + 33), ((uint8_t)0));
            gm_tpm220j5qhjke t116;
            GM_ST(uint8_t, (uint8_t *)&t116 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t116 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t116 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t116 + 8), t115);
            gm_b0_1 t117 = gm_f_push_7koe9lk_sso7d0d((void *)NULL, cx, NULL, t109, &t116);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t118 = gm_l5;
            void * t119 = gm_l20;
            gm_t88rcucg1b7uk t120 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t119));
            gm_t88rcucg1b7uk t121 = gm_f_optional_rh6okj3_sso7d0d((void *)NULL, cx, NULL, t118, t120);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9qkh0rsooc8d t122;
            GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)3ULL));
            void * t123 = gm_l20;
            void * t124 = gm_l21;
            gm_ts6oqppjh0ba3 t125;
            GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t125 + 1), t122);
            gm_trl9d7m1k5lbd t126;
            GM_ST(uint16_t, (uint8_t *)&t126 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t126 + 4, 0);
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t126 + 0), t125);
            GM_ST(void *, ((uint8_t *)&t126 + 8), t123);
            GM_ST(void *, ((uint8_t *)&t126 + 16), t124);
            gm_tl874t2atnlh3 t127 = gm_l4;
            gm_t2utdmquh0c0o t128;
            memset(&t128, 0, sizeof t128);
            GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)31ULL));
            GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t128 + 8), t126);
            void * t129 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t121, &t128, t127);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l22 = t129;
        }
    } else {
        void * t130 = gm_l0;
        gm_ts6oqppjh0ba3 t131 = gm_l1;
        void * t132 = gm_l20;
        void * t133 = gm_l21;
        gm_tl874t2atnlh3 t134 = gm_l4;
        void * t135 = gm_f_arith_op_hsstk43_sso7d0d((void *)NULL, cx, NULL, t130, t131, t132, t133, t134);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t135;
    }
    void * t136 = gm_l22;
    gm_t88rcucg1b7uk t137 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t136));
    gm_l23 = t137;
    {
        gm_t88rcucg1b7uk t138 = gm_l23;
        gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        void * t140 = gm_l22;
        gm_t88rcucg1b7uk t141 = gm_l23;
        gm_tl874t2atnlh3 t142 = gm_l4;
        gm_t2utdmquh0c0o t143;
        memset(&t143, 0, sizeof t143);
        GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)6ULL));
        void * t144 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t141, &t143, t142);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl2khmuphncd t145;
        GM_ST(gm_b16_8, ((uint8_t *)&t145 + 0), t139);
        GM_ST(void *, ((uint8_t *)&t145 + 16), t140);
        GM_ST(void *, ((uint8_t *)&t145 + 24), t144);
        gm_tl874t2atnlh3 t146 = gm_l4;
        gm_t2utdmquh0c0o t147;
        GM_ST(uint8_t, (uint8_t *)&t147 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t147 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t147 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t147 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t147 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t147 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)48ULL));
        GM_ST(gm_trl2khmuphncd, ((uint8_t *)&t147 + 8), t145);
        void * t148 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t138, &t147, t146);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l24 = t148;
    }
    gm_t88rcucg1b7uk t149 = gm_l23;
    gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    void * t151 = gm_l24;
    gm_tl874t2atnlh3 t152 = gm_l4;
    void * t153 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t149, t150, t151, t152);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t153;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_equalize_ni1r5ra(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_equalize_ni1r5ra F;
    void * gm_l0; /* cx */
    void * gm_l1; /* l */
    void * gm_l2; /* r */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_t88rcucg1b7uk gm_l5; /* lt */
    gm_t88rcucg1b7uk gm_l6; /* rt */
    gm_closure gm_l7; /* wraps */
    GM_STACK_CHECK(&F, 1249u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    uint8_t gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    gm_th2lqbo77pvsc gm_l15;
    uint8_t gm_l16;
    gm_th2lqbo77pvsc gm_l17;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    F.l4 = t22;
    void * t23 = gm_l0;
    void * t24 = (void *)(((uint8_t *)t23) + 440);
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
    void * t27 = gm_l1;
    gm_t88rcucg1b7uk t28 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t27));
    gm_t88rcucg1b7uk t29 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t24, t26, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t29;
    void * t30 = gm_l0;
    void * t31 = (void *)(((uint8_t *)t30) + 440);
    void * t32 = gm_l0;
    void * t33 = GM_LD(void *, (((uint8_t *)t32) + 384));
    void * t34 = gm_l2;
    gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t34));
    gm_t88rcucg1b7uk t36 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t31, t33, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t36;
    {
        {
            void * t37 = F.l4;
            gm_t88rcucg1b7uk t38 = gm_l5;
            uint8_t t39 = gm_f_has_infer_3o82a0b(t37, GM_CONV(gm_csguankko4lmhd, t38));
            uint8_t t40 = (uint8_t)!t39;
            if (!t40) {
                goto gm_lb2;
            }
            void * t41 = F.l4;
            gm_t88rcucg1b7uk t42 = gm_l5;
            uint8_t t43 = gm_f_is_error_8k27gd1(t41, GM_CONV(gm_csguankko4lmhd, t42));
            uint8_t t44 = (uint8_t)!t43;
            if (!t44) {
                goto gm_lb2;
            }
            void * t45 = gm_l0;
            gm_t88rcucg1b7uk t46 = gm_l5;
            uint8_t t47 = gm_f_eq_allowed_d841u9b((void *)NULL, cx, NULL, t45, t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t48 = (uint8_t)!t47;
            if (!t48) {
                goto gm_lb2;
            }
            void * t49 = gm_l0;
            gm_tl874t2atnlh3 t50 = gm_l3;
            void * t51 = gm_l0;
            gm_t88rcucg1b7uk t52 = gm_l5;
            gm_b16_8 t53 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t51, t52);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t54;
            GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t53);
            gm_b16_8 t55 = gm_f_format_535vc4d((void *)NULL, cx, NULL, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
            gm_b0_1 t57 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t49, t50, t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_closure t58 = ((gm_closure){(void *)gm_f_wraps_v23gro7, (void *)&F.h, cx});
    gm_l7 = t58;
    {
        {
            void * t59 = F.l4;
            gm_t88rcucg1b7uk t60 = gm_l6;
            gm_f_kind_jcnt4hm((void *)&gm_l9, t59, GM_CONV(gm_csguankko4lmhd, t60));
            {
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)24ULL));
                    if (!t62) {
                        goto gm_lb6;
                    }
                    gm_l8 = ((uint8_t)1);
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    gm_l8 = ((uint8_t)0);
                    goto gm_lb5;
                }
gm_lb7:;
                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 424, 8);
            }
gm_lb5:;
            uint8_t t63 = gm_l8;
            if (!t63) {
                goto gm_lb4;
            }
            gm_closure t64 = gm_l7;
            gm_t88rcucg1b7uk t65 = gm_l5;
            gm_closure t66 = t64;
            gm_node *ccx67 = t66.cx;
            void * t68 = t66.code;
            uint8_t t69;
            if (GM_PTR_TAGGED(t68)) {
                t69 = ((uint8_t (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t68))(GM_CONV(gm_csguankko4lmhd, t65));
            } else {
                t69 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t68)(t66.env, ccx67, NULL, t65);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t69) {
                goto gm_lb4;
            }
            void * t70 = gm_l1;
            void * t71 = gm_l0;
            void * t72 = gm_l2;
            gm_t88rcucg1b7uk t73 = gm_l5;
            void * t74 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t71, t72, t73);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t3mf58gv9kf3n t75;
            GM_ST(void *, ((uint8_t *)&t75 + 0), t70);
            GM_ST(void *, ((uint8_t *)&t75 + 8), t74);
            F.ret = t75;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        {
            void * t76 = F.l4;
            gm_t88rcucg1b7uk t77 = gm_l5;
            gm_f_kind_jcnt4hm((void *)&gm_l11, t76, GM_CONV(gm_csguankko4lmhd, t77));
            {
                {
                    uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                    uint8_t t79 = (uint8_t)(t78 == ((uint8_t)24ULL));
                    if (!t79) {
                        goto gm_lb11;
                    }
                    gm_l10 = ((uint8_t)1);
                    goto gm_lb10;
                }
gm_lb11:;
                {
                    gm_l10 = ((uint8_t)0);
                    goto gm_lb10;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 425, 8);
            }
gm_lb10:;
            uint8_t t80 = gm_l10;
            if (!t80) {
                goto gm_lb9;
            }
            gm_closure t81 = gm_l7;
            gm_t88rcucg1b7uk t82 = gm_l6;
            gm_closure t83 = t81;
            gm_node *ccx84 = t83.cx;
            void * t85 = t83.code;
            uint8_t t86;
            if (GM_PTR_TAGGED(t85)) {
                t86 = ((uint8_t (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t85))(GM_CONV(gm_csguankko4lmhd, t82));
            } else {
                t86 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t85)(t83.env, ccx84, NULL, t82);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t86) {
                goto gm_lb9;
            }
            void * t87 = gm_l0;
            void * t88 = gm_l1;
            gm_t88rcucg1b7uk t89 = gm_l6;
            void * t90 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t87, t88, t89);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t91 = gm_l2;
            gm_t3mf58gv9kf3n t92;
            GM_ST(void *, ((uint8_t *)&t92 + 0), t90);
            GM_ST(void *, ((uint8_t *)&t92 + 8), t91);
            F.ret = t92;
            goto gm_fret;
        }
gm_lb9:;
    }
gm_lb8:;
    void * t93 = F.l4;
    gm_t88rcucg1b7uk t94 = gm_l5;
    uint8_t t95 = gm_f_has_infer_3o82a0b(t93, GM_CONV(gm_csguankko4lmhd, t94));
    if (t95) {
        gm_l13 = ((uint8_t)1);
    } else {
        void * t96 = F.l4;
        gm_t88rcucg1b7uk t97 = gm_l6;
        uint8_t t98 = gm_f_has_infer_3o82a0b(t96, GM_CONV(gm_csguankko4lmhd, t97));
        gm_l13 = t98;
    }
    uint8_t t99 = gm_l13;
    if (t99) {
        gm_l12 = ((uint8_t)1);
    } else {
        gm_t88rcucg1b7uk t100 = gm_l5;
        gm_t88rcucg1b7uk t101 = gm_l6;
        uint8_t t102 = (gm_eq9m6mvtmgde(((uint8_t *)&t100), ((uint8_t *)&t101)));
        gm_l12 = t102;
    }
    uint8_t t103 = gm_l12;
    if (t103) {
        void * t104 = gm_l0;
        void * t105 = gm_l1;
        gm_t88rcucg1b7uk t106 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t105));
        void * t107 = gm_l2;
        gm_t88rcucg1b7uk t108 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t107));
        gm_tl874t2atnlh3 t109 = gm_l3;
        gm_b16_8 t110;
        GM_ST(void *, (uint8_t *)&t110, (void *)(gm_s0pm20lshv21u));
        GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(20));
        gm_t88rcucg1b7uk t111 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t104, t106, t108, t109, t110);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t112 = gm_l1;
        void * t113 = gm_l2;
        gm_t3mf58gv9kf3n t114;
        GM_ST(void *, ((uint8_t *)&t114 + 0), t112);
        GM_ST(void *, ((uint8_t *)&t114 + 8), t113);
        F.ret = t114;
        goto gm_fret;
    }
    {
        void * t115 = gm_l0;
        gm_t88rcucg1b7uk t116 = gm_l6;
        gm_t88rcucg1b7uk t117 = gm_l5;
        gm_f_coercion_steps_ibqvhta((void *)&gm_l15, (void *)NULL, cx, NULL, t115, t116, t117);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t118 = (uint8_t)((((uint8_t *)&gm_l15))[16] != 0);
            if (t118) {
                goto gm_lb14;
            }
            gm_l14 = ((uint8_t)0);
            goto gm_lb13;
        }
gm_lb14:;
        {
            gm_l14 = ((uint8_t)1);
            goto gm_lb13;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 430, 8);
    }
gm_lb13:;
    uint8_t t119 = gm_l14;
    if (t119) {
        void * t120 = gm_l1;
        void * t121 = gm_l0;
        void * t122 = gm_l2;
        gm_t88rcucg1b7uk t123 = gm_l5;
        void * t124 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t121, t122, t123);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t3mf58gv9kf3n t125;
        GM_ST(void *, ((uint8_t *)&t125 + 0), t120);
        GM_ST(void *, ((uint8_t *)&t125 + 8), t124);
        F.ret = t125;
        goto gm_fret;
    }
    {
        void * t126 = gm_l0;
        gm_t88rcucg1b7uk t127 = gm_l5;
        gm_t88rcucg1b7uk t128 = gm_l6;
        gm_f_coercion_steps_ibqvhta((void *)&gm_l17, (void *)NULL, cx, NULL, t126, t127, t128);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t129 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
            if (t129) {
                goto gm_lb17;
            }
            gm_l16 = ((uint8_t)0);
            goto gm_lb16;
        }
gm_lb17:;
        {
            gm_l16 = ((uint8_t)1);
            goto gm_lb16;
        }
gm_lb18:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 431, 8);
    }
gm_lb16:;
    uint8_t t130 = gm_l16;
    if (t130) {
        void * t131 = gm_l0;
        void * t132 = gm_l1;
        gm_t88rcucg1b7uk t133 = gm_l6;
        void * t134 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t131, t132, t133);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t135 = gm_l2;
        gm_t3mf58gv9kf3n t136;
        GM_ST(void *, ((uint8_t *)&t136 + 0), t134);
        GM_ST(void *, ((uint8_t *)&t136 + 8), t135);
        F.ret = t136;
        goto gm_fret;
    }
    {
        void * t137 = gm_l0;
        gm_tl874t2atnlh3 t138 = gm_l3;
        void * t139 = gm_l0;
        gm_t88rcucg1b7uk t140 = gm_l5;
        gm_b16_8 t141 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t139, t140);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t142 = gm_l0;
        gm_t88rcucg1b7uk t143 = gm_l6;
        gm_b16_8 t144 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t142, t143);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t145;
        GM_ST(gm_b16_8, ((uint8_t *)&t145 + 0), t141);
        GM_ST(gm_b16_8, ((uint8_t *)&t145 + 16), t144);
        gm_b16_8 t146 = gm_f_format_md1u4fd((void *)NULL, cx, NULL, &t145);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t147 = GM_LD(gm_b16_8, ((uint8_t *)&t146));
        gm_b0_1 t148 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t137, t138, t147);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t149 = gm_l1;
    void * t150 = gm_l2;
    gm_t3mf58gv9kf3n t151;
    GM_ST(void *, ((uint8_t *)&t151 + 0), t149);
    GM_ST(void *, ((uint8_t *)&t151 + 8), t150);
    F.ret = t151;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_equalize_ni1r5ra_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_equalize_ni1r5ra F;
    void * gm_l0; /* cx */
    void * gm_l1; /* l */
    void * gm_l2; /* r */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_t88rcucg1b7uk gm_l5; /* lt */
    gm_t88rcucg1b7uk gm_l6; /* rt */
    gm_closure gm_l7; /* wraps */
    GM_STACK_CHECK(&F, 1249u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    uint8_t gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    gm_th2lqbo77pvsc gm_l15;
    uint8_t gm_l16;
    gm_th2lqbo77pvsc gm_l17;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    F.l4 = t22;
    void * t23 = gm_l0;
    void * t24 = (void *)(((uint8_t *)t23) + 440);
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
    void * t27 = gm_l1;
    gm_t88rcucg1b7uk t28 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t27));
    gm_t88rcucg1b7uk t29 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t24, t26, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t29;
    void * t30 = gm_l0;
    void * t31 = (void *)(((uint8_t *)t30) + 440);
    void * t32 = gm_l0;
    void * t33 = GM_LD(void *, (((uint8_t *)t32) + 384));
    void * t34 = gm_l2;
    gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t34));
    gm_t88rcucg1b7uk t36 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t31, t33, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t36;
    {
        {
            void * t37 = F.l4;
            gm_t88rcucg1b7uk t38 = gm_l5;
            uint8_t t39 = gm_f_has_infer_3o82a0b(t37, GM_CONV(gm_csguankko4lmhd, t38));
            uint8_t t40 = (uint8_t)!t39;
            if (!t40) {
                goto gm_lb2;
            }
            void * t41 = F.l4;
            gm_t88rcucg1b7uk t42 = gm_l5;
            uint8_t t43 = gm_f_is_error_8k27gd1(t41, GM_CONV(gm_csguankko4lmhd, t42));
            uint8_t t44 = (uint8_t)!t43;
            if (!t44) {
                goto gm_lb2;
            }
            void * t45 = gm_l0;
            gm_t88rcucg1b7uk t46 = gm_l5;
            uint8_t t47 = gm_f_eq_allowed_d841u9b_sso7d0d((void *)NULL, cx, NULL, t45, t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t48 = (uint8_t)!t47;
            if (!t48) {
                goto gm_lb2;
            }
            void * t49 = gm_l0;
            gm_tl874t2atnlh3 t50 = gm_l3;
            void * t51 = gm_l0;
            gm_t88rcucg1b7uk t52 = gm_l5;
            gm_b16_8 t53 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t51, t52);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t54;
            GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t53);
            gm_b16_8 t55 = gm_f_format_535vc4d_sso7d0d((void *)NULL, cx, NULL, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
            gm_b0_1 t57 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t49, t50, t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_closure t58 = ((gm_closure){(void *)gm_f_wraps_v23gro7, (void *)&F.h, cx});
    gm_l7 = t58;
    {
        {
            void * t59 = F.l4;
            gm_t88rcucg1b7uk t60 = gm_l6;
            gm_f_kind_jcnt4hm((void *)&gm_l9, t59, GM_CONV(gm_csguankko4lmhd, t60));
            {
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)24ULL));
                    if (!t62) {
                        goto gm_lb6;
                    }
                    gm_l8 = ((uint8_t)1);
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    gm_l8 = ((uint8_t)0);
                    goto gm_lb5;
                }
gm_lb7:;
                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 424, 8);
            }
gm_lb5:;
            uint8_t t63 = gm_l8;
            if (!t63) {
                goto gm_lb4;
            }
            gm_closure t64 = gm_l7;
            gm_t88rcucg1b7uk t65 = gm_l5;
            gm_closure t66 = t64;
            gm_node *ccx67 = t66.cx;
            void * t68 = t66.code;
            uint8_t t69;
            if (GM_PTR_TAGGED(t68)) {
                t69 = ((uint8_t (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t68))(GM_CONV(gm_csguankko4lmhd, t65));
            } else {
                t69 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t68)(t66.env, ccx67, NULL, t65);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t69) {
                goto gm_lb4;
            }
            void * t70 = gm_l1;
            void * t71 = gm_l0;
            void * t72 = gm_l2;
            gm_t88rcucg1b7uk t73 = gm_l5;
            void * t74 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t71, t72, t73);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t3mf58gv9kf3n t75;
            GM_ST(void *, ((uint8_t *)&t75 + 0), t70);
            GM_ST(void *, ((uint8_t *)&t75 + 8), t74);
            F.ret = t75;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        {
            void * t76 = F.l4;
            gm_t88rcucg1b7uk t77 = gm_l5;
            gm_f_kind_jcnt4hm((void *)&gm_l11, t76, GM_CONV(gm_csguankko4lmhd, t77));
            {
                {
                    uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                    uint8_t t79 = (uint8_t)(t78 == ((uint8_t)24ULL));
                    if (!t79) {
                        goto gm_lb11;
                    }
                    gm_l10 = ((uint8_t)1);
                    goto gm_lb10;
                }
gm_lb11:;
                {
                    gm_l10 = ((uint8_t)0);
                    goto gm_lb10;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 425, 8);
            }
gm_lb10:;
            uint8_t t80 = gm_l10;
            if (!t80) {
                goto gm_lb9;
            }
            gm_closure t81 = gm_l7;
            gm_t88rcucg1b7uk t82 = gm_l6;
            gm_closure t83 = t81;
            gm_node *ccx84 = t83.cx;
            void * t85 = t83.code;
            uint8_t t86;
            if (GM_PTR_TAGGED(t85)) {
                t86 = ((uint8_t (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t85))(GM_CONV(gm_csguankko4lmhd, t82));
            } else {
                t86 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t85)(t83.env, ccx84, NULL, t82);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t86) {
                goto gm_lb9;
            }
            void * t87 = gm_l0;
            void * t88 = gm_l1;
            gm_t88rcucg1b7uk t89 = gm_l6;
            void * t90 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t87, t88, t89);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t91 = gm_l2;
            gm_t3mf58gv9kf3n t92;
            GM_ST(void *, ((uint8_t *)&t92 + 0), t90);
            GM_ST(void *, ((uint8_t *)&t92 + 8), t91);
            F.ret = t92;
            goto gm_fret;
        }
gm_lb9:;
    }
gm_lb8:;
    void * t93 = F.l4;
    gm_t88rcucg1b7uk t94 = gm_l5;
    uint8_t t95 = gm_f_has_infer_3o82a0b(t93, GM_CONV(gm_csguankko4lmhd, t94));
    if (t95) {
        gm_l13 = ((uint8_t)1);
    } else {
        void * t96 = F.l4;
        gm_t88rcucg1b7uk t97 = gm_l6;
        uint8_t t98 = gm_f_has_infer_3o82a0b(t96, GM_CONV(gm_csguankko4lmhd, t97));
        gm_l13 = t98;
    }
    uint8_t t99 = gm_l13;
    if (t99) {
        gm_l12 = ((uint8_t)1);
    } else {
        gm_t88rcucg1b7uk t100 = gm_l5;
        gm_t88rcucg1b7uk t101 = gm_l6;
        uint8_t t102 = (gm_eq9m6mvtmgde(((uint8_t *)&t100), ((uint8_t *)&t101)));
        gm_l12 = t102;
    }
    uint8_t t103 = gm_l12;
    if (t103) {
        void * t104 = gm_l0;
        void * t105 = gm_l1;
        gm_t88rcucg1b7uk t106 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t105));
        void * t107 = gm_l2;
        gm_t88rcucg1b7uk t108 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t107));
        gm_tl874t2atnlh3 t109 = gm_l3;
        gm_b16_8 t110;
        GM_ST(void *, (uint8_t *)&t110, (void *)(gm_s0pm20lshv21u));
        GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(20));
        gm_t88rcucg1b7uk t111 = gm_f_unify_operands_5sp7j1j_sso7d0d((void *)NULL, cx, NULL, t104, t106, t108, t109, t110);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t112 = gm_l1;
        void * t113 = gm_l2;
        gm_t3mf58gv9kf3n t114;
        GM_ST(void *, ((uint8_t *)&t114 + 0), t112);
        GM_ST(void *, ((uint8_t *)&t114 + 8), t113);
        F.ret = t114;
        goto gm_fret;
    }
    {
        void * t115 = gm_l0;
        gm_t88rcucg1b7uk t116 = gm_l6;
        gm_t88rcucg1b7uk t117 = gm_l5;
        gm_f_coercion_steps_ibqvhta_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t115, t116, t117);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t118 = (uint8_t)((((uint8_t *)&gm_l15))[16] != 0);
            if (t118) {
                goto gm_lb14;
            }
            gm_l14 = ((uint8_t)0);
            goto gm_lb13;
        }
gm_lb14:;
        {
            gm_l14 = ((uint8_t)1);
            goto gm_lb13;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 430, 8);
    }
gm_lb13:;
    uint8_t t119 = gm_l14;
    if (t119) {
        void * t120 = gm_l1;
        void * t121 = gm_l0;
        void * t122 = gm_l2;
        gm_t88rcucg1b7uk t123 = gm_l5;
        void * t124 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t121, t122, t123);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t3mf58gv9kf3n t125;
        GM_ST(void *, ((uint8_t *)&t125 + 0), t120);
        GM_ST(void *, ((uint8_t *)&t125 + 8), t124);
        F.ret = t125;
        goto gm_fret;
    }
    {
        void * t126 = gm_l0;
        gm_t88rcucg1b7uk t127 = gm_l5;
        gm_t88rcucg1b7uk t128 = gm_l6;
        gm_f_coercion_steps_ibqvhta_sso7d0d((void *)&gm_l17, (void *)NULL, cx, NULL, t126, t127, t128);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t129 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
            if (t129) {
                goto gm_lb17;
            }
            gm_l16 = ((uint8_t)0);
            goto gm_lb16;
        }
gm_lb17:;
        {
            gm_l16 = ((uint8_t)1);
            goto gm_lb16;
        }
gm_lb18:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 431, 8);
    }
gm_lb16:;
    uint8_t t130 = gm_l16;
    if (t130) {
        void * t131 = gm_l0;
        void * t132 = gm_l1;
        gm_t88rcucg1b7uk t133 = gm_l6;
        void * t134 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t131, t132, t133);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t135 = gm_l2;
        gm_t3mf58gv9kf3n t136;
        GM_ST(void *, ((uint8_t *)&t136 + 0), t134);
        GM_ST(void *, ((uint8_t *)&t136 + 8), t135);
        F.ret = t136;
        goto gm_fret;
    }
    {
        void * t137 = gm_l0;
        gm_tl874t2atnlh3 t138 = gm_l3;
        void * t139 = gm_l0;
        gm_t88rcucg1b7uk t140 = gm_l5;
        gm_b16_8 t141 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t139, t140);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t142 = gm_l0;
        gm_t88rcucg1b7uk t143 = gm_l6;
        gm_b16_8 t144 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t142, t143);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t145;
        GM_ST(gm_b16_8, ((uint8_t *)&t145 + 0), t141);
        GM_ST(gm_b16_8, ((uint8_t *)&t145 + 16), t144);
        gm_b16_8 t146 = gm_f_format_md1u4fd_sso7d0d((void *)NULL, cx, NULL, &t145);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t147 = GM_LD(gm_b16_8, ((uint8_t *)&t146));
        gm_b0_1 t148 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t137, t138, t147);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t149 = gm_l1;
    void * t150 = gm_l2;
    gm_t3mf58gv9kf3n t151;
    GM_ST(void *, ((uint8_t *)&t151 + 0), t149);
    GM_ST(void *, ((uint8_t *)&t151 + 8), t150);
    F.ret = t151;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_has_optional_operand_279ro7i(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_has_optional_operand_279ro7i F;
    void * gm_l0; /* cx */
    void * gm_l1; /* a */
    void * gm_l2; /* b */
    gm_tgglga8ro3isc gm_l3; /* <tmp> */
    gm_tqsk8dt6ib3qq gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t88rcucg1b7uk gm_l7; /* t */
    GM_STACK_CHECK(&F, 335u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    void * t10 = gm_l1;
    gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t10));
    void * t12 = gm_l2;
    gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t12));
    gm_tgglga8ro3isc t14;
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t14 + 0), t11);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t14 + 4), t13);
    gm_l3 = t14;
    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
    gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l3) + 4));
    gm_tqsk8dt6ib3qq t17;
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t17 + 0), t15);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t17 + 4), t16);
    gm_l4 = t17;
    void * t18 = (void *)((uint8_t *)&gm_l4);
    uint64_t t19 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t20;
    GM_ST(void *, (uint8_t *)&t20, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(t19));
    gm_l5 = t20;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t21 = gm_l6;
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t23 = (t21 < t22);
            if (!t23) {
                goto gm_lb1;
            }
            {
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t26 = gm_l6;
                {
                    {
                        gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
                        gm_l7 = t27;
                        void * t28 = gm_l0;
                        void * t29 = GM_LD(void *, (((uint8_t *)t28) + 384));
                        void * t30 = (void *)(((uint8_t *)t29) + 8);
                        void * t31 = gm_l0;
                        void * t32 = (void *)(((uint8_t *)t31) + 440);
                        void * t33 = gm_l0;
                        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 384));
                        gm_t88rcucg1b7uk t35 = gm_l7;
                        gm_t88rcucg1b7uk t36 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t32, t34, t35);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_kind_jcnt4hm((void *)&gm_l9, t30, GM_CONV(gm_csguankko4lmhd, t36));
                        {
                            {
                                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)13ULL));
                                if (!t38) {
                                    goto gm_lb7;
                                }
                                gm_l8 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l8 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 284, 12);
                        }
gm_lb6:;
                        uint8_t t39 = gm_l8;
                        if (t39) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 283, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t40 = gm_l6;
            uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t41;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_has_optional_operand_279ro7i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_has_optional_operand_279ro7i F;
    void * gm_l0; /* cx */
    void * gm_l1; /* a */
    void * gm_l2; /* b */
    gm_tgglga8ro3isc gm_l3; /* <tmp> */
    gm_tqsk8dt6ib3qq gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t88rcucg1b7uk gm_l7; /* t */
    GM_STACK_CHECK(&F, 335u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    void * t10 = gm_l1;
    gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t10));
    void * t12 = gm_l2;
    gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t12));
    gm_tgglga8ro3isc t14;
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t14 + 0), t11);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t14 + 4), t13);
    gm_l3 = t14;
    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
    gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l3) + 4));
    gm_tqsk8dt6ib3qq t17;
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t17 + 0), t15);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t17 + 4), t16);
    gm_l4 = t17;
    void * t18 = (void *)((uint8_t *)&gm_l4);
    uint64_t t19 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t20;
    GM_ST(void *, (uint8_t *)&t20, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(t19));
    gm_l5 = t20;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t21 = gm_l6;
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t23 = (t21 < t22);
            if (!t23) {
                goto gm_lb1;
            }
            {
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t26 = gm_l6;
                {
                    {
                        gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
                        gm_l7 = t27;
                        void * t28 = gm_l0;
                        void * t29 = GM_LD(void *, (((uint8_t *)t28) + 384));
                        void * t30 = (void *)(((uint8_t *)t29) + 8);
                        void * t31 = gm_l0;
                        void * t32 = (void *)(((uint8_t *)t31) + 440);
                        void * t33 = gm_l0;
                        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 384));
                        gm_t88rcucg1b7uk t35 = gm_l7;
                        gm_t88rcucg1b7uk t36 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t32, t34, t35);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_kind_jcnt4hm((void *)&gm_l9, t30, GM_CONV(gm_csguankko4lmhd, t36));
                        {
                            {
                                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)13ULL));
                                if (!t38) {
                                    goto gm_lb7;
                                }
                                gm_l8 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l8 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 284, 12);
                        }
gm_lb6:;
                        uint8_t t39 = gm_l8;
                        if (t39) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 283, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t40 = gm_l6;
            uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t41;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_literal_tif53t0(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_literal_tif53t0 F;
    void * gm_l0; /* e */
    void * gm_l1; /* inner */
    GM_STACK_CHECK(&F, 51u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    void * t9 = gm_l0;
    {
        {
            {
                {
                    uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
                    uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
                    if (!t11) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
                    uint8_t t13 = (uint8_t)(t12 == ((uint8_t)1ULL));
                    if (!t13) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)9ULL));
            if (!t15) {
                goto gm_lb6;
            }
            void * t16 = GM_LD(void *, ((((uint8_t *)t9) + 8) + 8));
            gm_l1 = t16;
            void * t17 = gm_l1;
            uint8_t t18 = gm_f_is_literal_tif53t0(t17);
            gm_l2 = t18;
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 69, 49);
    }
gm_lb1:;
    uint8_t t19 = gm_l2;
    F.ret = t19;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_neg_expr_p72q1ni(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_neg_expr_p72q1ni F;
    void * gm_l0; /* cx */
    void * gm_l1; /* operand */
    gm_tkn42u7na3t81 gm_l2; /* expect */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* v */
    uint8_t gm_l5; /* literal */
    void * gm_l7; /* r */
    gm_t88rcucg1b7uk gm_l8; /* t */
    GM_STACK_CHECK(&F, 1165u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    uint8_t gm_l12;
    gm_tlehlk3mrhb8h gm_l13;
    void * t14 = gm_l0;
    void * t15 = gm_l1;
    gm_tkn42u7na3t81 t16 = gm_l2;
    void * t17 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t14, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t17;
    void * t18 = gm_l1;
    uint8_t t19 = gm_f_is_literal_tif53t0(t18);
    if (t19) {
        gm_l9 = ((uint8_t)1);
    } else {
        void * t20 = gm_l0;
        void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
        void * t22 = (void *)(((uint8_t *)t21) + 8);
        void * t23 = gm_l4;
        gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t23));
        gm_f_kind_jcnt4hm((void *)&gm_l11, t22, GM_CONV(gm_csguankko4lmhd, t24));
        {
            {
                uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                uint8_t t26 = (uint8_t)(t25 == ((uint8_t)24ULL));
                if (!t26) {
                    goto gm_lb2;
                }
                gm_l10 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l10 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 46, 39);
        }
gm_lb1:;
        uint8_t t27 = gm_l10;
        gm_l9 = t27;
    }
    uint8_t t28 = gm_l9;
    gm_l5 = t28;
    void * t29 = gm_l4;
    {
        {
            uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)0ULL));
            if (!t31) {
                goto gm_lb5;
            }
            memmove(((uint8_t *)&F.l6), ((((uint8_t *)t29) + 8) + 8), 48);
            uint8_t t32 = gm_l5;
            if (t32) {
                {
                    void * t33 = gm_l4;
                    gm_tbil905j7kv47 t34;
                    gm_f_neg_agd5c5k((void *)&t34, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l6)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t2utdmquh0c0o t35;
                    GM_ST(uint8_t, (uint8_t *)&t35 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t35 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t35 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t35 + 56, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t35 + 8), t34);
                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t33) + 8), t35);
                }
                void * t36 = gm_l4;
                gm_tl874t2atnlh3 t37 = gm_l3;
                GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t36) + 72), t37);
                void * t38 = gm_l4;
                F.ret = t38;
                goto gm_fret;
            }
            goto gm_lb4;
        }
gm_lb5:;
        {
            uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)2ULL));
            if (!t40) {
                goto gm_lb6;
            }
            void * t41 = GM_LD(void *, ((((uint8_t *)t29) + 8) + 8));
            gm_l7 = t41;
            {
                {
                    uint8_t t42 = gm_l5;
                    if (!t42) {
                        goto gm_lb8;
                    }
                    {
                        void * t43 = gm_l7;
                        uint8_t t44 = gm_f_is_zero_5aept6u(&(*(gm_t5sshbe29di0m *)((uint8_t *)t43)));
                        uint8_t t45 = (uint8_t)!t44;
                        if (!t45) {
                            goto gm_lb8;
                        }
                    }
                    {
                        void * t46 = gm_l4;
                        void * t47 = gm_l7;
                        gm_t5sshbe29di0m t48;
                        gm_f_neg_0u9uqg6((void *)&t48, (void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)t47)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t2utdmquh0c0o t49;
                        gm_f_untyped_float_m6lbr0g((void *)&t49, (void *)NULL, cx, NULL, &t48);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t46) + 8), t49);
                    }
                    void * t50 = gm_l4;
                    gm_tl874t2atnlh3 t51 = gm_l3;
                    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t50) + 72), t51);
                    void * t52 = gm_l4;
                    F.ret = t52;
                    goto gm_fret;
                }
gm_lb8:;
            }
gm_lb7:;
            goto gm_lb4;
        }
gm_lb6:;
        {
            goto gm_lb4;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 47, 5);
    }
gm_lb4:;
    void * t53 = gm_l0;
    void * t54 = (void *)(((uint8_t *)t53) + 440);
    void * t55 = gm_l0;
    void * t56 = GM_LD(void *, (((uint8_t *)t55) + 384));
    void * t57 = gm_l4;
    gm_t88rcucg1b7uk t58 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t57));
    gm_t88rcucg1b7uk t59 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t54, t56, t58);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t59;
    void * t60 = gm_l0;
    void * t61 = GM_LD(void *, (((uint8_t *)t60) + 384));
    void * t62 = (void *)(((uint8_t *)t61) + 8);
    gm_t88rcucg1b7uk t63 = gm_l8;
    uint8_t t64 = gm_f_is_vector_gkq6b88(t62, GM_CONV(gm_csguankko4lmhd, t63));
    if (t64) {
        void * t65 = gm_l0;
        void * t66 = gm_l4;
        gm_tl874t2atnlh3 t67 = gm_l3;
        gm_t9qkh0rsooc8d t68;
        GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)0ULL));
        void * t69 = gm_f_vector_unary_2mbe97t((void *)NULL, cx, NULL, t65, t68, t66, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t69;
        goto gm_fret;
    }
    void * t70 = gm_l0;
    void * t71 = gm_l4;
    gm_t88rcucg1b7uk t72 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t71));
    uint8_t t73 = gm_f_is_compound_number_kbipjl5((void *)NULL, cx, NULL, t70, t72);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t73) {
        void * t74 = gm_l0;
        void * t75 = gm_l4;
        gm_tl874t2atnlh3 t76 = gm_l3;
        gm_t9qkh0rsooc8d t77;
        GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)0ULL));
        void * t78 = gm_f_compound_number_unary_4h478fs((void *)NULL, cx, NULL, t74, t77, t75, t76);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t78;
        goto gm_fret;
    }
    {
        void * t79 = gm_l0;
        void * t80 = GM_LD(void *, (((uint8_t *)t79) + 384));
        void * t81 = (void *)(((uint8_t *)t80) + 8);
        gm_t88rcucg1b7uk t82 = gm_l8;
        gm_f_kind_jcnt4hm((void *)&gm_l13, t81, GM_CONV(gm_csguankko4lmhd, t82));
    }
    {
        {
            uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
            uint8_t t84 = (uint8_t)(t83 == ((uint8_t)17ULL));
            if (!t84) {
                goto gm_lb11;
            }
            gm_l12 = ((uint8_t)1);
            goto gm_lb10;
        }
gm_lb11:;
        {
            gm_l12 = ((uint8_t)0);
            goto gm_lb10;
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 64, 8);
    }
gm_lb10:;
    uint8_t t85 = gm_l12;
    if (t85) {
        void * t86 = gm_l0;
        gm_tl874t2atnlh3 t87 = gm_l3;
        gm_b16_8 t88;
        GM_ST(void *, (uint8_t *)&t88, (void *)(gm_shnmjdmsj431f));
        GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(16));
        void * t89 = gm_f_unsupported_r3r7qdh((void *)NULL, cx, NULL, t86, t87, t88);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t89;
        goto gm_fret;
    }
    {
        void * t90 = gm_l0;
        void * t91 = (void *)(((uint8_t *)t90) + 536);
        void * t92 = gm_l4;
        gm_t88rcucg1b7uk t93 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t92));
        gm_tl874t2atnlh3 t94 = gm_l3;
        gm_b16_8 t95;
        GM_ST(void *, (uint8_t *)&t95, (void *)(gm_skolmnfc0ccbd));
        GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(1));
        gm_t91vm1g0k2rpm t96;
        GM_ST(uint16_t, (uint8_t *)&t96 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t96 + 36, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t96 + 0), t93);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t96 + 4), t94);
        GM_ST(gm_b16_8, ((uint8_t *)&t96 + 16), t95);
        GM_ST(uint8_t, ((uint8_t *)&t96 + 32), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t96 + 33), ((uint8_t)1));
        gm_tpm220j5qhjke t97;
        GM_ST(uint8_t, (uint8_t *)&t97 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t97 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t97 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)3ULL));
        GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t97 + 8), t96);
        gm_b0_1 t98 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t91, &t97);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t99 = gm_l4;
        gm_t88rcucg1b7uk t100 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t99));
        void * t101 = gm_l4;
        gm_t9qkh0rsooc8d t102;
        GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)0ULL));
        gm_t8ghgl2jj0qha t103;
        GM_ST(uint8_t, (uint8_t *)&t103 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t103 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t103 + 0), t102);
        GM_ST(void *, ((uint8_t *)&t103 + 8), t101);
        gm_tl874t2atnlh3 t104 = gm_l3;
        gm_t2utdmquh0c0o t105;
        memset(&t105, 0, sizeof t105);
        GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)30ULL));
        GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t105 + 8), t103);
        void * t106 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t100, &t105, t104);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t106;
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
__attribute__((aligned(4))) void * gm_f_neg_expr_p72q1ni_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_neg_expr_p72q1ni F;
    void * gm_l0; /* cx */
    void * gm_l1; /* operand */
    gm_tkn42u7na3t81 gm_l2; /* expect */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* v */
    uint8_t gm_l5; /* literal */
    void * gm_l7; /* r */
    gm_t88rcucg1b7uk gm_l8; /* t */
    GM_STACK_CHECK(&F, 1165u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    uint8_t gm_l12;
    gm_tlehlk3mrhb8h gm_l13;
    void * t14 = gm_l0;
    void * t15 = gm_l1;
    gm_tkn42u7na3t81 t16 = gm_l2;
    void * t17 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t14, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t17;
    void * t18 = gm_l1;
    uint8_t t19 = gm_f_is_literal_tif53t0(t18);
    if (t19) {
        gm_l9 = ((uint8_t)1);
    } else {
        void * t20 = gm_l0;
        void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
        void * t22 = (void *)(((uint8_t *)t21) + 8);
        void * t23 = gm_l4;
        gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t23));
        gm_f_kind_jcnt4hm((void *)&gm_l11, t22, GM_CONV(gm_csguankko4lmhd, t24));
        {
            {
                uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                uint8_t t26 = (uint8_t)(t25 == ((uint8_t)24ULL));
                if (!t26) {
                    goto gm_lb2;
                }
                gm_l10 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l10 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 46, 39);
        }
gm_lb1:;
        uint8_t t27 = gm_l10;
        gm_l9 = t27;
    }
    uint8_t t28 = gm_l9;
    gm_l5 = t28;
    void * t29 = gm_l4;
    {
        {
            uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)0ULL));
            if (!t31) {
                goto gm_lb5;
            }
            memmove(((uint8_t *)&F.l6), ((((uint8_t *)t29) + 8) + 8), 48);
            uint8_t t32 = gm_l5;
            if (t32) {
                {
                    void * t33 = gm_l4;
                    gm_tbil905j7kv47 t34;
                    gm_f_neg_agd5c5k_sso7d0d((void *)&t34, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l6)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t2utdmquh0c0o t35;
                    GM_ST(uint8_t, (uint8_t *)&t35 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t35 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t35 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t35 + 56, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t35 + 8), t34);
                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t33) + 8), t35);
                }
                void * t36 = gm_l4;
                gm_tl874t2atnlh3 t37 = gm_l3;
                GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t36) + 72), t37);
                void * t38 = gm_l4;
                F.ret = t38;
                goto gm_fret;
            }
            goto gm_lb4;
        }
gm_lb5:;
        {
            uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)2ULL));
            if (!t40) {
                goto gm_lb6;
            }
            void * t41 = GM_LD(void *, ((((uint8_t *)t29) + 8) + 8));
            gm_l7 = t41;
            {
                {
                    uint8_t t42 = gm_l5;
                    if (!t42) {
                        goto gm_lb8;
                    }
                    {
                        void * t43 = gm_l7;
                        uint8_t t44 = gm_f_is_zero_5aept6u(&(*(gm_t5sshbe29di0m *)((uint8_t *)t43)));
                        uint8_t t45 = (uint8_t)!t44;
                        if (!t45) {
                            goto gm_lb8;
                        }
                    }
                    {
                        void * t46 = gm_l4;
                        void * t47 = gm_l7;
                        gm_t5sshbe29di0m t48;
                        gm_f_neg_0u9uqg6_sso7d0d((void *)&t48, (void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)t47)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t2utdmquh0c0o t49;
                        gm_f_untyped_float_m6lbr0g_sso7d0d((void *)&t49, (void *)NULL, cx, NULL, &t48);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t46) + 8), t49);
                    }
                    void * t50 = gm_l4;
                    gm_tl874t2atnlh3 t51 = gm_l3;
                    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t50) + 72), t51);
                    void * t52 = gm_l4;
                    F.ret = t52;
                    goto gm_fret;
                }
gm_lb8:;
            }
gm_lb7:;
            goto gm_lb4;
        }
gm_lb6:;
        {
            goto gm_lb4;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 47, 5);
    }
gm_lb4:;
    void * t53 = gm_l0;
    void * t54 = (void *)(((uint8_t *)t53) + 440);
    void * t55 = gm_l0;
    void * t56 = GM_LD(void *, (((uint8_t *)t55) + 384));
    void * t57 = gm_l4;
    gm_t88rcucg1b7uk t58 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t57));
    gm_t88rcucg1b7uk t59 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t54, t56, t58);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t59;
    void * t60 = gm_l0;
    void * t61 = GM_LD(void *, (((uint8_t *)t60) + 384));
    void * t62 = (void *)(((uint8_t *)t61) + 8);
    gm_t88rcucg1b7uk t63 = gm_l8;
    uint8_t t64 = gm_f_is_vector_gkq6b88(t62, GM_CONV(gm_csguankko4lmhd, t63));
    if (t64) {
        void * t65 = gm_l0;
        void * t66 = gm_l4;
        gm_tl874t2atnlh3 t67 = gm_l3;
        gm_t9qkh0rsooc8d t68;
        GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)0ULL));
        void * t69 = gm_f_vector_unary_2mbe97t_sso7d0d((void *)NULL, cx, NULL, t65, t68, t66, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t69;
        goto gm_fret;
    }
    void * t70 = gm_l0;
    void * t71 = gm_l4;
    gm_t88rcucg1b7uk t72 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t71));
    uint8_t t73 = gm_f_is_compound_number_kbipjl5_sso7d0d((void *)NULL, cx, NULL, t70, t72);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t73) {
        void * t74 = gm_l0;
        void * t75 = gm_l4;
        gm_tl874t2atnlh3 t76 = gm_l3;
        gm_t9qkh0rsooc8d t77;
        GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)0ULL));
        void * t78 = gm_f_compound_number_unary_4h478fs_sso7d0d((void *)NULL, cx, NULL, t74, t77, t75, t76);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t78;
        goto gm_fret;
    }
    {
        void * t79 = gm_l0;
        void * t80 = GM_LD(void *, (((uint8_t *)t79) + 384));
        void * t81 = (void *)(((uint8_t *)t80) + 8);
        gm_t88rcucg1b7uk t82 = gm_l8;
        gm_f_kind_jcnt4hm((void *)&gm_l13, t81, GM_CONV(gm_csguankko4lmhd, t82));
    }
    {
        {
            uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
            uint8_t t84 = (uint8_t)(t83 == ((uint8_t)17ULL));
            if (!t84) {
                goto gm_lb11;
            }
            gm_l12 = ((uint8_t)1);
            goto gm_lb10;
        }
gm_lb11:;
        {
            gm_l12 = ((uint8_t)0);
            goto gm_lb10;
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 64, 8);
    }
gm_lb10:;
    uint8_t t85 = gm_l12;
    if (t85) {
        void * t86 = gm_l0;
        gm_tl874t2atnlh3 t87 = gm_l3;
        gm_b16_8 t88;
        GM_ST(void *, (uint8_t *)&t88, (void *)(gm_shnmjdmsj431f));
        GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(16));
        void * t89 = gm_f_unsupported_r3r7qdh_sso7d0d((void *)NULL, cx, NULL, t86, t87, t88);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t89;
        goto gm_fret;
    }
    {
        void * t90 = gm_l0;
        void * t91 = (void *)(((uint8_t *)t90) + 536);
        void * t92 = gm_l4;
        gm_t88rcucg1b7uk t93 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t92));
        gm_tl874t2atnlh3 t94 = gm_l3;
        gm_b16_8 t95;
        GM_ST(void *, (uint8_t *)&t95, (void *)(gm_skolmnfc0ccbd));
        GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(1));
        gm_t91vm1g0k2rpm t96;
        GM_ST(uint16_t, (uint8_t *)&t96 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t96 + 36, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t96 + 0), t93);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t96 + 4), t94);
        GM_ST(gm_b16_8, ((uint8_t *)&t96 + 16), t95);
        GM_ST(uint8_t, ((uint8_t *)&t96 + 32), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t96 + 33), ((uint8_t)1));
        gm_tpm220j5qhjke t97;
        GM_ST(uint8_t, (uint8_t *)&t97 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t97 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t97 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)3ULL));
        GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t97 + 8), t96);
        gm_b0_1 t98 = gm_f_push_7koe9lk_sso7d0d((void *)NULL, cx, NULL, t91, &t97);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t99 = gm_l4;
        gm_t88rcucg1b7uk t100 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t99));
        void * t101 = gm_l4;
        gm_t9qkh0rsooc8d t102;
        GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)0ULL));
        gm_t8ghgl2jj0qha t103;
        GM_ST(uint8_t, (uint8_t *)&t103 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t103 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t103 + 0), t102);
        GM_ST(void *, ((uint8_t *)&t103 + 8), t101);
        gm_tl874t2atnlh3 t104 = gm_l3;
        gm_t2utdmquh0c0o t105;
        memset(&t105, 0, sizeof t105);
        GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)30ULL));
        GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t105 + 8), t103);
        void * t106 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t100, &t105, t104);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t106;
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
extern __attribute__((aligned(4))) void gm_f_nested_padding_mask_0t1gu5q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) void gm_f_nested_padding_mask_0t1gu5q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_pointer_arith_abqsrkl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_pointer_arith_abqsrkl F;
    void * gm_l0; /* cx */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    void * gm_l2; /* lhs */
    void * gm_l3; /* rhs */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* lt */
    void * gm_l7; /* r */
    gm_t88rcucg1b7uk gm_l8; /* rt */
    uint8_t gm_l9; /* sub */
    gm_t88rcucg1b7uk gm_l10; /* elem */
    gm_t88rcucg1b7uk gm_l11; /* le */
    gm_t88rcucg1b7uk gm_l12; /* ro */
    void * gm_l13; /* l */
    void * gm_l14; /* r2 */
    gm_t5fru0lp11n7t gm_l15; /* <temporary array> */
    gm_t5fru0lp11n7t gm_l16; /* <temporary array> */
    GM_STACK_CHECK(&F, 1492u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tlehlk3mrhb8h gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    uint8_t gm_l19;
    gm_b16_8 gm_l20;
    uint8_t gm_l21;
    gm_tlehlk3mrhb8h gm_l22;
    gm_t15hmfia7l7vj gm_l23;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 384));
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    gm_l5 = t16;
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 440);
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
    void * t21 = gm_l2;
    gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t21));
    gm_t88rcucg1b7uk t23 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t18, t20, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t23;
    void * t24 = gm_l0;
    void * t25 = gm_l3;
    gm_tkn42u7na3t81 t26;
    memset(&t26, 0, sizeof t26);
    void * t27 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t24, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t27;
    void * t28 = gm_l0;
    void * t29 = (void *)(((uint8_t *)t28) + 440);
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 384));
    void * t32 = gm_l7;
    gm_t88rcucg1b7uk t33 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t32));
    gm_t88rcucg1b7uk t34 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t29, t31, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t34;
    {
        {
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)1ULL));
            if (!t36) {
                goto gm_lb2;
            }
            gm_l9 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l9 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 259, 12);
    }
gm_lb1:;
    {
        {
            void * t37 = gm_l5;
            gm_t88rcucg1b7uk t38 = gm_l8;
            gm_f_kind_jcnt4hm((void *)&gm_l17, t37, GM_CONV(gm_csguankko4lmhd, t38));
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)9ULL));
            if (!t40) {
                goto gm_lb5;
            }
            gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l17) + 8) + 4));
            gm_l10 = t41;
            {
                {
                    {
                        void * t42 = gm_l5;
                        gm_t88rcucg1b7uk t43 = gm_l6;
                        gm_f_kind_jcnt4hm((void *)&gm_l18, t42, GM_CONV(gm_csguankko4lmhd, t43));
                    }
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)9ULL));
                    if (!t45) {
                        goto gm_lb7;
                    }
                    gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l18) + 8) + 4));
                    gm_l11 = t46;
                    uint8_t t47 = gm_l9;
                    uint8_t t48 = (uint8_t)!t47;
                    if (t48) {
                        gm_l19 = ((uint8_t)1);
                    } else {
                        gm_t88rcucg1b7uk t49 = gm_l10;
                        gm_t88rcucg1b7uk t50 = gm_l11;
                        uint8_t t51 = (!gm_eq9m6mvtmgde(((uint8_t *)&t49), ((uint8_t *)&t50)));
                        gm_l19 = t51;
                    }
                    uint8_t t52 = gm_l19;
                    if (t52) {
                        void * t53 = gm_l0;
                        gm_tl874t2atnlh3 t54 = gm_l4;
                        uint8_t t55 = gm_l9;
                        if (t55) {
                            gm_b16_8 t56;
                            GM_ST(void *, (uint8_t *)&t56, (void *)(gm_sa7q2bqmn8lgb));
                            GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(8));
                            gm_l20 = t56;
                        } else {
                            gm_b16_8 t57;
                            GM_ST(void *, (uint8_t *)&t57, (void *)(gm_s4o70d89183c2));
                            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(3));
                            gm_l20 = t57;
                        }
                        gm_b16_8 t58 = gm_l20;
                        void * t59 = gm_l0;
                        gm_t88rcucg1b7uk t60 = gm_l6;
                        gm_b16_8 t61 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t59, t60);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t62 = gm_l0;
                        gm_t88rcucg1b7uk t63 = gm_l8;
                        gm_b16_8 t64 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t62, t63);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tfeab279c16rr t65;
                        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t58);
                        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 16), t61);
                        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 32), t64);
                        gm_b16_8 t66 = gm_f_format_sfq90nb((void *)NULL, cx, NULL, &t65);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
                        gm_b0_1 t68 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t53, t54, t67);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t69 = gm_l0;
                        void * t70 = GM_LD(void *, (((uint8_t *)t69) + 384));
                        gm_tl874t2atnlh3 t71 = gm_l4;
                        void * t72 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t70, t71);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t72;
                        goto gm_fret;
                    }
                    void * t73 = gm_l5;
                    gm_t88rcucg1b7uk t74 = gm_l10;
                    gm_t88rcucg1b7uk t75 = gm_f_many_ptr_l4v11f8((void *)NULL, cx, NULL, t73, ((uint8_t)1), t74);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l12 = t75;
                    void * t76 = gm_l0;
                    void * t77 = gm_l2;
                    gm_t88rcucg1b7uk t78 = gm_l12;
                    void * t79 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t76, t77, t78);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l13 = t79;
                    void * t80 = gm_l0;
                    void * t81 = gm_l7;
                    gm_t88rcucg1b7uk t82 = gm_l12;
                    void * t83 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t80, t81, t82);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t83;
                    {
                        void * t84 = gm_l5;
                        gm_t15hmfia7l7vj t85;
                        GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t85 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)13ULL));
                        gm_tlehlk3mrhb8h t86;
                        memset(&t86, 0, sizeof t86);
                        GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)2ULL));
                        gm_t88rcucg1b7uk t87 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t84, &t86);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t88 = gm_l13;
                        void * t89 = gm_l14;
                        gm_t5fru0lp11n7t t90;
                        GM_ST(void *, ((uint8_t *)&t90 + 0), t88);
                        GM_ST(void *, ((uint8_t *)&t90 + 8), t89);
                        gm_l15 = t90;
                        void * t91 = (void *)((uint8_t *)&gm_l15);
                        uint64_t t92 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t93;
                        GM_ST(void *, (uint8_t *)&t93, (void *)(((uint8_t *)t91 + (uintptr_t)((uint64_t)0ULL) * 8)));
                        GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(t92));
                        gm_tl874t2atnlh3 t94 = gm_l4;
                        void * t95 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t85, t87, t93, t94);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t95;
                        goto gm_fret;
                    }
                }
gm_lb7:;
                void * t96 = gm_l0;
                void * t97 = GM_LD(void *, (((uint8_t *)t96) + 384));
                gm_tl874t2atnlh3 t98 = gm_l4;
                void * t99 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t97, t98);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t99;
                goto gm_fret;
            }
gm_lb6:;
        }
gm_lb5:;
    }
gm_lb4:;
    void * t100 = gm_l5;
    gm_t88rcucg1b7uk t101 = gm_l8;
    gm_f_kind_jcnt4hm((void *)&gm_l22, t100, GM_CONV(gm_csguankko4lmhd, t101));
    {
        {
            uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
            uint8_t t103 = (uint8_t)(t102 == ((uint8_t)24ULL));
            if (!t103) {
                goto gm_lb9;
            }
            gm_l21 = ((uint8_t)1);
            goto gm_lb8;
        }
gm_lb9:;
        {
            gm_l21 = ((uint8_t)0);
            goto gm_lb8;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 272, 8);
    }
gm_lb8:;
    uint8_t t104 = gm_l21;
    if (t104) {
        void * t105 = gm_l0;
        gm_t88rcucg1b7uk t106 = gm_l8;
        void * t107 = gm_l5;
        gm_t88rcucg1b7uk t108 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t107);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t109 = gm_l4;
        gm_b16_8 t110;
        GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sfeo7g7huf2q1));
        GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(16));
        gm_t88rcucg1b7uk t111 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t105, t106, t108, t109, t110);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        {
            {
                gm_t88rcucg1b7uk t112 = gm_l8;
                void * t113 = gm_l5;
                gm_t88rcucg1b7uk t114 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t113);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t115 = (!gm_eq9m6mvtmgde(((uint8_t *)&t112), ((uint8_t *)&t114)));
                if (!t115) {
                    goto gm_lb12;
                }
                gm_t88rcucg1b7uk t116 = gm_l8;
                void * t117 = gm_l5;
                gm_tlehlk3mrhb8h t118;
                memset(&t118, 0, sizeof t118);
                GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)2ULL));
                gm_t88rcucg1b7uk t119 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t117, &t118);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t120 = (!gm_eq9m6mvtmgde(((uint8_t *)&t116), ((uint8_t *)&t119)));
                if (!t120) {
                    goto gm_lb12;
                }
                void * t121 = gm_l5;
                gm_t88rcucg1b7uk t122 = gm_l8;
                uint8_t t123 = gm_f_is_error_8k27gd1(t121, GM_CONV(gm_csguankko4lmhd, t122));
                uint8_t t124 = (uint8_t)!t123;
                if (!t124) {
                    goto gm_lb12;
                }
                void * t125 = gm_l0;
                void * t126 = gm_l7;
                gm_tl874t2atnlh3 t127 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t126) + 72));
                void * t128 = gm_l0;
                gm_t88rcucg1b7uk t129 = gm_l8;
                gm_b16_8 t130 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t128, t129);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t131;
                GM_ST(gm_b16_8, ((uint8_t *)&t131 + 0), t130);
                gm_b16_8 t132 = gm_f_format_33edc64((void *)NULL, cx, NULL, t131);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&t132));
                gm_b0_1 t134 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t125, t127, t133);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t135 = gm_l0;
                void * t136 = GM_LD(void *, (((uint8_t *)t135) + 384));
                gm_tl874t2atnlh3 t137 = gm_l4;
                void * t138 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t136, t137);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t138;
                goto gm_fret;
            }
gm_lb12:;
        }
gm_lb11:;
    }
    uint8_t t139 = gm_l9;
    if (t139) {
        gm_t15hmfia7l7vj t140;
        GM_ST(uint8_t, (uint8_t *)&t140 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t140 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t140 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t140 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t140 + 0), ((uint8_t)12ULL));
        gm_l23 = t140;
    } else {
        gm_t15hmfia7l7vj t141;
        GM_ST(uint8_t, (uint8_t *)&t141 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t141 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t141 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t141 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t141 + 0), ((uint8_t)11ULL));
        gm_l23 = t141;
    }
    gm_t15hmfia7l7vj t142 = gm_l23;
    gm_t88rcucg1b7uk t143 = gm_l6;
    void * t144 = gm_l2;
    void * t145 = gm_l7;
    gm_t5fru0lp11n7t t146;
    GM_ST(void *, ((uint8_t *)&t146 + 0), t144);
    GM_ST(void *, ((uint8_t *)&t146 + 8), t145);
    gm_l16 = t146;
    void * t147 = (void *)((uint8_t *)&gm_l16);
    uint64_t t148 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t149;
    GM_ST(void *, (uint8_t *)&t149, (void *)(((uint8_t *)t147 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t149 + 8, (uintptr_t)(t148));
    gm_tl874t2atnlh3 t150 = gm_l4;
    void * t151 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t142, t143, t149, t150);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t151;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_pointer_arith_abqsrkl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_pointer_arith_abqsrkl F;
    void * gm_l0; /* cx */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    void * gm_l2; /* lhs */
    void * gm_l3; /* rhs */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* lt */
    void * gm_l7; /* r */
    gm_t88rcucg1b7uk gm_l8; /* rt */
    uint8_t gm_l9; /* sub */
    gm_t88rcucg1b7uk gm_l10; /* elem */
    gm_t88rcucg1b7uk gm_l11; /* le */
    gm_t88rcucg1b7uk gm_l12; /* ro */
    void * gm_l13; /* l */
    void * gm_l14; /* r2 */
    gm_t5fru0lp11n7t gm_l15; /* <temporary array> */
    gm_t5fru0lp11n7t gm_l16; /* <temporary array> */
    GM_STACK_CHECK(&F, 1492u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tlehlk3mrhb8h gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    uint8_t gm_l19;
    gm_b16_8 gm_l20;
    uint8_t gm_l21;
    gm_tlehlk3mrhb8h gm_l22;
    gm_t15hmfia7l7vj gm_l23;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 384));
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    gm_l5 = t16;
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 440);
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
    void * t21 = gm_l2;
    gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t21));
    gm_t88rcucg1b7uk t23 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t18, t20, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t23;
    void * t24 = gm_l0;
    void * t25 = gm_l3;
    gm_tkn42u7na3t81 t26;
    memset(&t26, 0, sizeof t26);
    void * t27 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t24, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t27;
    void * t28 = gm_l0;
    void * t29 = (void *)(((uint8_t *)t28) + 440);
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 384));
    void * t32 = gm_l7;
    gm_t88rcucg1b7uk t33 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t32));
    gm_t88rcucg1b7uk t34 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t29, t31, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t34;
    {
        {
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)1ULL));
            if (!t36) {
                goto gm_lb2;
            }
            gm_l9 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l9 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 259, 12);
    }
gm_lb1:;
    {
        {
            void * t37 = gm_l5;
            gm_t88rcucg1b7uk t38 = gm_l8;
            gm_f_kind_jcnt4hm((void *)&gm_l17, t37, GM_CONV(gm_csguankko4lmhd, t38));
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)9ULL));
            if (!t40) {
                goto gm_lb5;
            }
            gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l17) + 8) + 4));
            gm_l10 = t41;
            {
                {
                    {
                        void * t42 = gm_l5;
                        gm_t88rcucg1b7uk t43 = gm_l6;
                        gm_f_kind_jcnt4hm((void *)&gm_l18, t42, GM_CONV(gm_csguankko4lmhd, t43));
                    }
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)9ULL));
                    if (!t45) {
                        goto gm_lb7;
                    }
                    gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l18) + 8) + 4));
                    gm_l11 = t46;
                    uint8_t t47 = gm_l9;
                    uint8_t t48 = (uint8_t)!t47;
                    if (t48) {
                        gm_l19 = ((uint8_t)1);
                    } else {
                        gm_t88rcucg1b7uk t49 = gm_l10;
                        gm_t88rcucg1b7uk t50 = gm_l11;
                        uint8_t t51 = (!gm_eq9m6mvtmgde(((uint8_t *)&t49), ((uint8_t *)&t50)));
                        gm_l19 = t51;
                    }
                    uint8_t t52 = gm_l19;
                    if (t52) {
                        void * t53 = gm_l0;
                        gm_tl874t2atnlh3 t54 = gm_l4;
                        uint8_t t55 = gm_l9;
                        if (t55) {
                            gm_b16_8 t56;
                            GM_ST(void *, (uint8_t *)&t56, (void *)(gm_sa7q2bqmn8lgb));
                            GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(8));
                            gm_l20 = t56;
                        } else {
                            gm_b16_8 t57;
                            GM_ST(void *, (uint8_t *)&t57, (void *)(gm_s4o70d89183c2));
                            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(3));
                            gm_l20 = t57;
                        }
                        gm_b16_8 t58 = gm_l20;
                        void * t59 = gm_l0;
                        gm_t88rcucg1b7uk t60 = gm_l6;
                        gm_b16_8 t61 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t59, t60);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t62 = gm_l0;
                        gm_t88rcucg1b7uk t63 = gm_l8;
                        gm_b16_8 t64 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t62, t63);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tfeab279c16rr t65;
                        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t58);
                        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 16), t61);
                        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 32), t64);
                        gm_b16_8 t66 = gm_f_format_sfq90nb_sso7d0d((void *)NULL, cx, NULL, &t65);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
                        gm_b0_1 t68 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t53, t54, t67);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t69 = gm_l0;
                        void * t70 = GM_LD(void *, (((uint8_t *)t69) + 384));
                        gm_tl874t2atnlh3 t71 = gm_l4;
                        void * t72 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t70, t71);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t72;
                        goto gm_fret;
                    }
                    void * t73 = gm_l5;
                    gm_t88rcucg1b7uk t74 = gm_l10;
                    gm_t88rcucg1b7uk t75 = gm_f_many_ptr_l4v11f8_sso7d0d((void *)NULL, cx, NULL, t73, ((uint8_t)1), t74);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l12 = t75;
                    void * t76 = gm_l0;
                    void * t77 = gm_l2;
                    gm_t88rcucg1b7uk t78 = gm_l12;
                    void * t79 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t76, t77, t78);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l13 = t79;
                    void * t80 = gm_l0;
                    void * t81 = gm_l7;
                    gm_t88rcucg1b7uk t82 = gm_l12;
                    void * t83 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t80, t81, t82);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t83;
                    {
                        void * t84 = gm_l5;
                        gm_t15hmfia7l7vj t85;
                        GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t85 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)13ULL));
                        gm_tlehlk3mrhb8h t86;
                        memset(&t86, 0, sizeof t86);
                        GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)2ULL));
                        gm_t88rcucg1b7uk t87 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t84, &t86);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t88 = gm_l13;
                        void * t89 = gm_l14;
                        gm_t5fru0lp11n7t t90;
                        GM_ST(void *, ((uint8_t *)&t90 + 0), t88);
                        GM_ST(void *, ((uint8_t *)&t90 + 8), t89);
                        gm_l15 = t90;
                        void * t91 = (void *)((uint8_t *)&gm_l15);
                        uint64_t t92 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t93;
                        GM_ST(void *, (uint8_t *)&t93, (void *)(((uint8_t *)t91 + (uintptr_t)((uint64_t)0ULL) * 8)));
                        GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(t92));
                        gm_tl874t2atnlh3 t94 = gm_l4;
                        void * t95 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t85, t87, t93, t94);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t95;
                        goto gm_fret;
                    }
                }
gm_lb7:;
                void * t96 = gm_l0;
                void * t97 = GM_LD(void *, (((uint8_t *)t96) + 384));
                gm_tl874t2atnlh3 t98 = gm_l4;
                void * t99 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t97, t98);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t99;
                goto gm_fret;
            }
gm_lb6:;
        }
gm_lb5:;
    }
gm_lb4:;
    void * t100 = gm_l5;
    gm_t88rcucg1b7uk t101 = gm_l8;
    gm_f_kind_jcnt4hm((void *)&gm_l22, t100, GM_CONV(gm_csguankko4lmhd, t101));
    {
        {
            uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
            uint8_t t103 = (uint8_t)(t102 == ((uint8_t)24ULL));
            if (!t103) {
                goto gm_lb9;
            }
            gm_l21 = ((uint8_t)1);
            goto gm_lb8;
        }
gm_lb9:;
        {
            gm_l21 = ((uint8_t)0);
            goto gm_lb8;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 272, 8);
    }
gm_lb8:;
    uint8_t t104 = gm_l21;
    if (t104) {
        void * t105 = gm_l0;
        gm_t88rcucg1b7uk t106 = gm_l8;
        void * t107 = gm_l5;
        gm_t88rcucg1b7uk t108 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t107);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t109 = gm_l4;
        gm_b16_8 t110;
        GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sfeo7g7huf2q1));
        GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(16));
        gm_t88rcucg1b7uk t111 = gm_f_unify_operands_5sp7j1j_sso7d0d((void *)NULL, cx, NULL, t105, t106, t108, t109, t110);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        {
            {
                gm_t88rcucg1b7uk t112 = gm_l8;
                void * t113 = gm_l5;
                gm_t88rcucg1b7uk t114 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t113);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t115 = (!gm_eq9m6mvtmgde(((uint8_t *)&t112), ((uint8_t *)&t114)));
                if (!t115) {
                    goto gm_lb12;
                }
                gm_t88rcucg1b7uk t116 = gm_l8;
                void * t117 = gm_l5;
                gm_tlehlk3mrhb8h t118;
                memset(&t118, 0, sizeof t118);
                GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)2ULL));
                gm_t88rcucg1b7uk t119 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t117, &t118);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t120 = (!gm_eq9m6mvtmgde(((uint8_t *)&t116), ((uint8_t *)&t119)));
                if (!t120) {
                    goto gm_lb12;
                }
                void * t121 = gm_l5;
                gm_t88rcucg1b7uk t122 = gm_l8;
                uint8_t t123 = gm_f_is_error_8k27gd1(t121, GM_CONV(gm_csguankko4lmhd, t122));
                uint8_t t124 = (uint8_t)!t123;
                if (!t124) {
                    goto gm_lb12;
                }
                void * t125 = gm_l0;
                void * t126 = gm_l7;
                gm_tl874t2atnlh3 t127 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t126) + 72));
                void * t128 = gm_l0;
                gm_t88rcucg1b7uk t129 = gm_l8;
                gm_b16_8 t130 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t128, t129);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t131;
                GM_ST(gm_b16_8, ((uint8_t *)&t131 + 0), t130);
                gm_b16_8 t132 = gm_f_format_33edc64_sso7d0d((void *)NULL, cx, NULL, t131);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&t132));
                gm_b0_1 t134 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t125, t127, t133);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t135 = gm_l0;
                void * t136 = GM_LD(void *, (((uint8_t *)t135) + 384));
                gm_tl874t2atnlh3 t137 = gm_l4;
                void * t138 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t136, t137);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t138;
                goto gm_fret;
            }
gm_lb12:;
        }
gm_lb11:;
    }
    uint8_t t139 = gm_l9;
    if (t139) {
        gm_t15hmfia7l7vj t140;
        GM_ST(uint8_t, (uint8_t *)&t140 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t140 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t140 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t140 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t140 + 0), ((uint8_t)12ULL));
        gm_l23 = t140;
    } else {
        gm_t15hmfia7l7vj t141;
        GM_ST(uint8_t, (uint8_t *)&t141 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t141 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t141 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t141 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t141 + 0), ((uint8_t)11ULL));
        gm_l23 = t141;
    }
    gm_t15hmfia7l7vj t142 = gm_l23;
    gm_t88rcucg1b7uk t143 = gm_l6;
    void * t144 = gm_l2;
    void * t145 = gm_l7;
    gm_t5fru0lp11n7t t146;
    GM_ST(void *, ((uint8_t *)&t146 + 0), t144);
    GM_ST(void *, ((uint8_t *)&t146 + 8), t145);
    gm_l16 = t146;
    void * t147 = (void *)((uint8_t *)&gm_l16);
    uint64_t t148 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t149;
    GM_ST(void *, (uint8_t *)&t149, (void *)(((uint8_t *)t147 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t149 + 8, (uintptr_t)(t148));
    gm_tl874t2atnlh3 t150 = gm_l4;
    void * t151 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t142, t143, t149, t150);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t151;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_range_value_b02g2v9(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, void * a2, void * a3, gm_tkn42u7na3t81 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_range_value_b02g2v9 F;
    void * gm_l0; /* cx */
    uint8_t gm_l1; /* inclusive */
    void * gm_l2; /* lo */
    void * gm_l3; /* hi */
    gm_tkn42u7na3t81 gm_l4; /* expect */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* tys */
    uint32_t gm_l7; /* template */
    gm_tkn42u7na3t81 gm_l8; /* want */
    gm_t88rcucg1b7uk gm_l9; /* x */
    gm_tbngattl1fo51 gm_l10; /* r */
    void * gm_l11; /* l */
    void * gm_l12; /* h */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_tnqk2qt7j42o9 gm_l14; /* <temporary array> */
    gm_t88rcucg1b7uk gm_l15; /* ty */
    GM_STACK_CHECK(&F, 1189u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t9805qtonbsag gm_l17;
    gm_thetuhtouve7f gm_l18;
    gm_t88rcucg1b7uk gm_l19;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, (((uint8_t *)t6) + 384));
    void * t8 = (void *)(((uint8_t *)t7) + 8);
    gm_l6 = t8;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 384));
    uint8_t t11 = gm_l1;
    gm_t9805qtonbsag t12 = gm_f_range_template_dbt7218((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l17 = t12;
    uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l17))[4] != 0);
    if (t13) {
        uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&gm_l17));
        gm_l7 = t14;
    } else {
        void * t15 = gm_l0;
        gm_tl874t2atnlh3 t16 = gm_l5;
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sgjci31f2rs96));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(48));
        gm_b0_1 t18 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t15, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
        gm_tl874t2atnlh3 t21 = gm_l5;
        void * t22 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t20, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t22;
        goto gm_fret;
    }
    gm_tkn42u7na3t81 t23;
    memset(&t23, 0, sizeof t23);
    gm_l8 = t23;
    {
        {
            uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
            if (!t24) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l4));
            gm_l9 = t25;
            {
                {
                    void * t26 = gm_l0;
                    void * t27 = GM_LD(void *, (((uint8_t *)t26) + 384));
                    void * t28 = gm_l0;
                    void * t29 = (void *)(((uint8_t *)t28) + 440);
                    void * t30 = gm_l0;
                    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 384));
                    gm_t88rcucg1b7uk t32 = gm_l9;
                    gm_t88rcucg1b7uk t33 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t29, t31, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_thetuhtouve7f t34 = gm_f_range_of_dmmo768((void *)NULL, cx, NULL, t27, t33);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t34;
                    uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l18))[8] != 0);
                    if (!t35) {
                        goto gm_lb4;
                    }
                    gm_tbngattl1fo51 t36 = GM_LD(gm_tbngattl1fo51, ((uint8_t *)&gm_l18));
                    gm_l10 = t36;
                    uint8_t t37 = GM_LD(uint8_t, ((uint8_t *)&gm_l10));
                    uint8_t t38 = gm_l1;
                    uint8_t t39 = ((t37 == t38));
                    if (t39) {
                        gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l10) + 4));
                        gm_tkn42u7na3t81 t41;
                        GM_ST(uint8_t, (uint8_t *)&t41 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t41 + 6, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t41), t40);
                        ((uint8_t *)&t41)[4] = 1;
                        gm_l8 = t41;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t42 = gm_l0;
    void * t43 = gm_l2;
    gm_tkn42u7na3t81 t44 = gm_l8;
    void * t45 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t42, t43, t44);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t45;
    void * t46 = gm_l0;
    void * t47 = gm_l3;
    uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
    if (t48) {
        gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
        gm_l19 = t49;
    } else {
        void * t50 = gm_l11;
        gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t50));
        gm_l19 = t51;
    }
    gm_t88rcucg1b7uk t52 = gm_l19;
    gm_tkn42u7na3t81 t53;
    GM_ST(uint8_t, (uint8_t *)&t53 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t53 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t53), t52);
    ((uint8_t *)&t53)[4] = 1;
    void * t54 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t46, t47, t53);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t54;
    uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
    if (t55) {
        gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
        gm_l13 = t56;
    } else {
        void * t57 = gm_l0;
        void * t58 = gm_l11;
        gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t58));
        void * t60 = gm_l12;
        gm_t88rcucg1b7uk t61 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t60));
        gm_tl874t2atnlh3 t62 = gm_l5;
        gm_b16_8 t63;
        GM_ST(void *, (uint8_t *)&t63, (void *)(gm_sp6ona76fn0di));
        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(12));
        gm_t88rcucg1b7uk t64 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t57, t59, t61, t62, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t64;
    }
    void * t65 = gm_l6;
    void * t66 = gm_l0;
    void * t67 = (void *)(((uint8_t *)t66) + 440);
    void * t68 = gm_l0;
    void * t69 = GM_LD(void *, (((uint8_t *)t68) + 384));
    gm_t88rcucg1b7uk t70 = gm_l13;
    gm_t88rcucg1b7uk t71 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t67, t69, t70);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t72 = gm_f_has_infer_3o82a0b(t65, GM_CONV(gm_csguankko4lmhd, t71));
    if (t72) {
        void * t73 = gm_l0;
        void * t74 = (void *)(((uint8_t *)t73) + 440);
        void * t75 = gm_l6;
        gm_t88rcucg1b7uk t76 = gm_l13;
        void * t77 = gm_l6;
        gm_t88rcucg1b7uk t78 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t77);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9qkh0rsooc8d t79 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t74, t75, t76, t78);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t80 = gm_l0;
    void * t81 = (void *)(((uint8_t *)t80) + 440);
    void * t82 = gm_l0;
    void * t83 = GM_LD(void *, (((uint8_t *)t82) + 384));
    gm_t88rcucg1b7uk t84 = gm_l13;
    gm_t88rcucg1b7uk t85 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t81, t83, t84);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t85;
    uint8_t t86 = gm_l1;
    if (t86) {
        void * t87 = gm_l0;
        void * t88 = (void *)(((uint8_t *)t87) + 536);
        gm_t88rcucg1b7uk t89 = gm_l13;
        gm_tl874t2atnlh3 t90 = gm_l5;
        gm_b16_8 t91;
        GM_ST(void *, (uint8_t *)&t91, (void *)(gm_svm0rfaqk3b2q));
        GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(3));
        gm_t91vm1g0k2rpm t92;
        GM_ST(uint16_t, (uint8_t *)&t92 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t92 + 36, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t92 + 0), t89);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t92 + 4), t90);
        GM_ST(gm_b16_8, ((uint8_t *)&t92 + 16), t91);
        GM_ST(uint8_t, ((uint8_t *)&t92 + 32), ((uint8_t)1));
        GM_ST(uint8_t, ((uint8_t *)&t92 + 33), ((uint8_t)0));
        gm_tpm220j5qhjke t93;
        GM_ST(uint8_t, (uint8_t *)&t93 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)3ULL));
        GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t93 + 8), t92);
        gm_b0_1 t94 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t88, &t93);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t95 = gm_l0;
        void * t96 = (void *)(((uint8_t *)t95) + 536);
        gm_t88rcucg1b7uk t97 = gm_l13;
        gm_tl874t2atnlh3 t98 = gm_l5;
        gm_t2i8ne5ibd7v4 t99;
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t99 + 0), t97);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t99 + 4), t98);
        gm_tpm220j5qhjke t100;
        GM_ST(uint8_t, (uint8_t *)&t100 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t100 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t100 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t100 + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&t100 + 32, 0);
        GM_ST(uint64_t, (uint8_t *)&t100 + 40, 0);
        GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t2i8ne5ibd7v4, ((uint8_t *)&t100 + 8), t99);
        gm_b0_1 t101 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t96, &t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t102 = gm_l0;
    void * t103 = gm_l11;
    gm_t88rcucg1b7uk t104 = gm_l13;
    void * t105 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t102, t103, t104);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t105;
    void * t106 = gm_l0;
    void * t107 = gm_l12;
    gm_t88rcucg1b7uk t108 = gm_l13;
    void * t109 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t106, t107, t108);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t109;
    void * t110 = gm_l0;
    void * t111 = GM_LD(void *, (((uint8_t *)t110) + 384));
    uint32_t t112 = gm_l7;
    gm_t88rcucg1b7uk t113 = gm_l13;
    gm_tnqk2qt7j42o9 t114;
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t114 + 0), t113);
    gm_l14 = t114;
    void * t115 = (void *)((uint8_t *)&gm_l14);
    uint64_t t116 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t117;
    GM_ST(void *, (uint8_t *)&t117, (void *)(((uint8_t *)t115 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(t116));
    gm_t88rcucg1b7uk t118 = gm_f_instantiate_adt_lbjcui1((void *)NULL, cx, NULL, t111, t112, t117);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t118;
    {
        gm_trqfvmjtt4sij t119;
        gm_f_list_vp1djv1_2((void *)&t119, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t119;
    }
    {
        void * t120 = (void *)((uint8_t *)&F.l16);
        void * t121 = gm_l11;
        gm_b0_1 t122 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t120, &(*(gm_tu9od693vb52r *)((uint8_t *)t121)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t123 = (void *)((uint8_t *)&F.l16);
        void * t124 = gm_l12;
        gm_b0_1 t125 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t123, &(*(gm_tu9od693vb52r *)((uint8_t *)t124)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_t88rcucg1b7uk t126 = gm_l15;
        gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
        gm_tl874t2atnlh3 t128 = gm_l5;
        gm_t2utdmquh0c0o t129;
        memset(&t129, 0, sizeof t129);
        GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)36ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t129 + 8), t127);
        void * t130 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t126, &t129, t128);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t130;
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
__attribute__((aligned(4))) void * gm_f_range_value_b02g2v9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, void * a2, void * a3, gm_tkn42u7na3t81 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_range_value_b02g2v9 F;
    void * gm_l0; /* cx */
    uint8_t gm_l1; /* inclusive */
    void * gm_l2; /* lo */
    void * gm_l3; /* hi */
    gm_tkn42u7na3t81 gm_l4; /* expect */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* tys */
    uint32_t gm_l7; /* template */
    gm_tkn42u7na3t81 gm_l8; /* want */
    gm_t88rcucg1b7uk gm_l9; /* x */
    gm_tbngattl1fo51 gm_l10; /* r */
    void * gm_l11; /* l */
    void * gm_l12; /* h */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_tnqk2qt7j42o9 gm_l14; /* <temporary array> */
    gm_t88rcucg1b7uk gm_l15; /* ty */
    GM_STACK_CHECK(&F, 1189u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t9805qtonbsag gm_l17;
    gm_thetuhtouve7f gm_l18;
    gm_t88rcucg1b7uk gm_l19;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, (((uint8_t *)t6) + 384));
    void * t8 = (void *)(((uint8_t *)t7) + 8);
    gm_l6 = t8;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 384));
    uint8_t t11 = gm_l1;
    gm_t9805qtonbsag t12 = gm_f_range_template_dbt7218_sso7d0d((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l17 = t12;
    uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l17))[4] != 0);
    if (t13) {
        uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&gm_l17));
        gm_l7 = t14;
    } else {
        void * t15 = gm_l0;
        gm_tl874t2atnlh3 t16 = gm_l5;
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sgjci31f2rs96));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(48));
        gm_b0_1 t18 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t15, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
        gm_tl874t2atnlh3 t21 = gm_l5;
        void * t22 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t20, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t22;
        goto gm_fret;
    }
    gm_tkn42u7na3t81 t23;
    memset(&t23, 0, sizeof t23);
    gm_l8 = t23;
    {
        {
            uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
            if (!t24) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l4));
            gm_l9 = t25;
            {
                {
                    void * t26 = gm_l0;
                    void * t27 = GM_LD(void *, (((uint8_t *)t26) + 384));
                    void * t28 = gm_l0;
                    void * t29 = (void *)(((uint8_t *)t28) + 440);
                    void * t30 = gm_l0;
                    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 384));
                    gm_t88rcucg1b7uk t32 = gm_l9;
                    gm_t88rcucg1b7uk t33 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t29, t31, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_thetuhtouve7f t34 = gm_f_range_of_dmmo768_sso7d0d((void *)NULL, cx, NULL, t27, t33);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t34;
                    uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l18))[8] != 0);
                    if (!t35) {
                        goto gm_lb4;
                    }
                    gm_tbngattl1fo51 t36 = GM_LD(gm_tbngattl1fo51, ((uint8_t *)&gm_l18));
                    gm_l10 = t36;
                    uint8_t t37 = GM_LD(uint8_t, ((uint8_t *)&gm_l10));
                    uint8_t t38 = gm_l1;
                    uint8_t t39 = ((t37 == t38));
                    if (t39) {
                        gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l10) + 4));
                        gm_tkn42u7na3t81 t41;
                        GM_ST(uint8_t, (uint8_t *)&t41 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t41 + 6, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t41), t40);
                        ((uint8_t *)&t41)[4] = 1;
                        gm_l8 = t41;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t42 = gm_l0;
    void * t43 = gm_l2;
    gm_tkn42u7na3t81 t44 = gm_l8;
    void * t45 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t42, t43, t44);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t45;
    void * t46 = gm_l0;
    void * t47 = gm_l3;
    uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
    if (t48) {
        gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
        gm_l19 = t49;
    } else {
        void * t50 = gm_l11;
        gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t50));
        gm_l19 = t51;
    }
    gm_t88rcucg1b7uk t52 = gm_l19;
    gm_tkn42u7na3t81 t53;
    GM_ST(uint8_t, (uint8_t *)&t53 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t53 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t53), t52);
    ((uint8_t *)&t53)[4] = 1;
    void * t54 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t46, t47, t53);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t54;
    uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
    if (t55) {
        gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
        gm_l13 = t56;
    } else {
        void * t57 = gm_l0;
        void * t58 = gm_l11;
        gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t58));
        void * t60 = gm_l12;
        gm_t88rcucg1b7uk t61 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t60));
        gm_tl874t2atnlh3 t62 = gm_l5;
        gm_b16_8 t63;
        GM_ST(void *, (uint8_t *)&t63, (void *)(gm_sp6ona76fn0di));
        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(12));
        gm_t88rcucg1b7uk t64 = gm_f_unify_operands_5sp7j1j_sso7d0d((void *)NULL, cx, NULL, t57, t59, t61, t62, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t64;
    }
    void * t65 = gm_l6;
    void * t66 = gm_l0;
    void * t67 = (void *)(((uint8_t *)t66) + 440);
    void * t68 = gm_l0;
    void * t69 = GM_LD(void *, (((uint8_t *)t68) + 384));
    gm_t88rcucg1b7uk t70 = gm_l13;
    gm_t88rcucg1b7uk t71 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t67, t69, t70);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t72 = gm_f_has_infer_3o82a0b(t65, GM_CONV(gm_csguankko4lmhd, t71));
    if (t72) {
        void * t73 = gm_l0;
        void * t74 = (void *)(((uint8_t *)t73) + 440);
        void * t75 = gm_l6;
        gm_t88rcucg1b7uk t76 = gm_l13;
        void * t77 = gm_l6;
        gm_t88rcucg1b7uk t78 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t77);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9qkh0rsooc8d t79 = gm_f_unify_t2qjv2p_sso7d0d((void *)NULL, cx, NULL, t74, t75, t76, t78);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t80 = gm_l0;
    void * t81 = (void *)(((uint8_t *)t80) + 440);
    void * t82 = gm_l0;
    void * t83 = GM_LD(void *, (((uint8_t *)t82) + 384));
    gm_t88rcucg1b7uk t84 = gm_l13;
    gm_t88rcucg1b7uk t85 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t81, t83, t84);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t85;
    uint8_t t86 = gm_l1;
    if (t86) {
        void * t87 = gm_l0;
        void * t88 = (void *)(((uint8_t *)t87) + 536);
        gm_t88rcucg1b7uk t89 = gm_l13;
        gm_tl874t2atnlh3 t90 = gm_l5;
        gm_b16_8 t91;
        GM_ST(void *, (uint8_t *)&t91, (void *)(gm_svm0rfaqk3b2q));
        GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(3));
        gm_t91vm1g0k2rpm t92;
        GM_ST(uint16_t, (uint8_t *)&t92 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t92 + 36, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t92 + 0), t89);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t92 + 4), t90);
        GM_ST(gm_b16_8, ((uint8_t *)&t92 + 16), t91);
        GM_ST(uint8_t, ((uint8_t *)&t92 + 32), ((uint8_t)1));
        GM_ST(uint8_t, ((uint8_t *)&t92 + 33), ((uint8_t)0));
        gm_tpm220j5qhjke t93;
        GM_ST(uint8_t, (uint8_t *)&t93 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)3ULL));
        GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t93 + 8), t92);
        gm_b0_1 t94 = gm_f_push_7koe9lk_sso7d0d((void *)NULL, cx, NULL, t88, &t93);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t95 = gm_l0;
        void * t96 = (void *)(((uint8_t *)t95) + 536);
        gm_t88rcucg1b7uk t97 = gm_l13;
        gm_tl874t2atnlh3 t98 = gm_l5;
        gm_t2i8ne5ibd7v4 t99;
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t99 + 0), t97);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t99 + 4), t98);
        gm_tpm220j5qhjke t100;
        GM_ST(uint8_t, (uint8_t *)&t100 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t100 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t100 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t100 + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&t100 + 32, 0);
        GM_ST(uint64_t, (uint8_t *)&t100 + 40, 0);
        GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t2i8ne5ibd7v4, ((uint8_t *)&t100 + 8), t99);
        gm_b0_1 t101 = gm_f_push_7koe9lk_sso7d0d((void *)NULL, cx, NULL, t96, &t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t102 = gm_l0;
    void * t103 = gm_l11;
    gm_t88rcucg1b7uk t104 = gm_l13;
    void * t105 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t102, t103, t104);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t105;
    void * t106 = gm_l0;
    void * t107 = gm_l12;
    gm_t88rcucg1b7uk t108 = gm_l13;
    void * t109 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t106, t107, t108);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t109;
    void * t110 = gm_l0;
    void * t111 = GM_LD(void *, (((uint8_t *)t110) + 384));
    uint32_t t112 = gm_l7;
    gm_t88rcucg1b7uk t113 = gm_l13;
    gm_tnqk2qt7j42o9 t114;
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t114 + 0), t113);
    gm_l14 = t114;
    void * t115 = (void *)((uint8_t *)&gm_l14);
    uint64_t t116 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t117;
    GM_ST(void *, (uint8_t *)&t117, (void *)(((uint8_t *)t115 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(t116));
    gm_t88rcucg1b7uk t118 = gm_f_instantiate_adt_lbjcui1_sso7d0d((void *)NULL, cx, NULL, t111, t112, t117);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t118;
    {
        gm_trqfvmjtt4sij t119;
        gm_f_list_vp1djv1_2_sso7d0d((void *)&t119, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t119;
    }
    {
        void * t120 = (void *)((uint8_t *)&F.l16);
        void * t121 = gm_l11;
        gm_b0_1 t122 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t120, &(*(gm_tu9od693vb52r *)((uint8_t *)t121)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t123 = (void *)((uint8_t *)&F.l16);
        void * t124 = gm_l12;
        gm_b0_1 t125 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t123, &(*(gm_tu9od693vb52r *)((uint8_t *)t124)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_t88rcucg1b7uk t126 = gm_l15;
        gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
        gm_tl874t2atnlh3 t128 = gm_l5;
        gm_t2utdmquh0c0o t129;
        memset(&t129, 0, sizeof t129);
        GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)36ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t129 + 8), t127);
        void * t130 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t126, &t129, t128);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t130;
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
__attribute__((aligned(4))) void * gm_f_unary_asf0eot(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tkn42u7na3t81 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_unary_asf0eot F;
    void * gm_l0; /* cx */
    gm_t9qkh0rsooc8d gm_l1; /* op */
    void * gm_l2; /* operand */
    gm_tkn42u7na3t81 gm_l3; /* expect */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* v */
    gm_t88rcucg1b7uk gm_l6; /* st */
    gm_t88rcucg1b7uk gm_l7; /* u */
    void * gm_l8; /* x */
    void * gm_l9; /* n */
    void * gm_l11; /* v */
    gm_t88rcucg1b7uk gm_l12; /* t */
    gm_t88rcucg1b7uk gm_l13; /* inner */
    void * gm_l14; /* r */
    GM_STACK_CHECK(&F, 2117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l15;
    gm_tkn42u7na3t81 gm_l16;
    gm_tttf9il9dihkp gm_l17;
    uint8_t gm_l18;
    gm_tlehlk3mrhb8h gm_l19;
    gm_tlehlk3mrhb8h gm_l20;
    uint8_t gm_l21;
    gm_tlehlk3mrhb8h gm_l22;
    {
        {
            {
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
                    if (!t22) {
                        goto gm_lb2;
                    }
                    void * t23 = gm_l0;
                    void * t24 = gm_l2;
                    gm_tkn42u7na3t81 t25 = gm_l3;
                    gm_tl874t2atnlh3 t26 = gm_l4;
                    void * t27 = gm_f_neg_expr_p72q1ni((void *)NULL, cx, NULL, t23, t24, t25, t26);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t27;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
                    if (!t29) {
                        goto gm_lb3;
                    }
                    void * t30 = gm_l0;
                    void * t31 = gm_l2;
                    gm_tkn42u7na3t81 t32 = gm_l3;
                    void * t33 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t30, t31, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l5 = t33;
                    void * t34 = gm_l0;
                    void * t35 = (void *)(((uint8_t *)t34) + 440);
                    void * t36 = gm_l0;
                    void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
                    void * t38 = gm_l5;
                    gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t38));
                    gm_t88rcucg1b7uk t40 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t35, t37, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l6 = t40;
                    void * t41 = gm_l0;
                    void * t42 = GM_LD(void *, (((uint8_t *)t41) + 384));
                    void * t43 = (void *)(((uint8_t *)t42) + 8);
                    gm_t88rcucg1b7uk t44 = gm_l6;
                    uint8_t t45 = gm_f_is_vector_gkq6b88(t43, GM_CONV(gm_csguankko4lmhd, t44));
                    if (t45) {
                        void * t46 = gm_l0;
                        void * t47 = gm_l5;
                        gm_tl874t2atnlh3 t48 = gm_l4;
                        gm_t9qkh0rsooc8d t49;
                        GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)1ULL));
                        void * t50 = gm_f_vector_unary_2mbe97t((void *)NULL, cx, NULL, t46, t49, t47, t48);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t50;
                        goto gm_fret;
                    }
                    void * t51 = gm_l0;
                    gm_t88rcucg1b7uk t52 = gm_l6;
                    uint8_t t53 = gm_f_is_compound_number_kbipjl5((void *)NULL, cx, NULL, t51, t52);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t53) {
                        void * t54 = gm_l0;
                        void * t55 = gm_l5;
                        gm_tl874t2atnlh3 t56 = gm_l4;
                        gm_t9qkh0rsooc8d t57;
                        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)1ULL));
                        void * t58 = gm_f_compound_number_unary_4h478fs((void *)NULL, cx, NULL, t54, t57, t55, t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t58;
                        goto gm_fret;
                    }
                    {
                        {
                            void * t59 = gm_l0;
                            gm_t88rcucg1b7uk t60 = gm_l6;
                            gm_b16_8 t61;
                            GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sa831sfid0hf3));
                            GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(1));
                            gm_tl874t2atnlh3 t62 = gm_l4;
                            gm_tkn42u7na3t81 t63 = gm_f_bits_operand_d1ppvrt((void *)NULL, cx, NULL, t59, t60, t61, t62);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l16 = t63;
                            uint8_t t64 = (uint8_t)((((uint8_t *)&gm_l16))[4] != 0);
                            if (!t64) {
                                goto gm_lb5;
                            }
                            gm_t88rcucg1b7uk t65 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l16));
                            gm_l7 = t65;
                            void * t66 = gm_l5;
                            gm_t88rcucg1b7uk t67 = gm_l7;
                            void * t68 = gm_f_bits_convert_8rcef5o((void *)NULL, cx, NULL, t66, t67);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l8 = t68;
                            gm_t88rcucg1b7uk t69 = gm_l7;
                            void * t70 = gm_l8;
                            gm_t9qkh0rsooc8d t71;
                            GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)1ULL));
                            gm_t8ghgl2jj0qha t72;
                            GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t72 + 4, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 0), t71);
                            GM_ST(void *, ((uint8_t *)&t72 + 8), t70);
                            gm_tl874t2atnlh3 t73 = gm_l4;
                            gm_t2utdmquh0c0o t74;
                            memset(&t74, 0, sizeof t74);
                            GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)30ULL));
                            GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t74 + 8), t72);
                            void * t75 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t69, &t74, t73);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l9 = t75;
                            {
                                {
                                    {
                                        void * t76 = gm_l0;
                                        gm_t88rcucg1b7uk t77 = gm_l6;
                                        gm_f_bits_padding_mask_d4bk9a4((void *)&gm_l17, (void *)NULL, cx, NULL, t76, t77);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t78 = (uint8_t)((((uint8_t *)&gm_l17))[48] != 0);
                                    if (!t78) {
                                        goto gm_lb7;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l17), 48);
                                    }
                                    {
                                        gm_t88rcucg1b7uk t79 = gm_l7;
                                        void * t80 = gm_l9;
                                        gm_t88rcucg1b7uk t81 = gm_l7;
                                        gm_tbil905j7kv47 t82 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l10));
                                        gm_tl874t2atnlh3 t83 = gm_l4;
                                        gm_ts6oqppjh0ba3 t84;
                                        GM_ST(uint8_t, (uint8_t *)&t84 + 1, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)7ULL));
                                        gm_t2utdmquh0c0o t85;
                                        GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t85 + 56, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)0ULL));
                                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t85 + 8), t82);
                                        void * t86 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t81, &t85, t83);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_trl9d7m1k5lbd t87;
                                        GM_ST(uint16_t, (uint8_t *)&t87 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                                        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t87 + 0), t84);
                                        GM_ST(void *, ((uint8_t *)&t87 + 8), t80);
                                        GM_ST(void *, ((uint8_t *)&t87 + 16), t86);
                                        gm_tl874t2atnlh3 t88 = gm_l4;
                                        gm_t2utdmquh0c0o t89;
                                        memset(&t89, 0, sizeof t89);
                                        GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)31ULL));
                                        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t89 + 8), t87);
                                        void * t90 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t79, &t89, t88);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l9 = t90;
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            void * t91 = gm_l9;
                            gm_t88rcucg1b7uk t92 = gm_l6;
                            void * t93 = gm_f_bits_convert_8rcef5o((void *)NULL, cx, NULL, t91, t92);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t93;
                            goto gm_fret;
                        }
gm_lb5:;
                    }
gm_lb4:;
                    {
                        void * t94 = gm_l0;
                        void * t95 = GM_LD(void *, (((uint8_t *)t94) + 384));
                        void * t96 = (void *)(((uint8_t *)t95) + 8);
                        gm_t88rcucg1b7uk t97 = gm_l6;
                        gm_f_kind_jcnt4hm((void *)&gm_l19, t96, GM_CONV(gm_csguankko4lmhd, t97));
                    }
                    {
                        {
                            uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                            uint8_t t99 = (uint8_t)(t98 == ((uint8_t)17ULL));
                            if (!t99) {
                                goto gm_lb9;
                            }
                            gm_l18 = ((uint8_t)1);
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            gm_l18 = ((uint8_t)0);
                            goto gm_lb8;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 21, 12);
                    }
gm_lb8:;
                    uint8_t t100 = gm_l18;
                    if (t100) {
                        void * t101 = gm_l0;
                        gm_tl874t2atnlh3 t102 = gm_l4;
                        gm_b16_8 t103;
                        GM_ST(void *, (uint8_t *)&t103, (void *)(gm_s2svafu2na27p));
                        GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(16));
                        void * t104 = gm_f_unsupported_r3r7qdh((void *)NULL, cx, NULL, t101, t102, t103);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t104;
                        goto gm_fret;
                    }
                    {
                        void * t105 = gm_l0;
                        void * t106 = (void *)(((uint8_t *)t105) + 536);
                        void * t107 = gm_l5;
                        gm_t88rcucg1b7uk t108 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t107));
                        gm_tl874t2atnlh3 t109 = gm_l4;
                        gm_b16_8 t110;
                        GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sa831sfid0hf3));
                        GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(1));
                        gm_t91vm1g0k2rpm t111;
                        GM_ST(uint16_t, (uint8_t *)&t111 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&t111 + 36, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t111 + 0), t108);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t111 + 4), t109);
                        GM_ST(gm_b16_8, ((uint8_t *)&t111 + 16), t110);
                        GM_ST(uint8_t, ((uint8_t *)&t111 + 32), ((uint8_t)1));
                        GM_ST(uint8_t, ((uint8_t *)&t111 + 33), ((uint8_t)0));
                        gm_tpm220j5qhjke t112;
                        GM_ST(uint8_t, (uint8_t *)&t112 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t112 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t112 + 8), t111);
                        gm_b0_1 t113 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t106, &t112);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t114 = gm_l5;
                        gm_t88rcucg1b7uk t115 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t114));
                        void * t116 = gm_l5;
                        gm_t9qkh0rsooc8d t117;
                        GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)1ULL));
                        gm_t8ghgl2jj0qha t118;
                        GM_ST(uint8_t, (uint8_t *)&t118 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t118 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t118 + 4, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t118 + 0), t117);
                        GM_ST(void *, ((uint8_t *)&t118 + 8), t116);
                        gm_tl874t2atnlh3 t119 = gm_l4;
                        gm_t2utdmquh0c0o t120;
                        memset(&t120, 0, sizeof t120);
                        GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)30ULL));
                        GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t120 + 8), t118);
                        void * t121 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t115, &t120, t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l15 = t121;
                    }
                    goto gm_lb1;
                }
gm_lb3:;
            }
            {
                {
                    uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t123 = (uint8_t)(t122 == ((uint8_t)5ULL));
                    if (!t123) {
                        goto gm_lb11;
                    }
                    void * t124 = gm_l0;
                    void * t125 = gm_l2;
                    void * t126 = gm_l0;
                    void * t127 = GM_LD(void *, (((uint8_t *)t126) + 384));
                    void * t128 = (void *)(((uint8_t *)t127) + 8);
                    gm_t88rcucg1b7uk t129 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t128);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tkn42u7na3t81 t130;
                    GM_ST(uint8_t, (uint8_t *)&t130 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t130 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t130), t129);
                    ((uint8_t *)&t130)[4] = 1;
                    void * t131 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t124, t125, t130);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t131;
                    void * t132 = gm_l0;
                    void * t133 = GM_LD(void *, (((uint8_t *)t132) + 384));
                    void * t134 = (void *)(((uint8_t *)t133) + 8);
                    void * t135 = gm_l0;
                    void * t136 = (void *)(((uint8_t *)t135) + 440);
                    void * t137 = gm_l0;
                    void * t138 = GM_LD(void *, (((uint8_t *)t137) + 384));
                    void * t139 = gm_l11;
                    gm_t88rcucg1b7uk t140 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t139));
                    gm_t88rcucg1b7uk t141 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t136, t138, t140);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t142 = gm_f_is_vector_gkq6b88(t134, GM_CONV(gm_csguankko4lmhd, t141));
                    if (t142) {
                        void * t143 = gm_l0;
                        void * t144 = gm_l11;
                        gm_tl874t2atnlh3 t145 = gm_l4;
                        gm_t9qkh0rsooc8d t146;
                        GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)5ULL));
                        void * t147 = gm_f_vector_unary_2mbe97t((void *)NULL, cx, NULL, t143, t146, t144, t145);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t147;
                        goto gm_fret;
                    }
                    void * t148 = gm_l0;
                    void * t149 = gm_l11;
                    void * t150 = gm_f_expect_bool_cdo5g1q((void *)NULL, cx, NULL, t148, t149);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t150;
                    void * t151 = gm_l0;
                    void * t152 = GM_LD(void *, (((uint8_t *)t151) + 384));
                    void * t153 = (void *)(((uint8_t *)t152) + 8);
                    gm_t88rcucg1b7uk t154 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t153);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t155 = gm_l11;
                    gm_t9qkh0rsooc8d t156;
                    GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)2ULL));
                    gm_t8ghgl2jj0qha t157;
                    GM_ST(uint8_t, (uint8_t *)&t157 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t157 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t157 + 4, 0);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t157 + 0), t156);
                    GM_ST(void *, ((uint8_t *)&t157 + 8), t155);
                    gm_tl874t2atnlh3 t158 = gm_l4;
                    gm_t2utdmquh0c0o t159;
                    memset(&t159, 0, sizeof t159);
                    GM_ST(uint8_t, ((uint8_t *)&t159 + 0), ((uint8_t)30ULL));
                    GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t159 + 8), t157);
                    void * t160 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t154, &t159, t158);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t160;
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t161 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t162 = (uint8_t)(t161 == ((uint8_t)2ULL));
                    if (!t162) {
                        goto gm_lb12;
                    }
                    void * t163 = gm_l0;
                    void * t164 = gm_l2;
                    gm_tkn42u7na3t81 t165 = gm_l3;
                    gm_tl874t2atnlh3 t166 = gm_l4;
                    void * t167 = gm_f_addr_of_expr_ffg7r6j((void *)NULL, cx, NULL, t163, t164, t165, t166);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t167;
                    goto gm_lb1;
                }
gm_lb12:;
                {
                    uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t169 = (uint8_t)(t168 == ((uint8_t)3ULL));
                    if (!t169) {
                        goto gm_lb13;
                    }
                    {
                        {
                            uint8_t t170 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
                            if (!t170) {
                                goto gm_lb15;
                            }
                            gm_t88rcucg1b7uk t171 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
                            gm_l12 = t171;
                            {
                                void * t172 = gm_l0;
                                void * t173 = GM_LD(void *, (((uint8_t *)t172) + 384));
                                void * t174 = (void *)(((uint8_t *)t173) + 8);
                                void * t175 = gm_l0;
                                void * t176 = (void *)(((uint8_t *)t175) + 440);
                                void * t177 = gm_l0;
                                void * t178 = GM_LD(void *, (((uint8_t *)t177) + 384));
                                void * t179 = (void *)(((uint8_t *)t178) + 8);
                                gm_t88rcucg1b7uk t180 = gm_l12;
                                gm_t88rcucg1b7uk t181 = gm_f_shallow_8ur803a((void *)NULL, cx, NULL, t176, t179, t180);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_kind_jcnt4hm((void *)&gm_l20, t174, GM_CONV(gm_csguankko4lmhd, t181));
                            }
                            uint8_t t182 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                            uint8_t t183 = (uint8_t)(t182 == ((uint8_t)13ULL));
                            if (!t183) {
                                goto gm_lb15;
                            }
                            gm_t88rcucg1b7uk t184 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l20) + 8));
                            gm_l13 = t184;
                            {
                                void * t185 = gm_l0;
                                void * t186 = GM_LD(void *, (((uint8_t *)t185) + 384));
                                void * t187 = (void *)(((uint8_t *)t186) + 8);
                                void * t188 = gm_l0;
                                void * t189 = (void *)(((uint8_t *)t188) + 440);
                                void * t190 = gm_l0;
                                void * t191 = GM_LD(void *, (((uint8_t *)t190) + 384));
                                void * t192 = (void *)(((uint8_t *)t191) + 8);
                                gm_t88rcucg1b7uk t193 = gm_l13;
                                gm_t88rcucg1b7uk t194 = gm_f_shallow_8ur803a((void *)NULL, cx, NULL, t189, t192, t193);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_kind_jcnt4hm((void *)&gm_l22, t187, GM_CONV(gm_csguankko4lmhd, t194));
                            }
                            {
                                {
                                    uint8_t t195 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
                                    uint8_t t196 = (uint8_t)(t195 == ((uint8_t)14ULL));
                                    if (!t196) {
                                        goto gm_lb17;
                                    }
                                    gm_l21 = ((uint8_t)1);
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    gm_l21 = ((uint8_t)0);
                                    goto gm_lb16;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 34, 97);
                            }
gm_lb16:;
                            uint8_t t197 = gm_l21;
                            if (!t197) {
                                goto gm_lb15;
                            }
                            void * t198 = gm_l0;
                            void * t199 = gm_l2;
                            gm_t88rcucg1b7uk t200 = gm_l13;
                            gm_tkn42u7na3t81 t201;
                            GM_ST(uint8_t, (uint8_t *)&t201 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t201 + 6, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t201), t200);
                            ((uint8_t *)&t201)[4] = 1;
                            gm_tl874t2atnlh3 t202 = gm_l4;
                            void * t203 = gm_f_make_err_expr_6arm2q7((void *)NULL, cx, NULL, t198, t199, t201, t202);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l14 = t203;
                            void * t204 = gm_l0;
                            void * t205 = gm_l14;
                            gm_t88rcucg1b7uk t206 = gm_l12;
                            void * t207 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t204, t205, t206);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t207;
                            goto gm_fret;
                        }
gm_lb15:;
                    }
gm_lb14:;
                    void * t208 = gm_l0;
                    void * t209 = gm_l2;
                    gm_tkn42u7na3t81 t210 = gm_l3;
                    gm_tl874t2atnlh3 t211 = gm_l4;
                    void * t212 = gm_f_make_err_expr_6arm2q7((void *)NULL, cx, NULL, t208, t209, t210, t211);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t212;
                    goto gm_lb1;
                }
gm_lb13:;
            }
            {
                {
                    uint8_t t213 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t214 = (uint8_t)(t213 == ((uint8_t)4ULL));
                    if (!t214) {
                        goto gm_lb19;
                    }
                    void * t215 = gm_l0;
                    void * t216 = gm_l2;
                    gm_tl874t2atnlh3 t217 = gm_l4;
                    void * t218 = gm_f_try_expr_ntgm5mj((void *)NULL, cx, NULL, t215, t216, t217);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t218;
                    goto gm_lb1;
                }
gm_lb19:;
                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 7, 119);
            }
        }
gm_lb1:;
    }
    {
        void * t219 = gm_l15;
        F.ret = t219;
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
__attribute__((aligned(4))) void * gm_f_unary_asf0eot_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tkn42u7na3t81 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_unary_asf0eot F;
    void * gm_l0; /* cx */
    gm_t9qkh0rsooc8d gm_l1; /* op */
    void * gm_l2; /* operand */
    gm_tkn42u7na3t81 gm_l3; /* expect */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* v */
    gm_t88rcucg1b7uk gm_l6; /* st */
    gm_t88rcucg1b7uk gm_l7; /* u */
    void * gm_l8; /* x */
    void * gm_l9; /* n */
    void * gm_l11; /* v */
    gm_t88rcucg1b7uk gm_l12; /* t */
    gm_t88rcucg1b7uk gm_l13; /* inner */
    void * gm_l14; /* r */
    GM_STACK_CHECK(&F, 2117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l15;
    gm_tkn42u7na3t81 gm_l16;
    gm_tttf9il9dihkp gm_l17;
    uint8_t gm_l18;
    gm_tlehlk3mrhb8h gm_l19;
    gm_tlehlk3mrhb8h gm_l20;
    uint8_t gm_l21;
    gm_tlehlk3mrhb8h gm_l22;
    {
        {
            {
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
                    if (!t22) {
                        goto gm_lb2;
                    }
                    void * t23 = gm_l0;
                    void * t24 = gm_l2;
                    gm_tkn42u7na3t81 t25 = gm_l3;
                    gm_tl874t2atnlh3 t26 = gm_l4;
                    void * t27 = gm_f_neg_expr_p72q1ni_sso7d0d((void *)NULL, cx, NULL, t23, t24, t25, t26);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t27;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
                    if (!t29) {
                        goto gm_lb3;
                    }
                    void * t30 = gm_l0;
                    void * t31 = gm_l2;
                    gm_tkn42u7na3t81 t32 = gm_l3;
                    void * t33 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t30, t31, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l5 = t33;
                    void * t34 = gm_l0;
                    void * t35 = (void *)(((uint8_t *)t34) + 440);
                    void * t36 = gm_l0;
                    void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
                    void * t38 = gm_l5;
                    gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t38));
                    gm_t88rcucg1b7uk t40 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t35, t37, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l6 = t40;
                    void * t41 = gm_l0;
                    void * t42 = GM_LD(void *, (((uint8_t *)t41) + 384));
                    void * t43 = (void *)(((uint8_t *)t42) + 8);
                    gm_t88rcucg1b7uk t44 = gm_l6;
                    uint8_t t45 = gm_f_is_vector_gkq6b88(t43, GM_CONV(gm_csguankko4lmhd, t44));
                    if (t45) {
                        void * t46 = gm_l0;
                        void * t47 = gm_l5;
                        gm_tl874t2atnlh3 t48 = gm_l4;
                        gm_t9qkh0rsooc8d t49;
                        GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)1ULL));
                        void * t50 = gm_f_vector_unary_2mbe97t_sso7d0d((void *)NULL, cx, NULL, t46, t49, t47, t48);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t50;
                        goto gm_fret;
                    }
                    void * t51 = gm_l0;
                    gm_t88rcucg1b7uk t52 = gm_l6;
                    uint8_t t53 = gm_f_is_compound_number_kbipjl5_sso7d0d((void *)NULL, cx, NULL, t51, t52);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t53) {
                        void * t54 = gm_l0;
                        void * t55 = gm_l5;
                        gm_tl874t2atnlh3 t56 = gm_l4;
                        gm_t9qkh0rsooc8d t57;
                        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)1ULL));
                        void * t58 = gm_f_compound_number_unary_4h478fs_sso7d0d((void *)NULL, cx, NULL, t54, t57, t55, t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t58;
                        goto gm_fret;
                    }
                    {
                        {
                            void * t59 = gm_l0;
                            gm_t88rcucg1b7uk t60 = gm_l6;
                            gm_b16_8 t61;
                            GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sa831sfid0hf3));
                            GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(1));
                            gm_tl874t2atnlh3 t62 = gm_l4;
                            gm_tkn42u7na3t81 t63 = gm_f_bits_operand_d1ppvrt_sso7d0d((void *)NULL, cx, NULL, t59, t60, t61, t62);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l16 = t63;
                            uint8_t t64 = (uint8_t)((((uint8_t *)&gm_l16))[4] != 0);
                            if (!t64) {
                                goto gm_lb5;
                            }
                            gm_t88rcucg1b7uk t65 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l16));
                            gm_l7 = t65;
                            void * t66 = gm_l5;
                            gm_t88rcucg1b7uk t67 = gm_l7;
                            void * t68 = gm_f_bits_convert_8rcef5o_sso7d0d((void *)NULL, cx, NULL, t66, t67);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l8 = t68;
                            gm_t88rcucg1b7uk t69 = gm_l7;
                            void * t70 = gm_l8;
                            gm_t9qkh0rsooc8d t71;
                            GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)1ULL));
                            gm_t8ghgl2jj0qha t72;
                            GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t72 + 4, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 0), t71);
                            GM_ST(void *, ((uint8_t *)&t72 + 8), t70);
                            gm_tl874t2atnlh3 t73 = gm_l4;
                            gm_t2utdmquh0c0o t74;
                            memset(&t74, 0, sizeof t74);
                            GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)30ULL));
                            GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t74 + 8), t72);
                            void * t75 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t69, &t74, t73);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l9 = t75;
                            {
                                {
                                    {
                                        void * t76 = gm_l0;
                                        gm_t88rcucg1b7uk t77 = gm_l6;
                                        gm_f_bits_padding_mask_d4bk9a4_sso7d0d((void *)&gm_l17, (void *)NULL, cx, NULL, t76, t77);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t78 = (uint8_t)((((uint8_t *)&gm_l17))[48] != 0);
                                    if (!t78) {
                                        goto gm_lb7;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l17), 48);
                                    }
                                    {
                                        gm_t88rcucg1b7uk t79 = gm_l7;
                                        void * t80 = gm_l9;
                                        gm_t88rcucg1b7uk t81 = gm_l7;
                                        gm_tbil905j7kv47 t82 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l10));
                                        gm_tl874t2atnlh3 t83 = gm_l4;
                                        gm_ts6oqppjh0ba3 t84;
                                        GM_ST(uint8_t, (uint8_t *)&t84 + 1, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)7ULL));
                                        gm_t2utdmquh0c0o t85;
                                        GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t85 + 56, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)0ULL));
                                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t85 + 8), t82);
                                        void * t86 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t81, &t85, t83);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_trl9d7m1k5lbd t87;
                                        GM_ST(uint16_t, (uint8_t *)&t87 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                                        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t87 + 0), t84);
                                        GM_ST(void *, ((uint8_t *)&t87 + 8), t80);
                                        GM_ST(void *, ((uint8_t *)&t87 + 16), t86);
                                        gm_tl874t2atnlh3 t88 = gm_l4;
                                        gm_t2utdmquh0c0o t89;
                                        memset(&t89, 0, sizeof t89);
                                        GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)31ULL));
                                        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t89 + 8), t87);
                                        void * t90 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t79, &t89, t88);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l9 = t90;
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            void * t91 = gm_l9;
                            gm_t88rcucg1b7uk t92 = gm_l6;
                            void * t93 = gm_f_bits_convert_8rcef5o_sso7d0d((void *)NULL, cx, NULL, t91, t92);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t93;
                            goto gm_fret;
                        }
gm_lb5:;
                    }
gm_lb4:;
                    {
                        void * t94 = gm_l0;
                        void * t95 = GM_LD(void *, (((uint8_t *)t94) + 384));
                        void * t96 = (void *)(((uint8_t *)t95) + 8);
                        gm_t88rcucg1b7uk t97 = gm_l6;
                        gm_f_kind_jcnt4hm((void *)&gm_l19, t96, GM_CONV(gm_csguankko4lmhd, t97));
                    }
                    {
                        {
                            uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                            uint8_t t99 = (uint8_t)(t98 == ((uint8_t)17ULL));
                            if (!t99) {
                                goto gm_lb9;
                            }
                            gm_l18 = ((uint8_t)1);
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            gm_l18 = ((uint8_t)0);
                            goto gm_lb8;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 21, 12);
                    }
gm_lb8:;
                    uint8_t t100 = gm_l18;
                    if (t100) {
                        void * t101 = gm_l0;
                        gm_tl874t2atnlh3 t102 = gm_l4;
                        gm_b16_8 t103;
                        GM_ST(void *, (uint8_t *)&t103, (void *)(gm_s2svafu2na27p));
                        GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(16));
                        void * t104 = gm_f_unsupported_r3r7qdh_sso7d0d((void *)NULL, cx, NULL, t101, t102, t103);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t104;
                        goto gm_fret;
                    }
                    {
                        void * t105 = gm_l0;
                        void * t106 = (void *)(((uint8_t *)t105) + 536);
                        void * t107 = gm_l5;
                        gm_t88rcucg1b7uk t108 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t107));
                        gm_tl874t2atnlh3 t109 = gm_l4;
                        gm_b16_8 t110;
                        GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sa831sfid0hf3));
                        GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(1));
                        gm_t91vm1g0k2rpm t111;
                        GM_ST(uint16_t, (uint8_t *)&t111 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&t111 + 36, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t111 + 0), t108);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t111 + 4), t109);
                        GM_ST(gm_b16_8, ((uint8_t *)&t111 + 16), t110);
                        GM_ST(uint8_t, ((uint8_t *)&t111 + 32), ((uint8_t)1));
                        GM_ST(uint8_t, ((uint8_t *)&t111 + 33), ((uint8_t)0));
                        gm_tpm220j5qhjke t112;
                        GM_ST(uint8_t, (uint8_t *)&t112 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t112 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t112 + 8), t111);
                        gm_b0_1 t113 = gm_f_push_7koe9lk_sso7d0d((void *)NULL, cx, NULL, t106, &t112);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t114 = gm_l5;
                        gm_t88rcucg1b7uk t115 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t114));
                        void * t116 = gm_l5;
                        gm_t9qkh0rsooc8d t117;
                        GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)1ULL));
                        gm_t8ghgl2jj0qha t118;
                        GM_ST(uint8_t, (uint8_t *)&t118 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t118 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t118 + 4, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t118 + 0), t117);
                        GM_ST(void *, ((uint8_t *)&t118 + 8), t116);
                        gm_tl874t2atnlh3 t119 = gm_l4;
                        gm_t2utdmquh0c0o t120;
                        memset(&t120, 0, sizeof t120);
                        GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)30ULL));
                        GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t120 + 8), t118);
                        void * t121 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t115, &t120, t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l15 = t121;
                    }
                    goto gm_lb1;
                }
gm_lb3:;
            }
            {
                {
                    uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t123 = (uint8_t)(t122 == ((uint8_t)5ULL));
                    if (!t123) {
                        goto gm_lb11;
                    }
                    void * t124 = gm_l0;
                    void * t125 = gm_l2;
                    void * t126 = gm_l0;
                    void * t127 = GM_LD(void *, (((uint8_t *)t126) + 384));
                    void * t128 = (void *)(((uint8_t *)t127) + 8);
                    gm_t88rcucg1b7uk t129 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t128);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tkn42u7na3t81 t130;
                    GM_ST(uint8_t, (uint8_t *)&t130 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t130 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t130), t129);
                    ((uint8_t *)&t130)[4] = 1;
                    void * t131 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t124, t125, t130);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t131;
                    void * t132 = gm_l0;
                    void * t133 = GM_LD(void *, (((uint8_t *)t132) + 384));
                    void * t134 = (void *)(((uint8_t *)t133) + 8);
                    void * t135 = gm_l0;
                    void * t136 = (void *)(((uint8_t *)t135) + 440);
                    void * t137 = gm_l0;
                    void * t138 = GM_LD(void *, (((uint8_t *)t137) + 384));
                    void * t139 = gm_l11;
                    gm_t88rcucg1b7uk t140 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t139));
                    gm_t88rcucg1b7uk t141 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t136, t138, t140);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t142 = gm_f_is_vector_gkq6b88(t134, GM_CONV(gm_csguankko4lmhd, t141));
                    if (t142) {
                        void * t143 = gm_l0;
                        void * t144 = gm_l11;
                        gm_tl874t2atnlh3 t145 = gm_l4;
                        gm_t9qkh0rsooc8d t146;
                        GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)5ULL));
                        void * t147 = gm_f_vector_unary_2mbe97t_sso7d0d((void *)NULL, cx, NULL, t143, t146, t144, t145);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t147;
                        goto gm_fret;
                    }
                    void * t148 = gm_l0;
                    void * t149 = gm_l11;
                    void * t150 = gm_f_expect_bool_cdo5g1q_sso7d0d((void *)NULL, cx, NULL, t148, t149);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t150;
                    void * t151 = gm_l0;
                    void * t152 = GM_LD(void *, (((uint8_t *)t151) + 384));
                    void * t153 = (void *)(((uint8_t *)t152) + 8);
                    gm_t88rcucg1b7uk t154 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t153);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t155 = gm_l11;
                    gm_t9qkh0rsooc8d t156;
                    GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)2ULL));
                    gm_t8ghgl2jj0qha t157;
                    GM_ST(uint8_t, (uint8_t *)&t157 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t157 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t157 + 4, 0);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t157 + 0), t156);
                    GM_ST(void *, ((uint8_t *)&t157 + 8), t155);
                    gm_tl874t2atnlh3 t158 = gm_l4;
                    gm_t2utdmquh0c0o t159;
                    memset(&t159, 0, sizeof t159);
                    GM_ST(uint8_t, ((uint8_t *)&t159 + 0), ((uint8_t)30ULL));
                    GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t159 + 8), t157);
                    void * t160 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t154, &t159, t158);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t160;
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t161 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t162 = (uint8_t)(t161 == ((uint8_t)2ULL));
                    if (!t162) {
                        goto gm_lb12;
                    }
                    void * t163 = gm_l0;
                    void * t164 = gm_l2;
                    gm_tkn42u7na3t81 t165 = gm_l3;
                    gm_tl874t2atnlh3 t166 = gm_l4;
                    void * t167 = gm_f_addr_of_expr_ffg7r6j_sso7d0d((void *)NULL, cx, NULL, t163, t164, t165, t166);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t167;
                    goto gm_lb1;
                }
gm_lb12:;
                {
                    uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t169 = (uint8_t)(t168 == ((uint8_t)3ULL));
                    if (!t169) {
                        goto gm_lb13;
                    }
                    {
                        {
                            uint8_t t170 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
                            if (!t170) {
                                goto gm_lb15;
                            }
                            gm_t88rcucg1b7uk t171 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
                            gm_l12 = t171;
                            {
                                void * t172 = gm_l0;
                                void * t173 = GM_LD(void *, (((uint8_t *)t172) + 384));
                                void * t174 = (void *)(((uint8_t *)t173) + 8);
                                void * t175 = gm_l0;
                                void * t176 = (void *)(((uint8_t *)t175) + 440);
                                void * t177 = gm_l0;
                                void * t178 = GM_LD(void *, (((uint8_t *)t177) + 384));
                                void * t179 = (void *)(((uint8_t *)t178) + 8);
                                gm_t88rcucg1b7uk t180 = gm_l12;
                                gm_t88rcucg1b7uk t181 = gm_f_shallow_8ur803a_sso7d0d((void *)NULL, cx, NULL, t176, t179, t180);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_kind_jcnt4hm((void *)&gm_l20, t174, GM_CONV(gm_csguankko4lmhd, t181));
                            }
                            uint8_t t182 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                            uint8_t t183 = (uint8_t)(t182 == ((uint8_t)13ULL));
                            if (!t183) {
                                goto gm_lb15;
                            }
                            gm_t88rcucg1b7uk t184 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l20) + 8));
                            gm_l13 = t184;
                            {
                                void * t185 = gm_l0;
                                void * t186 = GM_LD(void *, (((uint8_t *)t185) + 384));
                                void * t187 = (void *)(((uint8_t *)t186) + 8);
                                void * t188 = gm_l0;
                                void * t189 = (void *)(((uint8_t *)t188) + 440);
                                void * t190 = gm_l0;
                                void * t191 = GM_LD(void *, (((uint8_t *)t190) + 384));
                                void * t192 = (void *)(((uint8_t *)t191) + 8);
                                gm_t88rcucg1b7uk t193 = gm_l13;
                                gm_t88rcucg1b7uk t194 = gm_f_shallow_8ur803a_sso7d0d((void *)NULL, cx, NULL, t189, t192, t193);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_kind_jcnt4hm((void *)&gm_l22, t187, GM_CONV(gm_csguankko4lmhd, t194));
                            }
                            {
                                {
                                    uint8_t t195 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
                                    uint8_t t196 = (uint8_t)(t195 == ((uint8_t)14ULL));
                                    if (!t196) {
                                        goto gm_lb17;
                                    }
                                    gm_l21 = ((uint8_t)1);
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    gm_l21 = ((uint8_t)0);
                                    goto gm_lb16;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 34, 97);
                            }
gm_lb16:;
                            uint8_t t197 = gm_l21;
                            if (!t197) {
                                goto gm_lb15;
                            }
                            void * t198 = gm_l0;
                            void * t199 = gm_l2;
                            gm_t88rcucg1b7uk t200 = gm_l13;
                            gm_tkn42u7na3t81 t201;
                            GM_ST(uint8_t, (uint8_t *)&t201 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t201 + 6, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t201), t200);
                            ((uint8_t *)&t201)[4] = 1;
                            gm_tl874t2atnlh3 t202 = gm_l4;
                            void * t203 = gm_f_make_err_expr_6arm2q7_sso7d0d((void *)NULL, cx, NULL, t198, t199, t201, t202);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l14 = t203;
                            void * t204 = gm_l0;
                            void * t205 = gm_l14;
                            gm_t88rcucg1b7uk t206 = gm_l12;
                            void * t207 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t204, t205, t206);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t207;
                            goto gm_fret;
                        }
gm_lb15:;
                    }
gm_lb14:;
                    void * t208 = gm_l0;
                    void * t209 = gm_l2;
                    gm_tkn42u7na3t81 t210 = gm_l3;
                    gm_tl874t2atnlh3 t211 = gm_l4;
                    void * t212 = gm_f_make_err_expr_6arm2q7_sso7d0d((void *)NULL, cx, NULL, t208, t209, t210, t211);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t212;
                    goto gm_lb1;
                }
gm_lb13:;
            }
            {
                {
                    uint8_t t213 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t214 = (uint8_t)(t213 == ((uint8_t)4ULL));
                    if (!t214) {
                        goto gm_lb19;
                    }
                    void * t215 = gm_l0;
                    void * t216 = gm_l2;
                    gm_tl874t2atnlh3 t217 = gm_l4;
                    void * t218 = gm_f_try_expr_ntgm5mj_sso7d0d((void *)NULL, cx, NULL, t215, t216, t217);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t218;
                    goto gm_lb1;
                }
gm_lb19:;
                gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 7, 119);
            }
        }
gm_lb1:;
    }
    {
        void * t219 = gm_l15;
        F.ret = t219;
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
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unify_operands_5sp7j1j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3, gm_b16_8 a4) {
    struct gm_fr_unify_operands_5sp7j1j F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* a */
    gm_t88rcucg1b7uk gm_l2; /* b */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_b16_8 gm_l4; /* what */
    gm_t88rcucg1b7uk gm_l5; /* ra */
    gm_t88rcucg1b7uk gm_l6; /* rb */
    uint8_t gm_l8; /* wrapped_a */
    uint8_t gm_l9; /* wrapped_b */
    GM_STACK_CHECK(&F, 871u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l10;
    gm_t9qkh0rsooc8d gm_l11;
    gm_tlehlk3mrhb8h gm_l12;
    gm_tlehlk3mrhb8h gm_l13;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 440);
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 384));
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    gm_t88rcucg1b7uk t20 = gm_l1;
    gm_t88rcucg1b7uk t21 = gm_l2;
    gm_t9qkh0rsooc8d t22 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t16, t19, t20, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t22;
    {
        {
            uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
            if (t23) {
                goto gm_lb2;
            }
            gm_l10 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l10 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 105, 8);
    }
gm_lb1:;
    uint8_t t24 = gm_l10;
    if (t24) {
        void * t25 = gm_l0;
        void * t26 = (void *)(((uint8_t *)t25) + 440);
        void * t27 = gm_l0;
        void * t28 = GM_LD(void *, (((uint8_t *)t27) + 384));
        gm_t88rcucg1b7uk t29 = gm_l1;
        gm_t88rcucg1b7uk t30 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t26, t28, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t30;
        void * t31 = gm_l0;
        void * t32 = (void *)(((uint8_t *)t31) + 440);
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 384));
        gm_t88rcucg1b7uk t35 = gm_l2;
        gm_t88rcucg1b7uk t36 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t32, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t36;
        {
            gm_tl874t2atnlh3 t37 = gm_l3;
            gm_b16_8 t38 = gm_l4;
            void * t39 = gm_l0;
            gm_t88rcucg1b7uk t40 = gm_l5;
            gm_b16_8 t41 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t39, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t42 = gm_l0;
            gm_t88rcucg1b7uk t43 = gm_l6;
            gm_b16_8 t44 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tfeab279c16rr t45;
            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t38);
            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 16), t41);
            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 32), t44);
            gm_b16_8 t46 = gm_f_format_32qgu0c((void *)NULL, cx, NULL, &t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
            gm_t4gut2c9fj1kt t48;
            gm_f_error_s6hn871((void *)&t48, (void *)NULL, cx, NULL, t37, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l7 = t48;
        }
        {
            void * t49 = gm_l0;
            void * t50 = GM_LD(void *, (((uint8_t *)t49) + 384));
            void * t51 = (void *)(((uint8_t *)t50) + 8);
            gm_t88rcucg1b7uk t52 = gm_l5;
            gm_f_kind_jcnt4hm((void *)&gm_l12, t51, GM_CONV(gm_csguankko4lmhd, t52));
        }
        {
            {
                uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                uint8_t t54 = (uint8_t)(t53 == ((uint8_t)13ULL));
                if (!t54) {
                    goto gm_lb5;
                }
                gm_l8 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                uint8_t t56 = (uint8_t)(t55 == ((uint8_t)14ULL));
                if (!t56) {
                    goto gm_lb6;
                }
                gm_l8 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb6:;
            {
                gm_l8 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb7:;
            gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 110, 22);
        }
gm_lb4:;
        {
            void * t57 = gm_l0;
            void * t58 = GM_LD(void *, (((uint8_t *)t57) + 384));
            void * t59 = (void *)(((uint8_t *)t58) + 8);
            gm_t88rcucg1b7uk t60 = gm_l6;
            gm_f_kind_jcnt4hm((void *)&gm_l13, t59, GM_CONV(gm_csguankko4lmhd, t60));
        }
        {
            {
                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                uint8_t t62 = (uint8_t)(t61 == ((uint8_t)13ULL));
                if (!t62) {
                    goto gm_lb9;
                }
                gm_l9 = ((uint8_t)1);
                goto gm_lb8;
            }
gm_lb9:;
            {
                uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                uint8_t t64 = (uint8_t)(t63 == ((uint8_t)14ULL));
                if (!t64) {
                    goto gm_lb10;
                }
                gm_l9 = ((uint8_t)1);
                goto gm_lb8;
            }
gm_lb10:;
            {
                gm_l9 = ((uint8_t)0);
                goto gm_lb8;
            }
gm_lb11:;
            gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 111, 22);
        }
gm_lb8:;
        {
            {
                gm_b16_8 t65 = gm_l4;
                gm_b16_8 t66;
                GM_ST(void *, (uint8_t *)&t66, (void *)(gm_sp6ona76fn0di));
                GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(12));
                uint8_t t67 = (gm_eq0iqiubfm7e(((uint8_t *)&t65), ((uint8_t *)&t66)));
                if (!t67) {
                    goto gm_lb13;
                }
                uint8_t t68 = gm_l8;
                uint8_t t69 = gm_l9;
                uint8_t t70 = (!(t68 == t69));
                if (!t70) {
                    goto gm_lb13;
                }
                void * t71 = (void *)((uint8_t *)&F.l7);
                gm_b16_8 t72;
                GM_ST(void *, (uint8_t *)&t72, (void *)(gm_sn0n6sp04joni));
                GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(81));
                gm_b0_1 t73 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t71, t72);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb12;
            }
gm_lb13:;
        }
gm_lb12:;
        {
            void * t74 = gm_l0;
            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 384));
            gm_b0_1 t76 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t75, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l7)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t77 = gm_l0;
        void * t78 = GM_LD(void *, (((uint8_t *)t77) + 384));
        void * t79 = (void *)(((uint8_t *)t78) + 8);
        gm_t88rcucg1b7uk t80 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t80;
        goto gm_fret;
    }
    void * t81 = gm_l0;
    void * t82 = (void *)(((uint8_t *)t81) + 440);
    void * t83 = gm_l0;
    void * t84 = GM_LD(void *, (((uint8_t *)t83) + 384));
    void * t85 = (void *)(((uint8_t *)t84) + 8);
    gm_t88rcucg1b7uk t86 = gm_l1;
    gm_t88rcucg1b7uk t87 = gm_f_shallow_8ur803a((void *)NULL, cx, NULL, t82, t85, t86);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t87;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unify_operands_5sp7j1j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3, gm_b16_8 a4) {
    struct gm_fr_unify_operands_5sp7j1j F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* a */
    gm_t88rcucg1b7uk gm_l2; /* b */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_b16_8 gm_l4; /* what */
    gm_t88rcucg1b7uk gm_l5; /* ra */
    gm_t88rcucg1b7uk gm_l6; /* rb */
    uint8_t gm_l8; /* wrapped_a */
    uint8_t gm_l9; /* wrapped_b */
    GM_STACK_CHECK(&F, 871u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l10;
    gm_t9qkh0rsooc8d gm_l11;
    gm_tlehlk3mrhb8h gm_l12;
    gm_tlehlk3mrhb8h gm_l13;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 440);
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 384));
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    gm_t88rcucg1b7uk t20 = gm_l1;
    gm_t88rcucg1b7uk t21 = gm_l2;
    gm_t9qkh0rsooc8d t22 = gm_f_unify_t2qjv2p_sso7d0d((void *)NULL, cx, NULL, t16, t19, t20, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t22;
    {
        {
            uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
            if (t23) {
                goto gm_lb2;
            }
            gm_l10 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l10 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 105, 8);
    }
gm_lb1:;
    uint8_t t24 = gm_l10;
    if (t24) {
        void * t25 = gm_l0;
        void * t26 = (void *)(((uint8_t *)t25) + 440);
        void * t27 = gm_l0;
        void * t28 = GM_LD(void *, (((uint8_t *)t27) + 384));
        gm_t88rcucg1b7uk t29 = gm_l1;
        gm_t88rcucg1b7uk t30 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t26, t28, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t30;
        void * t31 = gm_l0;
        void * t32 = (void *)(((uint8_t *)t31) + 440);
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 384));
        gm_t88rcucg1b7uk t35 = gm_l2;
        gm_t88rcucg1b7uk t36 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t32, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t36;
        {
            gm_tl874t2atnlh3 t37 = gm_l3;
            gm_b16_8 t38 = gm_l4;
            void * t39 = gm_l0;
            gm_t88rcucg1b7uk t40 = gm_l5;
            gm_b16_8 t41 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t39, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t42 = gm_l0;
            gm_t88rcucg1b7uk t43 = gm_l6;
            gm_b16_8 t44 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tfeab279c16rr t45;
            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t38);
            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 16), t41);
            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 32), t44);
            gm_b16_8 t46 = gm_f_format_32qgu0c_sso7d0d((void *)NULL, cx, NULL, &t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
            gm_t4gut2c9fj1kt t48;
            gm_f_error_s6hn871_sso7d0d((void *)&t48, (void *)NULL, cx, NULL, t37, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l7 = t48;
        }
        {
            void * t49 = gm_l0;
            void * t50 = GM_LD(void *, (((uint8_t *)t49) + 384));
            void * t51 = (void *)(((uint8_t *)t50) + 8);
            gm_t88rcucg1b7uk t52 = gm_l5;
            gm_f_kind_jcnt4hm((void *)&gm_l12, t51, GM_CONV(gm_csguankko4lmhd, t52));
        }
        {
            {
                uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                uint8_t t54 = (uint8_t)(t53 == ((uint8_t)13ULL));
                if (!t54) {
                    goto gm_lb5;
                }
                gm_l8 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                uint8_t t56 = (uint8_t)(t55 == ((uint8_t)14ULL));
                if (!t56) {
                    goto gm_lb6;
                }
                gm_l8 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb6:;
            {
                gm_l8 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb7:;
            gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 110, 22);
        }
gm_lb4:;
        {
            void * t57 = gm_l0;
            void * t58 = GM_LD(void *, (((uint8_t *)t57) + 384));
            void * t59 = (void *)(((uint8_t *)t58) + 8);
            gm_t88rcucg1b7uk t60 = gm_l6;
            gm_f_kind_jcnt4hm((void *)&gm_l13, t59, GM_CONV(gm_csguankko4lmhd, t60));
        }
        {
            {
                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                uint8_t t62 = (uint8_t)(t61 == ((uint8_t)13ULL));
                if (!t62) {
                    goto gm_lb9;
                }
                gm_l9 = ((uint8_t)1);
                goto gm_lb8;
            }
gm_lb9:;
            {
                uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                uint8_t t64 = (uint8_t)(t63 == ((uint8_t)14ULL));
                if (!t64) {
                    goto gm_lb10;
                }
                gm_l9 = ((uint8_t)1);
                goto gm_lb8;
            }
gm_lb10:;
            {
                gm_l9 = ((uint8_t)0);
                goto gm_lb8;
            }
gm_lb11:;
            gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 111, 22);
        }
gm_lb8:;
        {
            {
                gm_b16_8 t65 = gm_l4;
                gm_b16_8 t66;
                GM_ST(void *, (uint8_t *)&t66, (void *)(gm_sp6ona76fn0di));
                GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(12));
                uint8_t t67 = (gm_eq0iqiubfm7e(((uint8_t *)&t65), ((uint8_t *)&t66)));
                if (!t67) {
                    goto gm_lb13;
                }
                uint8_t t68 = gm_l8;
                uint8_t t69 = gm_l9;
                uint8_t t70 = (!(t68 == t69));
                if (!t70) {
                    goto gm_lb13;
                }
                void * t71 = (void *)((uint8_t *)&F.l7);
                gm_b16_8 t72;
                GM_ST(void *, (uint8_t *)&t72, (void *)(gm_sn0n6sp04joni));
                GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(81));
                gm_b0_1 t73 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t71, t72);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb12;
            }
gm_lb13:;
        }
gm_lb12:;
        {
            void * t74 = gm_l0;
            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 384));
            gm_b0_1 t76 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t75, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l7)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t77 = gm_l0;
        void * t78 = GM_LD(void *, (((uint8_t *)t77) + 384));
        void * t79 = (void *)(((uint8_t *)t78) + 8);
        gm_t88rcucg1b7uk t80 = gm_f_error_ki8i3k6_sso7d0d((void *)NULL, cx, NULL, t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t80;
        goto gm_fret;
    }
    void * t81 = gm_l0;
    void * t82 = (void *)(((uint8_t *)t81) + 440);
    void * t83 = gm_l0;
    void * t84 = GM_LD(void *, (((uint8_t *)t83) + 384));
    void * t85 = (void *)(((uint8_t *)t84) + 8);
    gm_t88rcucg1b7uk t86 = gm_l1;
    gm_t88rcucg1b7uk t87 = gm_f_shallow_8ur803a_sso7d0d((void *)NULL, cx, NULL, t82, t85, t86);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t87;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_wraps_v23gro7(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_wraps_v23gro7 F;
    gm_t88rcucg1b7uk gm_l0; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    gm_tlehlk3mrhb8h gm_l3;
    void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_equalize_ni1r5ra *)((&F.h)->up))->l4));
    gm_t88rcucg1b7uk t7 = gm_l0;
    gm_f_kind_jcnt4hm((void *)&gm_l3, t6, GM_CONV(gm_csguankko4lmhd, t7));
    {
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)13ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)14ULL));
            if (!t11) {
                goto gm_lb3;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcb5hu9mujsjvv, 423, 35);
    }
gm_lb1:;
    uint8_t t12 = gm_l2;
    if (t12) {
        void * t13 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_equalize_ni1r5ra *)((&F.h)->up))->l4));
        gm_t88rcucg1b7uk t14 = gm_l0;
        uint8_t t15 = gm_f_has_infer_3o82a0b(t13, GM_CONV(gm_csguankko4lmhd, t14));
        uint8_t t16 = (uint8_t)!t15;
        gm_l1 = t16;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t17 = gm_l1;
    F.ret = t17;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
