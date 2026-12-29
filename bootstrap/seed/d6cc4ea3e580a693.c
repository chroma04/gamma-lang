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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c69snm9duhi_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cdjioq0c058_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_14_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_15_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_3_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_8_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cl1ove1i7cb_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cpr60jghihe_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cramav0v1j7_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k0ubvsg9co4_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k17qhacplmd_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1c23houpq5_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1umgjqrbkf_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k29me40lmug_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3g87bhjcmn_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4ceh9co83t_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4tuunuc8jl_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k50tm4e59vb_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k5m9lemc4jn_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k7m03s5da2h_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9lrk3munne_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ka5jrrkpb0m_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kaqthd69992_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kas9b8iij92_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kbhckstt7he_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kbod7g2drsj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kcpgrrimme6_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ke2jl3426nf_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kfe4qrmse3u_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kfrg55vko7f_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kgmjnof9vph_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kh4n2n13ctv_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kigtuledmnd_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kilp8uf9em3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kilpt5one9g_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kilv69sjf20_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klbcn3bpcbd_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_knh54cfepsb_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kolm4drqk8i_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kq7al2b46o7_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kqdgqefd6b2_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kqgh0cs1nau_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kr34utjbe88_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ksnt7req9vi_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ksshs1jenam_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ktrrr3gmskm_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kvav9ee63k3_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_for_body_nn16jt1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_member_names_17el54k {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
    gm_b0_1 w0;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_06va7u3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_h3ujpb1(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_jla4pqb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_nn16jt1(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vgf3305(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
extern const uint8_t gm_c06qhr1548p[11] __attribute__((aligned(1)));
extern const uint8_t gm_c0vhvgpd2rk[7] __attribute__((aligned(1)));
extern const uint8_t gm_c10ecu0jncn[10] __attribute__((aligned(1)));
extern const uint8_t gm_c14rqmb7h1u[23] __attribute__((aligned(1)));
extern const uint8_t gm_c1ud45er2tv[1] __attribute__((aligned(1)));
extern const uint8_t gm_c24peb9hkig[16] __attribute__((aligned(1)));
extern const uint8_t gm_c33nl3spb4g[13] __attribute__((aligned(1)));
extern const uint8_t gm_c3ifu0an6s3[110] __attribute__((aligned(1)));
extern const uint8_t gm_c3uvqrpi0r4[1] __attribute__((aligned(1)));
extern const uint8_t gm_c45ehmc57pf[17] __attribute__((aligned(1)));
extern const uint8_t gm_c49vbslcnv7[4] __attribute__((aligned(1)));
extern const uint8_t gm_c4f7v5er3vm[16] __attribute__((aligned(1)));
extern const uint8_t gm_c509gscpc79[12] __attribute__((aligned(1)));
extern const uint8_t gm_c583a6noc86[4] __attribute__((aligned(1)));
extern const uint8_t gm_c5dtd041g53[1] __attribute__((aligned(1)));
extern const uint8_t gm_c5hm1q1bhjb[3] __attribute__((aligned(1)));
extern const uint8_t gm_c62sev3r509[1] __attribute__((aligned(1)));
extern const uint8_t gm_c69544ter0k[15] __attribute__((aligned(1)));
extern const gm_c69snm9duhi_t gm_c69snm9duhi[1] __attribute__((aligned(8)));
extern const uint8_t gm_c6b9kh1rtk6[8] __attribute__((aligned(1)));
extern const uint8_t gm_c6dpeg7c7pn[7] __attribute__((aligned(1)));
extern const uint8_t gm_c6eps4mul7s[1] __attribute__((aligned(1)));
extern const uint8_t gm_c7de3eptq2i[7] __attribute__((aligned(1)));
extern const uint8_t gm_c7fvsbve1eh[18] __attribute__((aligned(1)));
extern const uint8_t gm_c7i03oksk2s[6] __attribute__((aligned(1)));
extern const uint8_t gm_c8dcnhcsmsl[7] __attribute__((aligned(1)));
extern const uint8_t gm_c8n9b71tnkk[13] __attribute__((aligned(1)));
extern const uint8_t gm_ca0nnmn4gmf[12] __attribute__((aligned(1)));
extern const uint8_t gm_ca670t619tg[1] __attribute__((aligned(1)));
extern const uint8_t gm_ca670t619tg_3[1] __attribute__((aligned(1)));
extern const uint8_t gm_cam4dn6da2t[22] __attribute__((aligned(1)));
extern const uint8_t gm_capvqjk6u1v[2] __attribute__((aligned(1)));
extern const uint8_t gm_cau2atnd303[15] __attribute__((aligned(1)));
extern const uint8_t gm_cb0n6fqsrb3[24] __attribute__((aligned(1)));
extern const uint8_t gm_cb4jrc9plkq[19] __attribute__((aligned(1)));
extern const uint8_t gm_cbfi5gjqjer[16] __attribute__((aligned(1)));
extern const uint8_t gm_cbtfdqchrtm[10] __attribute__((aligned(1)));
extern const uint8_t gm_cc5iio3s0t7[8] __attribute__((aligned(1)));
extern const uint8_t gm_cc7b06pnl1q[1] __attribute__((aligned(1)));
extern const uint8_t gm_cc97bb7n3qm[45] __attribute__((aligned(1)));
extern const uint8_t gm_ccb0ck521b8[13] __attribute__((aligned(1)));
extern const uint8_t gm_ccg3rk5gp5r[17] __attribute__((aligned(1)));
extern const uint8_t gm_cci5gftrcgl[13] __attribute__((aligned(1)));
extern const uint8_t gm_ccjo505203v[14] __attribute__((aligned(1)));
extern const uint8_t gm_ccvq3binqrd[13] __attribute__((aligned(1)));
extern const gm_cdjioq0c058_t gm_cdjioq0c058[1] __attribute__((aligned(8)));
extern const uint8_t gm_ce5bv88ao1a[6] __attribute__((aligned(1)));
extern const uint8_t gm_ce9dcaj09r1[65] __attribute__((aligned(1)));
extern const uint8_t gm_ceangd4rjng[7] __attribute__((aligned(1)));
extern const uint8_t gm_cegc5aninu5[1] __attribute__((aligned(1)));
extern const uint8_t gm_celpgpm1fi8[1] __attribute__((aligned(1)));
extern const uint8_t gm_cf36eeqbs3g[49] __attribute__((aligned(1)));
extern const uint8_t gm_cfuaut7oa51[4] __attribute__((aligned(1)));
extern const uint8_t gm_cg1bk13pikr[12] __attribute__((aligned(1)));
extern const uint8_t gm_cgg4vrclotn[12] __attribute__((aligned(1)));
extern const uint8_t gm_cgjufk6qvlt[10] __attribute__((aligned(1)));
extern const gm_cgsmfcq937e_14_t gm_cgsmfcq937e_14[1] __attribute__((aligned(8)));
extern const gm_cgsmfcq937e_15_t gm_cgsmfcq937e_15[1] __attribute__((aligned(8)));
extern const gm_cgsmfcq937e_3_t gm_cgsmfcq937e_3[1] __attribute__((aligned(8)));
extern const gm_cgsmfcq937e_8_t gm_cgsmfcq937e_8[1] __attribute__((aligned(8)));
extern const uint8_t gm_ch2k5atbqe3[3] __attribute__((aligned(1)));
extern const uint8_t gm_ch3qcmtapgq[1] __attribute__((aligned(1)));
extern const uint8_t gm_chtf2n20g83[1] __attribute__((aligned(1)));
extern const uint8_t gm_chv3533b78v[72] __attribute__((aligned(8)));
extern const uint8_t gm_ci0m8pkfv0i[5] __attribute__((aligned(1)));
extern const uint8_t gm_cip1m933ees[18] __attribute__((aligned(1)));
extern const uint8_t gm_ckf6dv8he27[19] __attribute__((aligned(1)));
extern const gm_cl1ove1i7cb_t gm_cl1ove1i7cb[1] __attribute__((aligned(8)));
extern const uint8_t gm_cl4mi9no7ck[102] __attribute__((aligned(1)));
extern const uint8_t gm_cl6i2qqkvkp[17] __attribute__((aligned(1)));
extern const uint8_t gm_clcpmme523s[16] __attribute__((aligned(1)));
extern const uint8_t gm_cleg9ubsf9f[11] __attribute__((aligned(1)));
extern const uint8_t gm_cltj8bcgpf5[13] __attribute__((aligned(1)));
extern const uint8_t gm_cm0gcp6hd1u[8] __attribute__((aligned(1)));
extern const uint8_t gm_cmem2vthp7l[13] __attribute__((aligned(1)));
extern const uint8_t gm_cnbasrptv55[13] __attribute__((aligned(1)));
extern const uint8_t gm_cni3mv6q6ld[18] __attribute__((aligned(1)));
extern const uint8_t gm_cniq4qinavc[12] __attribute__((aligned(1)));
extern const uint8_t gm_cnk4e6lu5qt[9] __attribute__((aligned(1)));
extern const uint8_t gm_cnqset61sji[17] __attribute__((aligned(1)));
extern const uint8_t gm_cnr6mqd3ogi[57] __attribute__((aligned(1)));
extern const uint8_t gm_co8dhcsf0bg[4] __attribute__((aligned(1)));
extern const uint8_t gm_coeib7u2cpa[5] __attribute__((aligned(1)));
extern const uint8_t gm_cop8vf1t852[5] __attribute__((aligned(1)));
extern const uint8_t gm_coq6u2k8j1i[10] __attribute__((aligned(1)));
extern const uint8_t gm_cos4i51m3eh[4] __attribute__((aligned(1)));
extern const uint8_t gm_cp0p4coohv4[11] __attribute__((aligned(1)));
extern const uint8_t gm_cp0qmh67h60[1] __attribute__((aligned(4)));
extern const uint8_t gm_cp4p0akbgnm[12] __attribute__((aligned(1)));
extern const uint8_t gm_cpgkpi0f3n0[21] __attribute__((aligned(1)));
extern const gm_cpr60jghihe_t gm_cpr60jghihe[1] __attribute__((aligned(8)));
extern const uint8_t gm_cqpv5sge34t[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqrug8rk89r[15] __attribute__((aligned(1)));
extern const uint8_t gm_cqvck1j0emm[9] __attribute__((aligned(1)));
extern const gm_cramav0v1j7_t gm_cramav0v1j7[1] __attribute__((aligned(8)));
extern const uint8_t gm_creeuu92qng[11] __attribute__((aligned(1)));
extern const uint8_t gm_crgi5vjt5vo[12] __attribute__((aligned(1)));
extern const uint8_t gm_crhm0vcq8u6[10] __attribute__((aligned(1)));
extern const uint8_t gm_crs738617ah[7] __attribute__((aligned(1)));
extern const uint8_t gm_crvli5t9jj7[60] __attribute__((aligned(1)));
extern const uint8_t gm_csbtjepok0l[10] __attribute__((aligned(1)));
extern const uint8_t gm_csuq7nkib6m[7] __attribute__((aligned(1)));
extern const uint8_t gm_ctgl7a931v2[14] __attribute__((aligned(1)));
extern const uint8_t gm_cthdq3e6ori[7] __attribute__((aligned(1)));
extern const uint8_t gm_ctiei78sf42[10] __attribute__((aligned(1)));
extern const uint8_t gm_cualraj2v0q[15] __attribute__((aligned(1)));
extern const uint8_t gm_cummm45luef[17] __attribute__((aligned(1)));
extern const uint8_t gm_cuokidpd7vd[5] __attribute__((aligned(1)));
extern const uint8_t gm_cv13b5dmjab[20] __attribute__((aligned(1)));
extern const uint8_t gm_cv5npqnefda[6] __attribute__((aligned(1)));
extern const uint8_t gm_cv657i8h7bn[12] __attribute__((aligned(1)));
extern const uint8_t gm_cvaocofphil[4] __attribute__((aligned(1)));
extern const uint8_t gm_cvpro1csih8[16] __attribute__((aligned(1)));
extern void *const gm_hl59qhlpefb8_sso7d0d[];
extern void *const gm_hl5aqi4imlms[];
extern void *const gm_hlbghss76p66[];
extern void *const gm_hlcmc42shhek[];
extern void *const gm_hlqm5bbp9520[];
extern const gm_k0ubvsg9co4_t gm_k0ubvsg9co4[1] __attribute__((aligned(8)));
extern const gm_k17qhacplmd_t gm_k17qhacplmd[1] __attribute__((aligned(8)));
extern const gm_k1c23houpq5_t gm_k1c23houpq5[1] __attribute__((aligned(8)));
extern const gm_k1umgjqrbkf_t gm_k1umgjqrbkf[1] __attribute__((aligned(8)));
extern const gm_k29me40lmug_t gm_k29me40lmug[1] __attribute__((aligned(8)));
extern const gm_k3g87bhjcmn_t gm_k3g87bhjcmn[1] __attribute__((aligned(8)));
extern const gm_k4ceh9co83t_t gm_k4ceh9co83t[1] __attribute__((aligned(8)));
extern const gm_k4tuunuc8jl_t gm_k4tuunuc8jl[1] __attribute__((aligned(8)));
extern const gm_k50tm4e59vb_t gm_k50tm4e59vb[1] __attribute__((aligned(8)));
extern const gm_k5m9lemc4jn_t gm_k5m9lemc4jn[1] __attribute__((aligned(8)));
extern const gm_k7m03s5da2h_t gm_k7m03s5da2h[1] __attribute__((aligned(8)));
extern const gm_k9lrk3munne_t gm_k9lrk3munne[1] __attribute__((aligned(8)));
extern const gm_ka5jrrkpb0m_t gm_ka5jrrkpb0m[1] __attribute__((aligned(8)));
extern const gm_kaqthd69992_t gm_kaqthd69992[1] __attribute__((aligned(8)));
extern const gm_kas9b8iij92_t gm_kas9b8iij92[1] __attribute__((aligned(8)));
extern const gm_kbhckstt7he_t gm_kbhckstt7he[1] __attribute__((aligned(8)));
extern const gm_kbod7g2drsj_t gm_kbod7g2drsj[1] __attribute__((aligned(8)));
extern const gm_kcpgrrimme6_t gm_kcpgrrimme6[1] __attribute__((aligned(8)));
extern const gm_ke2jl3426nf_t gm_ke2jl3426nf[1] __attribute__((aligned(8)));
extern const gm_kfe4qrmse3u_t gm_kfe4qrmse3u[1] __attribute__((aligned(8)));
extern const gm_kfrg55vko7f_t gm_kfrg55vko7f[1] __attribute__((aligned(8)));
extern const gm_kgmjnof9vph_t gm_kgmjnof9vph[1] __attribute__((aligned(8)));
extern const gm_kh4n2n13ctv_t gm_kh4n2n13ctv[1] __attribute__((aligned(8)));
extern const gm_kigtuledmnd_t gm_kigtuledmnd[1] __attribute__((aligned(8)));
extern const gm_kilp8uf9em3_t gm_kilp8uf9em3[1] __attribute__((aligned(8)));
extern const gm_kilpt5one9g_t gm_kilpt5one9g[1] __attribute__((aligned(8)));
extern const gm_kilv69sjf20_t gm_kilv69sjf20[1] __attribute__((aligned(8)));
extern const uint8_t gm_kivo344kc89[32] __attribute__((aligned(8)));
extern const gm_klbcn3bpcbd_t gm_klbcn3bpcbd[1] __attribute__((aligned(8)));
extern const gm_knh54cfepsb_t gm_knh54cfepsb[1] __attribute__((aligned(8)));
extern const gm_kolm4drqk8i_t gm_kolm4drqk8i[1] __attribute__((aligned(8)));
extern const uint8_t gm_kpt1jk9keqg[24] __attribute__((aligned(8)));
extern const gm_kq7al2b46o7_t gm_kq7al2b46o7[1] __attribute__((aligned(8)));
extern const gm_kqdgqefd6b2_t gm_kqdgqefd6b2[1] __attribute__((aligned(8)));
extern const gm_kqgh0cs1nau_t gm_kqgh0cs1nau[1] __attribute__((aligned(8)));
extern const gm_kr34utjbe88_t gm_kr34utjbe88[1] __attribute__((aligned(8)));
extern const gm_ksnt7req9vi_t gm_ksnt7req9vi[1] __attribute__((aligned(8)));
extern const gm_ksshs1jenam_t gm_ksshs1jenam[1] __attribute__((aligned(8)));
extern const gm_ktrrr3gmskm_t gm_ktrrr3gmskm[1] __attribute__((aligned(8)));
extern const gm_kvav9ee63k3_t gm_kvav9ee63k3[1] __attribute__((aligned(8)));
extern const uint8_t gm_s01aerdf23b33[14];
extern const uint8_t gm_s02aodrl2fpra[12];
extern const uint8_t gm_s02rj6blh1at1[5];
extern const uint8_t gm_s03c24qg7i06q[13];
extern const uint8_t gm_s049rlfhk3i2d[6];
extern const uint8_t gm_s04a35h53le03[43];
extern const uint8_t gm_s05md74nitg4l[26];
extern const uint8_t gm_s05nac71n4vio[24];
extern const uint8_t gm_s08dcqdp58r5f[3];
extern const uint8_t gm_s08ekjvgo9fro[101];
extern const uint8_t gm_s08qu1nakvept[22];
extern const uint8_t gm_s091lteo20dar[64];
extern const uint8_t gm_s0a4j68jvngao[23];
extern const uint8_t gm_s0a7g9uhidnl8[23];
extern const uint8_t gm_s0ad3307s8jmo[105];
extern const uint8_t gm_s0adesbq24e9u[6];
extern const uint8_t gm_s0bpji6inee0r[19];
extern const uint8_t gm_s0c0b0t3frgo8[11];
extern const uint8_t gm_s0e9nt7u0mvf9[66];
extern const uint8_t gm_s0f7k3o2l717f[21];
extern const uint8_t gm_s0ibfi39mcc7n[9];
extern const uint8_t gm_s0j5c49gnifu8[18];
extern const uint8_t gm_s0lfqktv89fgs[61];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0mpcnom7nq2p[47];
extern const uint8_t gm_s0mph2pjoa3np[17];
extern const uint8_t gm_s0mvn6fq7f8va[13];
extern const uint8_t gm_s0n03nrf296lf[33];
extern const uint8_t gm_s0nnk79up541r[32];
extern const uint8_t gm_s0q6kpmhsprri[33];
extern const uint8_t gm_s0qbjm15aot6s[11];
extern const uint8_t gm_s0t5omnh472sf[21];
extern const uint8_t gm_s0ug1ukauk3l9[74];
extern const uint8_t gm_s0uikrq0o93jc[15];
extern const uint8_t gm_s0ve0dba4rtj8[13];
extern const uint8_t gm_s11aakm4d1c2s[19];
extern const uint8_t gm_s11md0m8iil36[10];
extern const uint8_t gm_s13vssup4nqsr[12];
extern const uint8_t gm_s15i3qlq36ep1[16];
extern const uint8_t gm_s16bsnuu7i04s[3];
extern const uint8_t gm_s16dlpkbbl1iu[10];
extern const uint8_t gm_s1a1r1qe3ssot[9];
extern const uint8_t gm_s1alpdaq78k1g[5];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1bpuqd44lur7[7];
extern const uint8_t gm_s1d673tn03i3r[5];
extern const uint8_t gm_s1ekjot5tdpje[67];
extern const uint8_t gm_s1gf327eapo1j[11];
extern const uint8_t gm_s1kvbdtols1cc[53];
extern const uint8_t gm_s1l7s35k2bj17[8];
extern const uint8_t gm_s1mq8jguiru60[12];
extern const uint8_t gm_s1o4icq3bp9ot[31];
extern const uint8_t gm_s1p5ld7i8mkfu[10];
extern const uint8_t gm_s1q0n6t6d7g6n[34];
extern const uint8_t gm_s1qfo73r5cemc[64];
extern const uint8_t gm_s1tqe3mtj6vb1[8];
extern const uint8_t gm_s1vtdmj2pfh5k[41];
extern const uint8_t gm_s2053hhvf16fm[2];
extern const uint8_t gm_s20ceq2pdpd1i[14];
extern const uint8_t gm_s20hc0vhilitd[19];
extern const uint8_t gm_s2254b9hkee3b[6];
extern const uint8_t gm_s234c3ipgrtdk[23];
extern const uint8_t gm_s23t712hkqlmp[5];
extern const uint8_t gm_s24et6r4rgifd[16];
extern const uint8_t gm_s24s9g8r9gc0v[7];
extern const uint8_t gm_s26o5frgr2hds[7];
extern const uint8_t gm_s273937kcgkuc[27];
extern const uint8_t gm_s27pt4vcvtscl[24];
extern const uint8_t gm_s2amdbjqrjj0r[19];
extern const uint8_t gm_s2bjh3dbncrc8[3];
extern const uint8_t gm_s2g22j1o1t23e[4];
extern const uint8_t gm_s2g9gpcumahrc[24];
extern const uint8_t gm_s2gjlt9eraf0q[10];
extern const uint8_t gm_s2hbi2g88pale[19];
extern const uint8_t gm_s2j1m46v0uc4p[10];
extern const uint8_t gm_s2jl146j9vpnj[20];
extern const uint8_t gm_s2kl2d59c04nf[19];
extern const uint8_t gm_s2kmbpuutp9qq[5];
extern const uint8_t gm_s2kuf1k3hms3g[25];
extern const uint8_t gm_s2ndavmvvcoki[8];
extern const uint8_t gm_s2nq2i5ut1dni[13];
extern const uint8_t gm_s2odv5tht4lj8[20];
extern const uint8_t gm_s2q18esn6v4q4[17];
extern const uint8_t gm_s2sa8pvlph0j7[59];
extern const uint8_t gm_s2u5mf7vjj6ie[24];
extern const uint8_t gm_s2u5posfkbgnq[2];
extern const uint8_t gm_s2um3bi38b1md[11];
extern const uint8_t gm_s2urait735ofq[5];
extern const uint8_t gm_s2vme195ddtm7[25];
extern const uint8_t gm_s2vmmrs8i9iqs[4];
extern const uint8_t gm_s3347hvco05di[6];
extern const uint8_t gm_s33fm62gcdbhu[11];
extern const uint8_t gm_s33ft5ck7snhl[4];
extern const uint8_t gm_s33h2lce46bnm[9];
extern const uint8_t gm_s34n6pusofh71[8];
extern const uint8_t gm_s35ivqmhul4pa[9];
extern const uint8_t gm_s36fvj1m1sub4[3];
extern const uint8_t gm_s37v6u2dqp80f[5];
extern const uint8_t gm_s389kh4hkfd99[6];
extern const uint8_t gm_s38r7nm91r4l0[12];
extern const uint8_t gm_s39mljh669qgl[2];
extern const uint8_t gm_s3brf0f9sa1j7[26];
extern const uint8_t gm_s3e9133b3pasn[3];
extern const uint8_t gm_s3fnen4si025q[27];
extern const uint8_t gm_s3h504f8epu8t[34];
extern const uint8_t gm_s3hhdo4dfru76[7];
extern const uint8_t gm_s3hinmnodmkmv[21];
extern const uint8_t gm_s3hlvhp72jeiv[12];
extern const uint8_t gm_s3iij9a939gcv[15];
extern const uint8_t gm_s3ilkivmnrfk4[28];
extern const uint8_t gm_s3jl3afv8nlvv[4];
extern const uint8_t gm_s3k9reqbrnuns[25];
extern const uint8_t gm_s3kfpoo7v2f2o[27];
extern const uint8_t gm_s3lbmpmt95hvh[7];
extern const uint8_t gm_s3m769if3iik9[32];
extern const uint8_t gm_s3mnje3d1c6qa[27];
extern const uint8_t gm_s3ndmfc1bk22f[23];
extern const uint8_t gm_s3ndsddjcvskd[3];
extern const uint8_t gm_s3o37fp7c0sqt[15];
extern const uint8_t gm_s3op5s1agh0ju[35];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3r7cg0hbrkdg[17];
extern const uint8_t gm_s3s76fqo1a9jk[24];
extern const uint8_t gm_s3sv7ungvk2dm[10];
extern const uint8_t gm_s3tbcth0rhaf7[5];
extern const uint8_t gm_s44k87s77r9lj[46];
extern const uint8_t gm_s45fljr5t8358[4];
extern const uint8_t gm_s4a6h3o2n8s33[94];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4c0t3s0kj31v[12];
extern const uint8_t gm_s4dkg167psqqv[46];
extern const uint8_t gm_s4fi69869ooj8[28];
extern const uint8_t gm_s4fmgp9ttvr01[21];
extern const uint8_t gm_s4g3rq58567m6[8];
extern const uint8_t gm_s4gc37vr9terk[58];
extern const uint8_t gm_s4h2qpm1qm9a0[8];
extern const uint8_t gm_s4hj0beu8p6ao[27];
extern const uint8_t gm_s4hp8mhves75a[41];
extern const uint8_t gm_s4i05mf7gcfb7[17];
extern const uint8_t gm_s4jglh3q4fib8[12];
extern const uint8_t gm_s4jhjvgae4896[13];
extern const uint8_t gm_s4k55k154s62m[120];
extern const uint8_t gm_s4k57chtk2mkc[88];
extern const uint8_t gm_s4knp8158ppl4[9];
extern const uint8_t gm_s4l2s2smm9apo[21];
extern const uint8_t gm_s4m9nol66dh0a[25];
extern const uint8_t gm_s4n5m9kt2s9ld[27];
extern const uint8_t gm_s4nddosr4taav[5];
extern const uint8_t gm_s4pmpk07ugvq6[5];
extern const uint8_t gm_s4qg6lddtahb8[4];
extern const uint8_t gm_s4ql65vkv7h9p[13];
extern const uint8_t gm_s4rugtmn8jarn[57];
extern const uint8_t gm_s4sak9mcv04d9[25];
extern const uint8_t gm_s4v8j7s5sr5c1[66];
extern const uint8_t gm_s4vgbnvmvj0st[34];
extern const uint8_t gm_s4vqnsfknimfg[28];
extern const uint8_t gm_s511vp5vjnnnk[68];
extern const uint8_t gm_s523ivho5m3dq[13];
extern const uint8_t gm_s52od60hi0cpi[21];
extern const uint8_t gm_s52q23iitpabs[30];
extern const uint8_t gm_s53c18pcajigs[51];
extern const uint8_t gm_s541nrvershlm[7];
extern const uint8_t gm_s58usb8pf0g96[41];
extern const uint8_t gm_s5c0ruf0vg8mu[3];
extern const uint8_t gm_s5ed1f66u9mdp[28];
extern const uint8_t gm_s5el4r6boe881[14];
extern const uint8_t gm_s5f5cm3m15nfe[12];
extern const uint8_t gm_s5m9qimbv7e8k[3];
extern const uint8_t gm_s5ocg5vi2qib3[21];
extern const uint8_t gm_s5ojatldfpfs2[8];
extern const uint8_t gm_s5p7bqbmkba97[13];
extern const uint8_t gm_s5p8g37lm2sjo[15];
extern const uint8_t gm_s5pn7basre0et[32];
extern const uint8_t gm_s5t8djk5cpdau[21];
extern const uint8_t gm_s6077qnlc299h[4];
extern const uint8_t gm_s66fbu3uhl900[20];
extern const uint8_t gm_s684ivkkpni41[7];
extern const uint8_t gm_s68voc4rs92m2[15];
extern const uint8_t gm_s6a2r0c9rjsfi[22];
extern const uint8_t gm_s6ac0uac1dtsl[62];
extern const uint8_t gm_s6b2qpq3tgsj8[12];
extern const uint8_t gm_s6c128h826nsg[25];
extern const uint8_t gm_s6cs6skh2j334[17];
extern const uint8_t gm_s6f3urtqqu41d[16];
extern const uint8_t gm_s6ket4hq2umi0[51];
extern const uint8_t gm_s6nm27ehg597q[7];
extern const uint8_t gm_s6qvm08vrap69[4];
extern const uint8_t gm_s6t4r831mukdr[3];
extern const uint8_t gm_s6tv3tkgkodqm[12];
extern const uint8_t gm_s6v08aos37nfe[8];
extern const uint8_t gm_s70bck1t85qpv[9];
extern const uint8_t gm_s70biagoesgq5[15];
extern const uint8_t gm_s71j6n6s8up14[17];
extern const uint8_t gm_s72l6okdj2d3g[95];
extern const uint8_t gm_s72tasmt4pg49[26];
extern const uint8_t gm_s736j3npg82a4[6];
extern const uint8_t gm_s73vhpsrl3o41[31];
extern const uint8_t gm_s756ctefg4er5[59];
extern const uint8_t gm_s75snq6p722c8[19];
extern const uint8_t gm_s77fi68iu5q6n[5];
extern const uint8_t gm_s7a0708p0cdgv[38];
extern const uint8_t gm_s7afre9utfb7n[8];
extern const uint8_t gm_s7agona8glbka[13];
extern const uint8_t gm_s7be0nfv7mjsj[14];
extern const uint8_t gm_s7bgih11drnlr[66];
extern const uint8_t gm_s7bqfholfgtfq[13];
extern const uint8_t gm_s7ddabri39fvk[9];
extern const uint8_t gm_s7ennks0q0vis[51];
extern const uint8_t gm_s7g0chs5u30do[21];
extern const uint8_t gm_s7h5sk98p4bgn[17];
extern const uint8_t gm_s7hi4f3a8v74u[13];
extern const uint8_t gm_s7hkl5mqa15gm[5];
extern const uint8_t gm_s7ifmhl5viqvs[10];
extern const uint8_t gm_s7mie2m30h1s9[28];
extern const uint8_t gm_s7rk1k9jrjscv[81];
extern const uint8_t gm_s7s25m3nlrif2[6];
extern const uint8_t gm_s7teaveu6apab[4];
extern const uint8_t gm_s7uog2i1g7057[28];
extern const uint8_t gm_s823123ng02vo[44];
extern const uint8_t gm_s82d2namrcvs3[17];
extern const uint8_t gm_s8575j3cip1vh[36];
extern const uint8_t gm_s86uh6df2eunn[20];
extern const uint8_t gm_s87cn2r2lvr9o[11];
extern const uint8_t gm_s883rjv2qnofc[9];
extern const uint8_t gm_s88lqrfvhc8i3[46];
extern const uint8_t gm_s88rffcs9cj2p[12];
extern const uint8_t gm_s898uefj5c9k6[28];
extern const uint8_t gm_s89md2uvrtjfh[14];
extern const uint8_t gm_s8abg3vemofr6[4];
extern const uint8_t gm_s8b01h2tetj3e[45];
extern const uint8_t gm_s8cnl9d427e86[29];
extern const uint8_t gm_s8cup0kpdd4dj[14];
extern const uint8_t gm_s8f9rv6hrr024[11];
extern const uint8_t gm_s8guqcjcce9oc[22];
extern const uint8_t gm_s8hg242g7rb4l[3];
extern const uint8_t gm_s8lmgjh8bsvgp[26];
extern const uint8_t gm_s8m8lg034q48k[23];
extern const uint8_t gm_s8mnqic20r702[7];
extern const uint8_t gm_s8mre3qset1hp[60];
extern const uint8_t gm_s8n08u0jdt15m[14];
extern const uint8_t gm_s8pvtaofn65p9[29];
extern const uint8_t gm_s8sgunk80orlb[26];
extern const uint8_t gm_s8ta4feq24fk9[12];
extern const uint8_t gm_s8tcfoh4csv95[21];
extern const uint8_t gm_s8toi1vce6sq1[5];
extern const uint8_t gm_s9236sqnmc8uc[9];
extern const uint8_t gm_s92e26p1o0g22[12];
extern const uint8_t gm_s967qbtu9ltck[12];
extern const uint8_t gm_s97nfli622uqg[5];
extern const uint8_t gm_s989kd388iles[5];
extern const uint8_t gm_s98se7jporda2[72];
extern const uint8_t gm_s9b81q4kouna6[11];
extern const uint8_t gm_s9bggu8oepdvs[19];
extern const uint8_t gm_s9bnhibq0fug8[5];
extern const uint8_t gm_s9e7jg1nv469k[6];
extern const uint8_t gm_s9ff7kbg5s1vv[10];
extern const uint8_t gm_s9i6iljekpsu5[87];
extern const uint8_t gm_s9iu5gsqog7uc[5];
extern const uint8_t gm_s9jmloct2mk5m[11];
extern const uint8_t gm_s9kh4fss59pii[11];
extern const uint8_t gm_s9krd4pni7gv1[6];
extern const uint8_t gm_s9lclteeapkg2[3];
extern const uint8_t gm_s9md3pg6vlt5h[3];
extern const uint8_t gm_s9mhd8h7bolj3[48];
extern const uint8_t gm_s9nk06pmq8hl1[34];
extern const uint8_t gm_s9ok67plsnbj1[7];
extern const uint8_t gm_s9pdhp63uj9bd[7];
extern const uint8_t gm_s9r71kmnlqpv8[17];
extern const uint8_t gm_s9rhhj2j5hs2v[36];
extern const uint8_t gm_s9vg8k4mbj38f[22];
extern const uint8_t gm_sa0ep7oknkrm1[18];
extern const uint8_t gm_sa15idp716r2q[12];
extern const uint8_t gm_sa36vve0410hq[7];
extern const uint8_t gm_sa3obh41s8f7p[70];
extern const uint8_t gm_sa42h1oh66nds[9];
extern const uint8_t gm_sa6br7uea4stj[69];
extern const uint8_t gm_sa70lf0p32gn5[28];
extern const uint8_t gm_sa71447djt33j[49];
extern const uint8_t gm_sa9o54tgja188[12];
extern const uint8_t gm_sa9ukgikn2pki[26];
extern const uint8_t gm_saaijhb2us085[61];
extern const uint8_t gm_sadbpc0umj5ds[129];
extern const uint8_t gm_sah1jmr01nidj[5];
extern const uint8_t gm_sahahh1a40c5c[37];
extern const uint8_t gm_sahjmrj1mjf77[8];
extern const uint8_t gm_sajbccb18c45d[6];
extern const uint8_t gm_sajhum9b4nr96[2];
extern const uint8_t gm_sajo3kdi51jpa[10];
extern const uint8_t gm_sam1nkbp8dhs9[16];
extern const uint8_t gm_samej00h4ubf3[10];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_sao8o4uk8stf6[4];
extern const uint8_t gm_sao9h06bhkdja[26];
extern const uint8_t gm_saq7q763oq882[48];
extern const uint8_t gm_sar5aak6f8jpo[44];
extern const uint8_t gm_sarlhchtvv77m[13];
extern const uint8_t gm_sasg9nroe4gk1[4];
extern const uint8_t gm_sasocllalvlsg[7];
extern const uint8_t gm_saturamfhig5d[45];
extern const uint8_t gm_sauf6ibu7mnba[5];
extern const uint8_t gm_saveva62qedei[8];
extern const uint8_t gm_sb02cov56i977[8];
extern const uint8_t gm_sb1h6t2fu2p5k[163];
extern const uint8_t gm_sb281auin9fds[20];
extern const uint8_t gm_sb2rimopi40u7[39];
extern const uint8_t gm_sb3m1tn1btt4p[9];
extern const uint8_t gm_sb51su7k16jou[13];
extern const uint8_t gm_sb5b70djeqhg8[16];
extern const uint8_t gm_sb5j6apm5mfoq[31];
extern const uint8_t gm_sb5s85si25i3o[24];
extern const uint8_t gm_sb658vbovt6jg[37];
extern const uint8_t gm_sb71rivinn7pn[10];
extern const uint8_t gm_sb7kik80lfbge[11];
extern const uint8_t gm_sb88rajuutaep[4];
extern const uint8_t gm_sba22t7gjfmfo[29];
extern const uint8_t gm_sbabluaguu2bc[51];
extern const uint8_t gm_sbe2lidu87fed[61];
extern const uint8_t gm_sbev23l7fen9q[26];
extern const uint8_t gm_sbgcf6rjaqh5h[8];
extern const uint8_t gm_sbgepjj6hgjej[4];
extern const uint8_t gm_sbnl5kqr464tc[21];
extern const uint8_t gm_sbo1c1kpq53tj[31];
extern const uint8_t gm_sbq9k9kvdokbf[20];
extern const uint8_t gm_sbu4asq8trfta[26];
extern const uint8_t gm_sbuhie0vb9t62[9];
extern const uint8_t gm_sbupitjaj376b[34];
extern const uint8_t gm_sbvdm2nk31pvh[9];
extern const uint8_t gm_sc12loraoaq3m[7];
extern const uint8_t gm_sc24a25pi012e[8];
extern const uint8_t gm_sc3pq8972q5i0[15];
extern const uint8_t gm_sc5qopgd7dm66[8];
extern const uint8_t gm_sc7o25d56sh4d[9];
extern const uint8_t gm_scc5n7285iivu[13];
extern const uint8_t gm_sce9ak22luehr[27];
extern const uint8_t gm_scedkbh0j6d78[6];
extern const uint8_t gm_scfama5f5jm1j[25];
extern const uint8_t gm_scfgh3fkfcf0s[14];
extern const uint8_t gm_scggaq5euuhe7[19];
extern const uint8_t gm_sciqh24mne54a[4];
extern const uint8_t gm_scj94qm5jal95[97];
extern const uint8_t gm_sckqm6be9dvme[13];
extern const uint8_t gm_scl6is0vlr1m0[62];
extern const uint8_t gm_scm68iob7m83n[54];
extern const uint8_t gm_scm8bbesu239t[5];
extern const uint8_t gm_scmcg8350emvu[19];
extern const uint8_t gm_scq68dvp20iat[38];
extern const uint8_t gm_scr08b2q68vji[8];
extern const uint8_t gm_scrq475mutg06[4];
extern const uint8_t gm_scttf7jtr4fn9[6];
extern const uint8_t gm_scumr3cdeol3i[13];
extern const uint8_t gm_scviua4g9o7rp[62];
extern const uint8_t gm_scvj6up3gbolp[25];
extern const uint8_t gm_sd0rfmo1vm5au[12];
extern const uint8_t gm_sd2ioiubqiqs5[46];
extern const uint8_t gm_sd3aml2dc6u3v[74];
extern const uint8_t gm_sd5r0412dj6fb[15];
extern const uint8_t gm_sd6pco3h20eto[41];
extern const uint8_t gm_sd6t9e70pfcub[29];
extern const uint8_t gm_sd8fspu6fb893[61];
extern const uint8_t gm_sd9regb2pbgv1[8];
extern const uint8_t gm_sdajtpr06648l[6];
extern const uint8_t gm_sdbekdpro29kh[39];
extern const uint8_t gm_sdbvbbg6vc50j[27];
extern const uint8_t gm_sdd9j9qgq2abj[29];
extern const uint8_t gm_sddmbtkcc2n83[11];
extern const uint8_t gm_sdeu8nuc597e8[19];
extern const uint8_t gm_sdft8ov6bb7s6[8];
extern const uint8_t gm_sdhlphf1ucpbo[18];
extern const uint8_t gm_sdj9af8hu07uk[18];
extern const uint8_t gm_sdjfsrjr2b2ke[2];
extern const uint8_t gm_sdl2p325mjqbt[63];
extern const uint8_t gm_sdod3eg1hkfc3[8];
extern const uint8_t gm_sdqn7n16togpr[29];
extern const uint8_t gm_sdsb9longvn22[40];
extern const uint8_t gm_sdt2alvv2h6jh[48];
extern const uint8_t gm_sdu3h28udk8s9[13];
extern const uint8_t gm_sdu7bd5v9q750[65];
extern const uint8_t gm_sduk7s8m3amo6[12];
extern const uint8_t gm_se01ng9cs6jft[7];
extern const uint8_t gm_se04n7tgfgnvh[6];
extern const uint8_t gm_se0kk0u6b53ko[6];
extern const uint8_t gm_se23d1hoq85r1[5];
extern const uint8_t gm_se2brnqtr8fht[13];
extern const uint8_t gm_se8us8vie9a8a[37];
extern const uint8_t gm_sear9h0hhleaj[6];
extern const uint8_t gm_secneq49c8dtf[36];
extern const uint8_t gm_secrjke11f3ph[13];
extern const uint8_t gm_seed2psedl17j[48];
extern const uint8_t gm_seh12nehvgmhj[12];
extern const uint8_t gm_seh5nimip6vkm[15];
extern const uint8_t gm_sehe453la4gnj[9];
extern const uint8_t gm_sej7fch3vkla7[24];
extern const uint8_t gm_sejinh96g1530[26];
extern const uint8_t gm_sejtof4qcrkoq[8];
extern const uint8_t gm_selmtbgalekup[10];
extern const uint8_t gm_semec5mr3jo2t[73];
extern const uint8_t gm_semhbv8seph85[21];
extern const uint8_t gm_sepu95c7o773o[6];
extern const uint8_t gm_ser25dconuss7[7];
extern const uint8_t gm_serk0pt9jcvpr[14];
extern const uint8_t gm_serrj3jlgmkb6[243];
extern const uint8_t gm_sesqjijoh7km4[9];
extern const uint8_t gm_setdfq42nhg1q[5];
extern const uint8_t gm_sf0p9o7g7fr6l[7];
extern const uint8_t gm_sf20puqngp9vm[9];
extern const uint8_t gm_sf37jkpot59cu[54];
extern const uint8_t gm_sf4ahu9mfer7v[5];
extern const uint8_t gm_sf4qubhm4h2hm[32];
extern const uint8_t gm_sf5jsgjp29cqn[14];
extern const uint8_t gm_sf93gl3ml6fhc[4];
extern const uint8_t gm_sf95vtk76dt5j[21];
extern const uint8_t gm_sf9nvp09l65v3[17];
extern const uint8_t gm_sfcgvtliokb7a[28];
extern const uint8_t gm_sfd2hpva2vj33[20];
extern const uint8_t gm_sfde9lsgge1ld[26];
extern const uint8_t gm_sfeb57kq1r2n4[4];
extern const uint8_t gm_sfflovsm8rlpo[51];
extern const uint8_t gm_sfg8mkf2826qa[5];
extern const uint8_t gm_sfggcm2ak7679[20];
extern const uint8_t gm_sfhb5i19r421v[6];
extern const uint8_t gm_sfi2ha42r1nr2[2];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfnkt27fe183k[5];
extern const uint8_t gm_sfpg6jsb3cfp6[23];
extern const uint8_t gm_sfrcaft0lo33k[60];
extern const uint8_t gm_sfrrtib86oiig[23];
extern const uint8_t gm_sfu9jja65n43a[30];
extern const uint8_t gm_sfvspsnv23gbt[7];
extern const uint8_t gm_sg07f6nomsq9e[5];
extern const uint8_t gm_sg1pc6fb3gsqc[26];
extern const uint8_t gm_sg25rp8qmrbme[57];
extern const uint8_t gm_sg26if17vtome[23];
extern const uint8_t gm_sg3453glm1u32[14];
extern const uint8_t gm_sg398rgmck67b[4];
extern const uint8_t gm_sg58j44mq0qb5[61];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg70ne63778bl[10];
extern const uint8_t gm_sg90up8jjg51i[15];
extern const uint8_t gm_sg9f179omsuch[12];
extern const uint8_t gm_sg9p9tqjtk124[21];
extern const uint8_t gm_sgal4nbdtbtvo[18];
extern const uint8_t gm_sgbcvt6rqctvd[7];
extern const uint8_t gm_sgbib360sn2mu[131];
extern const uint8_t gm_sgbklk5omjecv[29];
extern const uint8_t gm_sgc0gatbmtea3[13];
extern const uint8_t gm_sgchj7ubg6umm[20];
extern const uint8_t gm_sgdlkdblgd4tn[32];
extern const uint8_t gm_sgemh066sqogf[4];
extern const uint8_t gm_sghbvso9tgr95[12];
extern const uint8_t gm_sghthopsiu72a[10];
extern const uint8_t gm_sgip9ekbho6mc[11];
extern const uint8_t gm_sgksioc7kn741[22];
extern const uint8_t gm_sgkuqlapm8vur[12];
extern const uint8_t gm_sgn4b569h4fbi[9];
extern const uint8_t gm_sgnt3t4lgofos[35];
extern const uint8_t gm_sgnue6os4vmvd[29];
extern const uint8_t gm_sgooul7ab8sa1[65];
extern const uint8_t gm_sgp5gt1voa0tq[12];
extern const uint8_t gm_sgpahsg79gte4[26];
extern const uint8_t gm_sgrkf3bk77nul[17];
extern const uint8_t gm_sgrtfciq340r4[42];
extern const uint8_t gm_sgrv5qufpkvf8[7];
extern const uint8_t gm_sgtlutvecf7kf[46];
extern const uint8_t gm_sh1bhfq1aiqkg[6];
extern const uint8_t gm_sh1e27cf0k9if[6];
extern const uint8_t gm_sh4b8t54h2jna[49];
extern const uint8_t gm_sh4hnt2nt83rq[107];
extern const uint8_t gm_sh5prd89hpoup[85];
extern const uint8_t gm_sh7dg9dli11hk[50];
extern const uint8_t gm_sh7ob55fi0i62[26];
extern const uint8_t gm_sh98n1rjca3dc[130];
extern const uint8_t gm_sha819aic5lkk[22];
extern const uint8_t gm_shakeh6dfb84i[17];
extern const uint8_t gm_shc54lihdjk4k[7];
extern const uint8_t gm_shepuag6qq1sl[21];
extern const uint8_t gm_shesnhdok5fgk[55];
extern const uint8_t gm_shg24ogv0rnt4[14];
extern const uint8_t gm_shh36vc8p1t4e[7];
extern const uint8_t gm_shjri07u8kc84[27];
extern const uint8_t gm_shl5hekt9ba4l[19];
extern const uint8_t gm_shmknkannurll[5];
extern const uint8_t gm_shmpls8n0g8h9[4];
extern const uint8_t gm_shne2m0cj5kgi[6];
extern const uint8_t gm_shnk1stovqggp[5];
extern const uint8_t gm_shnkfdgrsoopu[4];
extern const uint8_t gm_shq1mm68lo6j8[15];
extern const uint8_t gm_shq8f6lkq6s9m[14];
extern const uint8_t gm_shqein5ip3gpn[19];
extern const uint8_t gm_shqvr1vn78f0b[54];
extern const uint8_t gm_shrelr880pj0m[7];
extern const uint8_t gm_sht5iivcbi64u[12];
extern const uint8_t gm_shtuc6se4lilq[7];
extern const uint8_t gm_shv04g3m44q7n[17];
extern const uint8_t gm_shv1k5m05egbe[6];
extern const uint8_t gm_shvak64vhokft[26];
extern const uint8_t gm_si2ih874n1gou[10];
extern const uint8_t gm_si2pj4mpn1kn5[11];
extern const uint8_t gm_si3s44ll3u1p2[42];
extern const uint8_t gm_si56o26p8hqsl[8];
extern const uint8_t gm_si5gf6931vagv[11];
extern const uint8_t gm_si68bogf7eu32[8];
extern const uint8_t gm_si6fvebhspqjd[15];
extern const uint8_t gm_si6ooauhec559[5];
extern const uint8_t gm_si6sr5gqkcui7[6];
extern const uint8_t gm_si7vj1dcaqhfd[5];
extern const uint8_t gm_sica240oidke0[8];
extern const uint8_t gm_sidlbibo929o4[12];
extern const uint8_t gm_sie82oc0ua5dm[3];
extern const uint8_t gm_sif4kr35r5dhh[81];
extern const uint8_t gm_siflgunfq3r7b[11];
extern const uint8_t gm_sifqqc9n3eem2[6];
extern const uint8_t gm_sig2nnitvlrl8[140];
extern const uint8_t gm_sihb3eljrjar6[16];
extern const uint8_t gm_sii138mtijnlu[32];
extern const uint8_t gm_sijhi2d4gchim[10];
extern const uint8_t gm_sijpms9e3mhjg[14];
extern const uint8_t gm_sik1l49uru5dh[13];
extern const uint8_t gm_sims8gu714a9a[14];
extern const uint8_t gm_sio6bogdhis0p[2];
extern const uint8_t gm_siqgrmkn8n4vn[8];
extern const uint8_t gm_siqqbpd696p8o[10];
extern const uint8_t gm_siqsbrpca71dl[19];
extern const uint8_t gm_sisp52otedii5[23];
extern const uint8_t gm_siutthg031g03[63];
extern const uint8_t gm_sivdpq4bdf3h5[17];
extern const uint8_t gm_sivqd3ognlec3[6];
extern const uint8_t gm_sj0tu4mea4egk[5];
extern const uint8_t gm_sj21lfdl9q0t4[6];
extern const uint8_t gm_sj2f7h0km68ut[32];
extern const uint8_t gm_sj2jft9n0jm50[3];
extern const uint8_t gm_sj3cmvbmi7cm6[9];
extern const uint8_t gm_sj5ke3qalt8me[9];
extern const uint8_t gm_sj6ih18t5qqaf[36];
extern const uint8_t gm_sj7kfef17i9q2[9];
extern const uint8_t gm_sj7osq6sb8i2r[108];
extern const uint8_t gm_sjaapc5hanq0p[5];
extern const uint8_t gm_sjb713eltfa88[112];
extern const uint8_t gm_sjc00l2ljprs2[4];
extern const uint8_t gm_sjc2du8rt4816[4];
extern const uint8_t gm_sjcgs2v314rl7[19];
extern const uint8_t gm_sjcm18p35o9rq[4];
extern const uint8_t gm_sjfdnh735o7f8[5];
extern const uint8_t gm_sjg1ri23hm753[6];
extern const uint8_t gm_sjgq6omn7612c[540];
extern const uint8_t gm_sjifgfpiu6k52[6];
extern const uint8_t gm_sjl0s4joed61f[15];
extern const uint8_t gm_sjl6g0cioc503[9];
extern const uint8_t gm_sjljm9omp36ob[52];
extern const uint8_t gm_sjltai3b82h79[4];
extern const uint8_t gm_sjrcmga748cdu[24];
extern const uint8_t gm_sjvgkv27ovi7g[48];
extern const uint8_t gm_sk0nn1pgdgqac[19];
extern const uint8_t gm_sk2tgsi47prt7[14];
extern const uint8_t gm_sk3ds49kbq6g1[81];
extern const uint8_t gm_sk6svdt0s2mvm[7];
extern const uint8_t gm_sk6ueggk5ji6v[10];
extern const uint8_t gm_sk754mj3p1el6[2];
extern const uint8_t gm_sk8325ro61m75[12];
extern const uint8_t gm_sk8llgi7v27a5[127];
extern const uint8_t gm_skapbb3maknat[5];
extern const uint8_t gm_skd5c72k4pcr6[23];
extern const uint8_t gm_skdlh41j251c6[8];
extern const uint8_t gm_skdv3lmatcupg[21];
extern const uint8_t gm_ske882p1cpf5s[10];
extern const uint8_t gm_skeepuem8d2t1[21];
extern const uint8_t gm_skf282h8e3q1e[49];
extern const uint8_t gm_skfdav0cuo9ri[14];
extern const uint8_t gm_skfrgfcfg8vrf[36];
extern const uint8_t gm_skh4rkm9k1elb[8];
extern const uint8_t gm_skjltb6l69n5p[11];
extern const uint8_t gm_skkpbu0t25nrh[28];
extern const uint8_t gm_skncrb7cb0ivn[22];
extern const uint8_t gm_sko695loms78h[8];
extern const uint8_t gm_skppsju05jjq8[26];
extern const uint8_t gm_skqca6hfr9kpi[30];
extern const uint8_t gm_sktjfeu2a0ava[15];
extern const uint8_t gm_sl0n65k3lfps6[18];
extern const uint8_t gm_sl0oflhpdomi7[5];
extern const uint8_t gm_sl1vmn7v60mdn[6];
extern const uint8_t gm_sl34v6fvasecs[31];
extern const uint8_t gm_sld9l7nonn4o9[17];
extern const uint8_t gm_slff7lshtgu6r[42];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_slhllpfip1vpg[3];
extern const uint8_t gm_slihpvinlr4pp[30];
extern const uint8_t gm_slipvb5272ocn[4];
extern const uint8_t gm_sll03ulrg0frn[81];
extern const uint8_t gm_slpekm89q5lb3[29];
extern const uint8_t gm_slqkungvid762[15];
extern const uint8_t gm_sls4i30cdmq9s[26];
extern const uint8_t gm_sltqebpmj61tp[3];
extern const uint8_t gm_sluco9qbar70k[10];
extern const uint8_t gm_slvu7caka1qb7[10];
extern const uint8_t gm_sm03uudimlmgi[59];
extern const uint8_t gm_sm1shkb8cv9r4[26];
extern const uint8_t gm_sm55k23067j17[16];
extern const uint8_t gm_sm5be4659ulci[2];
extern const uint8_t gm_sm7p819bg8637[13];
extern const uint8_t gm_sm8lk58tvpvg6[25];
extern const uint8_t gm_sm9m81v5v04r9[12];
extern const uint8_t gm_smaguor10so8u[12];
extern const uint8_t gm_smarqt2mi26ea[7];
extern const uint8_t gm_smbbaf3n1gml2[8];
extern const uint8_t gm_smd171q6j6al8[20];
extern const uint8_t gm_smdjnv4d2cfrh[31];
extern const uint8_t gm_smenhaait5aek[51];
extern const uint8_t gm_smerqm8g793l6[2];
extern const uint8_t gm_smimi08sfrg0n[5];
extern const uint8_t gm_smk08v391jpq1[23];
extern const uint8_t gm_smkkcjkpmt4r9[11];
extern const uint8_t gm_smmdc12kfegnc[15];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smos9ggka3uc3[10];
extern const uint8_t gm_smpdttgra9a1b[85];
extern const uint8_t gm_smsfenuf6tgql[7];
extern const uint8_t gm_smu4n91ve4e0v[4];
extern const uint8_t gm_smurk4n2ra6mi[11];
extern const uint8_t gm_smv96er1uehm8[94];
extern const uint8_t gm_smviu3logd6du[4];
extern const uint8_t gm_sn0785fueq6ki[64];
extern const uint8_t gm_sn0ug6ammghf0[8];
extern const uint8_t gm_sn12gub8tjj5h[6];
extern const uint8_t gm_sn2nv9doqtqt3[5];
extern const uint8_t gm_sn3osb5mv0jn7[28];
extern const uint8_t gm_sn3tcnrle7f4r[4];
extern const uint8_t gm_sn4gb2qts08ck[14];
extern const uint8_t gm_sn6kc8j7viv9e[19];
extern const uint8_t gm_sn6sqlran7h3r[7];
extern const uint8_t gm_snaenr23tbgmb[23];
extern const uint8_t gm_snboa22b96bbc[4];
extern const uint8_t gm_snc5ns3akncuq[6];
extern const uint8_t gm_snf877edekrff[11];
extern const uint8_t gm_snftglmif3ta2[11];
extern const uint8_t gm_sngckqdbegtlc[26];
extern const uint8_t gm_sngug8co99ok1[26];
extern const uint8_t gm_snh4bqal7ilnv[55];
extern const uint8_t gm_snhkhrbd8tjtf[45];
extern const uint8_t gm_snie66eoi110n[22];
extern const uint8_t gm_snk5sdi9p8rv7[5];
extern const uint8_t gm_snoq0o06l5uns[15];
extern const uint8_t gm_snps96dj7ecq0[17];
extern const uint8_t gm_snqbu1qqmr5lp[4];
extern const uint8_t gm_snr2l2v2pqfua[4];
extern const uint8_t gm_snr5o5tak6405[4];
extern const uint8_t gm_sns1hl83hdlcn[5];
extern const uint8_t gm_snsdttqt02uug[12];
extern const uint8_t gm_sntddact5d6vp[4];
extern const uint8_t gm_snukl6jqep6jf[4];
extern const uint8_t gm_snvn4jaklkik3[65];
extern const uint8_t gm_snvncjka7ph6m[7];
extern const uint8_t gm_so05t2goj6895[24];
extern const uint8_t gm_so1cj5pdd8ana[20];
extern const uint8_t gm_so20alk78dkna[62];
extern const uint8_t gm_so2pnermu207h[23];
extern const uint8_t gm_so3hnoui8sg80[12];
extern const uint8_t gm_so3qrsvnd4euf[12];
extern const uint8_t gm_so4mj8r7k5aek[3];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so52klh2mgoce[23];
extern const uint8_t gm_so597te7oecin[72];
extern const uint8_t gm_so81pe3qfh0hc[15];
extern const uint8_t gm_so9dv7ocujp0b[15];
extern const uint8_t gm_soa5tg48qb85s[22];
extern const uint8_t gm_sobnp9i68hvdj[16];
extern const uint8_t gm_soddt1qk53ki9[8];
extern const uint8_t gm_sodgjk6pvm3b4[21];
extern const uint8_t gm_sodi7jjra685n[6];
extern const uint8_t gm_soeesub7ccc96[31];
extern const uint8_t gm_soen72f0a3ekq[19];
extern const uint8_t gm_sog6ie61bmisu[7];
extern const uint8_t gm_sogv4el7uffui[58];
extern const uint8_t gm_soi4hbchhjloe[4];
extern const uint8_t gm_soimgd0jo62fr[28];
extern const uint8_t gm_soj5b6opbh60v[10];
extern const uint8_t gm_sok6cqmanrjko[92];
extern const uint8_t gm_soka1k58t5da3[16];
extern const uint8_t gm_sokpg5qd8r9va[20];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_sono5n5lrjd7h[10];
extern const uint8_t gm_soo0b43e4t7sn[12];
extern const uint8_t gm_soqhrfmr1feii[7];
extern const uint8_t gm_sortc7ha7mjs2[27];
extern const uint8_t gm_sovlckpk2gctr[16];
extern const uint8_t gm_sovn1qud9dmh0[70];
extern const uint8_t gm_sp0ag7curvl4o[42];
extern const uint8_t gm_sp1c4mkcjhl22[19];
extern const uint8_t gm_sp4426g665gvh[53];
extern const uint8_t gm_sp55ov14fpupk[28];
extern const uint8_t gm_sp6arm6po2khp[20];
extern const uint8_t gm_sp7cdd0n91vli[8];
extern const uint8_t gm_sp7fbepv94vjk[3];
extern const uint8_t gm_sp8ppesjprts0[67];
extern const uint8_t gm_sp8uk3g6rvbme[152];
extern const uint8_t gm_spa4t2l419v39[14];
extern const uint8_t gm_spf5krhuq011v[11];
extern const uint8_t gm_spfda095eoqse[34];
extern const uint8_t gm_spg4d1df6jnji[7];
extern const uint8_t gm_spj9rva8kb5ar[3];
extern const uint8_t gm_spki3o9t7n682[4];
extern const uint8_t gm_spkrf9e7cr6h4[7];
extern const uint8_t gm_spm0cds2upaql[7];
extern const uint8_t gm_spmv5l6cklh5d[18];
extern const uint8_t gm_spnr89edksdqp[4];
extern const uint8_t gm_sppeomacjvkpm[7];
extern const uint8_t gm_spqmq1ln67me5[79];
extern const uint8_t gm_sps7gfr3iknaa[5];
extern const uint8_t gm_spvfph5mfb023[16];
extern const uint8_t gm_spvg0rt0dloah[9];
extern const uint8_t gm_spvqf4hejjdbj[7];
extern const uint8_t gm_sq0dqiq83b924[9];
extern const uint8_t gm_sq12h87ngj5nl[9];
extern const uint8_t gm_sq5grn4267090[63];
extern const uint8_t gm_sq64eqmcuoej6[15];
extern const uint8_t gm_sq6kdq5587s3n[11];
extern const uint8_t gm_sq74d2mm90j1l[12];
extern const uint8_t gm_sq75i0jov46r1[63];
extern const uint8_t gm_sq7ohh8h77bn7[26];
extern const uint8_t gm_sq98g0itpb0cn[19];
extern const uint8_t gm_sq9jk07jm2tgi[10];
extern const uint8_t gm_sq9ngpqr0m7ek[31];
extern const uint8_t gm_sqbbhnhgkc31j[14];
extern const uint8_t gm_sqfrv3g5v9m2n[5];
extern const uint8_t gm_sqhtkmjf7oi52[24];
extern const uint8_t gm_sqjv937j0ot9s[5];
extern const uint8_t gm_sqk8phuvunvgk[56];
extern const uint8_t gm_sqkn3op33hp4i[24];
extern const uint8_t gm_sql0in48r61nd[5];
extern const uint8_t gm_sql5f30410gqn[20];
extern const uint8_t gm_sqlp5qu42o606[11];
extern const uint8_t gm_sqmd0r48ameas[7];
extern const uint8_t gm_sqng9e86ibuo8[19];
extern const uint8_t gm_sqnhbdef81e90[10];
extern const uint8_t gm_sqo53qdk8p225[8];
extern const uint8_t gm_sqp133sovb148[25];
extern const uint8_t gm_sqqlqus41v6vq[12];
extern const uint8_t gm_sqr1rjjq3dpuh[17];
extern const uint8_t gm_sqri8tum3tpfm[3];
extern const uint8_t gm_sqs6r7f5gl2vu[26];
extern const uint8_t gm_squedv51820an[5];
extern const uint8_t gm_squv1ktk9abst[41];
extern const uint8_t gm_sqvepl1893o5g[3];
extern const uint8_t gm_sr0eglvffdcak[8];
extern const uint8_t gm_sr2i0hp71qc0v[6];
extern const uint8_t gm_sr2oeunjjbqtf[14];
extern const uint8_t gm_sr2qa646easkn[56];
extern const uint8_t gm_sr3et5tffndla[28];
extern const uint8_t gm_sr3kfc5vno0ft[15];
extern const uint8_t gm_sr486u97qk9sk[13];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr54681eccerj[11];
extern const uint8_t gm_sr5dv5eplgm5r[13];
extern const uint8_t gm_sr5hmn4fnbh3s[3];
extern const uint8_t gm_sr82af5e87dso[54];
extern const uint8_t gm_sr8m5cvuum3fb[5];
extern const uint8_t gm_sr8o3r2mb0he1[81];
extern const uint8_t gm_srapck7sfu75m[34];
extern const char gm_src0gtuh94b1fce[];
extern const char gm_src3ukoldgd7ran[];
extern const char gm_src563df9lf2t92[];
extern const char gm_src6b5gn9iggr1p[];
extern const char gm_src8lmgjh8bsvgp[];
extern const char gm_src8pvk8vd1qnr1[];
extern const char gm_src947s096ojljr[];
extern const char gm_srcdi14bvm95s1q[];
extern const char gm_srceoep1gquqdsq[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcfjrpo4i6b0at[];
extern const char gm_srcg0kv26hi1j2m[];
extern const char gm_srckfibkpt681aa[];
extern const char gm_srckg5f2c0p31ur[];
extern const char gm_srckkag3ue0m9in[];
extern const char gm_srclu7allsekqhf[];
extern const char gm_srcml1jlm4abpm3[];
extern const char gm_srcmm27gepldtcm[];
extern const char gm_srcmok80ho8hh01[];
extern const char gm_srco6vk2t1k7lkg[];
extern const char gm_srcof88223poitd[];
extern const char gm_srcok2brbaepru3[];
extern const char gm_srcp2gphcvgkhg0[];
extern const char gm_srcp33bek143l58[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcs0lfp5dp4qgs[];
extern const char gm_srcsjpne8pvea7e[];
extern const char gm_srcuro7l7pd15c2[];
extern const uint8_t gm_srd2ukct5o1qh[6];
extern const uint8_t gm_srfobl8913gvl[3];
extern const uint8_t gm_srgomhqckrjuc[10];
extern const uint8_t gm_sri0h4dm5d3ul[17];
extern const uint8_t gm_srjo6vku5gka5[20];
extern const uint8_t gm_srlklqc70q6ju[3];
extern const uint8_t gm_srltb43nuabaq[5];
extern const uint8_t gm_srq5utruoa2v3[28];
extern const uint8_t gm_srrjdhjujsp18[16];
extern const uint8_t gm_srrqh3pev0igg[9];
extern const uint8_t gm_srsbjtfrhs8q1[16];
extern const uint8_t gm_srsqg3jktvvh1[34];
extern const uint8_t gm_srv4dcfccuset[3];
extern const uint8_t gm_srvi01p0as8h9[15];
extern const uint8_t gm_srvl2rg1hpk9a[16];
extern const uint8_t gm_ss0g40l133d39[13];
extern const uint8_t gm_ss1tfcodfeqeu[3];
extern const uint8_t gm_ss34ilcmun9p0[19];
extern const uint8_t gm_ss3f6irsroj9l[37];
extern const uint8_t gm_ss3tptge0i2av[36];
extern const uint8_t gm_ss4337v5p4tj3[5];
extern const uint8_t gm_ss5q3rrcb010f[27];
extern const uint8_t gm_ss8lvrvkhracl[21];
extern const uint8_t gm_ss8mnjves3ogt[12];
extern const uint8_t gm_ss9fj8tanu5jn[51];
extern const uint8_t gm_sscvos19u8jd8[24];
extern const uint8_t gm_ssernqr4cfhok[32];
extern const uint8_t gm_ssf1r8m922l8a[16];
extern const uint8_t gm_ssfg877iegnma[4];
extern const uint8_t gm_ssgnvuivrkqi2[84];
extern const uint8_t gm_ssj9o3d4o7kbv[43];
extern const uint8_t gm_ssjpne8pvea7e[23];
extern const uint8_t gm_ssn1v6q1cq4so[3];
extern const uint8_t gm_ssnnp97m1kei1[8];
extern const uint8_t gm_sso7iusdc4q0g[11];
extern const uint8_t gm_sspbbn4skfqau[8];
extern const uint8_t gm_sspppdgt1j7r3[29];
extern const uint8_t gm_ssqg2h6hrn099[9];
extern const uint8_t gm_ssscpugolo2j1[37];
extern const uint8_t gm_sstmd1b5da98l[25];
extern const uint8_t gm_sstr4ffsnqfee[6];
extern const uint8_t gm_ssvpi8gpvt9jm[10];
extern const uint8_t gm_st027n235d4us[45];
extern const uint8_t gm_st0caaee167rh[24];
extern const uint8_t gm_st3p5nb1e6cc8[5];
extern const uint8_t gm_st5l3qgm06gag[18];
extern const uint8_t gm_st5m8p9gv610i[12];
extern const uint8_t gm_st5nnur2j246q[36];
extern const uint8_t gm_st5oflrv0tmc6[21];
extern const uint8_t gm_st62vtcrpam9i[17];
extern const uint8_t gm_st7pul9bg6mqu[8];
extern const uint8_t gm_st87qih3spnnu[15];
extern const uint8_t gm_st8vis9r8b4d9[31];
extern const uint8_t gm_st943craifob3[31];
extern const uint8_t gm_st9mtka6mhfd9[29];
extern const uint8_t gm_stabrbc330nqe[18];
extern const uint8_t gm_stapduvfaru1r[68];
extern const uint8_t gm_stc3e0j0moc2h[5];
extern const uint8_t gm_stcd71a4feia0[10];
extern const uint8_t gm_stclkv4qnta30[9];
extern const uint8_t gm_stcra6t86qfhh[4];
extern const uint8_t gm_std3g89n1j9ln[8];
extern const uint8_t gm_std91rqsr8j0b[7];
extern const uint8_t gm_stdh0kbfgj33k[9];
extern const uint8_t gm_stebpdkdauq9p[6];
extern const uint8_t gm_steedqlnueqqr[8];
extern const uint8_t gm_stf78sip9123r[58];
extern const uint8_t gm_stfor4qir1ijs[14];
extern const uint8_t gm_sthtklncdroln[3];
extern const uint8_t gm_stn0r86gl3sc3[13];
extern const uint8_t gm_stoicv7ns2elf[14];
extern const uint8_t gm_stotuneqhj37e[36];
extern const uint8_t gm_stpdu6olnph3l[33];
extern const uint8_t gm_stqiimqtsnd8d[9];
extern const uint8_t gm_stt0il17c6uj9[17];
extern const uint8_t gm_sttp5u65omp7t[15];
extern const uint8_t gm_stuutd7nfq21h[3];
extern const uint8_t gm_stvgh52bfcgit[52];
extern const uint8_t gm_su03its4kclfl[10];
extern const uint8_t gm_su2ndlglvt2c0[11];
extern const uint8_t gm_su2vudghakb3u[55];
extern const uint8_t gm_su42nkrseeged[18];
extern const uint8_t gm_su71itml70ikf[5];
extern const uint8_t gm_su7ft5rc766n4[3];
extern const uint8_t gm_su857f8o8i6a0[13];
extern const uint8_t gm_sua89kt0f2v9n[30];
extern const uint8_t gm_suatl193icom4[41];
extern const uint8_t gm_sub7l8h1sjc33[12];
extern const uint8_t gm_subcm6amchfvv[5];
extern const uint8_t gm_sufbh0g4mbom0[11];
extern const uint8_t gm_sufoqrq4onvgh[16];
extern const uint8_t gm_suftpl3n8736g[5];
extern const uint8_t gm_suifusi0pb6s0[12];
extern const uint8_t gm_sujvknhnh5am8[19];
extern const uint8_t gm_suketc630ddb9[61];
extern const uint8_t gm_sumd85rpgjjrv[9];
extern const uint8_t gm_supi6mhbcvtna[5];
extern const uint8_t gm_supobfk7sjp99[48];
extern const uint8_t gm_suvf0cqih9u7i[17];
extern const uint8_t gm_suvpgtuh49tp7[20];
extern const uint8_t gm_sv7lsha1e0i8r[13];
extern const uint8_t gm_sv8qamggba7e1[18];
extern const uint8_t gm_sv9j89ufns35b[16];
extern const uint8_t gm_svd1idu6ksvnb[90];
extern const uint8_t gm_svg70al9ibq8e[56];
extern const uint8_t gm_svhe917rela4j[20];
extern const uint8_t gm_svksed7nkdegg[25];
extern const uint8_t gm_svl4l2v56ma30[8];
extern const uint8_t gm_svld8cc4ptomt[16];
extern const uint8_t gm_svocs6aii9rqg[75];
extern const uint8_t gm_svt8aldhoetro[3];
extern const uint8_t gm_svvuql4te1jp4[9];
extern const gm_tmpl gm_tpl005eoei82778;
extern const uint32_t gm_tpl005eoei82778_i[];
extern const gm_tmpl_piece gm_tpl005eoei82778_p[];
extern const gm_spec *const gm_tpl005eoei82778_s[];
extern const uint32_t gm_tpl00nmcu166crh_i[];
extern const uint32_t gm_tpl00rv7vuig9ur_i[];
extern const uint32_t gm_tpl01783i1nc2v3_i[];
extern const gm_tmpl_piece gm_tpl028d8ncdt3eq_p[];
extern const uint32_t gm_tpl04hr2npsr626_i[];
extern const gm_tmpl_piece gm_tpl05osb04qe3ad_p[];
extern const gm_tmpl gm_tpl0c7sat2t7j6v;
extern const uint32_t gm_tpl0c7sat2t7j6v_i[];
extern const gm_tmpl_piece gm_tpl0c7sat2t7j6v_p[];
extern const gm_spec *const gm_tpl0c7sat2t7j6v_s[];
extern const gm_tmpl_piece gm_tpl0cgce8migcnp_p[];
extern const gm_tmpl gm_tpl0e2i60vm7gtr;
extern const uint32_t gm_tpl0e2i60vm7gtr_i[];
extern const gm_tmpl_piece gm_tpl0e2i60vm7gtr_p[];
extern const gm_spec *const gm_tpl0e2i60vm7gtr_s[];
extern const gm_tmpl_piece gm_tpl0e782j7cr191_p[];
extern const uint32_t gm_tpl0eln6evo1vf9_i[];
extern const gm_tmpl gm_tpl0euitr9hdia5;
extern const uint32_t gm_tpl0euitr9hdia5_i[];
extern const gm_tmpl_piece gm_tpl0euitr9hdia5_p[];
extern const gm_spec *const gm_tpl0euitr9hdia5_s[];
extern const gm_tmpl_piece gm_tpl0hnhi2vu03lm_p[];
extern const gm_tmpl gm_tpl0jj60jomb08c;
extern const uint32_t gm_tpl0jj60jomb08c_i[];
extern const gm_tmpl_piece gm_tpl0jj60jomb08c_p[];
extern const gm_spec *const gm_tpl0jj60jomb08c_s[];
extern const gm_tmpl gm_tpl0n7kmejjk8it;
extern const uint32_t gm_tpl0n7kmejjk8it_i[];
extern const gm_tmpl_piece gm_tpl0n7kmejjk8it_p[];
extern const gm_spec *const gm_tpl0n7kmejjk8it_s[];
extern const gm_tmpl gm_tpl0o2pvt74r1jo;
extern const uint32_t gm_tpl0o2pvt74r1jo_i[];
extern const gm_tmpl_piece gm_tpl0o2pvt74r1jo_p[];
extern const gm_spec *const gm_tpl0o2pvt74r1jo_s[];
extern const gm_tmpl gm_tpl0q3rsndpu857;
extern const uint32_t gm_tpl0q3rsndpu857_i[];
extern const gm_tmpl_piece gm_tpl0q3rsndpu857_p[];
extern const gm_spec *const gm_tpl0q3rsndpu857_s[];
extern const gm_tmpl_piece gm_tpl0sb47rg6hcij_p[];
extern const gm_spec *const gm_tpl0stjtt2gdn50_s[];
extern const uint32_t gm_tpl0tljhf3n7k2p_i[];
extern const gm_tmpl_piece gm_tpl0tr163o4bba1_p[];
extern const gm_spec *const gm_tpl0u0hke6b77dt_s[];
extern const uint32_t gm_tpl0uott3s3afvp_i[];
extern const gm_tmpl gm_tpl0v2pofusugn6;
extern const uint32_t gm_tpl0v2pofusugn6_i[];
extern const gm_tmpl_piece gm_tpl0v2pofusugn6_p[];
extern const gm_spec *const gm_tpl0v2pofusugn6_s[];
extern const gm_tmpl gm_tpl1063t2ivhtlr;
extern const uint32_t gm_tpl1063t2ivhtlr_i[];
extern const gm_tmpl_piece gm_tpl1063t2ivhtlr_p[];
extern const gm_spec *const gm_tpl1063t2ivhtlr_s[];
extern const gm_tmpl_piece gm_tpl13591hp4g6qh_p[];
extern const gm_tmpl_piece gm_tpl14n6ndgi62j1_p[];
extern const gm_spec *const gm_tpl16gsv91msflc_s[];
extern const gm_tmpl gm_tpl16petnrgdcd0;
extern const uint32_t gm_tpl16petnrgdcd0_i[];
extern const gm_tmpl_piece gm_tpl16petnrgdcd0_p[];
extern const gm_spec *const gm_tpl16petnrgdcd0_s[];
extern const uint32_t gm_tpl17t0pmu1kh1u_i[];
extern const gm_spec *const gm_tpl17v0tkf1pke1_s[];
extern const gm_spec *const gm_tpl1bh0s5ll1m9j_s[];
extern const uint32_t gm_tpl1esj64hm706h_i[];
extern const gm_tmpl gm_tpl1f1njss89nj4;
extern const uint32_t gm_tpl1f1njss89nj4_i[];
extern const gm_tmpl_piece gm_tpl1f1njss89nj4_p[];
extern const gm_spec *const gm_tpl1f1njss89nj4_s[];
extern const uint32_t gm_tpl1jdo63itgjkn_i[];
extern const uint32_t gm_tpl1lvejpvpq0qh_i[];
extern const gm_tmpl gm_tpl1na3pd9egd42;
extern const uint32_t gm_tpl1na3pd9egd42_i[];
extern const gm_tmpl_piece gm_tpl1na3pd9egd42_p[];
extern const gm_spec *const gm_tpl1na3pd9egd42_s[];
extern const gm_spec *const gm_tpl1os40ii1iecn_s[];
extern const gm_spec *const gm_tpl1qq6rf1tb5ds_s[];
extern const uint32_t gm_tpl1u24a06iag0n_i[];
extern const gm_tmpl_piece gm_tpl1u8koiam5nmo_p[];
extern const uint32_t gm_tpl1vbgcviqausd_i[];
extern const gm_tmpl_piece gm_tpl21lvst2ss96k_p[];
extern const gm_spec *const gm_tpl24fci6dm83eo_s[];
extern const gm_tmpl_piece gm_tpl265m7jpg5oed_p[];
extern const gm_spec *const gm_tpl265m7jpg5oed_s[];
extern const gm_spec *const gm_tpl29spsi1atllj_s[];
extern const uint32_t gm_tpl2a7pmi7aq67m_i[];
extern const gm_tmpl_piece gm_tpl2arnv1ofugei_p[];
extern const gm_spec *const gm_tpl2arnv1ofugei_s[];
extern const uint32_t gm_tpl2dia2gbnfh9l_i[];
extern const uint32_t gm_tpl2fcbm03ka11j_i[];
extern const gm_spec *const gm_tpl2n21e2pibb33_s[];
extern const gm_tmpl gm_tpl2r84u6vnc58k;
extern const uint32_t gm_tpl2r84u6vnc58k_i[];
extern const gm_tmpl_piece gm_tpl2r84u6vnc58k_p[];
extern const gm_spec *const gm_tpl2r84u6vnc58k_s[];
extern const gm_tmpl_piece gm_tpl2re1r0fre48m_p[];
extern const gm_spec *const gm_tpl2t32b8pbge3k_s[];
extern const gm_tmpl gm_tpl2u97uspakqd9;
extern const uint32_t gm_tpl2u97uspakqd9_i[];
extern const gm_tmpl_piece gm_tpl2u97uspakqd9_p[];
extern const gm_spec *const gm_tpl2u97uspakqd9_s[];
extern const uint32_t gm_tpl3052vn0bjbcl_i[];
extern const gm_tmpl_piece gm_tpl30bsqpfobjg8_p[];
extern const gm_spec *const gm_tpl32o7ct8vibbi_s[];
extern const gm_spec *const gm_tpl335dut97l9dl_s[];
extern const gm_spec *const gm_tpl3bnq2anocte9_s[];
extern const gm_tmpl gm_tpl3ec7hs9olnns;
extern const uint32_t gm_tpl3ec7hs9olnns_i[];
extern const gm_tmpl_piece gm_tpl3ec7hs9olnns_p[];
extern const gm_spec *const gm_tpl3ec7hs9olnns_s[];
extern const gm_tmpl gm_tpl3fu53qt58qjh;
extern const uint32_t gm_tpl3fu53qt58qjh_i[];
extern const gm_tmpl_piece gm_tpl3fu53qt58qjh_p[];
extern const gm_spec *const gm_tpl3fu53qt58qjh_s[];
extern const gm_tmpl gm_tpl3jlrgt0cfgj3;
extern const uint32_t gm_tpl3jlrgt0cfgj3_i[];
extern const gm_tmpl_piece gm_tpl3jlrgt0cfgj3_p[];
extern const gm_spec *const gm_tpl3jlrgt0cfgj3_s[];
extern const gm_tmpl gm_tpl3lqpj3d2egtb;
extern const uint32_t gm_tpl3lqpj3d2egtb_i[];
extern const gm_tmpl_piece gm_tpl3lqpj3d2egtb_p[];
extern const gm_spec *const gm_tpl3lqpj3d2egtb_s[];
extern const gm_spec *const gm_tpl3q3m44l3pqqn_s[];
extern const gm_tmpl_piece gm_tpl3sv6aqbksrr5_p[];
extern const gm_tmpl_piece gm_tpl3tcah2c39gjk_p[];
extern const gm_tmpl_piece gm_tpl3vt9nasckl6p_p[];
extern const gm_tmpl gm_tpl43ga74tkr85q;
extern const uint32_t gm_tpl43ga74tkr85q_i[];
extern const gm_tmpl_piece gm_tpl43ga74tkr85q_p[];
extern const gm_spec *const gm_tpl43ga74tkr85q_s[];
extern const uint32_t gm_tpl44b660pgg1c8_i[];
extern const gm_tmpl gm_tpl44cjgoji4tlu;
extern const uint32_t gm_tpl44cjgoji4tlu_i[];
extern const gm_tmpl_piece gm_tpl44cjgoji4tlu_p[];
extern const gm_spec *const gm_tpl44cjgoji4tlu_s[];
extern const uint32_t gm_tpl4561ar79q0c0_i[];
extern const gm_tmpl_piece gm_tpl4561ar79q0c0_p[];
extern const gm_spec *const gm_tpl470f2c4pe1su_s[];
extern const gm_tmpl gm_tpl4c2mfb3cngak;
extern const uint32_t gm_tpl4c2mfb3cngak_i[];
extern const gm_tmpl_piece gm_tpl4c2mfb3cngak_p[];
extern const gm_spec *const gm_tpl4c2mfb3cngak_s[];
extern const gm_tmpl gm_tpl4da5g6o10ghc;
extern const uint32_t gm_tpl4da5g6o10ghc_i[];
extern const gm_tmpl_piece gm_tpl4da5g6o10ghc_p[];
extern const gm_spec *const gm_tpl4da5g6o10ghc_s[];
extern const gm_spec *const gm_tpl4e4n6ul1t53g_s[];
extern const gm_tmpl gm_tpl4egrmgrt7crq;
extern const uint32_t gm_tpl4egrmgrt7crq_i[];
extern const gm_tmpl_piece gm_tpl4egrmgrt7crq_p[];
extern const gm_spec *const gm_tpl4egrmgrt7crq_s[];
extern const gm_tmpl gm_tpl4ibp8q7a1cpp;
extern const uint32_t gm_tpl4ibp8q7a1cpp_i[];
extern const gm_tmpl_piece gm_tpl4ibp8q7a1cpp_p[];
extern const gm_spec *const gm_tpl4ibp8q7a1cpp_s[];
extern const gm_spec *const gm_tpl4isjs1bg9fhg_s[];
extern const gm_tmpl gm_tpl4ivrecg9ncdu;
extern const uint32_t gm_tpl4ivrecg9ncdu_i[];
extern const gm_tmpl_piece gm_tpl4ivrecg9ncdu_p[];
extern const gm_spec *const gm_tpl4ivrecg9ncdu_s[];
extern const gm_tmpl gm_tpl4mhnbmvg0r80;
extern const uint32_t gm_tpl4mhnbmvg0r80_i[];
extern const gm_tmpl_piece gm_tpl4mhnbmvg0r80_p[];
extern const gm_spec *const gm_tpl4mhnbmvg0r80_s[];
extern const gm_spec *const gm_tpl4mli0f9rjihf_s[];
extern const gm_tmpl_piece gm_tpl4nfbp2ikscbk_p[];
extern const gm_tmpl gm_tpl4npct6bth1c7;
extern const uint32_t gm_tpl4npct6bth1c7_i[];
extern const gm_tmpl_piece gm_tpl4npct6bth1c7_p[];
extern const gm_spec *const gm_tpl4npct6bth1c7_s[];
extern const uint32_t gm_tpl4o9g8c43tino_i[];
extern const gm_spec *const gm_tpl4phv0vr9as7f_s[];
extern const uint32_t gm_tpl51qtie2a1sci_i[];
extern const gm_spec *const gm_tpl52cv2e94esne_s[];
extern const gm_tmpl gm_tpl5536lp5da6eq;
extern const uint32_t gm_tpl5536lp5da6eq_i[];
extern const gm_tmpl_piece gm_tpl5536lp5da6eq_p[];
extern const gm_spec *const gm_tpl5536lp5da6eq_s[];
extern const gm_tmpl gm_tpl55mhnmub0ffl;
extern const uint32_t gm_tpl55mhnmub0ffl_i[];
extern const gm_tmpl_piece gm_tpl55mhnmub0ffl_p[];
extern const gm_spec *const gm_tpl55mhnmub0ffl_s[];
extern const gm_spec *const gm_tpl5677p7i476ao_s[];
extern const uint32_t gm_tpl570sljg0ivt5_i[];
extern const uint32_t gm_tpl57885m6mq8et_i[];
extern const gm_spec *const gm_tpl59iq1fkasntv_s[];
extern const gm_tmpl gm_tpl59lqltdr0h0r;
extern const uint32_t gm_tpl59lqltdr0h0r_i[];
extern const gm_tmpl_piece gm_tpl59lqltdr0h0r_p[];
extern const gm_spec *const gm_tpl59lqltdr0h0r_s[];
extern const uint32_t gm_tpl5a8og2hcltt3_i[];
extern const uint32_t gm_tpl5bktimg3r1ni_i[];
extern const gm_tmpl gm_tpl5c6n9e2iidjc;
extern const uint32_t gm_tpl5c6n9e2iidjc_i[];
extern const gm_tmpl_piece gm_tpl5c6n9e2iidjc_p[];
extern const gm_spec *const gm_tpl5c6n9e2iidjc_s[];
extern const uint32_t gm_tpl5cgoa6ddohcv_i[];
extern const uint32_t gm_tpl5d3ksa1ntdkn_i[];
extern const gm_spec *const gm_tpl5h4mc65ti3jt_s[];
extern const uint32_t gm_tpl5i3t8j31ai9t_i[];
extern const gm_tmpl_piece gm_tpl5i3t8j31ai9t_p[];
extern const gm_spec *const gm_tpl5q9oi9aqgs43_s[];
extern const gm_tmpl gm_tpl5t4mm96lhl1f;
extern const uint32_t gm_tpl5t4mm96lhl1f_i[];
extern const gm_tmpl_piece gm_tpl5t4mm96lhl1f_p[];
extern const gm_spec *const gm_tpl5t4mm96lhl1f_s[];
extern const gm_tmpl gm_tpl5u1243j7rbdp;
extern const uint32_t gm_tpl5u1243j7rbdp_i[];
extern const gm_tmpl_piece gm_tpl5u1243j7rbdp_p[];
extern const gm_spec *const gm_tpl5u1243j7rbdp_s[];
extern const gm_tmpl_piece gm_tpl5uqj3jbiq5f0_p[];
extern const gm_tmpl gm_tpl61lhai9t1j0r;
extern const uint32_t gm_tpl61lhai9t1j0r_i[];
extern const gm_tmpl_piece gm_tpl61lhai9t1j0r_p[];
extern const gm_spec *const gm_tpl61lhai9t1j0r_s[];
extern const gm_spec *const gm_tpl63q0okjspir3_s[];
extern const uint32_t gm_tpl65jqebqot15g_i[];
extern const gm_spec *const gm_tpl68oh02lfq7s5_s[];
extern const uint32_t gm_tpl69qlgb4nvkqp_i[];
extern const gm_tmpl_piece gm_tpl6bjoajp2fh2n_p[];
extern const gm_tmpl gm_tpl6fas3mugop2g;
extern const uint32_t gm_tpl6fas3mugop2g_i[];
extern const gm_tmpl_piece gm_tpl6fas3mugop2g_p[];
extern const gm_spec *const gm_tpl6fas3mugop2g_s[];
extern const gm_tmpl gm_tpl6gp425a13qgr;
extern const uint32_t gm_tpl6gp425a13qgr_i[];
extern const gm_tmpl_piece gm_tpl6gp425a13qgr_p[];
extern const gm_spec *const gm_tpl6gp425a13qgr_s[];
extern const gm_tmpl_piece gm_tpl6lldue1mm65c_p[];
extern const uint32_t gm_tpl6mra39d4fo2s_i[];
extern const uint32_t gm_tpl6o3cbplf6tkv_i[];
extern const gm_spec *const gm_tpl6o3cbplf6tkv_s[];
extern const gm_tmpl gm_tpl6pohii1e8pbg;
extern const uint32_t gm_tpl6pohii1e8pbg_i[];
extern const gm_tmpl_piece gm_tpl6pohii1e8pbg_p[];
extern const gm_spec *const gm_tpl6pohii1e8pbg_s[];
extern const gm_spec *const gm_tpl6pt2e51nqbtc_s[];
extern const gm_tmpl gm_tpl6puhq0j0f4ro;
extern const uint32_t gm_tpl6puhq0j0f4ro_i[];
extern const gm_tmpl_piece gm_tpl6puhq0j0f4ro_p[];
extern const gm_spec *const gm_tpl6puhq0j0f4ro_s[];
extern const gm_tmpl_piece gm_tpl6r9reg6pnruq_p[];
extern const gm_tmpl_piece gm_tpl6rgl0akrj87c_p[];
extern const gm_tmpl gm_tpl6s7ufou2uts6;
extern const uint32_t gm_tpl6s7ufou2uts6_i[];
extern const gm_tmpl_piece gm_tpl6s7ufou2uts6_p[];
extern const gm_spec *const gm_tpl6s7ufou2uts6_s[];
extern const uint32_t gm_tpl6skdtj6qlkmd_i[];
extern const gm_tmpl_piece gm_tpl6skdtj6qlkmd_p[];
extern const gm_spec *const gm_tpl6sma3t7grktc_s[];
extern const gm_tmpl_piece gm_tpl6tnfk0d9dl8e_p[];
extern const uint32_t gm_tpl6uesap599qjt_i[];
extern const uint32_t gm_tpl6vfpiq020ehi_i[];
extern const gm_spec *const gm_tpl6vfpiq020ehi_s[];
extern const gm_tmpl gm_tpl726l5jbs5bmh;
extern const uint32_t gm_tpl726l5jbs5bmh_i[];
extern const gm_tmpl_piece gm_tpl726l5jbs5bmh_p[];
extern const gm_spec *const gm_tpl726l5jbs5bmh_s[];
extern const gm_tmpl gm_tpl737bm31hf71o;
extern const uint32_t gm_tpl737bm31hf71o_i[];
extern const gm_tmpl_piece gm_tpl737bm31hf71o_p[];
extern const gm_spec *const gm_tpl737bm31hf71o_s[];
extern const gm_tmpl gm_tpl73dfrd33duqe;
extern const uint32_t gm_tpl73dfrd33duqe_i[];
extern const gm_tmpl_piece gm_tpl73dfrd33duqe_p[];
extern const gm_spec *const gm_tpl73dfrd33duqe_s[];
extern const uint32_t gm_tpl77gpruiccsl2_i[];
extern const gm_tmpl gm_tpl7apsnqatih57;
extern const uint32_t gm_tpl7apsnqatih57_i[];
extern const gm_tmpl_piece gm_tpl7apsnqatih57_p[];
extern const gm_spec *const gm_tpl7apsnqatih57_s[];
extern const uint32_t gm_tpl7b1ibjg22p4i_i[];
extern const gm_spec *const gm_tpl7b1ibjg22p4i_s[];
extern const gm_tmpl_piece gm_tpl7b2kb2ainpff_p[];
extern const gm_tmpl gm_tpl7b4l0929mgk1;
extern const uint32_t gm_tpl7b4l0929mgk1_i[];
extern const gm_tmpl_piece gm_tpl7b4l0929mgk1_p[];
extern const gm_spec *const gm_tpl7b4l0929mgk1_s[];
extern const uint32_t gm_tpl7ccc6t8gfo85_i[];
extern const uint32_t gm_tpl7cjap0b34jjm_i[];
extern const gm_tmpl gm_tpl7gc0eivell79;
extern const uint32_t gm_tpl7gc0eivell79_i[];
extern const gm_tmpl_piece gm_tpl7gc0eivell79_p[];
extern const gm_spec *const gm_tpl7gc0eivell79_s[];
extern const gm_spec *const gm_tpl7m3t7r6fqpf7_s[];
extern const uint32_t gm_tpl7q3877j711qc_i[];
extern const gm_tmpl gm_tpl7q5nkhpklqbs;
extern const uint32_t gm_tpl7q5nkhpklqbs_i[];
extern const gm_tmpl_piece gm_tpl7q5nkhpklqbs_p[];
extern const gm_spec *const gm_tpl7q5nkhpklqbs_s[];
extern const uint32_t gm_tpl7ut0r685hcaa_i[];
extern const gm_tmpl gm_tpl810t9tkid6i2;
extern const uint32_t gm_tpl810t9tkid6i2_i[];
extern const gm_tmpl_piece gm_tpl810t9tkid6i2_p[];
extern const gm_spec *const gm_tpl810t9tkid6i2_s[];
extern const gm_tmpl_piece gm_tpl81nh98hgo1rk_p[];
extern const gm_spec *const gm_tpl81nh98hgo1rk_s[];
extern const uint32_t gm_tpl81nunf5qvo6u_i[];
extern const uint32_t gm_tpl81uel28fst2a_i[];
extern const gm_spec *const gm_tpl82mi3mv6t0is_s[];
extern const gm_tmpl_piece gm_tpl82nt5tav1er7_p[];
extern const gm_spec *const gm_tpl83sl0ca60bu9_s[];
extern const uint32_t gm_tpl84co505h34ud_i[];
extern const gm_tmpl gm_tpl85p2q6ermgga;
extern const uint32_t gm_tpl85p2q6ermgga_i[];
extern const gm_tmpl_piece gm_tpl85p2q6ermgga_p[];
extern const gm_spec *const gm_tpl85p2q6ermgga_s[];
extern const gm_spec *const gm_tpl896mu4np77il_s[];
extern const uint32_t gm_tpl8d08a3q8htau_i[];
extern const uint32_t gm_tpl8geisveh2vug_i[];
extern const gm_spec *const gm_tpl8geisveh2vug_s[];
extern const uint32_t gm_tpl8gj5o7rmo2fl_i[];
extern const gm_tmpl_piece gm_tpl8nmc259qeh4g_p[];
extern const gm_tmpl_piece gm_tpl8nqn0hncnfd4_p[];
extern const gm_tmpl_piece gm_tpl8pvdc7qbgge6_p[];
extern const uint32_t gm_tpl8ro9atn5p92f_i[];
extern const uint32_t gm_tpl8un0qv11eeom_i[];
extern const uint32_t gm_tpl8v9uhia7uc1b_i[];
extern const uint32_t gm_tpl9225uv77leci_i[];
extern const gm_tmpl_piece gm_tpl9225uv77leci_p[];
extern const gm_tmpl gm_tpl98as72l6ukas;
extern const uint32_t gm_tpl98as72l6ukas_i[];
extern const gm_tmpl_piece gm_tpl98as72l6ukas_p[];
extern const gm_spec *const gm_tpl98as72l6ukas_s[];
extern const gm_tmpl gm_tpl9900stiqclaj;
extern const uint32_t gm_tpl9900stiqclaj_i[];
extern const gm_tmpl_piece gm_tpl9900stiqclaj_p[];
extern const gm_spec *const gm_tpl9900stiqclaj_s[];
extern const gm_tmpl_piece gm_tpl9bim66fl3b37_p[];
extern const gm_spec *const gm_tpl9cnobsjbh0r2_s[];
extern const gm_tmpl gm_tpl9e7ektlc1vje;
extern const uint32_t gm_tpl9e7ektlc1vje_i[];
extern const gm_tmpl_piece gm_tpl9e7ektlc1vje_p[];
extern const gm_spec *const gm_tpl9e7ektlc1vje_s[];
extern const uint32_t gm_tpl9jpnn57fadge_i[];
extern const gm_spec *const gm_tpl9ljuo8s7738q_s[];
extern const gm_tmpl_piece gm_tpl9p5406jtlms7_p[];
extern const gm_tmpl gm_tpl9qc0voknsp7g;
extern const uint32_t gm_tpl9qc0voknsp7g_i[];
extern const gm_tmpl_piece gm_tpl9qc0voknsp7g_p[];
extern const gm_spec *const gm_tpl9qc0voknsp7g_s[];
extern const uint32_t gm_tpl9qc9gsejh10d_i[];
extern const gm_spec *const gm_tpl9s09hqjpb581_s[];
extern const gm_spec *const gm_tpl9v7lb7n4a602_s[];
extern const gm_tmpl gm_tpl9vu8tqcv1d9s;
extern const uint32_t gm_tpl9vu8tqcv1d9s_i[];
extern const gm_tmpl_piece gm_tpl9vu8tqcv1d9s_p[];
extern const gm_spec *const gm_tpl9vu8tqcv1d9s_s[];
extern const gm_spec *const gm_tpla15qb3qedeuc_s[];
extern const gm_tmpl gm_tpla2agpt5tr41d;
extern const uint32_t gm_tpla2agpt5tr41d_i[];
extern const gm_tmpl_piece gm_tpla2agpt5tr41d_p[];
extern const gm_spec *const gm_tpla2agpt5tr41d_s[];
extern const gm_tmpl gm_tpla5rqmr49dnnk;
extern const uint32_t gm_tpla5rqmr49dnnk_i[];
extern const gm_tmpl_piece gm_tpla5rqmr49dnnk_p[];
extern const gm_spec *const gm_tpla5rqmr49dnnk_s[];
extern const gm_tmpl gm_tpla6b7o385jo3o;
extern const uint32_t gm_tpla6b7o385jo3o_i[];
extern const gm_tmpl_piece gm_tpla6b7o385jo3o_p[];
extern const gm_spec *const gm_tpla6b7o385jo3o_s[];
extern const gm_tmpl gm_tpla6rojfclgc54;
extern const uint32_t gm_tpla6rojfclgc54_i[];
extern const gm_tmpl_piece gm_tpla6rojfclgc54_p[];
extern const gm_spec *const gm_tpla6rojfclgc54_s[];
extern const gm_tmpl_piece gm_tpla843kfhqtvit_p[];
extern const gm_tmpl gm_tpla8nvlakostko;
extern const uint32_t gm_tpla8nvlakostko_i[];
extern const gm_tmpl_piece gm_tpla8nvlakostko_p[];
extern const gm_spec *const gm_tpla8nvlakostko_s[];
extern const uint32_t gm_tplabkhlaogn35v_i[];
extern const uint32_t gm_tplacjkb64s2e83_i[];
extern const gm_spec *const gm_tplacjkb64s2e83_s[];
extern const gm_tmpl gm_tplae6k9mv0s1dm;
extern const uint32_t gm_tplae6k9mv0s1dm_i[];
extern const gm_tmpl_piece gm_tplae6k9mv0s1dm_p[];
extern const gm_spec *const gm_tplae6k9mv0s1dm_s[];
extern const uint32_t gm_tplamm5t71udd8k_i[];
extern const gm_spec *const gm_tplaq7jlj8i0s87_s[];
extern const uint32_t gm_tplaqje7ooa5hcl_i[];
extern const gm_tmpl_piece gm_tplaqje7ooa5hcl_p[];
extern const uint32_t gm_tplar04pgor24ut_i[];
extern const gm_tmpl_piece gm_tplau4cbc1piuvn_p[];
extern const gm_spec *const gm_tplav8bdvvt8rem_s[];
extern const gm_tmpl gm_tplb2gsdj8iioqj;
extern const uint32_t gm_tplb2gsdj8iioqj_i[];
extern const gm_tmpl_piece gm_tplb2gsdj8iioqj_p[];
extern const gm_spec *const gm_tplb2gsdj8iioqj_s[];
extern const uint32_t gm_tplb5ldvki5nntc_i[];
extern const gm_spec *const gm_tplb86t2p96msdt_s[];
extern const gm_tmpl_piece gm_tplb8kabsvo7ffq_p[];
extern const uint32_t gm_tplba0kefu5gu2c_i[];
extern const uint32_t gm_tplbbb2359ajcoh_i[];
extern const gm_spec *const gm_tplbbopfj3f21eb_s[];
extern const gm_spec *const gm_tplbdrnrpalngql_s[];
extern const gm_tmpl gm_tplbeuo81m3df3c;
extern const uint32_t gm_tplbeuo81m3df3c_i[];
extern const gm_tmpl_piece gm_tplbeuo81m3df3c_p[];
extern const gm_spec *const gm_tplbeuo81m3df3c_s[];
extern const uint32_t gm_tplbhr53qk9g6ch_i[];
extern const gm_spec *const gm_tplbjh9dr2llnkb_s[];
extern const gm_tmpl_piece gm_tplbmcpcu1c6osb_p[];
extern const gm_spec *const gm_tplbmcpcu1c6osb_s[];
extern const gm_tmpl gm_tplbmf4neusqbo5;
extern const uint32_t gm_tplbmf4neusqbo5_i[];
extern const gm_tmpl_piece gm_tplbmf4neusqbo5_p[];
extern const gm_spec *const gm_tplbmf4neusqbo5_s[];
extern const gm_spec *const gm_tplbn5t5stpvru2_s[];
extern const gm_spec *const gm_tplbndaeg2jut2s_s[];
extern const gm_tmpl gm_tplbo9m7g1k1pso;
extern const uint32_t gm_tplbo9m7g1k1pso_i[];
extern const gm_tmpl_piece gm_tplbo9m7g1k1pso_p[];
extern const gm_spec *const gm_tplbo9m7g1k1pso_s[];
extern const gm_tmpl_piece gm_tplbo9rmalpf2vj_p[];
extern const gm_tmpl_piece gm_tplbpcqejou2sao_p[];
extern const gm_tmpl_piece gm_tplbqqnfekph537_p[];
extern const gm_spec *const gm_tplbr4481icc4dg_s[];
extern const uint32_t gm_tplbr5d1kr4l84u_i[];
extern const gm_spec *const gm_tplbtqgdimqhkr1_s[];
extern const uint32_t gm_tplbulo51k20om4_i[];
extern const gm_tmpl gm_tplc5cre0uqposd;
extern const uint32_t gm_tplc5cre0uqposd_i[];
extern const gm_tmpl_piece gm_tplc5cre0uqposd_p[];
extern const gm_spec *const gm_tplc5cre0uqposd_s[];
extern const gm_spec *const gm_tplc65rc46hqohp_s[];
extern const gm_tmpl gm_tplc8t6jcht87o4;
extern const uint32_t gm_tplc8t6jcht87o4_i[];
extern const gm_tmpl_piece gm_tplc8t6jcht87o4_p[];
extern const gm_spec *const gm_tplc8t6jcht87o4_s[];
extern const gm_tmpl gm_tplc9e3pb6cfpe5;
extern const uint32_t gm_tplc9e3pb6cfpe5_i[];
extern const gm_tmpl_piece gm_tplc9e3pb6cfpe5_p[];
extern const gm_spec *const gm_tplc9e3pb6cfpe5_s[];
extern const gm_spec *const gm_tplcb1495nujsb7_s[];
extern const gm_tmpl gm_tplcds7lgoqlsvc;
extern const uint32_t gm_tplcds7lgoqlsvc_i[];
extern const gm_tmpl_piece gm_tplcds7lgoqlsvc_p[];
extern const gm_spec *const gm_tplcds7lgoqlsvc_s[];
extern const gm_tmpl_piece gm_tplcein5d5pq2cs_p[];
extern const uint32_t gm_tplceqrbdtcd9p5_i[];
extern const gm_tmpl_piece gm_tplch6j1o92ejeu_p[];
extern const gm_spec *const gm_tplch6j1o92ejeu_s[];
extern const gm_tmpl gm_tplcilp3mvhfo4n;
extern const uint32_t gm_tplcilp3mvhfo4n_i[];
extern const gm_tmpl_piece gm_tplcilp3mvhfo4n_p[];
extern const gm_spec *const gm_tplcilp3mvhfo4n_s[];
extern const gm_tmpl gm_tplck4jpb6nd99p;
extern const uint32_t gm_tplck4jpb6nd99p_i[];
extern const gm_tmpl_piece gm_tplck4jpb6nd99p_p[];
extern const gm_spec *const gm_tplck4jpb6nd99p_s[];
extern const gm_tmpl_piece gm_tplcmg4ao6sfu3m_p[];
extern const gm_tmpl gm_tplcs4vcik4uqk1;
extern const uint32_t gm_tplcs4vcik4uqk1_i[];
extern const gm_tmpl_piece gm_tplcs4vcik4uqk1_p[];
extern const gm_spec *const gm_tplcs4vcik4uqk1_s[];
extern const gm_spec *const gm_tplcte0qqjaa0q0_s[];
extern const gm_tmpl gm_tplcu4ld9ff7fqv;
extern const uint32_t gm_tplcu4ld9ff7fqv_i[];
extern const gm_tmpl_piece gm_tplcu4ld9ff7fqv_p[];
extern const gm_spec *const gm_tplcu4ld9ff7fqv_s[];
extern const gm_tmpl gm_tplcum50jbi7oqd;
extern const uint32_t gm_tplcum50jbi7oqd_i[];
extern const gm_tmpl_piece gm_tplcum50jbi7oqd_p[];
extern const gm_spec *const gm_tplcum50jbi7oqd_s[];
extern const gm_tmpl gm_tpld1ficc6ikf1e;
extern const uint32_t gm_tpld1ficc6ikf1e_i[];
extern const gm_tmpl_piece gm_tpld1ficc6ikf1e_p[];
extern const gm_spec *const gm_tpld1ficc6ikf1e_s[];
extern const gm_tmpl gm_tpldd3nb0v6hrk4;
extern const uint32_t gm_tpldd3nb0v6hrk4_i[];
extern const gm_tmpl_piece gm_tpldd3nb0v6hrk4_p[];
extern const gm_spec *const gm_tpldd3nb0v6hrk4_s[];
extern const gm_tmpl_piece gm_tpldff5gvnhne6f_p[];
extern const gm_spec *const gm_tpldhof7u5v5b2c_s[];
extern const uint32_t gm_tpldiv6dh0or1km_i[];
extern const uint32_t gm_tpldm28gt81dafq_i[];
extern const gm_spec *const gm_tpldm28gt81dafq_s[];
extern const gm_tmpl gm_tpldmf341p6a4v3;
extern const uint32_t gm_tpldmf341p6a4v3_i[];
extern const gm_tmpl_piece gm_tpldmf341p6a4v3_p[];
extern const gm_spec *const gm_tpldmf341p6a4v3_s[];
extern const uint32_t gm_tpldn0f5pu1hnuj_i[];
extern const gm_tmpl_piece gm_tpldn0f5pu1hnuj_p[];
extern const gm_tmpl gm_tpldp3bk13rlc44;
extern const uint32_t gm_tpldp3bk13rlc44_i[];
extern const gm_tmpl_piece gm_tpldp3bk13rlc44_p[];
extern const gm_spec *const gm_tpldp3bk13rlc44_s[];
extern const gm_tmpl_piece gm_tpldqconulnsb88_p[];
extern const uint32_t gm_tpldqjt9kdk4ntt_i[];
extern const gm_tmpl_piece gm_tpldqrk6ll2jb23_p[];
extern const gm_tmpl_piece gm_tpldu1003b7br77_p[];
extern const gm_spec *const gm_tpldunbbu9dpisn_s[];
extern const gm_tmpl gm_tpldvh3e1jcen1u;
extern const uint32_t gm_tpldvh3e1jcen1u_i[];
extern const gm_tmpl_piece gm_tpldvh3e1jcen1u_p[];
extern const gm_spec *const gm_tpldvh3e1jcen1u_s[];
extern const uint32_t gm_tple41tg2t64d1i_i[];
extern const gm_spec *const gm_tple41tg2t64d1i_s[];
extern const gm_spec *const gm_tple4upi9cflnq6_s[];
extern const gm_tmpl gm_tple63p32c9sech;
extern const uint32_t gm_tple63p32c9sech_i[];
extern const gm_tmpl_piece gm_tple63p32c9sech_p[];
extern const gm_spec *const gm_tple63p32c9sech_s[];
extern const gm_tmpl gm_tple7i0r0sg6sjs;
extern const uint32_t gm_tple7i0r0sg6sjs_i[];
extern const gm_tmpl_piece gm_tple7i0r0sg6sjs_p[];
extern const gm_spec *const gm_tple7i0r0sg6sjs_s[];
extern const uint32_t gm_tple83f280583pu_i[];
extern const gm_tmpl_piece gm_tple83f280583pu_p[];
extern const gm_tmpl_piece gm_tplec2d6tt24j0q_p[];
extern const gm_tmpl gm_tpled61een8fpfm;
extern const uint32_t gm_tpled61een8fpfm_i[];
extern const gm_tmpl_piece gm_tpled61een8fpfm_p[];
extern const gm_spec *const gm_tpled61een8fpfm_s[];
extern const gm_tmpl gm_tpleg5u95laqcd0;
extern const uint32_t gm_tpleg5u95laqcd0_i[];
extern const gm_tmpl_piece gm_tpleg5u95laqcd0_p[];
extern const gm_spec *const gm_tpleg5u95laqcd0_s[];
extern const gm_tmpl_piece gm_tplegelorakvcn7_p[];
extern const gm_tmpl_piece gm_tplenatqap1hjoj_p[];
extern const gm_spec *const gm_tpleo7934k1qvrc_s[];
extern const gm_spec *const gm_tpleoabj1u2rb54_s[];
extern const gm_tmpl gm_tplf1r4lr6ofdql;
extern const uint32_t gm_tplf1r4lr6ofdql_i[];
extern const gm_tmpl_piece gm_tplf1r4lr6ofdql_p[];
extern const gm_spec *const gm_tplf1r4lr6ofdql_s[];
extern const gm_spec *const gm_tplf28d52hmmd2n_s[];
extern const gm_tmpl_piece gm_tplf3c2iulsht2e_p[];
extern const gm_tmpl_piece gm_tplf47ic67et8nk_p[];
extern const uint32_t gm_tplf5ru0la4s49h_i[];
extern const gm_tmpl_piece gm_tplf6770ieb5fa8_p[];
extern const gm_spec *const gm_tplf8er2klne616_s[];
extern const uint32_t gm_tplf9434bnahqi1_i[];
extern const gm_spec *const gm_tplf9q60in6m019_s[];
extern const gm_tmpl_piece gm_tplfb2ai3ogr30d_p[];
extern const gm_tmpl_piece gm_tplfft5kohcphn8_p[];
extern const gm_tmpl_piece gm_tplfg7j0v7js1f7_p[];
extern const gm_tmpl_piece gm_tplfj93s0hv9u0k_p[];
extern const gm_spec *const gm_tplfjua3t6jsoe6_s[];
extern const gm_tmpl gm_tplfkugp8hqqhvu;
extern const uint32_t gm_tplfkugp8hqqhvu_i[];
extern const gm_tmpl_piece gm_tplfkugp8hqqhvu_p[];
extern const gm_spec *const gm_tplfkugp8hqqhvu_s[];
extern const gm_tmpl_piece gm_tplfo19v5itil8t_p[];
extern const uint32_t gm_tplfqk35ejq39la_i[];
extern const uint32_t gm_tplfqr816g9de0k_i[];
extern const uint32_t gm_tplfrm74l83ht8l_i[];
extern const gm_tmpl_piece gm_tplfsmasr3tgalo_p[];
extern const gm_tmpl_piece gm_tplft0ecs37svcn_p[];
extern const gm_spec *const gm_tplft0ecs37svcn_s[];
extern const uint32_t gm_tplful0p0r5pifs_i[];
extern const gm_tmpl gm_tplg0rms0t7302m;
extern const uint32_t gm_tplg0rms0t7302m_i[];
extern const gm_tmpl_piece gm_tplg0rms0t7302m_p[];
extern const gm_spec *const gm_tplg0rms0t7302m_s[];
extern const gm_tmpl_piece gm_tplg24lfmv0pffq_p[];
extern const gm_spec *const gm_tplg2qlrjk1sunc_s[];
extern const gm_tmpl gm_tplg45fl0f0qtll;
extern const uint32_t gm_tplg45fl0f0qtll_i[];
extern const gm_tmpl_piece gm_tplg45fl0f0qtll_p[];
extern const gm_spec *const gm_tplg45fl0f0qtll_s[];
extern const gm_tmpl gm_tplg45jfs21ci2c;
extern const uint32_t gm_tplg45jfs21ci2c_i[];
extern const gm_tmpl_piece gm_tplg45jfs21ci2c_p[];
extern const gm_spec *const gm_tplg45jfs21ci2c_s[];
extern const uint32_t gm_tplg7qqe6k170ko_i[];
extern const gm_tmpl gm_tplgemvjdfjljaa;
extern const uint32_t gm_tplgemvjdfjljaa_i[];
extern const gm_tmpl_piece gm_tplgemvjdfjljaa_p[];
extern const gm_spec *const gm_tplgemvjdfjljaa_s[];
extern const gm_tmpl_piece gm_tplggs57b0p2or4_p[];
extern const gm_tmpl gm_tplgi2upbkvrmlf;
extern const uint32_t gm_tplgi2upbkvrmlf_i[];
extern const gm_tmpl_piece gm_tplgi2upbkvrmlf_p[];
extern const gm_spec *const gm_tplgi2upbkvrmlf_s[];
extern const gm_tmpl_piece gm_tplgja2nber62dc_p[];
extern const gm_tmpl_piece gm_tplgjqa4ejl8op1_p[];
extern const gm_spec *const gm_tplgjqa4ejl8op1_s[];
extern const gm_tmpl_piece gm_tplgnp9u7qeb3h6_p[];
extern const uint32_t gm_tplgp08d1iih1si_i[];
extern const gm_tmpl gm_tplgqohfqetaph7;
extern const uint32_t gm_tplgqohfqetaph7_i[];
extern const gm_tmpl_piece gm_tplgqohfqetaph7_p[];
extern const gm_spec *const gm_tplgqohfqetaph7_s[];
extern const gm_tmpl_piece gm_tplgr5ke8m2gifs_p[];
extern const gm_tmpl_piece gm_tplgvu725182gad_p[];
extern const gm_tmpl gm_tplh2em7r1dmffm;
extern const uint32_t gm_tplh2em7r1dmffm_i[];
extern const gm_tmpl_piece gm_tplh2em7r1dmffm_p[];
extern const gm_spec *const gm_tplh2em7r1dmffm_s[];
extern const gm_tmpl gm_tplh78gsuiavvas;
extern const uint32_t gm_tplh78gsuiavvas_i[];
extern const gm_tmpl_piece gm_tplh78gsuiavvas_p[];
extern const gm_spec *const gm_tplh78gsuiavvas_s[];
extern const gm_tmpl gm_tplhatoh83mi4is;
extern const uint32_t gm_tplhatoh83mi4is_i[];
extern const gm_tmpl_piece gm_tplhatoh83mi4is_p[];
extern const gm_spec *const gm_tplhatoh83mi4is_s[];
extern const gm_tmpl gm_tplhdb29uo8rm6j;
extern const uint32_t gm_tplhdb29uo8rm6j_i[];
extern const gm_tmpl_piece gm_tplhdb29uo8rm6j_p[];
extern const gm_spec *const gm_tplhdb29uo8rm6j_s[];
extern const gm_tmpl_piece gm_tplhgdgs8lv4h7d_p[];
extern const gm_tmpl gm_tplhiqpct20jd67;
extern const uint32_t gm_tplhiqpct20jd67_i[];
extern const gm_tmpl_piece gm_tplhiqpct20jd67_p[];
extern const gm_spec *const gm_tplhiqpct20jd67_s[];
extern const gm_tmpl gm_tplhl4q6p2b5f92;
extern const uint32_t gm_tplhl4q6p2b5f92_i[];
extern const gm_tmpl_piece gm_tplhl4q6p2b5f92_p[];
extern const gm_spec *const gm_tplhl4q6p2b5f92_s[];
extern const gm_tmpl_piece gm_tplhnpn03800fme_p[];
extern const gm_spec *const gm_tplhojm4dgu514i_s[];
extern const gm_tmpl_piece gm_tplhr052mejl71h_p[];
extern const gm_tmpl gm_tplhr6emralh8q6;
extern const uint32_t gm_tplhr6emralh8q6_i[];
extern const gm_tmpl_piece gm_tplhr6emralh8q6_p[];
extern const gm_spec *const gm_tplhr6emralh8q6_s[];
extern const gm_tmpl_piece gm_tplhrko1gs9n6tk_p[];
extern const uint32_t gm_tplhrqv5p3pfbh5_i[];
extern const gm_spec *const gm_tplhsjoaouq0t9r_s[];
extern const uint32_t gm_tpli08vvf1bckj4_i[];
extern const uint32_t gm_tpli2vu74n9ss6f_i[];
extern const gm_tmpl gm_tpli5qk7ba3cmgh;
extern const uint32_t gm_tpli5qk7ba3cmgh_i[];
extern const gm_tmpl_piece gm_tpli5qk7ba3cmgh_p[];
extern const gm_spec *const gm_tpli5qk7ba3cmgh_s[];
extern const gm_spec *const gm_tpli6589k90khul_s[];
extern const uint32_t gm_tpli7ohq5o5sj5n_i[];
extern const gm_tmpl_piece gm_tpli824iv2hf4o6_p[];
extern const gm_tmpl_piece gm_tplif9lfomksqi9_p[];
extern const gm_tmpl_piece gm_tpliig5tr0gjn5a_p[];
extern const gm_tmpl gm_tpliq8p2spcvq06;
extern const uint32_t gm_tpliq8p2spcvq06_i[];
extern const gm_tmpl_piece gm_tpliq8p2spcvq06_p[];
extern const gm_spec *const gm_tpliq8p2spcvq06_s[];
extern const gm_tmpl gm_tpliqi7pna59a9o;
extern const uint32_t gm_tpliqi7pna59a9o_i[];
extern const gm_tmpl_piece gm_tpliqi7pna59a9o_p[];
extern const gm_spec *const gm_tpliqi7pna59a9o_s[];
extern const gm_tmpl gm_tpliqop9b6n8puu;
extern const uint32_t gm_tpliqop9b6n8puu_i[];
extern const gm_tmpl_piece gm_tpliqop9b6n8puu_p[];
extern const gm_spec *const gm_tpliqop9b6n8puu_s[];
extern const gm_spec *const gm_tpliqpvgtpo05sn_s[];
extern const gm_spec *const gm_tplivip1s1762gt_s[];
extern const gm_spec *const gm_tplj16n1o03849r_s[];
extern const gm_spec *const gm_tplj2fkvs2pglcq_s[];
extern const uint32_t gm_tplj404qkl25bce_i[];
extern const uint32_t gm_tplj451rojbvr15_i[];
extern const gm_spec *const gm_tplj4gqj9p0fguq_s[];
extern const uint32_t gm_tplj5oj2b2mgc1e_i[];
extern const gm_spec *const gm_tplj7j0vuugbh2u_s[];
extern const gm_tmpl_piece gm_tplj972sj9sp61d_p[];
extern const gm_spec *const gm_tplja7aur1oiv70_s[];
extern const gm_tmpl gm_tpljd9codq72bc9;
extern const uint32_t gm_tpljd9codq72bc9_i[];
extern const gm_tmpl_piece gm_tpljd9codq72bc9_p[];
extern const gm_spec *const gm_tpljd9codq72bc9_s[];
extern const gm_tmpl_piece gm_tpljhar6jmbtsst_p[];
extern const uint32_t gm_tpljkde9cibn2er_i[];
extern const uint32_t gm_tpljkkf2k2jrgrk_i[];
extern const gm_spec *const gm_tpljp04bm7luf3o_s[];
extern const gm_tmpl_piece gm_tpljueetjft1ril_p[];
extern const gm_spec *const gm_tpljveker806rc6_s[];
extern const uint32_t gm_tplk25d3iiaamil_i[];
extern const gm_spec *const gm_tplk3nkr2eh6don_s[];
extern const gm_spec *const gm_tplkaran1m5lpqm_s[];
extern const gm_tmpl gm_tplkd4irlmplk3e;
extern const uint32_t gm_tplkd4irlmplk3e_i[];
extern const gm_tmpl_piece gm_tplkd4irlmplk3e_p[];
extern const gm_spec *const gm_tplkd4irlmplk3e_s[];
extern const gm_spec *const gm_tplkfag0fic60vv_s[];
extern const gm_spec *const gm_tplkinjhvj7vqlj_s[];
extern const uint32_t gm_tplkjc1g73er3ub_i[];
extern const gm_spec *const gm_tplknfbq49i74sp_s[];
extern const gm_tmpl gm_tplkodpfg3ik1kh;
extern const uint32_t gm_tplkodpfg3ik1kh_i[];
extern const gm_tmpl_piece gm_tplkodpfg3ik1kh_p[];
extern const gm_spec *const gm_tplkodpfg3ik1kh_s[];
extern const gm_tmpl_piece gm_tplkqb8bq1vg3ka_p[];
extern const gm_tmpl gm_tplkqsnkpnsqknj;
extern const uint32_t gm_tplkqsnkpnsqknj_i[];
extern const gm_tmpl_piece gm_tplkqsnkpnsqknj_p[];
extern const gm_spec *const gm_tplkqsnkpnsqknj_s[];
extern const gm_tmpl gm_tplksrq9kcn68vt;
extern const uint32_t gm_tplksrq9kcn68vt_i[];
extern const gm_tmpl_piece gm_tplksrq9kcn68vt_p[];
extern const gm_spec *const gm_tplksrq9kcn68vt_s[];
extern const gm_tmpl_piece gm_tpll1qgtsa3fmcg_p[];
extern const uint32_t gm_tpll66vdkdoc48m_i[];
extern const gm_tmpl_piece gm_tpll6jntfkrhtt4_p[];
extern const uint32_t gm_tpll6pilv9krmhr_i[];
extern const gm_tmpl_piece gm_tpll7e7l256ra8m_p[];
extern const gm_tmpl_piece gm_tpllaurt6qemv8q_p[];
extern const gm_spec *const gm_tpllbgi055uoiek_s[];
extern const gm_tmpl gm_tpllbu1ke0v3v7a;
extern const uint32_t gm_tpllbu1ke0v3v7a_i[];
extern const gm_tmpl_piece gm_tpllbu1ke0v3v7a_p[];
extern const gm_spec *const gm_tpllbu1ke0v3v7a_s[];
extern const gm_tmpl_piece gm_tplld08lp5kl07i_p[];
extern const uint32_t gm_tplld0dt78h0tum_i[];
extern const gm_tmpl gm_tpllf7nufk7lvkm;
extern const uint32_t gm_tpllf7nufk7lvkm_i[];
extern const gm_tmpl_piece gm_tpllf7nufk7lvkm_p[];
extern const gm_spec *const gm_tpllf7nufk7lvkm_s[];
extern const gm_tmpl_piece gm_tpllgrg03l2v74l_p[];
extern const gm_tmpl gm_tplli6rlvq5vnvb;
extern const uint32_t gm_tplli6rlvq5vnvb_i[];
extern const gm_tmpl_piece gm_tplli6rlvq5vnvb_p[];
extern const gm_spec *const gm_tplli6rlvq5vnvb_s[];
extern const gm_tmpl gm_tpllij295ucsdin;
extern const uint32_t gm_tpllij295ucsdin_i[];
extern const gm_tmpl_piece gm_tpllij295ucsdin_p[];
extern const gm_spec *const gm_tpllij295ucsdin_s[];
extern const uint32_t gm_tplliui9i6kojq8_i[];
extern const gm_spec *const gm_tpllktp07diubcq_s[];
extern const gm_tmpl_piece gm_tpllqboe50ngs7g_p[];
extern const gm_spec *const gm_tplls1lesito750_s[];
extern const gm_spec *const gm_tpllvdurmh7ms7p_s[];
extern const gm_tmpl_piece gm_tplm16s64mnihe4_p[];
extern const gm_tmpl gm_tplm2m182mt5ljj;
extern const uint32_t gm_tplm2m182mt5ljj_i[];
extern const gm_tmpl_piece gm_tplm2m182mt5ljj_p[];
extern const gm_spec *const gm_tplm2m182mt5ljj_s[];
extern const gm_tmpl_piece gm_tplm3a458dq976v_p[];
extern const gm_spec *const gm_tplm3a458dq976v_s[];
extern const gm_spec *const gm_tplm3dvc32djhr7_s[];
extern const gm_tmpl_piece gm_tplm511o9lpn0tb_p[];
extern const gm_tmpl_piece gm_tplm9hj31tk9ip4_p[];
extern const gm_tmpl_piece gm_tplm9t4pej720h2_p[];
extern const gm_tmpl_piece gm_tplmb77tke0r7gp_p[];
extern const gm_tmpl_piece gm_tplmcmsjqrp0d64_p[];
extern const uint32_t gm_tplmeuuf37dghpi_i[];
extern const gm_tmpl_piece gm_tplmf3sceb1v6sh_p[];
extern const uint32_t gm_tplmghq7vvcvnvi_i[];
extern const gm_spec *const gm_tplmiqlr2bu75gm_s[];
extern const uint32_t gm_tplmkb4jrr2jqel_i[];
extern const uint32_t gm_tplmm5mgnjalbfr_i[];
extern const gm_tmpl_piece gm_tplmn77qas0g7s4_p[];
extern const gm_tmpl gm_tplmnlel5aohei6;
extern const uint32_t gm_tplmnlel5aohei6_i[];
extern const gm_tmpl_piece gm_tplmnlel5aohei6_p[];
extern const gm_spec *const gm_tplmnlel5aohei6_s[];
extern const gm_spec *const gm_tplmo458jpb0n1e_s[];
extern const uint32_t gm_tplmo7la5fccbum_i[];
extern const uint32_t gm_tplmpc7ghuokash_i[];
extern const gm_tmpl gm_tplmqflu0tp0eas;
extern const uint32_t gm_tplmqflu0tp0eas_i[];
extern const gm_tmpl_piece gm_tplmqflu0tp0eas_p[];
extern const gm_spec *const gm_tplmqflu0tp0eas_s[];
extern const gm_spec *const gm_tplmr9p697ovoo7_s[];
extern const gm_tmpl_piece gm_tplmsd0sfgf2v66_p[];
extern const gm_tmpl_piece gm_tpln1554he46gkc_p[];
extern const gm_tmpl gm_tpln2j7s58m8uan;
extern const uint32_t gm_tpln2j7s58m8uan_i[];
extern const gm_tmpl_piece gm_tpln2j7s58m8uan_p[];
extern const gm_spec *const gm_tpln2j7s58m8uan_s[];
extern const gm_tmpl gm_tpln38mjgenps81;
extern const uint32_t gm_tpln38mjgenps81_i[];
extern const gm_tmpl_piece gm_tpln38mjgenps81_p[];
extern const gm_spec *const gm_tpln38mjgenps81_s[];
extern const gm_tmpl gm_tpln3oiikkmeckc;
extern const uint32_t gm_tpln3oiikkmeckc_i[];
extern const gm_tmpl_piece gm_tpln3oiikkmeckc_p[];
extern const gm_spec *const gm_tpln3oiikkmeckc_s[];
extern const gm_spec *const gm_tpln4t9g9do4qg7_s[];
extern const gm_tmpl_piece gm_tpln5ioe1q518f0_p[];
extern const gm_spec *const gm_tpln7ptjfs3pum5_s[];
extern const uint32_t gm_tpln8gtl1e9t7j8_i[];
extern const uint32_t gm_tplnb9cl2s2ukch_i[];
extern const gm_spec *const gm_tplnbbj7t6ap7ht_s[];
extern const uint32_t gm_tplnc4en2s3t0da_i[];
extern const gm_tmpl gm_tplncqge1lihp58;
extern const uint32_t gm_tplncqge1lihp58_i[];
extern const gm_tmpl_piece gm_tplncqge1lihp58_p[];
extern const gm_spec *const gm_tplncqge1lihp58_s[];
extern const gm_tmpl gm_tplng9oodjda6bg;
extern const uint32_t gm_tplng9oodjda6bg_i[];
extern const gm_tmpl_piece gm_tplng9oodjda6bg_p[];
extern const gm_spec *const gm_tplng9oodjda6bg_s[];
extern const gm_tmpl gm_tplngknbnp9i821;
extern const uint32_t gm_tplngknbnp9i821_i[];
extern const gm_tmpl_piece gm_tplngknbnp9i821_p[];
extern const gm_spec *const gm_tplngknbnp9i821_s[];
extern const gm_tmpl_piece gm_tplnmm43n0jmcod_p[];
extern const gm_spec *const gm_tplnmm43n0jmcod_s[];
extern const gm_tmpl_piece gm_tplnrfprs01gfmj_p[];
extern const gm_tmpl gm_tplnrt3ito76b2v;
extern const uint32_t gm_tplnrt3ito76b2v_i[];
extern const gm_tmpl_piece gm_tplnrt3ito76b2v_p[];
extern const gm_spec *const gm_tplnrt3ito76b2v_s[];
extern const uint32_t gm_tplnt454lmhb7iv_i[];
extern const gm_tmpl_piece gm_tplo08f1kg3k97n_p[];
extern const gm_tmpl gm_tplo2tal1e749if;
extern const uint32_t gm_tplo2tal1e749if_i[];
extern const gm_tmpl_piece gm_tplo2tal1e749if_p[];
extern const gm_spec *const gm_tplo2tal1e749if_s[];
extern const gm_spec *const gm_tploblcdf1g38ca_s[];
extern const gm_tmpl gm_tplof36cm9vqs8e;
extern const uint32_t gm_tplof36cm9vqs8e_i[];
extern const gm_tmpl_piece gm_tplof36cm9vqs8e_p[];
extern const gm_spec *const gm_tplof36cm9vqs8e_s[];
extern const gm_tmpl_piece gm_tplofbca76togmi_p[];
extern const gm_spec *const gm_tploj4uaptg6qnk_s[];
extern const gm_tmpl gm_tplok9pv33vcsg0;
extern const uint32_t gm_tplok9pv33vcsg0_i[];
extern const gm_tmpl_piece gm_tplok9pv33vcsg0_p[];
extern const gm_spec *const gm_tplok9pv33vcsg0_s[];
extern const gm_tmpl gm_tplokvovhsdbec1;
extern const uint32_t gm_tplokvovhsdbec1_i[];
extern const gm_tmpl_piece gm_tplokvovhsdbec1_p[];
extern const gm_spec *const gm_tplokvovhsdbec1_s[];
extern const gm_tmpl gm_tplolonhuuitsj2;
extern const uint32_t gm_tplolonhuuitsj2_i[];
extern const gm_tmpl_piece gm_tplolonhuuitsj2_p[];
extern const gm_spec *const gm_tplolonhuuitsj2_s[];
extern const gm_spec *const gm_tplom6fga2t4kfv_s[];
extern const gm_tmpl_piece gm_tplon7jjdagu30i_p[];
extern const gm_tmpl gm_tplooqfb0umhrq0;
extern const uint32_t gm_tplooqfb0umhrq0_i[];
extern const gm_tmpl_piece gm_tplooqfb0umhrq0_p[];
extern const gm_spec *const gm_tplooqfb0umhrq0_s[];
extern const gm_spec *const gm_tplop2uhngiv88m_s[];
extern const uint32_t gm_tplorj2ck0ovl7t_i[];
extern const gm_tmpl gm_tplos649kqnf7fi;
extern const uint32_t gm_tplos649kqnf7fi_i[];
extern const gm_tmpl_piece gm_tplos649kqnf7fi_p[];
extern const gm_spec *const gm_tplos649kqnf7fi_s[];
extern const gm_tmpl_piece gm_tplotost4gd8bha_p[];
extern const gm_tmpl gm_tplp3l2s17nqpoi;
extern const uint32_t gm_tplp3l2s17nqpoi_i[];
extern const gm_tmpl_piece gm_tplp3l2s17nqpoi_p[];
extern const gm_spec *const gm_tplp3l2s17nqpoi_s[];
extern const gm_spec *const gm_tplp3rnngb19vkd_s[];
extern const gm_spec *const gm_tplp8bm1idobgcj_s[];
extern const uint32_t gm_tplp98fsht4k706_i[];
extern const gm_tmpl_piece gm_tplpav1vs8t9nu9_p[];
extern const uint32_t gm_tplpcjaq35mrruk_i[];
extern const gm_tmpl gm_tplpdqokb3gljs2;
extern const uint32_t gm_tplpdqokb3gljs2_i[];
extern const gm_tmpl_piece gm_tplpdqokb3gljs2_p[];
extern const gm_spec *const gm_tplpdqokb3gljs2_s[];
extern const gm_tmpl gm_tplpf7ckn15kjth;
extern const uint32_t gm_tplpf7ckn15kjth_i[];
extern const gm_tmpl_piece gm_tplpf7ckn15kjth_p[];
extern const gm_spec *const gm_tplpf7ckn15kjth_s[];
extern const gm_spec *const gm_tplpj1vfgivuj13_s[];
extern const gm_tmpl_piece gm_tplpkq4i4j83tmk_p[];
extern const uint32_t gm_tplptfb9kvaaidf_i[];
extern const uint32_t gm_tplptu6sgqf50o0_i[];
extern const uint32_t gm_tplpuv9c7er9lrc_i[];
extern const gm_tmpl gm_tplq0gioeoiukeh;
extern const uint32_t gm_tplq0gioeoiukeh_i[];
extern const gm_tmpl_piece gm_tplq0gioeoiukeh_p[];
extern const gm_spec *const gm_tplq0gioeoiukeh_s[];
extern const gm_tmpl gm_tplq0mvos8lisnf;
extern const uint32_t gm_tplq0mvos8lisnf_i[];
extern const gm_tmpl_piece gm_tplq0mvos8lisnf_p[];
extern const gm_spec *const gm_tplq0mvos8lisnf_s[];
extern const gm_spec *const gm_tplq11qqgpg1tv1_s[];
extern const gm_spec *const gm_tplq11vafeh61qd_s[];
extern const uint32_t gm_tplq54tg5m6aueh_i[];
extern const gm_tmpl gm_tplq75gqr5tvlmd;
extern const uint32_t gm_tplq75gqr5tvlmd_i[];
extern const gm_tmpl_piece gm_tplq75gqr5tvlmd_p[];
extern const gm_spec *const gm_tplq75gqr5tvlmd_s[];
extern const gm_spec *const gm_tplq7f1db7of7bn_s[];
extern const uint32_t gm_tplqci9e677opav_i[];
extern const gm_tmpl gm_tplqf4sdp4e4jgr;
extern const uint32_t gm_tplqf4sdp4e4jgr_i[];
extern const gm_tmpl_piece gm_tplqf4sdp4e4jgr_p[];
extern const gm_spec *const gm_tplqf4sdp4e4jgr_s[];
extern const gm_spec *const gm_tplqfgvjo31nom3_s[];
extern const gm_spec *const gm_tplqhkq3ve0gjdj_s[];
extern const uint32_t gm_tplqhugo4i82obv_i[];
extern const gm_tmpl gm_tplqjo10upi8bs6;
extern const uint32_t gm_tplqjo10upi8bs6_i[];
extern const gm_tmpl_piece gm_tplqjo10upi8bs6_p[];
extern const gm_spec *const gm_tplqjo10upi8bs6_s[];
extern const gm_tmpl_piece gm_tplqm5shuhajt4a_p[];
extern const uint32_t gm_tplqn6e8rqmlvpo_i[];
extern const gm_tmpl_piece gm_tplqn6e8rqmlvpo_p[];
extern const uint32_t gm_tplqpg9790rv4ki_i[];
extern const uint32_t gm_tplqpi0kdavqkt9_i[];
extern const gm_spec *const gm_tplqpi0kdavqkt9_s[];
extern const gm_tmpl gm_tplqrbhvccemc9k;
extern const uint32_t gm_tplqrbhvccemc9k_i[];
extern const gm_tmpl_piece gm_tplqrbhvccemc9k_p[];
extern const gm_spec *const gm_tplqrbhvccemc9k_s[];
extern const gm_spec *const gm_tplr2r8ntvc497l_s[];
extern const gm_spec *const gm_tplr56bnbeufpod_s[];
extern const gm_spec *const gm_tplr8v2reffjkk5_s[];
extern const gm_spec *const gm_tplr8vkqgn7raqo_s[];
extern const uint32_t gm_tplr976guo57cat_i[];
extern const uint32_t gm_tplr9kq0pku58q3_i[];
extern const gm_tmpl gm_tplrbicm1oan2em;
extern const uint32_t gm_tplrbicm1oan2em_i[];
extern const gm_tmpl_piece gm_tplrbicm1oan2em_p[];
extern const gm_spec *const gm_tplrbicm1oan2em_s[];
extern const gm_tmpl gm_tplrd5hip684e7e;
extern const uint32_t gm_tplrd5hip684e7e_i[];
extern const gm_tmpl_piece gm_tplrd5hip684e7e_p[];
extern const gm_spec *const gm_tplrd5hip684e7e_s[];
extern const gm_spec *const gm_tplrfd6gt4ivckl_s[];
extern const gm_tmpl gm_tplrffp652tkgo2;
extern const uint32_t gm_tplrffp652tkgo2_i[];
extern const gm_tmpl_piece gm_tplrffp652tkgo2_p[];
extern const gm_spec *const gm_tplrffp652tkgo2_s[];
extern const uint32_t gm_tplrggmhh3aoo5s_i[];
extern const gm_tmpl_piece gm_tplrggmhh3aoo5s_p[];
extern const uint32_t gm_tplrgo7romk0g20_i[];
extern const gm_tmpl gm_tplrhbup8oj2moh;
extern const uint32_t gm_tplrhbup8oj2moh_i[];
extern const gm_tmpl_piece gm_tplrhbup8oj2moh_p[];
extern const gm_spec *const gm_tplrhbup8oj2moh_s[];
extern const uint32_t gm_tplrp27aeu2njq5_i[];
extern const gm_spec *const gm_tplrpouqnnj8vo1_s[];
extern const gm_tmpl gm_tplrtgv8em132rl;
extern const uint32_t gm_tplrtgv8em132rl_i[];
extern const gm_tmpl_piece gm_tplrtgv8em132rl_p[];
extern const gm_spec *const gm_tplrtgv8em132rl_s[];
extern const uint32_t gm_tplruf3ms5lqgst_i[];
extern const gm_spec *const gm_tplrumqd89erlgq_s[];
extern const gm_tmpl gm_tpls3bkia55iqee;
extern const uint32_t gm_tpls3bkia55iqee_i[];
extern const gm_tmpl_piece gm_tpls3bkia55iqee_p[];
extern const gm_spec *const gm_tpls3bkia55iqee_s[];
extern const gm_tmpl gm_tpls5bjfpqmr7e0;
extern const uint32_t gm_tpls5bjfpqmr7e0_i[];
extern const gm_tmpl_piece gm_tpls5bjfpqmr7e0_p[];
extern const gm_spec *const gm_tpls5bjfpqmr7e0_s[];
extern const gm_tmpl gm_tpls6mepptmrufb;
extern const uint32_t gm_tpls6mepptmrufb_i[];
extern const gm_tmpl_piece gm_tpls6mepptmrufb_p[];
extern const gm_spec *const gm_tpls6mepptmrufb_s[];
extern const gm_tmpl gm_tpls85ptecv5rkj;
extern const uint32_t gm_tpls85ptecv5rkj_i[];
extern const gm_tmpl_piece gm_tpls85ptecv5rkj_p[];
extern const gm_spec *const gm_tpls85ptecv5rkj_s[];
extern const gm_tmpl_piece gm_tplsdokr8v76bhc_p[];
extern const gm_tmpl_piece gm_tplsf6r3t44km8l_p[];
extern const uint32_t gm_tplsil8jb9ng0ao_i[];
extern const gm_spec *const gm_tplsjsgtuerrig2_s[];
extern const gm_spec *const gm_tplsjufktgf4o1v_s[];
extern const uint32_t gm_tplsk61arhvk7g4_i[];
extern const uint32_t gm_tplsk9b8o9jgshf_i[];
extern const uint32_t gm_tplska2t1f86rr8_i[];
extern const gm_tmpl_piece gm_tplsleqso6g0tjq_p[];
extern const uint32_t gm_tplsm5f7cplsvdp_i[];
extern const gm_tmpl gm_tplsns868vihk0u;
extern const uint32_t gm_tplsns868vihk0u_i[];
extern const gm_tmpl_piece gm_tplsns868vihk0u_p[];
extern const gm_spec *const gm_tplsns868vihk0u_s[];
extern const gm_tmpl_piece gm_tplso01g2paq6o6_p[];
extern const uint32_t gm_tplsogg2sp0m9p9_i[];
extern const gm_tmpl gm_tplsrr2cfplv9ff;
extern const uint32_t gm_tplsrr2cfplv9ff_i[];
extern const gm_tmpl_piece gm_tplsrr2cfplv9ff_p[];
extern const gm_spec *const gm_tplsrr2cfplv9ff_s[];
extern const uint32_t gm_tplt1lu36t604pk_i[];
extern const gm_tmpl gm_tplt320ru9bfpdd;
extern const uint32_t gm_tplt320ru9bfpdd_i[];
extern const gm_tmpl_piece gm_tplt320ru9bfpdd_p[];
extern const gm_spec *const gm_tplt320ru9bfpdd_s[];
extern const gm_spec *const gm_tplt3knh0ehirt7_s[];
extern const gm_spec *const gm_tplt5ks894658kl_s[];
extern const gm_tmpl gm_tpltktipp7m43tk;
extern const uint32_t gm_tpltktipp7m43tk_i[];
extern const gm_tmpl_piece gm_tpltktipp7m43tk_p[];
extern const gm_spec *const gm_tpltktipp7m43tk_s[];
extern const gm_tmpl gm_tpltue438lnncbq;
extern const uint32_t gm_tpltue438lnncbq_i[];
extern const gm_tmpl_piece gm_tpltue438lnncbq_p[];
extern const gm_spec *const gm_tpltue438lnncbq_s[];
extern const gm_spec *const gm_tplu0n2ra1s30o8_s[];
extern const uint32_t gm_tplu0rdj3ds7u0l_i[];
extern const gm_spec *const gm_tplu272587ugnvi_s[];
extern const gm_spec *const gm_tplu58b6rd4mq28_s[];
extern const gm_tmpl_piece gm_tplu65cpe6nhlbb_p[];
extern const gm_tmpl gm_tplu7oi9kuo0adg;
extern const uint32_t gm_tplu7oi9kuo0adg_i[];
extern const gm_tmpl_piece gm_tplu7oi9kuo0adg_p[];
extern const gm_spec *const gm_tplu7oi9kuo0adg_s[];
extern const gm_tmpl gm_tplua69gir871ue;
extern const uint32_t gm_tplua69gir871ue_i[];
extern const gm_tmpl_piece gm_tplua69gir871ue_p[];
extern const gm_spec *const gm_tplua69gir871ue_s[];
extern const uint32_t gm_tpludgprff7jihr_i[];
extern const gm_spec *const gm_tplue01enectvb0_s[];
extern const gm_tmpl gm_tplueje3nombrfc;
extern const uint32_t gm_tplueje3nombrfc_i[];
extern const gm_tmpl_piece gm_tplueje3nombrfc_p[];
extern const gm_spec *const gm_tplueje3nombrfc_s[];
extern const uint32_t gm_tpluf8termqcruk_i[];
extern const uint32_t gm_tplugm36655v1ns_i[];
extern const uint32_t gm_tpluguraohl9kn4_i[];
extern const uint32_t gm_tplui5jhtbi10vv_i[];
extern const gm_tmpl_piece gm_tplujvihvrjm2o2_p[];
extern const gm_tmpl_piece gm_tplukjghf5ng2te_p[];
extern const uint32_t gm_tplun02iesa1r5k_i[];
extern const uint32_t gm_tplup0bf5d2eopf_i[];
extern const uint32_t gm_tplurleasos6378_i[];
extern const gm_tmpl gm_tpluttgpct24aib;
extern const uint32_t gm_tpluttgpct24aib_i[];
extern const gm_tmpl_piece gm_tpluttgpct24aib_p[];
extern const gm_spec *const gm_tpluttgpct24aib_s[];
extern const gm_spec *const gm_tpluuksm24afvp0_s[];
extern const gm_tmpl gm_tpluuts50bm11md;
extern const uint32_t gm_tpluuts50bm11md_i[];
extern const gm_tmpl_piece gm_tpluuts50bm11md_p[];
extern const gm_spec *const gm_tpluuts50bm11md_s[];
extern const uint32_t gm_tpluuvn3e79ch3o_i[];
extern const gm_spec *const gm_tplv05t19d54qoj_s[];
extern const gm_spec *const gm_tplv1i7e9gejv6a_s[];
extern const gm_tmpl_piece gm_tplv23k7silrvnp_p[];
extern const gm_tmpl_piece gm_tplv5b4msneucvg_p[];
extern const gm_tmpl_piece gm_tplv8ckuk7p1s8m_p[];
extern const gm_tmpl gm_tplvbcfr0k6nmhv;
extern const uint32_t gm_tplvbcfr0k6nmhv_i[];
extern const gm_tmpl_piece gm_tplvbcfr0k6nmhv_p[];
extern const gm_spec *const gm_tplvbcfr0k6nmhv_s[];
extern const uint32_t gm_tplvcccam8nulr1_i[];
extern const gm_tmpl_piece gm_tplveaglbhvc5ls_p[];
extern const gm_spec *const gm_tplvf2bf6hftf4i_s[];
extern const uint32_t gm_tplvflfleui9qjm_i[];
extern const gm_spec *const gm_tplvftnuchaenfj_s[];
extern const gm_tmpl_piece gm_tplvh6h6ohtn4gb_p[];
extern const uint32_t gm_tplvhqm2e81i4ob_i[];
extern const gm_tmpl gm_tplvk1pmcp9tr4p;
extern const uint32_t gm_tplvk1pmcp9tr4p_i[];
extern const gm_tmpl_piece gm_tplvk1pmcp9tr4p_p[];
extern const gm_spec *const gm_tplvk1pmcp9tr4p_s[];
extern const gm_tmpl gm_tplvkpfj3qq0aig;
extern const uint32_t gm_tplvkpfj3qq0aig_i[];
extern const gm_tmpl_piece gm_tplvkpfj3qq0aig_p[];
extern const gm_spec *const gm_tplvkpfj3qq0aig_s[];
extern const gm_tmpl_piece gm_tplvkvnlb2orh55_p[];
extern const gm_tmpl gm_tplvqtc1muq8317;
extern const uint32_t gm_tplvqtc1muq8317_i[];
extern const gm_tmpl_piece gm_tplvqtc1muq8317_p[];
extern const gm_spec *const gm_tplvqtc1muq8317_s[];
extern const gm_tmpl gm_tplvr86go2496c7;
extern const uint32_t gm_tplvr86go2496c7_i[];
extern const gm_tmpl_piece gm_tplvr86go2496c7_p[];
extern const gm_spec *const gm_tplvr86go2496c7_s[];
extern const uint32_t gm_tplvrmulr6rg858_i[];
extern const gm_spec *const gm_tplvs00lnqri3p8_s[];
extern const uint32_t gm_tplvv610d042tt6_i[];
extern const gm_type gm_ty0iqiubfm7e;
extern const gm_type gm_tybihgc69jv3;
extern const gm_type gm_tyjmccqdb90f;
extern const gm_type gm_tyov4e3mbi0f;
extern const gm_variant gm_tyov4e3mbi0f_v[];
extern const gm_variant gm_tyskds3peaki_v[];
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_nn16jt1(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_nn16jt1 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* k */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_member_names_17el54k *)((&F.h)->up))->l1);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 467, 5);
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
const char gm_src0gtuh94b1fce[] = "compiler/cgen/expr.gm";
const char gm_src3ukoldgd7ran[] = "compiler/parse/items.gm";
const char gm_src563df9lf2t92[] = "compiler/interp/frame.gm";
const char gm_src6b5gn9iggr1p[] = "compiler/ratio/ratio.gm";
const char gm_src8lmgjh8bsvgp[] = "compiler/check/exhaust.gm";
const char gm_src8pvk8vd1qnr1[] = "compiler/doc/md_html.gm";
const char gm_src947s096ojljr[] = "lib/std/collections/deque/deque.gm";
const char gm_srcdi14bvm95s1q[] = "compiler/lir/notes.gm";
const char gm_srceoep1gquqdsq[] = "compiler/fmt/layout.gm";
const char gm_srcfjrpo4i6b0at[] = "compiler/pkg/support.gm";
const char gm_srcg0kv26hi1j2m[] = "<core>/iter.gm";
const char gm_srckg5f2c0p31ur[] = "compiler/sema/generics.gm";
const char gm_srckkag3ue0m9in[] = "compiler/native/coff.gm";
const char gm_srclu7allsekqhf[] = "compiler/check/infer.gm";
const char gm_srcml1jlm4abpm3[] = "compiler/fmt/command.gm";
const char gm_srcmm27gepldtcm[] = "compiler/driver/toolchain.gm";
const char gm_srcmok80ho8hh01[] = "compiler/cgen/func.gm";
const char gm_srco6vk2t1k7lkg[] = "compiler/native/ir.gm";
const char gm_srcof88223poitd[] = "compiler/native/dwarf.gm";
const char gm_srcok2brbaepru3[] = "compiler/driver/target.gm";
const char gm_srcp2gphcvgkhg0[] = "compiler/doc/markdown.gm";
const char gm_srcp33bek143l58[] = "compiler/parse/stmt.gm";
const char gm_srcrgc9bkquf6nr[] = "<core>/list.gm";
const char gm_srcs0lfp5dp4qgs[] = "compiler/lint/command.gm";
const char gm_srcsjpne8pvea7e[] = "compiler/native/opt.gm";
const char gm_srcuro7l7pd15c2[] = "compiler/cgen/consts.gm";
const gm_c69snm9duhi_t gm_c69snm9duhi[1] __attribute__((aligned(8))) = {{(const void *)(gm_cf36eeqbs3g), {49,0,0,0,0,0,0,0}}};
const gm_cdjioq0c058_t gm_cdjioq0c058[1] __attribute__((aligned(8))) = {{(const void *)(gm_cp0qmh67h60), {0,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_14_t gm_cgsmfcq937e_14[1] __attribute__((aligned(8))) = {{(const void *)(gm_cegc5aninu5), {0,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_15_t gm_cgsmfcq937e_15[1] __attribute__((aligned(8))) = {{(const void *)(gm_c3uvqrpi0r4), {0,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_3_t gm_cgsmfcq937e_3[1] __attribute__((aligned(8))) = {{(const void *)(gm_cfuaut7oa51), {4,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_8_t gm_cgsmfcq937e_8[1] __attribute__((aligned(8))) = {{(const void *)(gm_c49vbslcnv7), {4,0,0,0,0,0,0,0}}};
const gm_cl1ove1i7cb_t gm_cl1ove1i7cb[1] __attribute__((aligned(8))) = {{(const void *)(gm_cnr6mqd3ogi), {57,0,0,0,0,0,0,0}}};
const gm_cpr60jghihe_t gm_cpr60jghihe[1] __attribute__((aligned(8))) = {{(const void *)(gm_cl4mi9no7ck), {102,0,0,0,0,0,0,0}}};
const gm_cramav0v1j7_t gm_cramav0v1j7[1] __attribute__((aligned(8))) = {{(const void *)(gm_c62sev3r509), {0,0,0,0,0,0,0,0}}};
const gm_k0ubvsg9co4_t gm_k0ubvsg9co4[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,143,0,0,0,17,0,0,0}, (const void *)(gm_s11md0m8iil36), {9,0,0,0,0,0,0,0}}};
const gm_k17qhacplmd_t gm_k17qhacplmd[1] __attribute__((aligned(8))) = {{(const void *)(gm_sortc7ha7mjs2), {26,0,0,0,0,0,0,0,43,1,0,0,26,0,0,0}, (const void *)(gm_ske882p1cpf5s), {9,0,0,0,0,0,0,0}}};
const gm_k1c23houpq5_t gm_k1c23houpq5[1] __attribute__((aligned(8))) = {{(const void *)(gm_s8m8lg034q48k), {22,0,0,0,0,0,0,0,232,0,0,0,24,0,0,0}, (const void *)(gm_s20ceq2pdpd1i), {13,0,0,0,0,0,0,0}}};
const gm_k1umgjqrbkf_t gm_k1umgjqrbkf[1] __attribute__((aligned(8))) = {{(const void *)(gm_soimgd0jo62fr), {27,0,0,0,0,0,0,0,166,0,0,0,14,0,0,0}, (const void *)(gm_smkkcjkpmt4r9), {10,0,0,0,0,0,0,0}}};
const gm_k29me40lmug_t gm_k29me40lmug[1] __attribute__((aligned(8))) = {{(const void *)(gm_sngug8co99ok1), {25,0,0,0,0,0,0,0,230,2,0,0,32,0,0,0}, (const void *)(gm_sgp5gt1voa0tq), {11,0,0,0,0,0,0,0}}};
const gm_k3g87bhjcmn_t gm_k3g87bhjcmn[1] __attribute__((aligned(8))) = {{(const void *)(gm_sstmd1b5da98l), {24,0,0,0,0,0,0,0,207,1,0,0,25,0,0,0}, (const void *)(gm_s3hlvhp72jeiv), {11,0,0,0,0,0,0,0}}};
const gm_k4ceh9co83t_t gm_k4ceh9co83t[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,217,1,0,0,18,0,0,0}, (const void *)(gm_sr5dv5eplgm5r), {12,0,0,0,0,0,0,0}}};
const gm_k4tuunuc8jl_t gm_k4tuunuc8jl[1] __attribute__((aligned(8))) = {{(const void *)(gm_s234c3ipgrtdk), {22,0,0,0,0,0,0,0,81,0,0,0,14,0,0,0}, (const void *)(gm_s9kh4fss59pii), {10,0,0,0,0,0,0,0}}};
const gm_k50tm4e59vb_t gm_k50tm4e59vb[1] __attribute__((aligned(8))) = {{(const void *)(gm_sq7ohh8h77bn7), {25,0,0,0,0,0,0,0,150,0,0,0,22,0,0,0}, (const void *)(gm_sifqqc9n3eem2), {5,0,0,0,0,0,0,0}}};
const gm_k5m9lemc4jn_t gm_k5m9lemc4jn[1] __attribute__((aligned(8))) = {{(const void *)(gm_s8sgunk80orlb), {25,0,0,0,0,0,0,0,21,0,0,0,10,0,0,0}, (const void *)(gm_stcd71a4feia0), {9,0,0,0,0,0,0,0}}};
const gm_k7m03s5da2h_t gm_k7m03s5da2h[1] __attribute__((aligned(8))) = {{(const void *)(gm_sfpg6jsb3cfp6), {22,0,0,0,0,0,0,0,237,0,0,0,33,0,0,0}, (const void *)(gm_sj5ke3qalt8me), {8,0,0,0,0,0,0,0}}};
const gm_k9lrk3munne_t gm_k9lrk3munne[1] __attribute__((aligned(8))) = {{(const void *)(gm_st8vis9r8b4d9), {30,0,0,0,0,0,0,0,14,2,0,0,22,0,0,0}, (const void *)(gm_scr08b2q68vji), {7,0,0,0,0,0,0,0}}};
const gm_ka5jrrkpb0m_t gm_ka5jrrkpb0m[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbu4asq8trfta), {25,0,0,0,0,0,0,0,119,0,0,0,20,0,0,0}, (const void *)(gm_se01ng9cs6jft), {6,0,0,0,0,0,0,0}}};
const gm_kaqthd69992_t gm_kaqthd69992[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp55ov14fpupk), {27,0,0,0,0,0,0,0,53,3,0,0,36,0,0,0}, (const void *)(gm_siqqbpd696p8o), {9,0,0,0,0,0,0,0}}};
const gm_kas9b8iij92_t gm_kas9b8iij92[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,139,0,0,0,18,0,0,0}, (const void *)(gm_s11md0m8iil36), {9,0,0,0,0,0,0,0}}};
const gm_kbhckstt7he_t gm_kbhckstt7he[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbq9k9kvdokbf), {19,0,0,0,0,0,0,0,34,0,0,0,14,0,0,0}, (const void *)(gm_sqbbhnhgkc31j), {13,0,0,0,0,0,0,0}}};
const gm_kbod7g2drsj_t gm_kbod7g2drsj[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp55ov14fpupk), {27,0,0,0,0,0,0,0,35,1,0,0,50,0,0,0}, (const void *)(gm_srgomhqckrjuc), {9,0,0,0,0,0,0,0}}};
const gm_kcpgrrimme6_t gm_kcpgrrimme6[1] __attribute__((aligned(8))) = {{(const void *)(gm_ssjpne8pvea7e), {22,0,0,0,0,0,0,0,243,4,0,0,13,0,0,0}, (const void *)(gm_s38r7nm91r4l0), {11,0,0,0,0,0,0,0}}};
const gm_ke2jl3426nf_t gm_ke2jl3426nf[1] __attribute__((aligned(8))) = {{(const void *)(gm_sortc7ha7mjs2), {26,0,0,0,0,0,0,0,231,0,0,0,18,0,0,0}, (const void *)(gm_sg3453glm1u32), {13,0,0,0,0,0,0,0}}};
const gm_kfe4qrmse3u_t gm_kfe4qrmse3u[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp55ov14fpupk), {27,0,0,0,0,0,0,0,46,1,0,0,68,0,0,0}, (const void *)(gm_srgomhqckrjuc), {9,0,0,0,0,0,0,0}}};
const gm_kfrg55vko7f_t gm_kfrg55vko7f[1] __attribute__((aligned(8))) = {{(const void *)(gm_sjrcmga748cdu), {23,0,0,0,0,0,0,0,117,0,0,0,12,0,0,0}, (const void *)(gm_s13vssup4nqsr), {11,0,0,0,0,0,0,0}}};
const gm_kgmjnof9vph_t gm_kgmjnof9vph[1] __attribute__((aligned(8))) = {{(const void *)(gm_sqp133sovb148), {24,0,0,0,0,0,0,0,39,0,0,0,20,0,0,0}, (const void *)(gm_sgc0gatbmtea3), {12,0,0,0,0,0,0,0}}};
const gm_kh4n2n13ctv_t gm_kh4n2n13ctv[1] __attribute__((aligned(8))) = {{(const void *)(gm_sq7ohh8h77bn7), {25,0,0,0,0,0,0,0,173,0,0,0,12,0,0,0}, (const void *)(gm_sifqqc9n3eem2), {5,0,0,0,0,0,0,0}}};
const gm_kigtuledmnd_t gm_kigtuledmnd[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,6,1,0,0,60,0,0,0}, (const void *)(gm_s1alpdaq78k1g), {4,0,0,0,0,0,0,0}}};
const gm_kilp8uf9em3_t gm_kilp8uf9em3[1] __attribute__((aligned(8))) = {{(const void *)(gm_scvj6up3gbolp), {24,0,0,0,0,0,0,0,133,0,0,0,139,0,0,0}, (const void *)(gm_s24et6r4rgifd), {15,0,0,0,0,0,0,0}}};
const gm_kilpt5one9g_t gm_kilpt5one9g[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgksioc7kn741), {21,0,0,0,0,0,0,0,59,0,0,0,36,0,0,0}, (const void *)(gm_s9jmloct2mk5m), {10,0,0,0,0,0,0,0}}};
const gm_kilv69sjf20_t gm_kilv69sjf20[1] __attribute__((aligned(8))) = {{(const void *)(gm_soa5tg48qb85s), {21,0,0,0,0,0,0,0,100,0,0,0,12,0,0,0}, (const void *)(gm_sovlckpk2gctr), {15,0,0,0,0,0,0,0}}};
const gm_klbcn3bpcbd_t gm_klbcn3bpcbd[1] __attribute__((aligned(8))) = {{(const void *)(gm_soa5tg48qb85s), {21,0,0,0,0,0,0,0,25,1,0,0,181,0,0,0}, (const void *)(gm_sj7kfef17i9q2), {8,0,0,0,0,0,0,0}}};
const gm_knh54cfepsb_t gm_knh54cfepsb[1] __attribute__((aligned(8))) = {{(const void *)(gm_s52q23iitpabs), {29,0,0,0,0,0,0,0,86,0,0,0,66,0,0,0}, (const void *)(gm_sc7o25d56sh4d), {8,0,0,0,0,0,0,0}}};
const gm_kolm4drqk8i_t gm_kolm4drqk8i[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb5s85si25i3o), {23,0,0,0,0,0,0,0,212,0,0,0,18,0,0,0}, (const void *)(gm_so9dv7ocujp0b), {14,0,0,0,0,0,0,0}}};
const gm_kq7al2b46o7_t gm_kq7al2b46o7[1] __attribute__((aligned(8))) = {{(const void *)(gm_s08qu1nakvept), {21,0,0,0,0,0,0,0,84,0,0,0,29,0,0,0}, (const void *)(gm_s7be0nfv7mjsj), {13,0,0,0,0,0,0,0}}};
const gm_kqdgqefd6b2_t gm_kqdgqefd6b2[1] __attribute__((aligned(8))) = {{(const void *)(gm_sejinh96g1530), {25,0,0,0,0,0,0,0,207,0,0,0,37,0,0,0}, (const void *)(gm_sog6ie61bmisu), {6,0,0,0,0,0,0,0}}};
const gm_kqgh0cs1nau_t gm_kqgh0cs1nau[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,148,1,0,0,104,0,0,0}, (const void *)(gm_ssnnp97m1kei1), {7,0,0,0,0,0,0,0}}};
const gm_kr34utjbe88_t gm_kr34utjbe88[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4fmgp9ttvr01), {20,0,0,0,0,0,0,0,75,0,0,0,167,0,0,0}, (const void *)(gm_st5m8p9gv610i), {11,0,0,0,0,0,0,0}}};
const gm_ksnt7req9vi_t gm_ksnt7req9vi[1] __attribute__((aligned(8))) = {{(const void *)(gm_sfde9lsgge1ld), {25,0,0,0,0,0,0,0,242,0,0,0,5,0,0,0}, (const void *)(gm_s2nq2i5ut1dni), {12,0,0,0,0,0,0,0}}};
const gm_ksshs1jenam_t gm_ksshs1jenam[1] __attribute__((aligned(8))) = {{(const void *)(gm_skkpbu0t25nrh), {27,0,0,0,0,0,0,0,202,0,0,0,15,0,0,0}, (const void *)(gm_s8tcfoh4csv95), {20,0,0,0,0,0,0,0}}};
const gm_ktrrr3gmskm_t gm_ktrrr3gmskm[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,37,2,0,0,13,0,0,0}, (const void *)(gm_scfgh3fkfcf0s), {13,0,0,0,0,0,0,0}}};
const gm_kvav9ee63k3_t gm_kvav9ee63k3[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,145,0,0,0,19,0,0,0}, (const void *)(gm_s11md0m8iil36), {9,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl0n7kmejjk8it_s[] = {NULL, NULL};
const gm_spec *const gm_tpl0stjtt2gdn50_s[] = {NULL};
const gm_spec *const gm_tpl0u0hke6b77dt_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl16gsv91msflc_s[] = {NULL};
const gm_spec *const gm_tpl17v0tkf1pke1_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl1bh0s5ll1m9j_s[] = {NULL};
const gm_spec *const gm_tpl1os40ii1iecn_s[] = {NULL};
const gm_spec *const gm_tpl1qq6rf1tb5ds_s[] = {NULL};
const gm_spec *const gm_tpl24fci6dm83eo_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl265m7jpg5oed_s[] = {NULL};
const gm_spec *const gm_tpl29spsi1atllj_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl2arnv1ofugei_s[] = {NULL};
const gm_spec *const gm_tpl2n21e2pibb33_s[] = {NULL, NULL};
const gm_spec *const gm_tpl2t32b8pbge3k_s[] = {NULL, NULL};
const gm_spec *const gm_tpl32o7ct8vibbi_s[] = {NULL};
const gm_spec *const gm_tpl335dut97l9dl_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl3bnq2anocte9_s[] = {NULL};
const gm_spec *const gm_tpl3ec7hs9olnns_s[] = {NULL, NULL};
const gm_spec *const gm_tpl3q3m44l3pqqn_s[] = {NULL, NULL};
const gm_spec *const gm_tpl470f2c4pe1su_s[] = {NULL};
const gm_spec *const gm_tpl4e4n6ul1t53g_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl4isjs1bg9fhg_s[] = {NULL};
const gm_spec *const gm_tpl4mli0f9rjihf_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl4phv0vr9as7f_s[] = {NULL, NULL};
const gm_spec *const gm_tpl52cv2e94esne_s[] = {NULL};
const gm_spec *const gm_tpl55mhnmub0ffl_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl5677p7i476ao_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl59iq1fkasntv_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl59lqltdr0h0r_s[] = {NULL};
const gm_spec *const gm_tpl5h4mc65ti3jt_s[] = {NULL};
const gm_spec *const gm_tpl5q9oi9aqgs43_s[] = {NULL};
const gm_spec *const gm_tpl63q0okjspir3_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl68oh02lfq7s5_s[] = {NULL, NULL};
const gm_spec *const gm_tpl6o3cbplf6tkv_s[] = {NULL, NULL};
const gm_spec *const gm_tpl6pt2e51nqbtc_s[] = {NULL};
const gm_spec *const gm_tpl6sma3t7grktc_s[] = {&(gm_spec){32, 0, 0, 0, 0, 1, 0u, -1}};
const gm_spec *const gm_tpl6vfpiq020ehi_s[] = {NULL, NULL};
const gm_spec *const gm_tpl7b1ibjg22p4i_s[] = {NULL};
const gm_spec *const gm_tpl7b4l0929mgk1_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl7m3t7r6fqpf7_s[] = {NULL};
const gm_spec *const gm_tpl81nh98hgo1rk_s[] = {NULL};
const gm_spec *const gm_tpl82mi3mv6t0is_s[] = {NULL, NULL};
const gm_spec *const gm_tpl83sl0ca60bu9_s[] = {NULL, NULL};
const gm_spec *const gm_tpl896mu4np77il_s[] = {NULL};
const gm_spec *const gm_tpl8geisveh2vug_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl9cnobsjbh0r2_s[] = {NULL};
const gm_spec *const gm_tpl9ljuo8s7738q_s[] = {NULL};
const gm_spec *const gm_tpl9s09hqjpb581_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl9v7lb7n4a602_s[] = {NULL, NULL};
const gm_spec *const gm_tpla15qb3qedeuc_s[] = {NULL};
const gm_spec *const gm_tplacjkb64s2e83_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplaq7jlj8i0s87_s[] = {NULL};
const gm_spec *const gm_tplav8bdvvt8rem_s[] = {NULL};
const gm_spec *const gm_tplb86t2p96msdt_s[] = {NULL, NULL};
const gm_spec *const gm_tplbbopfj3f21eb_s[] = {&(gm_spec){32, 0, 0, 0, 1, 1, 16u, -1}};
const gm_spec *const gm_tplbdrnrpalngql_s[] = {NULL};
const gm_spec *const gm_tplbjh9dr2llnkb_s[] = {NULL, NULL};
const gm_spec *const gm_tplbmcpcu1c6osb_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplbn5t5stpvru2_s[] = {NULL};
const gm_spec *const gm_tplbndaeg2jut2s_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplbr4481icc4dg_s[] = {NULL, NULL};
const gm_spec *const gm_tplbtqgdimqhkr1_s[] = {NULL, NULL};
const gm_spec *const gm_tplc65rc46hqohp_s[] = {NULL};
const gm_spec *const gm_tplcb1495nujsb7_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplch6j1o92ejeu_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplcte0qqjaa0q0_s[] = {NULL};
const gm_spec *const gm_tplcu4ld9ff7fqv_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpldd3nb0v6hrk4_s[] = {NULL, NULL};
const gm_spec *const gm_tpldhof7u5v5b2c_s[] = {NULL};
const gm_spec *const gm_tpldm28gt81dafq_s[] = {&(gm_spec){32, 0, 0, 0, 1, 2, 2u, -1}};
const gm_spec *const gm_tpldunbbu9dpisn_s[] = {NULL};
const gm_spec *const gm_tple41tg2t64d1i_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tple4upi9cflnq6_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpleo7934k1qvrc_s[] = {NULL, NULL};
const gm_spec *const gm_tpleoabj1u2rb54_s[] = {NULL};
const gm_spec *const gm_tplf28d52hmmd2n_s[] = {NULL};
const gm_spec *const gm_tplf8er2klne616_s[] = {NULL};
const gm_spec *const gm_tplf9q60in6m019_s[] = {NULL, NULL};
const gm_spec *const gm_tplfjua3t6jsoe6_s[] = {NULL};
const gm_spec *const gm_tplft0ecs37svcn_s[] = {NULL, NULL};
const gm_spec *const gm_tplg2qlrjk1sunc_s[] = {NULL};
const gm_spec *const gm_tplg45fl0f0qtll_s[] = {NULL};
const gm_spec *const gm_tplgjqa4ejl8op1_s[] = {NULL};
const gm_spec *const gm_tplhojm4dgu514i_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplhr6emralh8q6_s[] = {NULL};
const gm_spec *const gm_tplhsjoaouq0t9r_s[] = {NULL, NULL};
const gm_spec *const gm_tpli6589k90khul_s[] = {NULL};
const gm_spec *const gm_tpliqpvgtpo05sn_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplivip1s1762gt_s[] = {&(gm_spec){32, 0, 0, 0, 0, 0, 0u, 2}};
const gm_spec *const gm_tplj16n1o03849r_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplj2fkvs2pglcq_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplj4gqj9p0fguq_s[] = {NULL, NULL};
const gm_spec *const gm_tplj7j0vuugbh2u_s[] = {NULL, NULL};
const gm_spec *const gm_tplja7aur1oiv70_s[] = {NULL, NULL};
const gm_spec *const gm_tpljp04bm7luf3o_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpljveker806rc6_s[] = {NULL, NULL};
const gm_spec *const gm_tplk3nkr2eh6don_s[] = {NULL};
const gm_spec *const gm_tplkaran1m5lpqm_s[] = {NULL, NULL};
const gm_spec *const gm_tplkfag0fic60vv_s[] = {NULL};
const gm_spec *const gm_tplkinjhvj7vqlj_s[] = {NULL};
const gm_spec *const gm_tplknfbq49i74sp_s[] = {NULL, NULL};
const gm_spec *const gm_tpllbgi055uoiek_s[] = {NULL, NULL};
const gm_spec *const gm_tpllktp07diubcq_s[] = {NULL, NULL};
const gm_spec *const gm_tplls1lesito750_s[] = {NULL};
const gm_spec *const gm_tpllvdurmh7ms7p_s[] = {NULL};
const gm_spec *const gm_tplm3a458dq976v_s[] = {NULL};
const gm_spec *const gm_tplm3dvc32djhr7_s[] = {NULL};
const gm_spec *const gm_tplmiqlr2bu75gm_s[] = {NULL};
const gm_spec *const gm_tplmo458jpb0n1e_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplmr9p697ovoo7_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpln4t9g9do4qg7_s[] = {NULL, NULL};
const gm_spec *const gm_tpln7ptjfs3pum5_s[] = {NULL};
const gm_spec *const gm_tplnbbj7t6ap7ht_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplngknbnp9i821_s[] = {NULL, NULL};
const gm_spec *const gm_tplnmm43n0jmcod_s[] = {NULL};
const gm_spec *const gm_tploblcdf1g38ca_s[] = {NULL};
const gm_spec *const gm_tplof36cm9vqs8e_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tploj4uaptg6qnk_s[] = {NULL, NULL};
const gm_spec *const gm_tplokvovhsdbec1_s[] = {NULL};
const gm_spec *const gm_tplom6fga2t4kfv_s[] = {NULL};
const gm_spec *const gm_tplop2uhngiv88m_s[] = {NULL};
const gm_spec *const gm_tplp3rnngb19vkd_s[] = {NULL};
const gm_spec *const gm_tplp8bm1idobgcj_s[] = {NULL};
const gm_spec *const gm_tplpj1vfgivuj13_s[] = {NULL};
const gm_spec *const gm_tplq11qqgpg1tv1_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplq11vafeh61qd_s[] = {NULL};
const gm_spec *const gm_tplq7f1db7of7bn_s[] = {NULL};
const gm_spec *const gm_tplqf4sdp4e4jgr_s[] = {NULL};
const gm_spec *const gm_tplqfgvjo31nom3_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplqhkq3ve0gjdj_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplqpi0kdavqkt9_s[] = {NULL, NULL};
const gm_spec *const gm_tplr2r8ntvc497l_s[] = {NULL};
const gm_spec *const gm_tplr56bnbeufpod_s[] = {NULL, NULL};
const gm_spec *const gm_tplr8v2reffjkk5_s[] = {NULL};
const gm_spec *const gm_tplr8vkqgn7raqo_s[] = {NULL, NULL};
const gm_spec *const gm_tplrfd6gt4ivckl_s[] = {NULL, NULL};
const gm_spec *const gm_tplrpouqnnj8vo1_s[] = {NULL};
const gm_spec *const gm_tplrumqd89erlgq_s[] = {NULL, NULL};
const gm_spec *const gm_tplsjsgtuerrig2_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplsjufktgf4o1v_s[] = {NULL};
const gm_spec *const gm_tplt3knh0ehirt7_s[] = {NULL};
const gm_spec *const gm_tplt5ks894658kl_s[] = {NULL};
const gm_spec *const gm_tplu0n2ra1s30o8_s[] = {NULL, NULL};
const gm_spec *const gm_tplu272587ugnvi_s[] = {NULL, NULL};
const gm_spec *const gm_tplu58b6rd4mq28_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplue01enectvb0_s[] = {NULL};
const gm_spec *const gm_tpluuksm24afvp0_s[] = {NULL};
const gm_spec *const gm_tplv05t19d54qoj_s[] = {NULL, NULL};
const gm_spec *const gm_tplv1i7e9gejv6a_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplvf2bf6hftf4i_s[] = {NULL, NULL};
const gm_spec *const gm_tplvftnuchaenfj_s[] = {NULL};
const gm_spec *const gm_tplvs00lnqri3p8_s[] = {NULL, NULL, NULL};
const gm_tmpl gm_tpl005eoei82778 = {1u, gm_tpl005eoei82778_p, gm_tpl005eoei82778_i, gm_tpl005eoei82778_s};
const gm_tmpl gm_tpl0c7sat2t7j6v = {1u, gm_tpl0c7sat2t7j6v_p, gm_tpl0c7sat2t7j6v_i, gm_tpl0c7sat2t7j6v_s};
const gm_tmpl gm_tpl0e2i60vm7gtr = {1u, gm_tpl0e2i60vm7gtr_p, gm_tpl0e2i60vm7gtr_i, gm_tpl0e2i60vm7gtr_s};
const gm_tmpl gm_tpl0euitr9hdia5 = {1u, gm_tpl0euitr9hdia5_p, gm_tpl0euitr9hdia5_i, gm_tpl0euitr9hdia5_s};
const gm_tmpl gm_tpl0jj60jomb08c = {2u, gm_tpl0jj60jomb08c_p, gm_tpl0jj60jomb08c_i, gm_tpl0jj60jomb08c_s};
const gm_tmpl gm_tpl0n7kmejjk8it = {2u, gm_tpl0n7kmejjk8it_p, gm_tpl0n7kmejjk8it_i, gm_tpl0n7kmejjk8it_s};
const gm_tmpl gm_tpl0o2pvt74r1jo = {5u, gm_tpl0o2pvt74r1jo_p, gm_tpl0o2pvt74r1jo_i, gm_tpl0o2pvt74r1jo_s};
const gm_tmpl gm_tpl0q3rsndpu857 = {1u, gm_tpl0q3rsndpu857_p, gm_tpl0q3rsndpu857_i, gm_tpl0q3rsndpu857_s};
const gm_tmpl gm_tpl0v2pofusugn6 = {1u, gm_tpl0v2pofusugn6_p, gm_tpl0v2pofusugn6_i, gm_tpl0v2pofusugn6_s};
const gm_tmpl gm_tpl1063t2ivhtlr = {3u, gm_tpl1063t2ivhtlr_p, gm_tpl1063t2ivhtlr_i, gm_tpl1063t2ivhtlr_s};
const gm_tmpl gm_tpl16petnrgdcd0 = {1u, gm_tpl16petnrgdcd0_p, gm_tpl16petnrgdcd0_i, gm_tpl16petnrgdcd0_s};
const gm_tmpl gm_tpl1f1njss89nj4 = {2u, gm_tpl1f1njss89nj4_p, gm_tpl1f1njss89nj4_i, gm_tpl1f1njss89nj4_s};
const gm_tmpl gm_tpl1na3pd9egd42 = {4u, gm_tpl1na3pd9egd42_p, gm_tpl1na3pd9egd42_i, gm_tpl1na3pd9egd42_s};
const gm_tmpl gm_tpl2r84u6vnc58k = {5u, gm_tpl2r84u6vnc58k_p, gm_tpl2r84u6vnc58k_i, gm_tpl2r84u6vnc58k_s};
const gm_tmpl gm_tpl2u97uspakqd9 = {3u, gm_tpl2u97uspakqd9_p, gm_tpl2u97uspakqd9_i, gm_tpl2u97uspakqd9_s};
const gm_tmpl gm_tpl3ec7hs9olnns = {2u, gm_tpl3ec7hs9olnns_p, gm_tpl3ec7hs9olnns_i, gm_tpl3ec7hs9olnns_s};
const gm_tmpl gm_tpl3fu53qt58qjh = {1u, gm_tpl3fu53qt58qjh_p, gm_tpl3fu53qt58qjh_i, gm_tpl3fu53qt58qjh_s};
const gm_tmpl gm_tpl3jlrgt0cfgj3 = {1u, gm_tpl3jlrgt0cfgj3_p, gm_tpl3jlrgt0cfgj3_i, gm_tpl3jlrgt0cfgj3_s};
const gm_tmpl gm_tpl3lqpj3d2egtb = {2u, gm_tpl3lqpj3d2egtb_p, gm_tpl3lqpj3d2egtb_i, gm_tpl3lqpj3d2egtb_s};
const gm_tmpl gm_tpl43ga74tkr85q = {1u, gm_tpl43ga74tkr85q_p, gm_tpl43ga74tkr85q_i, gm_tpl43ga74tkr85q_s};
const gm_tmpl gm_tpl44cjgoji4tlu = {1u, gm_tpl44cjgoji4tlu_p, gm_tpl44cjgoji4tlu_i, gm_tpl44cjgoji4tlu_s};
const gm_tmpl gm_tpl4c2mfb3cngak = {1u, gm_tpl4c2mfb3cngak_p, gm_tpl4c2mfb3cngak_i, gm_tpl4c2mfb3cngak_s};
const gm_tmpl gm_tpl4da5g6o10ghc = {1u, gm_tpl4da5g6o10ghc_p, gm_tpl4da5g6o10ghc_i, gm_tpl4da5g6o10ghc_s};
const gm_tmpl gm_tpl4egrmgrt7crq = {2u, gm_tpl4egrmgrt7crq_p, gm_tpl4egrmgrt7crq_i, gm_tpl4egrmgrt7crq_s};
const gm_tmpl gm_tpl4ibp8q7a1cpp = {4u, gm_tpl4ibp8q7a1cpp_p, gm_tpl4ibp8q7a1cpp_i, gm_tpl4ibp8q7a1cpp_s};
const gm_tmpl gm_tpl4ivrecg9ncdu = {2u, gm_tpl4ivrecg9ncdu_p, gm_tpl4ivrecg9ncdu_i, gm_tpl4ivrecg9ncdu_s};
const gm_tmpl gm_tpl4mhnbmvg0r80 = {1u, gm_tpl4mhnbmvg0r80_p, gm_tpl4mhnbmvg0r80_i, gm_tpl4mhnbmvg0r80_s};
const gm_tmpl gm_tpl4npct6bth1c7 = {1u, gm_tpl4npct6bth1c7_p, gm_tpl4npct6bth1c7_i, gm_tpl4npct6bth1c7_s};
const gm_tmpl gm_tpl5536lp5da6eq = {4u, gm_tpl5536lp5da6eq_p, gm_tpl5536lp5da6eq_i, gm_tpl5536lp5da6eq_s};
const gm_tmpl gm_tpl55mhnmub0ffl = {3u, gm_tpl55mhnmub0ffl_p, gm_tpl55mhnmub0ffl_i, gm_tpl55mhnmub0ffl_s};
const gm_tmpl gm_tpl59lqltdr0h0r = {1u, gm_tpl59lqltdr0h0r_p, gm_tpl59lqltdr0h0r_i, gm_tpl59lqltdr0h0r_s};
const gm_tmpl gm_tpl5c6n9e2iidjc = {3u, gm_tpl5c6n9e2iidjc_p, gm_tpl5c6n9e2iidjc_i, gm_tpl5c6n9e2iidjc_s};
const gm_tmpl gm_tpl5t4mm96lhl1f = {2u, gm_tpl5t4mm96lhl1f_p, gm_tpl5t4mm96lhl1f_i, gm_tpl5t4mm96lhl1f_s};
const gm_tmpl gm_tpl5u1243j7rbdp = {4u, gm_tpl5u1243j7rbdp_p, gm_tpl5u1243j7rbdp_i, gm_tpl5u1243j7rbdp_s};
const gm_tmpl gm_tpl61lhai9t1j0r = {1u, gm_tpl61lhai9t1j0r_p, gm_tpl61lhai9t1j0r_i, gm_tpl61lhai9t1j0r_s};
const gm_tmpl gm_tpl6fas3mugop2g = {1u, gm_tpl6fas3mugop2g_p, gm_tpl6fas3mugop2g_i, gm_tpl6fas3mugop2g_s};
const gm_tmpl gm_tpl6gp425a13qgr = {2u, gm_tpl6gp425a13qgr_p, gm_tpl6gp425a13qgr_i, gm_tpl6gp425a13qgr_s};
const gm_tmpl gm_tpl6pohii1e8pbg = {5u, gm_tpl6pohii1e8pbg_p, gm_tpl6pohii1e8pbg_i, gm_tpl6pohii1e8pbg_s};
const gm_tmpl gm_tpl6puhq0j0f4ro = {1u, gm_tpl6puhq0j0f4ro_p, gm_tpl6puhq0j0f4ro_i, gm_tpl6puhq0j0f4ro_s};
const gm_tmpl gm_tpl6s7ufou2uts6 = {1u, gm_tpl6s7ufou2uts6_p, gm_tpl6s7ufou2uts6_i, gm_tpl6s7ufou2uts6_s};
const gm_tmpl gm_tpl726l5jbs5bmh = {1u, gm_tpl726l5jbs5bmh_p, gm_tpl726l5jbs5bmh_i, gm_tpl726l5jbs5bmh_s};
const gm_tmpl gm_tpl737bm31hf71o = {3u, gm_tpl737bm31hf71o_p, gm_tpl737bm31hf71o_i, gm_tpl737bm31hf71o_s};
const gm_tmpl gm_tpl73dfrd33duqe = {1u, gm_tpl73dfrd33duqe_p, gm_tpl73dfrd33duqe_i, gm_tpl73dfrd33duqe_s};
const gm_tmpl gm_tpl7apsnqatih57 = {1u, gm_tpl7apsnqatih57_p, gm_tpl7apsnqatih57_i, gm_tpl7apsnqatih57_s};
const gm_tmpl gm_tpl7b4l0929mgk1 = {3u, gm_tpl7b4l0929mgk1_p, gm_tpl7b4l0929mgk1_i, gm_tpl7b4l0929mgk1_s};
const gm_tmpl gm_tpl7gc0eivell79 = {7u, gm_tpl7gc0eivell79_p, gm_tpl7gc0eivell79_i, gm_tpl7gc0eivell79_s};
const gm_tmpl gm_tpl7q5nkhpklqbs = {2u, gm_tpl7q5nkhpklqbs_p, gm_tpl7q5nkhpklqbs_i, gm_tpl7q5nkhpklqbs_s};
const gm_tmpl gm_tpl810t9tkid6i2 = {1u, gm_tpl810t9tkid6i2_p, gm_tpl810t9tkid6i2_i, gm_tpl810t9tkid6i2_s};
const gm_tmpl gm_tpl85p2q6ermgga = {1u, gm_tpl85p2q6ermgga_p, gm_tpl85p2q6ermgga_i, gm_tpl85p2q6ermgga_s};
const gm_tmpl gm_tpl98as72l6ukas = {2u, gm_tpl98as72l6ukas_p, gm_tpl98as72l6ukas_i, gm_tpl98as72l6ukas_s};
const gm_tmpl gm_tpl9900stiqclaj = {1u, gm_tpl9900stiqclaj_p, gm_tpl9900stiqclaj_i, gm_tpl9900stiqclaj_s};
const gm_tmpl gm_tpl9e7ektlc1vje = {2u, gm_tpl9e7ektlc1vje_p, gm_tpl9e7ektlc1vje_i, gm_tpl9e7ektlc1vje_s};
const gm_tmpl gm_tpl9qc0voknsp7g = {1u, gm_tpl9qc0voknsp7g_p, gm_tpl9qc0voknsp7g_i, gm_tpl9qc0voknsp7g_s};
const gm_tmpl gm_tpl9vu8tqcv1d9s = {2u, gm_tpl9vu8tqcv1d9s_p, gm_tpl9vu8tqcv1d9s_i, gm_tpl9vu8tqcv1d9s_s};
const gm_tmpl gm_tpla2agpt5tr41d = {9u, gm_tpla2agpt5tr41d_p, gm_tpla2agpt5tr41d_i, gm_tpla2agpt5tr41d_s};
const gm_tmpl gm_tpla5rqmr49dnnk = {4u, gm_tpla5rqmr49dnnk_p, gm_tpla5rqmr49dnnk_i, gm_tpla5rqmr49dnnk_s};
const gm_tmpl gm_tpla6b7o385jo3o = {1u, gm_tpla6b7o385jo3o_p, gm_tpla6b7o385jo3o_i, gm_tpla6b7o385jo3o_s};
const gm_tmpl gm_tpla6rojfclgc54 = {1u, gm_tpla6rojfclgc54_p, gm_tpla6rojfclgc54_i, gm_tpla6rojfclgc54_s};
const gm_tmpl gm_tpla8nvlakostko = {1u, gm_tpla8nvlakostko_p, gm_tpla8nvlakostko_i, gm_tpla8nvlakostko_s};
const gm_tmpl gm_tplae6k9mv0s1dm = {2u, gm_tplae6k9mv0s1dm_p, gm_tplae6k9mv0s1dm_i, gm_tplae6k9mv0s1dm_s};
const gm_tmpl gm_tplb2gsdj8iioqj = {2u, gm_tplb2gsdj8iioqj_p, gm_tplb2gsdj8iioqj_i, gm_tplb2gsdj8iioqj_s};
const gm_tmpl gm_tplbeuo81m3df3c = {1u, gm_tplbeuo81m3df3c_p, gm_tplbeuo81m3df3c_i, gm_tplbeuo81m3df3c_s};
const gm_tmpl gm_tplbmf4neusqbo5 = {3u, gm_tplbmf4neusqbo5_p, gm_tplbmf4neusqbo5_i, gm_tplbmf4neusqbo5_s};
const gm_tmpl gm_tplbo9m7g1k1pso = {2u, gm_tplbo9m7g1k1pso_p, gm_tplbo9m7g1k1pso_i, gm_tplbo9m7g1k1pso_s};
const gm_tmpl gm_tplc5cre0uqposd = {2u, gm_tplc5cre0uqposd_p, gm_tplc5cre0uqposd_i, gm_tplc5cre0uqposd_s};
const gm_tmpl gm_tplc8t6jcht87o4 = {2u, gm_tplc8t6jcht87o4_p, gm_tplc8t6jcht87o4_i, gm_tplc8t6jcht87o4_s};
const gm_tmpl gm_tplc9e3pb6cfpe5 = {2u, gm_tplc9e3pb6cfpe5_p, gm_tplc9e3pb6cfpe5_i, gm_tplc9e3pb6cfpe5_s};
const gm_tmpl gm_tplcds7lgoqlsvc = {5u, gm_tplcds7lgoqlsvc_p, gm_tplcds7lgoqlsvc_i, gm_tplcds7lgoqlsvc_s};
const gm_tmpl gm_tplcilp3mvhfo4n = {1u, gm_tplcilp3mvhfo4n_p, gm_tplcilp3mvhfo4n_i, gm_tplcilp3mvhfo4n_s};
const gm_tmpl gm_tplck4jpb6nd99p = {1u, gm_tplck4jpb6nd99p_p, gm_tplck4jpb6nd99p_i, gm_tplck4jpb6nd99p_s};
const gm_tmpl gm_tplcs4vcik4uqk1 = {2u, gm_tplcs4vcik4uqk1_p, gm_tplcs4vcik4uqk1_i, gm_tplcs4vcik4uqk1_s};
const gm_tmpl gm_tplcu4ld9ff7fqv = {5u, gm_tplcu4ld9ff7fqv_p, gm_tplcu4ld9ff7fqv_i, gm_tplcu4ld9ff7fqv_s};
const gm_tmpl gm_tplcum50jbi7oqd = {4u, gm_tplcum50jbi7oqd_p, gm_tplcum50jbi7oqd_i, gm_tplcum50jbi7oqd_s};
const gm_tmpl gm_tpld1ficc6ikf1e = {1u, gm_tpld1ficc6ikf1e_p, gm_tpld1ficc6ikf1e_i, gm_tpld1ficc6ikf1e_s};
const gm_tmpl gm_tpldd3nb0v6hrk4 = {2u, gm_tpldd3nb0v6hrk4_p, gm_tpldd3nb0v6hrk4_i, gm_tpldd3nb0v6hrk4_s};
const gm_tmpl gm_tpldmf341p6a4v3 = {6u, gm_tpldmf341p6a4v3_p, gm_tpldmf341p6a4v3_i, gm_tpldmf341p6a4v3_s};
const gm_tmpl gm_tpldp3bk13rlc44 = {1u, gm_tpldp3bk13rlc44_p, gm_tpldp3bk13rlc44_i, gm_tpldp3bk13rlc44_s};
const gm_tmpl gm_tpldvh3e1jcen1u = {2u, gm_tpldvh3e1jcen1u_p, gm_tpldvh3e1jcen1u_i, gm_tpldvh3e1jcen1u_s};
const gm_tmpl gm_tple63p32c9sech = {1u, gm_tple63p32c9sech_p, gm_tple63p32c9sech_i, gm_tple63p32c9sech_s};
const gm_tmpl gm_tple7i0r0sg6sjs = {1u, gm_tple7i0r0sg6sjs_p, gm_tple7i0r0sg6sjs_i, gm_tple7i0r0sg6sjs_s};
const gm_tmpl gm_tpled61een8fpfm = {1u, gm_tpled61een8fpfm_p, gm_tpled61een8fpfm_i, gm_tpled61een8fpfm_s};
const gm_tmpl gm_tpleg5u95laqcd0 = {3u, gm_tpleg5u95laqcd0_p, gm_tpleg5u95laqcd0_i, gm_tpleg5u95laqcd0_s};
const gm_tmpl gm_tplf1r4lr6ofdql = {2u, gm_tplf1r4lr6ofdql_p, gm_tplf1r4lr6ofdql_i, gm_tplf1r4lr6ofdql_s};
const gm_tmpl gm_tplfkugp8hqqhvu = {3u, gm_tplfkugp8hqqhvu_p, gm_tplfkugp8hqqhvu_i, gm_tplfkugp8hqqhvu_s};
const gm_tmpl gm_tplg0rms0t7302m = {1u, gm_tplg0rms0t7302m_p, gm_tplg0rms0t7302m_i, gm_tplg0rms0t7302m_s};
const gm_tmpl gm_tplg45fl0f0qtll = {1u, gm_tplg45fl0f0qtll_p, gm_tplg45fl0f0qtll_i, gm_tplg45fl0f0qtll_s};
const gm_tmpl gm_tplg45jfs21ci2c = {1u, gm_tplg45jfs21ci2c_p, gm_tplg45jfs21ci2c_i, gm_tplg45jfs21ci2c_s};
const gm_tmpl gm_tplgemvjdfjljaa = {2u, gm_tplgemvjdfjljaa_p, gm_tplgemvjdfjljaa_i, gm_tplgemvjdfjljaa_s};
const gm_tmpl gm_tplgi2upbkvrmlf = {7u, gm_tplgi2upbkvrmlf_p, gm_tplgi2upbkvrmlf_i, gm_tplgi2upbkvrmlf_s};
const gm_tmpl gm_tplgqohfqetaph7 = {1u, gm_tplgqohfqetaph7_p, gm_tplgqohfqetaph7_i, gm_tplgqohfqetaph7_s};
const gm_tmpl gm_tplh2em7r1dmffm = {1u, gm_tplh2em7r1dmffm_p, gm_tplh2em7r1dmffm_i, gm_tplh2em7r1dmffm_s};
const gm_tmpl gm_tplh78gsuiavvas = {1u, gm_tplh78gsuiavvas_p, gm_tplh78gsuiavvas_i, gm_tplh78gsuiavvas_s};
const gm_tmpl gm_tplhatoh83mi4is = {1u, gm_tplhatoh83mi4is_p, gm_tplhatoh83mi4is_i, gm_tplhatoh83mi4is_s};
const gm_tmpl gm_tplhdb29uo8rm6j = {2u, gm_tplhdb29uo8rm6j_p, gm_tplhdb29uo8rm6j_i, gm_tplhdb29uo8rm6j_s};
const gm_tmpl gm_tplhiqpct20jd67 = {1u, gm_tplhiqpct20jd67_p, gm_tplhiqpct20jd67_i, gm_tplhiqpct20jd67_s};
const gm_tmpl gm_tplhl4q6p2b5f92 = {1u, gm_tplhl4q6p2b5f92_p, gm_tplhl4q6p2b5f92_i, gm_tplhl4q6p2b5f92_s};
const gm_tmpl gm_tplhr6emralh8q6 = {1u, gm_tplhr6emralh8q6_p, gm_tplhr6emralh8q6_i, gm_tplhr6emralh8q6_s};
const gm_tmpl gm_tpli5qk7ba3cmgh = {3u, gm_tpli5qk7ba3cmgh_p, gm_tpli5qk7ba3cmgh_i, gm_tpli5qk7ba3cmgh_s};
const gm_tmpl gm_tpliq8p2spcvq06 = {2u, gm_tpliq8p2spcvq06_p, gm_tpliq8p2spcvq06_i, gm_tpliq8p2spcvq06_s};
const gm_tmpl gm_tpliqi7pna59a9o = {1u, gm_tpliqi7pna59a9o_p, gm_tpliqi7pna59a9o_i, gm_tpliqi7pna59a9o_s};
const gm_tmpl gm_tpliqop9b6n8puu = {1u, gm_tpliqop9b6n8puu_p, gm_tpliqop9b6n8puu_i, gm_tpliqop9b6n8puu_s};
const gm_tmpl gm_tpljd9codq72bc9 = {1u, gm_tpljd9codq72bc9_p, gm_tpljd9codq72bc9_i, gm_tpljd9codq72bc9_s};
const gm_tmpl gm_tplkd4irlmplk3e = {2u, gm_tplkd4irlmplk3e_p, gm_tplkd4irlmplk3e_i, gm_tplkd4irlmplk3e_s};
const gm_tmpl gm_tplkodpfg3ik1kh = {1u, gm_tplkodpfg3ik1kh_p, gm_tplkodpfg3ik1kh_i, gm_tplkodpfg3ik1kh_s};
const gm_tmpl gm_tplkqsnkpnsqknj = {1u, gm_tplkqsnkpnsqknj_p, gm_tplkqsnkpnsqknj_i, gm_tplkqsnkpnsqknj_s};
const gm_tmpl gm_tplksrq9kcn68vt = {1u, gm_tplksrq9kcn68vt_p, gm_tplksrq9kcn68vt_i, gm_tplksrq9kcn68vt_s};
const gm_tmpl gm_tpllbu1ke0v3v7a = {2u, gm_tpllbu1ke0v3v7a_p, gm_tpllbu1ke0v3v7a_i, gm_tpllbu1ke0v3v7a_s};
const gm_tmpl gm_tpllf7nufk7lvkm = {2u, gm_tpllf7nufk7lvkm_p, gm_tpllf7nufk7lvkm_i, gm_tpllf7nufk7lvkm_s};
const gm_tmpl gm_tplli6rlvq5vnvb = {3u, gm_tplli6rlvq5vnvb_p, gm_tplli6rlvq5vnvb_i, gm_tplli6rlvq5vnvb_s};
const gm_tmpl gm_tpllij295ucsdin = {2u, gm_tpllij295ucsdin_p, gm_tpllij295ucsdin_i, gm_tpllij295ucsdin_s};
const gm_tmpl gm_tplm2m182mt5ljj = {1u, gm_tplm2m182mt5ljj_p, gm_tplm2m182mt5ljj_i, gm_tplm2m182mt5ljj_s};
const gm_tmpl gm_tplmnlel5aohei6 = {1u, gm_tplmnlel5aohei6_p, gm_tplmnlel5aohei6_i, gm_tplmnlel5aohei6_s};
const gm_tmpl gm_tplmqflu0tp0eas = {1u, gm_tplmqflu0tp0eas_p, gm_tplmqflu0tp0eas_i, gm_tplmqflu0tp0eas_s};
const gm_tmpl gm_tpln2j7s58m8uan = {5u, gm_tpln2j7s58m8uan_p, gm_tpln2j7s58m8uan_i, gm_tpln2j7s58m8uan_s};
const gm_tmpl gm_tpln38mjgenps81 = {2u, gm_tpln38mjgenps81_p, gm_tpln38mjgenps81_i, gm_tpln38mjgenps81_s};
const gm_tmpl gm_tpln3oiikkmeckc = {3u, gm_tpln3oiikkmeckc_p, gm_tpln3oiikkmeckc_i, gm_tpln3oiikkmeckc_s};
const gm_tmpl gm_tplncqge1lihp58 = {2u, gm_tplncqge1lihp58_p, gm_tplncqge1lihp58_i, gm_tplncqge1lihp58_s};
const gm_tmpl gm_tplng9oodjda6bg = {3u, gm_tplng9oodjda6bg_p, gm_tplng9oodjda6bg_i, gm_tplng9oodjda6bg_s};
const gm_tmpl gm_tplngknbnp9i821 = {2u, gm_tplngknbnp9i821_p, gm_tplngknbnp9i821_i, gm_tplngknbnp9i821_s};
const gm_tmpl gm_tplnrt3ito76b2v = {1u, gm_tplnrt3ito76b2v_p, gm_tplnrt3ito76b2v_i, gm_tplnrt3ito76b2v_s};
const gm_tmpl gm_tplo2tal1e749if = {3u, gm_tplo2tal1e749if_p, gm_tplo2tal1e749if_i, gm_tplo2tal1e749if_s};
const gm_tmpl gm_tplof36cm9vqs8e = {8u, gm_tplof36cm9vqs8e_p, gm_tplof36cm9vqs8e_i, gm_tplof36cm9vqs8e_s};
const gm_tmpl gm_tplok9pv33vcsg0 = {1u, gm_tplok9pv33vcsg0_p, gm_tplok9pv33vcsg0_i, gm_tplok9pv33vcsg0_s};
const gm_tmpl gm_tplokvovhsdbec1 = {1u, gm_tplokvovhsdbec1_p, gm_tplokvovhsdbec1_i, gm_tplokvovhsdbec1_s};
const gm_tmpl gm_tplolonhuuitsj2 = {1u, gm_tplolonhuuitsj2_p, gm_tplolonhuuitsj2_i, gm_tplolonhuuitsj2_s};
const gm_tmpl gm_tplooqfb0umhrq0 = {4u, gm_tplooqfb0umhrq0_p, gm_tplooqfb0umhrq0_i, gm_tplooqfb0umhrq0_s};
const gm_tmpl gm_tplos649kqnf7fi = {2u, gm_tplos649kqnf7fi_p, gm_tplos649kqnf7fi_i, gm_tplos649kqnf7fi_s};
const gm_tmpl gm_tplp3l2s17nqpoi = {1u, gm_tplp3l2s17nqpoi_p, gm_tplp3l2s17nqpoi_i, gm_tplp3l2s17nqpoi_s};
const gm_tmpl gm_tplpdqokb3gljs2 = {4u, gm_tplpdqokb3gljs2_p, gm_tplpdqokb3gljs2_i, gm_tplpdqokb3gljs2_s};
const gm_tmpl gm_tplpf7ckn15kjth = {1u, gm_tplpf7ckn15kjth_p, gm_tplpf7ckn15kjth_i, gm_tplpf7ckn15kjth_s};
const gm_tmpl gm_tplq0gioeoiukeh = {2u, gm_tplq0gioeoiukeh_p, gm_tplq0gioeoiukeh_i, gm_tplq0gioeoiukeh_s};
const gm_tmpl gm_tplq0mvos8lisnf = {1u, gm_tplq0mvos8lisnf_p, gm_tplq0mvos8lisnf_i, gm_tplq0mvos8lisnf_s};
const gm_tmpl gm_tplq75gqr5tvlmd = {2u, gm_tplq75gqr5tvlmd_p, gm_tplq75gqr5tvlmd_i, gm_tplq75gqr5tvlmd_s};
const gm_tmpl gm_tplqf4sdp4e4jgr = {1u, gm_tplqf4sdp4e4jgr_p, gm_tplqf4sdp4e4jgr_i, gm_tplqf4sdp4e4jgr_s};
const gm_tmpl gm_tplqjo10upi8bs6 = {1u, gm_tplqjo10upi8bs6_p, gm_tplqjo10upi8bs6_i, gm_tplqjo10upi8bs6_s};
const gm_tmpl gm_tplqrbhvccemc9k = {1u, gm_tplqrbhvccemc9k_p, gm_tplqrbhvccemc9k_i, gm_tplqrbhvccemc9k_s};
const gm_tmpl gm_tplrbicm1oan2em = {1u, gm_tplrbicm1oan2em_p, gm_tplrbicm1oan2em_i, gm_tplrbicm1oan2em_s};
const gm_tmpl gm_tplrd5hip684e7e = {1u, gm_tplrd5hip684e7e_p, gm_tplrd5hip684e7e_i, gm_tplrd5hip684e7e_s};
const gm_tmpl gm_tplrffp652tkgo2 = {4u, gm_tplrffp652tkgo2_p, gm_tplrffp652tkgo2_i, gm_tplrffp652tkgo2_s};
const gm_tmpl gm_tplrhbup8oj2moh = {1u, gm_tplrhbup8oj2moh_p, gm_tplrhbup8oj2moh_i, gm_tplrhbup8oj2moh_s};
const gm_tmpl gm_tplrtgv8em132rl = {2u, gm_tplrtgv8em132rl_p, gm_tplrtgv8em132rl_i, gm_tplrtgv8em132rl_s};
const gm_tmpl gm_tpls3bkia55iqee = {1u, gm_tpls3bkia55iqee_p, gm_tpls3bkia55iqee_i, gm_tpls3bkia55iqee_s};
const gm_tmpl gm_tpls5bjfpqmr7e0 = {1u, gm_tpls5bjfpqmr7e0_p, gm_tpls5bjfpqmr7e0_i, gm_tpls5bjfpqmr7e0_s};
const gm_tmpl gm_tpls6mepptmrufb = {6u, gm_tpls6mepptmrufb_p, gm_tpls6mepptmrufb_i, gm_tpls6mepptmrufb_s};
const gm_tmpl gm_tpls85ptecv5rkj = {1u, gm_tpls85ptecv5rkj_p, gm_tpls85ptecv5rkj_i, gm_tpls85ptecv5rkj_s};
const gm_tmpl gm_tplsns868vihk0u = {4u, gm_tplsns868vihk0u_p, gm_tplsns868vihk0u_i, gm_tplsns868vihk0u_s};
const gm_tmpl gm_tplsrr2cfplv9ff = {1u, gm_tplsrr2cfplv9ff_p, gm_tplsrr2cfplv9ff_i, gm_tplsrr2cfplv9ff_s};
const gm_tmpl gm_tplt320ru9bfpdd = {1u, gm_tplt320ru9bfpdd_p, gm_tplt320ru9bfpdd_i, gm_tplt320ru9bfpdd_s};
const gm_tmpl gm_tpltktipp7m43tk = {3u, gm_tpltktipp7m43tk_p, gm_tpltktipp7m43tk_i, gm_tpltktipp7m43tk_s};
const gm_tmpl gm_tpltue438lnncbq = {1u, gm_tpltue438lnncbq_p, gm_tpltue438lnncbq_i, gm_tpltue438lnncbq_s};
const gm_tmpl gm_tplu7oi9kuo0adg = {1u, gm_tplu7oi9kuo0adg_p, gm_tplu7oi9kuo0adg_i, gm_tplu7oi9kuo0adg_s};
const gm_tmpl gm_tplua69gir871ue = {1u, gm_tplua69gir871ue_p, gm_tplua69gir871ue_i, gm_tplua69gir871ue_s};
const gm_tmpl gm_tplueje3nombrfc = {4u, gm_tplueje3nombrfc_p, gm_tplueje3nombrfc_i, gm_tplueje3nombrfc_s};
const gm_tmpl gm_tpluttgpct24aib = {1u, gm_tpluttgpct24aib_p, gm_tpluttgpct24aib_i, gm_tpluttgpct24aib_s};
const gm_tmpl gm_tpluuts50bm11md = {1u, gm_tpluuts50bm11md_p, gm_tpluuts50bm11md_i, gm_tpluuts50bm11md_s};
const gm_tmpl gm_tplvbcfr0k6nmhv = {2u, gm_tplvbcfr0k6nmhv_p, gm_tplvbcfr0k6nmhv_i, gm_tplvbcfr0k6nmhv_s};
const gm_tmpl gm_tplvk1pmcp9tr4p = {1u, gm_tplvk1pmcp9tr4p_p, gm_tplvk1pmcp9tr4p_i, gm_tplvk1pmcp9tr4p_s};
const gm_tmpl gm_tplvkpfj3qq0aig = {1u, gm_tplvkpfj3qq0aig_p, gm_tplvkpfj3qq0aig_i, gm_tplvkpfj3qq0aig_s};
const gm_tmpl gm_tplvqtc1muq8317 = {2u, gm_tplvqtc1muq8317_p, gm_tplvqtc1muq8317_i, gm_tplvqtc1muq8317_s};
const gm_tmpl gm_tplvr86go2496c7 = {1u, gm_tplvr86go2496c7_p, gm_tplvr86go2496c7_i, gm_tplvr86go2496c7_s};
const gm_tmpl_piece gm_tpl028d8ncdt3eq_p[] = {{gm_s87cn2r2lvr9o, 10}, {gm_sg5gdnrith2i6, 2}, {gm_sjcm18p35o9rq, 3}, {gm_smu4n91ve4e0v, 3}};
const gm_tmpl_piece gm_tpl05osb04qe3ad_p[] = {{gm_s7hkl5mqa15gm, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl0cgce8migcnp_p[] = {{gm_s0j5c49gnifu8, 17}, {gm_sld9l7nonn4o9, 16}};
const gm_tmpl_piece gm_tpl0e782j7cr191_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s9bggu8oepdvs, 18}, {gm_s3e9133b3pasn, 2}, {gm_s0t5omnh472sf, 20}};
const gm_tmpl_piece gm_tpl0hnhi2vu03lm_p[] = {{gm_s2u5posfkbgnq, 1}, {gm_s39mljh669qgl, 1}, {gm_sajhum9b4nr96, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl0sb47rg6hcij_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s9b81q4kouna6, 10}, {gm_s8pvtaofn65p9, 28}, {gm_sc24a25pi012e, 7}, {gm_snukl6jqep6jf, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl0tr163o4bba1_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s33h2lce46bnm, 8}, {gm_slvu7caka1qb7, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl13591hp4g6qh_p[] = {{gm_snhkhrbd8tjtf, 44}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl14n6ndgi62j1_p[] = {{gm_snps96dj7ecq0, 16}, {gm_s8abg3vemofr6, 3}, {gm_s4v8j7s5sr5c1, 65}};
const gm_tmpl_piece gm_tpl1u8koiam5nmo_p[] = {{gm_s88lqrfvhc8i3, 45}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl21lvst2ss96k_p[] = {{gm_sscvos19u8jd8, 23}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl265m7jpg5oed_p[] = {{gm_sfi2ha42r1nr2, 1}, {gm_stabrbc330nqe, 17}};
const gm_tmpl_piece gm_tpl2arnv1ofugei_p[] = {{gm_s04a35h53le03, 42}, {gm_stapduvfaru1r, 67}};
const gm_tmpl_piece gm_tpl2re1r0fre48m_p[] = {{gm_sdt2alvv2h6jh, 47}, {gm_s72l6okdj2d3g, 94}};
const gm_tmpl_piece gm_tpl30bsqpfobjg8_p[] = {{gm_s7rk1k9jrjscv, 80}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl3sv6aqbksrr5_p[] = {{gm_s73vhpsrl3o41, 30}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl3tcah2c39gjk_p[] = {{gm_sthtklncdroln, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl3vt9nasckl6p_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sn3osb5mv0jn7, 27}, {gm_s0lfqktv89fgs, 60}};
const gm_tmpl_piece gm_tpl4561ar79q0c0_p[] = {{gm_s3ndmfc1bk22f, 22}, {gm_snvn4jaklkik3, 64}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tpl4nfbp2ikscbk_p[] = {{gm_smd171q6j6al8, 19}, {gm_s5m9qimbv7e8k, 2}};
const gm_tmpl_piece gm_tpl5i3t8j31ai9t_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sg07f6nomsq9e, 4}};
const gm_tmpl_piece gm_tpl5uqj3jbiq5f0_p[] = {{gm_sg5gdnrith2i6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl6bjoajp2fh2n_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_ss34ilcmun9p0, 18}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sb281auin9fds, 19}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sq12h87ngj5nl, 8}};
const gm_tmpl_piece gm_tpl6lldue1mm65c_p[] = {{gm_soo0b43e4t7sn, 11}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl6r9reg6pnruq_p[] = {{gm_squv1ktk9abst, 40}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl6rgl0akrj87c_p[] = {{gm_sqk8phuvunvgk, 55}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl6skdtj6qlkmd_p[] = {{gm_s1tqe3mtj6vb1, 7}, {gm_scrq475mutg06, 3}};
const gm_tmpl_piece gm_tpl6tnfk0d9dl8e_p[] = {{gm_sihb3eljrjar6, 15}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl7apsnqatih57_p[] = {{gm_sko695loms78h, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl7b2kb2ainpff_p[] = {{gm_sm55k23067j17, 15}, {gm_s24s9g8r9gc0v, 6}, {gm_s23t712hkqlmp, 4}, {gm_s3brf0f9sa1j7, 25}, {gm_sub7l8h1sjc33, 11}, {gm_s39mljh669qgl, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl81nh98hgo1rk_p[] = {{gm_secrjke11f3ph, 12}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tpl82nt5tav1er7_p[] = {{gm_sbe2lidu87fed, 60}, {gm_sb5b70djeqhg8, 15}};
const gm_tmpl_piece gm_tpl8nmc259qeh4g_p[] = {{gm_srvl2rg1hpk9a, 15}, {gm_s0n03nrf296lf, 32}, {gm_s4rugtmn8jarn, 56}};
const gm_tmpl_piece gm_tpl8nqn0hncnfd4_p[] = {{gm_s02aodrl2fpra, 11}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl8pvdc7qbgge6_p[] = {{gm_snk5sdi9p8rv7, 4}, {gm_sm5be4659ulci, 1}};
const gm_tmpl_piece gm_tpl9225uv77leci_p[] = {{gm_s1bpuqd44lur7, 6}, {gm_su2ndlglvt2c0, 10}};
const gm_tmpl_piece gm_tpl9bim66fl3b37_p[] = {{gm_sono5n5lrjd7h, 9}, {gm_sao4mumvadoct, 3}, {gm_sr8m5cvuum3fb, 4}};
const gm_tmpl_piece gm_tpl9p5406jtlms7_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sgchj7ubg6umm, 19}};
const gm_tmpl_piece gm_tpla843kfhqtvit_p[] = {{gm_sf4ahu9mfer7v, 4}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplaqje7ooa5hcl_p[] = {{gm_s5c0ruf0vg8mu, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplau4cbc1piuvn_p[] = {{gm_s33fm62gcdbhu, 10}, {gm_sisp52otedii5, 22}, {gm_sjifgfpiu6k52, 5}, {gm_sejtof4qcrkoq, 7}};
const gm_tmpl_piece gm_tplb8kabsvo7ffq_p[] = {{gm_s2amdbjqrjj0r, 18}, {gm_sh1bhfq1aiqkg, 5}};
const gm_tmpl_piece gm_tplbmcpcu1c6osb_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_sjfdnh735o7f8, 4}, {gm_srv4dcfccuset, 2}, {gm_s3p0rbs9hc3lg, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplbo9rmalpf2vj_p[] = {{gm_s7h5sk98p4bgn, 16}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sjcm18p35o9rq, 3}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplbpcqejou2sao_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_shvak64vhokft, 25}, {gm_so514oj5nbhcu, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplbqqnfekph537_p[] = {{gm_stt0il17c6uj9, 16}, {gm_s4fi69869ooj8, 27}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplcein5d5pq2cs_p[] = {{gm_sodgjk6pvm3b4, 20}, {gm_s5el4r6boe881, 13}, {gm_smdjnv4d2cfrh, 30}};
const gm_tmpl_piece gm_tplch6j1o92ejeu_p[] = {{gm_s5p8g37lm2sjo, 14}, {gm_st9mtka6mhfd9, 28}, {gm_sg5gdnrith2i6, 2}, {gm_sn0ug6ammghf0, 7}, {gm_sk6svdt0s2mvm, 6}};
const gm_tmpl_piece gm_tplcmg4ao6sfu3m_p[] = {{gm_sehe453la4gnj, 8}, {gm_s02rj6blh1at1, 4}};
const gm_tmpl_piece gm_tpldff5gvnhne6f_p[] = {{gm_s0qbjm15aot6s, 10}, {gm_sg5gdnrith2i6, 2}, {gm_shrelr880pj0m, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpldn0f5pu1hnuj_p[] = {{gm_sp1c4mkcjhl22, 18}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpldqconulnsb88_p[] = {{gm_sauf6ibu7mnba, 4}, {gm_s3e9133b3pasn, 2}, {gm_se8us8vie9a8a, 36}, {gm_si2ih874n1gou, 9}};
const gm_tmpl_piece gm_tpldqrk6ll2jb23_p[] = {{gm_svl4l2v56ma30, 7}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpldu1003b7br77_p[] = {{gm_semhbv8seph85, 20}, {gm_sspbbn4skfqau, 7}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tple83f280583pu_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_s8n08u0jdt15m, 13}, {gm_sg5gdnrith2i6, 2}, {gm_spnr89edksdqp, 3}, {gm_s2g22j1o1t23e, 3}, {gm_se0kk0u6b53ko, 5}};
const gm_tmpl_piece gm_tplec2d6tt24j0q_p[] = {{gm_sio6bogdhis0p, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplegelorakvcn7_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sa71447djt33j, 48}};
const gm_tmpl_piece gm_tplenatqap1hjoj_p[] = {{gm_s3op5s1agh0ju, 34}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplf3c2iulsht2e_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smooaouqmm8dj, 1}};
const gm_tmpl_piece gm_tplf47ic67et8nk_p[] = {{gm_sghbvso9tgr95, 11}, {gm_smsfenuf6tgql, 6}, {gm_s1asl1e1tvb0k, 1}, {gm_subcm6amchfvv, 4}};
const gm_tmpl_piece gm_tplf6770ieb5fa8_p[] = {{gm_sppeomacjvkpm, 6}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplfb2ai3ogr30d_p[] = {{gm_shepuag6qq1sl, 20}, {gm_snie66eoi110n, 21}};
const gm_tmpl_piece gm_tplfft5kohcphn8_p[] = {{gm_som0q53jqvjh3, 4}, {gm_ssn1v6q1cq4so, 2}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tplfg7j0v7js1f7_p[] = {{gm_spg4d1df6jnji, 6}, {gm_sqr1rjjq3dpuh, 16}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplfj93s0hv9u0k_p[] = {{gm_smooaouqmm8dj, 1}, {gm_stoicv7ns2elf, 13}, {gm_sr4qbrk6tlgaa, 0}, {gm_sg5gdnrith2i6, 2}, {gm_ss4337v5p4tj3, 4}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplfo19v5itil8t_p[] = {{gm_ss5q3rrcb010f, 26}, {gm_st5nnur2j246q, 35}, {gm_s9236sqnmc8uc, 8}};
const gm_tmpl_piece gm_tplfsmasr3tgalo_p[] = {{gm_sokpg5qd8r9va, 19}, {gm_sf0p9o7g7fr6l, 6}, {gm_sg398rgmck67b, 3}};
const gm_tmpl_piece gm_tplft0ecs37svcn_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s7mie2m30h1s9, 27}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplg24lfmv0pffq_p[] = {{gm_snaenr23tbgmb, 22}, {gm_s3347hvco05di, 5}, {gm_s4l2s2smm9apo, 20}};
const gm_tmpl_piece gm_tplggs57b0p2or4_p[] = {{gm_st62vtcrpam9i, 16}, {gm_s4hp8mhves75a, 40}};
const gm_tmpl_piece gm_tplgja2nber62dc_p[] = {{gm_smooaouqmm8dj, 1}, {gm_sstr4ffsnqfee, 5}};
const gm_tmpl_piece gm_tplgjqa4ejl8op1_p[] = {{gm_som0q53jqvjh3, 4}, {gm_sbupitjaj376b, 33}};
const gm_tmpl_piece gm_tplgnp9u7qeb3h6_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_shh36vc8p1t4e, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplgr5ke8m2gifs_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_s2urait735ofq, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplgvu725182gad_p[] = {{gm_st87qih3spnnu, 14}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplhgdgs8lv4h7d_p[] = {{gm_s898uefj5c9k6, 27}, {gm_s8abg3vemofr6, 3}, {gm_sq98g0itpb0cn, 18}, {gm_snvncjka7ph6m, 6}, {gm_sc12loraoaq3m, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplhnpn03800fme_p[] = {{gm_shv04g3m44q7n, 16}, {gm_srfobl8913gvl, 2}, {gm_srsqg3jktvvh1, 33}};
const gm_tmpl_piece gm_tplhr052mejl71h_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sm1shkb8cv9r4, 25}, {gm_s0c0b0t3frgo8, 10}};
const gm_tmpl_piece gm_tplhrko1gs9n6tk_p[] = {{gm_s4sak9mcv04d9, 24}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tpli824iv2hf4o6_p[] = {{gm_sam1nkbp8dhs9, 15}, {gm_sjltai3b82h79, 3}, {gm_s7a0708p0cdgv, 37}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplif9lfomksqi9_p[] = {{gm_sjl6g0cioc503, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpliig5tr0gjn5a_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_spj9rva8kb5ar, 2}, {gm_s77fi68iu5q6n, 4}};
const gm_tmpl_piece gm_tplj972sj9sp61d_p[] = {{gm_sdbekdpro29kh, 38}, {gm_ss0g40l133d39, 12}, {gm_smooaouqmm8dj, 1}, {gm_saveva62qedei, 7}, {gm_sg5gdnrith2i6, 2}, {gm_s0adesbq24e9u, 5}, {gm_srvi01p0as8h9, 14}};
const gm_tmpl_piece gm_tpljd9codq72bc9_p[] = {{gm_s4vqnsfknimfg, 27}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpljhar6jmbtsst_p[] = {{gm_sqs6r7f5gl2vu, 25}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpljueetjft1ril_p[] = {{gm_spkrf9e7cr6h4, 6}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplkqb8bq1vg3ka_p[] = {{gm_shq1mm68lo6j8, 14}, {gm_sqjv937j0ot9s, 4}, {gm_sfnkt27fe183k, 4}, {gm_sr3kfc5vno0ft, 14}};
const gm_tmpl_piece gm_tpll1qgtsa3fmcg_p[] = {{gm_sj6ih18t5qqaf, 35}, {gm_s3p0rbs9hc3lg, 1}, {gm_smooaouqmm8dj, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpll6jntfkrhtt4_p[] = {{gm_som0q53jqvjh3, 4}, {gm_scedkbh0j6d78, 5}, {gm_s2kl2d59c04nf, 18}};
const gm_tmpl_piece gm_tpll7e7l256ra8m_p[] = {{gm_sbev23l7fen9q, 25}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpllaurt6qemv8q_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s11aakm4d1c2s, 18}};
const gm_tmpl_piece gm_tplld08lp5kl07i_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s4qg6lddtahb8, 3}};
const gm_tmpl_piece gm_tpllgrg03l2v74l_p[] = {{gm_sivdpq4bdf3h5, 16}, {gm_srsbjtfrhs8q1, 15}, {gm_smooaouqmm8dj, 1}, {gm_s7teaveu6apab, 3}};
const gm_tmpl_piece gm_tpllqboe50ngs7g_p[] = {{gm_sh4b8t54h2jna, 48}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplm16s64mnihe4_p[] = {{gm_s66fbu3uhl900, 19}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplm3a458dq976v_p[] = {{gm_saturamfhig5d, 44}, {gm_s989kd388iles, 4}};
const gm_tmpl_piece gm_tplm511o9lpn0tb_p[] = {{gm_soj5b6opbh60v, 9}, {gm_sk754mj3p1el6, 1}, {gm_s0mvn6fq7f8va, 12}, {gm_sk754mj3p1el6, 1}, {gm_sej7fch3vkla7, 23}};
const gm_tmpl_piece gm_tplm9hj31tk9ip4_p[] = {{gm_sbvdm2nk31pvh, 8}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplm9t4pej720h2_p[] = {{gm_spmv5l6cklh5d, 17}, {gm_sfcgvtliokb7a, 27}, {gm_sq64eqmcuoej6, 14}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplmb77tke0r7gp_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_scm8bbesu239t, 4}};
const gm_tmpl_piece gm_tplmcmsjqrp0d64_p[] = {{gm_sb658vbovt6jg, 36}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplmf3sceb1v6sh_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplmn77qas0g7s4_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sngckqdbegtlc, 25}};
const gm_tmpl_piece gm_tplmqflu0tp0eas_p[] = {{gm_s4h2qpm1qm9a0, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplmsd0sfgf2v66_p[] = {{gm_s03c24qg7i06q, 12}, {gm_skd5c72k4pcr6, 22}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpln1554he46gkc_p[] = {{gm_s823123ng02vo, 43}, {gm_sl0n65k3lfps6, 17}};
const gm_tmpl_piece gm_tpln5ioe1q518f0_p[] = {{gm_s0m0qaokk51g0, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplnmm43n0jmcod_p[] = {{gm_scc5n7285iivu, 12}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplnrfprs01gfmj_p[] = {{gm_s3jl3afv8nlvv, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplo08f1kg3k97n_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sgip9ekbho6mc, 10}, {gm_s2g9gpcumahrc, 23}, {gm_spf5krhuq011v, 10}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplofbca76togmi_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sq6kdq5587s3n, 10}, {gm_s3iij9a939gcv, 14}, {gm_srq5utruoa2v3, 27}, {gm_so20alk78dkna, 61}, {gm_s7agona8glbka, 12}, {gm_so05t2goj6895, 23}, {gm_si6sr5gqkcui7, 5}};
const gm_tmpl_piece gm_tplon7jjdagu30i_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s7afre9utfb7n, 7}, {gm_stuutd7nfq21h, 2}, {gm_sao9h06bhkdja, 25}};
const gm_tmpl_piece gm_tplotost4gd8bha_p[] = {{gm_su03its4kclfl, 9}, {gm_stdh0kbfgj33k, 8}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplpav1vs8t9nu9_p[] = {{gm_sidlbibo929o4, 11}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplpkq4i4j83tmk_p[] = {{gm_s3o37fp7c0sqt, 14}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplqm5shuhajt4a_p[] = {{gm_smbbaf3n1gml2, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplqn6e8rqmlvpo_p[] = {{gm_s1l7s35k2bj17, 7}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplrggmhh3aoo5s_p[] = {{gm_s3h504f8epu8t, 33}, {gm_sjc2du8rt4816, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpls6mepptmrufb_p[] = {{gm_s3fnen4si025q, 26}, {gm_s92e26p1o0g22, 11}, {gm_s8n08u0jdt15m, 13}, {gm_shc54lihdjk4k, 6}, {gm_spnr89edksdqp, 3}, {gm_s0adesbq24e9u, 5}, {gm_srvi01p0as8h9, 14}};
const gm_tmpl_piece gm_tplsdokr8v76bhc_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sesqjijoh7km4, 8}};
const gm_tmpl_piece gm_tplsf6r3t44km8l_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_svt8aldhoetro, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplsleqso6g0tjq_p[] = {{gm_ssfg877iegnma, 3}, {gm_s97nfli622uqg, 4}};
const gm_tmpl_piece gm_tplso01g2paq6o6_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s9r71kmnlqpv8, 16}, {gm_s72tasmt4pg49, 25}};
const gm_tmpl_piece gm_tplu65cpe6nhlbb_p[] = {{gm_smk08v391jpq1, 22}, {gm_s52od60hi0cpi, 20}};
const gm_tmpl_piece gm_tplueje3nombrfc_p[] = {{gm_sufoqrq4onvgh, 15}, {gm_sgbcvt6rqctvd, 6}, {gm_sjcm18p35o9rq, 3}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplujvihvrjm2o2_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sg26if17vtome, 22}, {gm_sb1h6t2fu2p5k, 162}};
const gm_tmpl_piece gm_tplukjghf5ng2te_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sp7cdd0n91vli, 7}, {gm_s08ekjvgo9fro, 100}};
const gm_tmpl_piece gm_tplv23k7silrvnp_p[] = {{gm_so81pe3qfh0hc, 14}, {gm_s53c18pcajigs, 50}};
const gm_tmpl_piece gm_tplv5b4msneucvg_p[] = {{gm_scj94qm5jal95, 96}, {gm_s2q18esn6v4q4, 16}};
const gm_tmpl_piece gm_tplv8ckuk7p1s8m_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s9krd4pni7gv1, 5}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplveaglbhvc5ls_p[] = {{gm_seh12nehvgmhj, 11}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplvh6h6ohtn4gb_p[] = {{gm_s8toi1vce6sq1, 4}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplvkvnlb2orh55_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s39mljh669qgl, 1}, {gm_s39mljh669qgl, 1}, {gm_slgmqgkioa4u6, 2}};
const gm_type gm_ty0iqiubfm7e = {.size = 16, .align = 8, .kind = GM_K_SLICE, .elem = &gm_tyjmccqdb90f};
const gm_type gm_ty0iqiubfm7e;
const gm_type gm_tybihgc69jv3 = {.size = 16, .align = 8, .kind = GM_K_SLICE, .elem = &gm_tyjmccqdb90f};
const gm_type gm_tybihgc69jv3;
const gm_type gm_tyov4e3mbi0f = {.size = 1, .align = 1, .name = "RmwOp", .kind = GM_K_UNION, .nvariants = 7, .variants = gm_tyov4e3mbi0f_v, .tag_offset = 0, .payload_offset = 0, .tag_size = 1, .bits = 8, .tag_signed = false};
const gm_type gm_tyov4e3mbi0f;
const gm_variant gm_tyskds3peaki_v[] = {{"Nop", 0, NULL}, {"Iconst", 1, NULL}, {"Fconst", 2, NULL}, {"Slot", 3, NULL}, {"Sym", 4, NULL}, {"TlsAddr", 5, NULL}, {"Param", 6, NULL}, {"Phi", 7, NULL}, {"Copy", 8, NULL}, {"Add", 9, NULL}, {"Sub", 10, NULL}, {"Mul", 11, NULL}, {"And", 12, NULL}, {"Or", 13, NULL}, {"Xor", 14, NULL}, {"Shl", 15, NULL}, {"Shr", 16, NULL}, {"Sar", 17, NULL}, {"Neg", 18, NULL}, {"Not", 19, NULL}, {"Rotl", 20, NULL}, {"MulHiU", 21, NULL}, {"MulHiS", 22, NULL}, {"AddC", 23, NULL}, {"SubB", 24, NULL}, {"DivU", 25, NULL}, {"DivS", 26, NULL}, {"RemU", 27, NULL}, {"RemS", 28, NULL}, {"Ext", 29, NULL}, {"Bsr", 30, NULL}, {"Bsf", 31, NULL}, {"Bswap", 32, NULL}, {"Madd", 33, NULL}, {"Msub", 34, NULL}, {"Cmp", 35, NULL}, {"Fcmp", 36, NULL}, {"Sel", 37, NULL}, {"Flags", 38, NULL}, {"AddO", 39, NULL}, {"SubO", 40, NULL}, {"MulO", 41, NULL}, {"Check", 42, NULL}, {"Load", 43, NULL}, {"Store", 44, NULL}, {"TlsLoad", 45, NULL}, {"TlsStore", 46, NULL}, {"MemCopy", 47, NULL}, {"MemZero", 48, NULL}, {"Fadd", 49, NULL}, {"Fsub", 50, NULL}, {"Fmul", 51, NULL}, {"Fdiv", 52, NULL}, {"Fsqrt", 53, NULL}, {"Fneg", 54, NULL}, {"Fabs", 55, NULL}, {"IntToF", 56, NULL}, {"FToInt", 57, NULL}, {"FToF", 58, NULL}, {"BitsToF", 59, NULL}, {"FToBits", 60, NULL}, {"Vop", 61, NULL}, {"Vop1", 62, NULL}, {"Vshi", 63, NULL}, {"Vmask", 64, NULL}, {"Call", 65, NULL}, {"Res2", 66, NULL}, {"AtomicSwap", 67, NULL}, {"AtomicAdd", 68, NULL}, {"AtomicCas", 69, NULL}, {"Fence", 70, NULL}, {"Line", 71, NULL}, {"Jmp", 72, NULL}, {"Br", 73, NULL}, {"BrCmp", 74, NULL}, {"BrF", 75, NULL}, {"BrTls", 76, NULL}, {"Switch", 77, NULL}, {"Ret", 78, NULL}, {"Trap", 79, NULL}, {"Unreachable", 80, NULL}};
const uint32_t gm_tpl00nmcu166crh_i[] = {0u};
const uint32_t gm_tpl00rv7vuig9ur_i[] = {0u};
const uint32_t gm_tpl01783i1nc2v3_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tpl04hr2npsr626_i[] = {0u};
const uint32_t gm_tpl0eln6evo1vf9_i[] = {0u};
const uint32_t gm_tpl0tljhf3n7k2p_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl0uott3s3afvp_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl17t0pmu1kh1u_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl1esj64hm706h_i[] = {0u, 1u};
const uint32_t gm_tpl1jdo63itgjkn_i[] = {0u};
const uint32_t gm_tpl1lvejpvpq0qh_i[] = {0u, 1u};
const uint32_t gm_tpl1u24a06iag0n_i[] = {0u};
const uint32_t gm_tpl1vbgcviqausd_i[] = {0u, 1u};
const uint32_t gm_tpl2a7pmi7aq67m_i[] = {0u};
const uint32_t gm_tpl2dia2gbnfh9l_i[] = {0u};
const uint32_t gm_tpl2fcbm03ka11j_i[] = {0u, 1u};
const uint32_t gm_tpl3052vn0bjbcl_i[] = {0u, 1u};
const uint32_t gm_tpl3ec7hs9olnns_i[] = {0u, 1u};
const uint32_t gm_tpl44b660pgg1c8_i[] = {0u, 1u};
const uint32_t gm_tpl4561ar79q0c0_i[] = {0u, 1u};
const uint32_t gm_tpl4o9g8c43tino_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl51qtie2a1sci_i[] = {0u};
const uint32_t gm_tpl570sljg0ivt5_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl57885m6mq8et_i[] = {0u};
const uint32_t gm_tpl5a8og2hcltt3_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl5bktimg3r1ni_i[] = {0u};
const uint32_t gm_tpl5c6n9e2iidjc_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl5cgoa6ddohcv_i[] = {0u};
const uint32_t gm_tpl5d3ksa1ntdkn_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl5i3t8j31ai9t_i[] = {0u};
const uint32_t gm_tpl65jqebqot15g_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl69qlgb4nvkqp_i[] = {0u, 1u};
const uint32_t gm_tpl6mra39d4fo2s_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl6o3cbplf6tkv_i[] = {0u, 1u};
const uint32_t gm_tpl6skdtj6qlkmd_i[] = {0u};
const uint32_t gm_tpl6uesap599qjt_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl6vfpiq020ehi_i[] = {0u, 1u};
const uint32_t gm_tpl737bm31hf71o_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl77gpruiccsl2_i[] = {0u};
const uint32_t gm_tpl7b1ibjg22p4i_i[] = {0u};
const uint32_t gm_tpl7ccc6t8gfo85_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl7cjap0b34jjm_i[] = {0u};
const uint32_t gm_tpl7q3877j711qc_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl7ut0r685hcaa_i[] = {0u};
const uint32_t gm_tpl81nunf5qvo6u_i[] = {0u};
const uint32_t gm_tpl81uel28fst2a_i[] = {0u, 1u};
const uint32_t gm_tpl84co505h34ud_i[] = {0u};
const uint32_t gm_tpl8d08a3q8htau_i[] = {0u, 1u};
const uint32_t gm_tpl8geisveh2vug_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u};
const uint32_t gm_tpl8gj5o7rmo2fl_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl8ro9atn5p92f_i[] = {0u, 1u};
const uint32_t gm_tpl8un0qv11eeom_i[] = {0u};
const uint32_t gm_tpl8v9uhia7uc1b_i[] = {0u};
const uint32_t gm_tpl9225uv77leci_i[] = {0u};
const uint32_t gm_tpl9jpnn57fadge_i[] = {0u, 1u};
const uint32_t gm_tpl9qc9gsejh10d_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tplabkhlaogn35v_i[] = {0u};
const uint32_t gm_tplacjkb64s2e83_i[] = {0u, 1u, 2u};
const uint32_t gm_tplamm5t71udd8k_i[] = {0u, 1u};
const uint32_t gm_tplaqje7ooa5hcl_i[] = {0u};
const uint32_t gm_tplar04pgor24ut_i[] = {0u};
const uint32_t gm_tplb5ldvki5nntc_i[] = {0u, 1u, 2u};
const uint32_t gm_tplba0kefu5gu2c_i[] = {0u};
const uint32_t gm_tplbbb2359ajcoh_i[] = {0u};
const uint32_t gm_tplbhr53qk9g6ch_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplbr5d1kr4l84u_i[] = {0u};
const uint32_t gm_tplbulo51k20om4_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tplceqrbdtcd9p5_i[] = {0u};
const uint32_t gm_tpldiv6dh0or1km_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpldm28gt81dafq_i[] = {0u};
const uint32_t gm_tpldn0f5pu1hnuj_i[] = {0u, 1u, 2u};
const uint32_t gm_tpldp3bk13rlc44_i[] = {0u};
const uint32_t gm_tpldqjt9kdk4ntt_i[] = {0u};
const uint32_t gm_tple41tg2t64d1i_i[] = {0u, 1u, 2u};
const uint32_t gm_tple63p32c9sech_i[] = {0u};
const uint32_t gm_tple83f280583pu_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpled61een8fpfm_i[] = {0u};
const uint32_t gm_tplf5ru0la4s49h_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplf9434bnahqi1_i[] = {0u};
const uint32_t gm_tplfqk35ejq39la_i[] = {0u, 1u, 2u};
const uint32_t gm_tplfqr816g9de0k_i[] = {0u, 1u, 2u};
const uint32_t gm_tplfrm74l83ht8l_i[] = {0u, 1u, 2u};
const uint32_t gm_tplful0p0r5pifs_i[] = {0u, 1u};
const uint32_t gm_tplg7qqe6k170ko_i[] = {0u, 1u};
const uint32_t gm_tplgp08d1iih1si_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplhrqv5p3pfbh5_i[] = {0u, 1u, 2u};
const uint32_t gm_tpli08vvf1bckj4_i[] = {0u, 1u, 2u};
const uint32_t gm_tpli2vu74n9ss6f_i[] = {0u};
const uint32_t gm_tpli7ohq5o5sj5n_i[] = {0u, 1u};
const uint32_t gm_tplj404qkl25bce_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplj451rojbvr15_i[] = {0u};
const uint32_t gm_tplj5oj2b2mgc1e_i[] = {0u};
const uint32_t gm_tpljkde9cibn2er_i[] = {0u, 1u};
const uint32_t gm_tpljkkf2k2jrgrk_i[] = {0u, 1u};
const uint32_t gm_tplk25d3iiaamil_i[] = {0u, 1u, 2u};
const uint32_t gm_tplkjc1g73er3ub_i[] = {0u};
const uint32_t gm_tpll66vdkdoc48m_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpll6pilv9krmhr_i[] = {0u};
const uint32_t gm_tplld0dt78h0tum_i[] = {0u};
const uint32_t gm_tplliui9i6kojq8_i[] = {0u, 1u};
const uint32_t gm_tplmeuuf37dghpi_i[] = {0u, 1u};
const uint32_t gm_tplmghq7vvcvnvi_i[] = {0u};
const uint32_t gm_tplmkb4jrr2jqel_i[] = {0u};
const uint32_t gm_tplmm5mgnjalbfr_i[] = {0u};
const uint32_t gm_tplmo7la5fccbum_i[] = {0u};
const uint32_t gm_tplmpc7ghuokash_i[] = {0u, 1u};
const uint32_t gm_tpln8gtl1e9t7j8_i[] = {0u};
const uint32_t gm_tplnb9cl2s2ukch_i[] = {0u};
const uint32_t gm_tplnc4en2s3t0da_i[] = {0u, 1u, 2u};
const uint32_t gm_tplnt454lmhb7iv_i[] = {0u};
const uint32_t gm_tplorj2ck0ovl7t_i[] = {0u};
const uint32_t gm_tplp98fsht4k706_i[] = {0u};
const uint32_t gm_tplpcjaq35mrruk_i[] = {0u, 1u, 2u};
const uint32_t gm_tplptfb9kvaaidf_i[] = {0u, 1u};
const uint32_t gm_tplptu6sgqf50o0_i[] = {0u};
const uint32_t gm_tplpuv9c7er9lrc_i[] = {0u, 1u};
const uint32_t gm_tplq54tg5m6aueh_i[] = {0u};
const uint32_t gm_tplqci9e677opav_i[] = {0u};
const uint32_t gm_tplqhugo4i82obv_i[] = {0u, 1u};
const uint32_t gm_tplqn6e8rqmlvpo_i[] = {0u, 1u};
const uint32_t gm_tplqpg9790rv4ki_i[] = {0u};
const uint32_t gm_tplqpi0kdavqkt9_i[] = {0u, 1u};
const uint32_t gm_tplr976guo57cat_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplr9kq0pku58q3_i[] = {0u, 1u, 2u};
const uint32_t gm_tplrggmhh3aoo5s_i[] = {0u, 1u};
const uint32_t gm_tplrgo7romk0g20_i[] = {0u};
const uint32_t gm_tplrp27aeu2njq5_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplruf3ms5lqgst_i[] = {0u};
const uint32_t gm_tpls3bkia55iqee_i[] = {0u};
const uint32_t gm_tplsil8jb9ng0ao_i[] = {0u};
const uint32_t gm_tplsk61arhvk7g4_i[] = {0u, 1u};
const uint32_t gm_tplsk9b8o9jgshf_i[] = {0u, 1u, 2u};
const uint32_t gm_tplska2t1f86rr8_i[] = {0u, 1u};
const uint32_t gm_tplsm5f7cplsvdp_i[] = {0u, 1u};
const uint32_t gm_tplsogg2sp0m9p9_i[] = {0u, 1u};
const uint32_t gm_tplt1lu36t604pk_i[] = {0u};
const uint32_t gm_tplu0rdj3ds7u0l_i[] = {0u, 1u};
const uint32_t gm_tpludgprff7jihr_i[] = {0u};
const uint32_t gm_tpluf8termqcruk_i[] = {0u};
const uint32_t gm_tplugm36655v1ns_i[] = {0u};
const uint32_t gm_tpluguraohl9kn4_i[] = {0u, 1u};
const uint32_t gm_tplui5jhtbi10vv_i[] = {0u, 1u, 2u};
const uint32_t gm_tplun02iesa1r5k_i[] = {0u};
const uint32_t gm_tplup0bf5d2eopf_i[] = {0u};
const uint32_t gm_tplurleasos6378_i[] = {0u};
const uint32_t gm_tpluuvn3e79ch3o_i[] = {0u};
const uint32_t gm_tplvcccam8nulr1_i[] = {0u, 1u};
const uint32_t gm_tplvflfleui9qjm_i[] = {0u};
const uint32_t gm_tplvhqm2e81i4ob_i[] = {0u};
const uint32_t gm_tplvrmulr6rg858_i[] = {0u};
const uint32_t gm_tplvv610d042tt6_i[] = {0u, 1u, 2u};
const uint8_t gm_c06qhr1548p[11] __attribute__((aligned(1))) = {103,109,95,99,108,95,99,108,97,115,115};
const uint8_t gm_c0vhvgpd2rk[7] __attribute__((aligned(1))) = {103,109,95,116,121,112,101};
const uint8_t gm_c10ecu0jncn[10] __attribute__((aligned(1))) = {103,109,95,119,115,111,99,107,101,116};
const uint8_t gm_c14rqmb7h1u[23] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,116,111,109,105,99,95,108,111,97,100,95,112,116,114};
const uint8_t gm_c1ud45er2tv[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c24peb9hkig[16] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,114,101,108,101,97,115,101};
const uint8_t gm_c33nl3spb4g[13] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,99,111,110,116};
const uint8_t gm_c3ifu0an6s3[110] __attribute__((aligned(1))) = {97,32,98,105,110,100,105,110,103,32,119,105,116,104,32,97,32,112,97,116,116,101,114,110,32,116,104,97,116,32,99,97,110,32,102,97,105,108,32,110,101,101,100,115,32,96,101,108,115,101,96,32,116,111,32,108,101,97,118,101,32,116,104,101,32,115,101,113,117,101,110,99,101,58,32,96,46,86,40,120,41,32,61,32,101,32,101,108,115,101,32,114,101,116,117,114,110,32,226,128,166,96,32,40,194,167,52,46,53,41};
const uint8_t gm_c45ehmc57pf[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,109,111,118,101,95,99,97,112,115};
const uint8_t gm_c4f7v5er3vm[16] __attribute__((aligned(1))) = {95,95,101,114,114,110,111,95,108,111,99,97,116,105,111,110};
const uint8_t gm_c509gscpc79[12] __attribute__((aligned(1))) = {103,109,95,99,104,95,102,111,114,103,101,116};
const uint8_t gm_c583a6noc86[4] __attribute__((aligned(1))) = {100,100,58,100};
const uint8_t gm_c5dtd041g53[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c5hm1q1bhjb[3] __attribute__((aligned(1))) = {109,97,112};
const uint8_t gm_c69544ter0k[15] __attribute__((aligned(1))) = {100,111,117,98,108,101,45,110,101,103,97,116,105,111,110};
const uint8_t gm_c6b9kh1rtk6[8] __attribute__((aligned(1))) = {103,109,95,109,117,108,104,105};
const uint8_t gm_c6dpeg7c7pn[7] __attribute__((aligned(1))) = {103,109,95,112,100,105,114};
const uint8_t gm_c6eps4mul7s[1] __attribute__((aligned(1))) = {97};
const uint8_t gm_c7de3eptq2i[7] __attribute__((aligned(1))) = {60,99,111,114,101,62,47};
const uint8_t gm_c7fvsbve1eh[18] __attribute__((aligned(1))) = {117,110,110,101,99,101,115,115,97,114,121,45,112,97,114,101,110,115};
const uint8_t gm_c7i03oksk2s[6] __attribute__((aligned(1))) = {95,95,68,65,84,65};
const uint8_t gm_c8dcnhcsmsl[7] __attribute__((aligned(1))) = {103,109,95,100,105,114,115};
const uint8_t gm_c8n9b71tnkk[13] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,99,104,101,99,107};
const uint8_t gm_ca0nnmn4gmf[12] __attribute__((aligned(1))) = {103,109,95,99,104,105,108,100,95,101,110,118};
const uint8_t gm_ca670t619tg[1] __attribute__((aligned(1))) = {11};
const uint8_t gm_ca670t619tg_3[1] __attribute__((aligned(1))) = {11};
const uint8_t gm_cam4dn6da2t[22] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,116,111,109,105,99,95,99,97,115,95,112,116,114};
const uint8_t gm_capvqjk6u1v[2] __attribute__((aligned(1))) = {117,56};
const uint8_t gm_cau2atnd303[15] __attribute__((aligned(1))) = {110,101,101,100,108,101,115,115,45,114,101,116,117,114,110};
const uint8_t gm_cb0n6fqsrb3[24] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,114,101,115,104,95,105,100,120,95,108,111,99,107,101,100};
const uint8_t gm_cb4jrc9plkq[19] __attribute__((aligned(1))) = {103,109,95,110,101,116,95,115,101,116,95,116,105,109,101,111,117,116,115};
const uint8_t gm_cbfi5gjqjer[16] __attribute__((aligned(1))) = {103,109,95,115,104,97,50,53,54,95,114,111,117,110,100,115};
const uint8_t gm_cbtfdqchrtm[10] __attribute__((aligned(1))) = {103,109,95,99,104,95,109,97,114,107};
const uint8_t gm_cc5iio3s0t7[8] __attribute__((aligned(1))) = {118,111,108,97,116,105,108,101};
const uint8_t gm_cc7b06pnl1q[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_cc97bb7n3qm[45] __attribute__((aligned(1))) = {97,112,112,108,121,32,116,104,101,32,102,105,120,101,115,32,111,102,32,116,104,101,32,119,97,114,110,105,110,103,115,32,116,104,97,116,32,104,97,118,101,32,111,110,101};
const uint8_t gm_ccb0ck521b8[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,102,49,54,95,103,101,116};
const uint8_t gm_ccg3rk5gp5r[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,104,101,97,112,95,112,97,114,116};
const uint8_t gm_cci5gftrcgl[13] __attribute__((aligned(1))) = {103,109,95,98,117,102,95,101,120,116,101,110,100};
const uint8_t gm_ccjo505203v[14] __attribute__((aligned(1))) = {103,109,95,112,111,115,105,120,95,115,112,97,119,110};
const uint8_t gm_ccvq3binqrd[13] __attribute__((aligned(1))) = {103,109,95,99,111,118,101,114,95,105,110,105,116};
const uint8_t gm_ce5bv88ao1a[6] __attribute__((aligned(1))) = {105,108,105,108,105,58};
const uint8_t gm_ce9dcaj09r1[65] __attribute__((aligned(1))) = {102,97,105,108,32,97,32,116,101,115,116,32,116,104,97,116,32,114,117,110,115,32,108,111,110,103,101,114,32,116,104,97,110,32,60,115,101,99,111,110,100,115,62,32,40,110,111,10,108,105,109,105,116,32,98,121,32,100,101,102,97,117,108,116,41};
const uint8_t gm_ceangd4rjng[7] __attribute__((aligned(1))) = {103,109,95,112,97,116,104};
const uint8_t gm_cegc5aninu5[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_celpgpm1fi8[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_cg1bk13pikr[12] __attribute__((aligned(1))) = {103,109,95,115,112,97,110,95,108,105,110,107};
const uint8_t gm_cgg4vrclotn[12] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,101,97,108};
const uint8_t gm_cgjufk6qvlt[10] __attribute__((aligned(1))) = {103,109,95,102,115,95,111,112,101,110};
const uint8_t gm_ch2k5atbqe3[3] __attribute__((aligned(1))) = {105,58,105};
const uint8_t gm_ch3qcmtapgq[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_chtf2n20g83[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_chv3533b78v[72] __attribute__((aligned(8))) = {1,0,0,0,0,0,0,0,3,0,0,0,0,0,0,0,6,0,0,0,0,0,0,0,9,0,0,0,0,0,0,0,13,0,0,0,0,0,0,0,16,0,0,0,0,0,0,0,19,0,0,0,0,0,0,0,23,0,0,0,0,0,0,0,26,0,0,0,0,0,0,0};
const uint8_t gm_ci0m8pkfv0i[5] __attribute__((aligned(1))) = {114,111,117,110,100};
const uint8_t gm_cip1m933ees[18] __attribute__((aligned(1))) = {115,116,97,98,108,101,95,115,111,114,116,95,98,121,95,107,101,121};
const uint8_t gm_ckf6dv8he27[19] __attribute__((aligned(1))) = {103,109,95,111,118,101,114,102,108,111,119,95,105,110,115,116,97,108,108};
const uint8_t gm_cl6i2qqkvkp[17] __attribute__((aligned(1))) = {103,109,95,97,108,116,115,116,97,99,107,95,107,101,121,101,100};
const uint8_t gm_clcpmme523s[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,116,111,114,101,95,115,98};
const uint8_t gm_cleg9ubsf9f[11] __attribute__((aligned(1))) = {103,109,95,110,116,95,109,97,114,107,115};
const uint8_t gm_cltj8bcgpf5[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,109,117,108,104,105,95,115};
const uint8_t gm_cm0gcp6hd1u[8] __attribute__((aligned(1))) = {104,97,115,104,95,109,97,112};
const uint8_t gm_cmem2vthp7l[13] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,119,114,105,116,101};
const uint8_t gm_cnbasrptv55[13] __attribute__((aligned(1))) = {103,109,95,104,101,97,112,95,112,114,111,98,101};
const uint8_t gm_cni3mv6q6ld[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,97,98,108,101,95,102,117,108,108};
const uint8_t gm_cniq4qinavc[12] __attribute__((aligned(1))) = {103,109,95,110,116,95,115,116,114,105,110,103};
const uint8_t gm_cnk4e6lu5qt[9] __attribute__((aligned(1))) = {103,109,95,99,104,95,97,100,100};
const uint8_t gm_cnqset61sji[17] __attribute__((aligned(1))) = {103,109,95,115,116,97,99,107,95,111,118,101,114,102,108,111,119};
const uint8_t gm_co8dhcsf0bg[4] __attribute__((aligned(1))) = {105,116,101,114};
const uint8_t gm_coeib7u2cpa[5] __attribute__((aligned(1))) = {114,117,108,101,115};
const uint8_t gm_cop8vf1t852[5] __attribute__((aligned(1))) = {117,110,105,111,110};
const uint8_t gm_coq6u2k8j1i[10] __attribute__((aligned(1))) = {103,109,95,119,105,116,104,95,103,111};
const uint8_t gm_cos4i51m3eh[4] __attribute__((aligned(1))) = {78,85,76,76};
const uint8_t gm_cp0p4coohv4[11] __attribute__((aligned(1))) = {103,109,95,118,101,104,95,111,110,99,101};
const uint8_t gm_cp0qmh67h60[1] __attribute__((aligned(4))) = {0};
const uint8_t gm_cp4p0akbgnm[12] __attribute__((aligned(1))) = {103,109,95,112,114,111,99,95,114,101,97,100};
const uint8_t gm_cpgkpi0f3n0[21] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,104,101,97,112,95,112,97,114,116,95,101,110,100};
const uint8_t gm_cqpv5sge34t[12] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,107,105,108,108};
const uint8_t gm_cqrug8rk89r[15] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,114,101,99,111,114,100};
const uint8_t gm_cqvck1j0emm[9] __attribute__((aligned(1))) = {103,109,95,110,116,95,115,101,116};
const uint8_t gm_creeuu92qng[11] __attribute__((aligned(1))) = {103,109,95,115,121,115,95,114,101,97,100};
const uint8_t gm_crgi5vjt5vo[12] __attribute__((aligned(1))) = {105,115,95,115,111,114,116,101,100,95,98,121};
const uint8_t gm_crhm0vcq8u6[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,109,97,105,110};
const uint8_t gm_crs738617ah[7] __attribute__((aligned(1))) = {105,105,105,105,105,105,58};
const uint8_t gm_crvli5t9jj7[60] __attribute__((aligned(1))) = {97,110,32,96,105,102,96,32,119,105,116,104,32,97,110,32,101,109,112,116,121,32,98,111,100,121,32,97,110,100,32,110,111,32,96,101,108,115,101,96,44,32,111,114,32,97,110,32,101,109,112,116,121,32,96,101,108,115,101,96};
const uint8_t gm_csbtjepok0l[10] __attribute__((aligned(1))) = {103,109,95,99,111,110,116,95,111,102};
const uint8_t gm_csuq7nkib6m[7] __attribute__((aligned(1))) = {105,105,105,108,105,58,105};
const uint8_t gm_ctgl7a931v2[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,114,111,109,95,99};
const uint8_t gm_cthdq3e6ori[7] __attribute__((aligned(1))) = {108,100,102,108,97,103,115};
const uint8_t gm_ctiei78sf42[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,109,97,114,107};
const uint8_t gm_cualraj2v0q[15] __attribute__((aligned(1))) = {115,101,108,102,45,97,115,115,105,103,110,109,101,110,116};
const uint8_t gm_cummm45luef[17] __attribute__((aligned(1))) = {103,109,95,119,105,116,104,95,101,120,116,101,110,115,105,111,110};
const uint8_t gm_cuokidpd7vd[5] __attribute__((aligned(1))) = {116,111,95,109,115};
const uint8_t gm_cv13b5dmjab[20] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,116,111,109,105,99,95,108,111,99,107,115};
const uint8_t gm_cv5npqnefda[6] __attribute__((aligned(1))) = {97,115,115,101,114,116};
const uint8_t gm_cv657i8h7bn[12] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,101,110,100};
const uint8_t gm_cvaocofphil[4] __attribute__((aligned(1))) = {110,97,109,101};
const uint8_t gm_cvpro1csih8[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,114,97,112,95,117,97,102};
const uint8_t gm_kivo344kc89[32] __attribute__((aligned(8))) = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,63,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
const uint8_t gm_kpt1jk9keqg[24] __attribute__((aligned(8))) = {1,0,0,0,255,255,255,255,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
const uint8_t gm_s01aerdf23b33[14] = ".html\"><code>";
const uint8_t gm_s049rlfhk3i2d[6] = "gm_pr";
const uint8_t gm_s05md74nitg4l[26] = "gm_safe_int_to_ptr({}ULL)";
const uint8_t gm_s05nac71n4vio[24] = "static GM_TLS uint64_t ";
const uint8_t gm_s08dcqdp58r5f[3] = ")[";
const uint8_t gm_s091lteo20dar[64] = "`m.select(a, b)` takes vectors of {} lanes, like `{}`; not `{}`";
const uint8_t gm_s0a4j68jvngao[23] = "declare `#invalidates(";
const uint8_t gm_s0a7g9uhidnl8[23] = "*(volatile {} *){}.ptr";
const uint8_t gm_s0ad3307s8jmo[105] = "a rest parameter is one name with an unnamed tuple type or a type parameter, and no default: `args: ..A`";
const uint8_t gm_s0bpji6inee0r[19] = "no element named `";
const uint8_t gm_s0e9nt7u0mvf9[66] = "a `ctl` operation was performed while a fiber was being discarded";
const uint8_t gm_s0f7k3o2l717f[21] = "declares C functions";
const uint8_t gm_s0ibfi39mcc7n[9] = "` clause";
const uint8_t gm_s0j5c49gnifu8[18] = "F.h.clause_lit = ";
const uint8_t gm_s0mpcnom7nq2p[47] = "an array can be indexed only by an enum, and `";
const uint8_t gm_s0mph2pjoa3np[17] = "` (required by `";
const uint8_t gm_s0nnk79up541r[32] = "invalid memory access: address ";
const uint8_t gm_s0q6kpmhsprri[33] = "shift amount {} too large for {}";
const uint8_t gm_s0ug1ukauk3l9[74] = "a float literal cannot have the type `{}` (in an instantiation used here)";
const uint8_t gm_s0uikrq0o93jc[15] = "_tlv_bootstrap";
const uint8_t gm_s0ve0dba4rtj8[13] = "assign-tuple";
const uint8_t gm_s15i3qlq36ep1[16] = "uint8_t pe[{}];";
const uint8_t gm_s16bsnuu7i04s[3] = "ms";
const uint8_t gm_s16dlpkbbl1iu[10] = "gm_sview ";
const uint8_t gm_s1a1r1qe3ssot[9] = "__int128";
const uint8_t gm_s1d673tn03i3r[5] = "] = ";
const uint8_t gm_s1ekjot5tdpje[67] = "positional arguments must come before a spread that supplies names";
const uint8_t gm_s1gf327eapo1j[11] = "ProcLaunch";
const uint8_t gm_s1kvbdtols1cc[53] = "internal error: break to a label that is not running";
const uint8_t gm_s1mq8jguiru60[12] = "rt_native.c";
const uint8_t gm_s1o4icq3bp9ot[31] = " */\012    gm_safe_frame_cap fc_l";
const uint8_t gm_s1p5ld7i8mkfu[10] = " (\302\24719.6)";
const uint8_t gm_s1q0n6t6d7g6n[34] = "range operators cannot be chained";
const uint8_t gm_s1qfo73r5cemc[64] = "gm_fiber *{} = gm_fiber_new(&{}, (uint8_t *){}, {}, {}, 0, {});";
const uint8_t gm_s1vtdmj2pfh5k[41] = "v{} has {} arguments for {} predecessors";
const uint8_t gm_s2053hhvf16fm[2] = "]";
const uint8_t gm_s20hc0vhilitd[19] = "#define GM_SAFE 1\012";
const uint8_t gm_s2254b9hkee3b[6] = "&gm_r";
const uint8_t gm_s26o5frgr2hds[7] = "git = ";
const uint8_t gm_s273937kcgkuc[27] = "compiler/lir/lower_ctrl.gm";
const uint8_t gm_s27pt4vcvtscl[24] = "write `a < b and b < c`";
const uint8_t gm_s2bjh3dbncrc8[3] = "\">";
const uint8_t gm_s2gjlt9eraf0q[10] = "{} :: ...";
const uint8_t gm_s2hbi2g88pale[19] = "gm_unw = gm_saved;";
const uint8_t gm_s2j1m46v0uc4p[10] = "black_box";
const uint8_t gm_s2jl146j9vpnj[20] = "{} cannot be hashed";
const uint8_t gm_s2kmbpuutp9qq[5] = "Addr";
const uint8_t gm_s2kuf1k3hms3g[25] = "the time is out of range";
const uint8_t gm_s2ndavmvvcoki[8] = "_value(";
const uint8_t gm_s2odv5tht4lj8[20] = "compiler/lsp/lsp.gm";
const uint8_t gm_s2sa8pvlph0j7[59] = "`{}` already has an unsigned type, which an index may have";
const uint8_t gm_s2u5mf7vjj6ie[24] = "({})(({}){} << (int){})";
const uint8_t gm_s2um3bi38b1md[11] = "gm_sb{}_{}";
const uint8_t gm_s2vme195ddtm7[25] = "slices have no method `.";
const uint8_t gm_s2vmmrs8i9iqs[4] = ")\012\012";
const uint8_t gm_s33ft5ck7snhl[4] = " @ ";
const uint8_t gm_s34n6pusofh71[8] = "tag of ";
const uint8_t gm_s35ivqmhul4pa[9] = "))) = {{";
const uint8_t gm_s36fvj1m1sub4[3] = "sp";
const uint8_t gm_s37v6u2dqp80f[5] = "exit";
const uint8_t gm_s389kh4hkfd99[6] = "F.w{}";
const uint8_t gm_s3hhdo4dfru76[7] = "ld.lld";
const uint8_t gm_s3hinmnodmkmv[21] = " invalid for length ";
const uint8_t gm_s3ilkivmnrfk4[28] = "` leaves the directory of `";
const uint8_t gm_s3k9reqbrnuns[25] = "`{}` takes {} argument{}";
const uint8_t gm_s3kfpoo7v2f2o[27] = "({}({}, {}) || {}({}, {}))";
const uint8_t gm_s3lbmpmt95hvh[7] = "update";
const uint8_t gm_s3m769if3iik9[32] = ", NULL, 0, 0 }; gm_bt_top = &B;";
const uint8_t gm_s3mnje3d1c6qa[27] = ".event == GM_EV_PERFORM) {";
const uint8_t gm_s3ndsddjcvskd[3] = "[]";
const uint8_t gm_s3r7cg0hbrkdg[17] = "error-union-type";
const uint8_t gm_s3s76fqo1a9jk[24] = "compiler/pkg/archive.gm";
const uint8_t gm_s3sv7ungvk2dm[10] = "write `!`";
const uint8_t gm_s3tbcth0rhaf7[5] = "\017\037@\000";
const uint8_t gm_s44k87s77r9lj[46] = "gm_safe_val_store_ptr({}.b, {}.c, {}, 0, {});";
const uint8_t gm_s45fljr5t8358[4] = ", a";
const uint8_t gm_s4a6h3o2n8s33[94] = "gm_node {}; {{ gm_node *f = gm_find({}, {}); if (f) {{ {} = *f; {}.next = {}; {} = &{}; }} }}";
const uint8_t gm_s4c0t3s0kj31v[12] = "this unwrap";
const uint8_t gm_s4dkg167psqqv[46] = "    uintptr_t n = GM_LD(uintptr_t, {} + {});\012";
const uint8_t gm_s4fi69869ooj8[28] = "` together have lanes 0 to ";
const uint8_t gm_s4g3rq58567m6[8] = "LiftErr";
const uint8_t gm_s4gc37vr9terk[58] = "`: `checksum` must be `sha256:` and 64 hexadecimal digits";
const uint8_t gm_s4i05mf7gcfb7[17] = "struct {} *gm_Fp";
const uint8_t gm_s4jglh3q4fib8[12] = "vm_assemble";
const uint8_t gm_s4jhjvgae4896[13] = "net_shutdown";
const uint8_t gm_s4k55k154s62m[120] = "use `{}` or `{:spec}` for an argument, `{0}` or `{0:spec}` for the value with that number, and `{{` for a literal brace";
const uint8_t gm_s4k57chtk2mkc[88] = "(void *code, void *env, gm_node *cx, const gm_type *t, const void *v, const gm_spec *s)";
const uint8_t gm_s4knp8158ppl4[9] = ") after ";
const uint8_t gm_s4m9nol66dh0a[25] = " are not ordered (\302\2477.5)";
const uint8_t gm_s4n5m9kt2s9ld[27] = "textDocument/signatureHelp";
const uint8_t gm_s4nddosr4taav[5] = "'\\u{";
const uint8_t gm_s4pmpk07ugvq6[5] = "last";
const uint8_t gm_s4ql65vkv7h9p[13] = "void *gm_out";
const uint8_t gm_s4vgbnvmvj0st[34] = "if this is deliberate, name it `_";
const uint8_t gm_s511vp5vjnnnk[68] = "`@caller_location()` is allowed only as a parameter's default value";
const uint8_t gm_s523ivho5m3dq[13] = "thread_local";
const uint8_t gm_s541nrvershlm[7] = "is_inf";
const uint8_t gm_s58usb8pf0g96[41] = "cannot infer the enum type of `.{}` here";
const uint8_t gm_s5ed1f66u9mdp[28] = "` to the function's effects";
const uint8_t gm_s5el4r6boe881[14] = " is freed at ";
const uint8_t gm_s5f5cm3m15nfe[12] = "(_Bool)({})";
const uint8_t gm_s5ocg5vi2qib3[21] = "patch version number";
const uint8_t gm_s5ojatldfpfs2[8] = "[build]";
const uint8_t gm_s5p7bqbmkba97[13] = "Would remove";
const uint8_t gm_s5pn7basre0et[32] = "gm_safe_memset({}, {}, {}, {});";
const uint8_t gm_s5t8djk5cpdau[21] = ", __ATOMIC_SEQ_CST, ";
const uint8_t gm_s6077qnlc299h[4] = "-lm";
const uint8_t gm_s684ivkkpni41[7] = ":reset";
const uint8_t gm_s68voc4rs92m2[15] = ",\"end_column\":";
const uint8_t gm_s6a2r0c9rjsfi[22] = "` is not one (\302\24715.7)";
const uint8_t gm_s6ac0uac1dtsl[62] = "{}: c-sources of package `{}` lists `{}`, which is not a file";
const uint8_t gm_s6b2qpq3tgsj8[12] = ", sha256 = ";
const uint8_t gm_s6c128h826nsg[25] = "compiler/interp/calls.gm";
const uint8_t gm_s6cs6skh2j334[17] = "FmtSpec { fill: ";
const uint8_t gm_s6f3urtqqu41d[16] = " digits after `";
const uint8_t gm_s6ket4hq2umi0[51] = "a function pointer type has one calling convention";
const uint8_t gm_s6nm27ehg597q[7] = "FsSync";
const uint8_t gm_s6qvm08vrap69[4] = ", (";
const uint8_t gm_s6t4r831mukdr[3] = ";\012";
const uint8_t gm_s6tv3tkgkodqm[12] = "` of type `";
const uint8_t gm_s6v08aos37nfe[8] = "profile";
const uint8_t gm_s70bck1t85qpv[9] = "\\x{:02x}";
const uint8_t gm_s70biagoesgq5[15] = "; gm_sptr argp";
const uint8_t gm_s71j6n6s8up14[17] = "remove the label";
const uint8_t gm_s736j3npg82a4[6] = "<end>";
const uint8_t gm_s756ctefg4er5[59] = "` is a function, which is not a value to format (\302\24721.6.1)";
const uint8_t gm_s75snq6p722c8[19] = "cannot assign to `";
const uint8_t gm_s7bgih11drnlr[66] = "integer types have no member `{}`: the {} `{}` is `{}.{}` (\302\2475.2)";
const uint8_t gm_s7bqfholfgtfq[13] = "    goto {};";
const uint8_t gm_s7ddabri39fvk[9] = "call fn ";
const uint8_t gm_s7ennks0q0vis[51] = "`p!` matches a successful result, but this is `{}`";
const uint8_t gm_s7g0chs5u30do[21] = "cannot remove {}: {}";
const uint8_t gm_s7h5sk98p4bgn[17] = "gm_format_spec(&";
const uint8_t gm_s7hi4f3a8v74u[13] = "inst->result";
const uint8_t gm_s7hkl5mqa15gm[5] = " in ";
const uint8_t gm_s7ifmhl5viqvs[10] = "keyword `";
const uint8_t gm_s7s25m3nlrif2[6] = "Float";
const uint8_t gm_s7uog2i1g7057[28] = "gm_safe_stack_pop(gm_bm{});";
const uint8_t gm_s82d2namrcvs3[17] = "__builtin_isnan(";
const uint8_t gm_s8575j3cip1vh[36] = " == 0) gm_trap(\"division by zero\", ";
const uint8_t gm_s86uh6df2eunn[20] = "with @{} label {}{}";
const uint8_t gm_s883rjv2qnofc[9] = " >= 0) {";
const uint8_t gm_s88rffcs9cj2p[12] = "std/process";
const uint8_t gm_s89md2uvrtjfh[14] = "gm_trap_bytes";
const uint8_t gm_s8b01h2tetj3e[45] = " has no default branch to use (required by `";
const uint8_t gm_s8cnl9d427e86[29] = "write the branches with `=>`";
const uint8_t gm_s8cup0kpdd4dj[14] = "invalid input";
const uint8_t gm_s8f9rv6hrr024[11] = "dependency";
const uint8_t gm_s8guqcjcce9oc[22] = "a mask (`bool` lanes)";
const uint8_t gm_s8hg242g7rb4l[3] = " -";
const uint8_t gm_s8lmgjh8bsvgp[26] = "compiler/check/exhaust.gm";
const uint8_t gm_s8mnqic20r702[7] = "&quot;";
const uint8_t gm_s8mre3qset1hp[60] = "expected a function with {} parameters, but this one has {}";
const uint8_t gm_s8pvtaofn65p9[29] = ") == 0 && __builtin_signbit(";
const uint8_t gm_s8ta4feq24fk9[12] = "step budget";
const uint8_t gm_s967qbtu9ltck[12] = "#vec [3]f32";
const uint8_t gm_s98se7jporda2[72] = " postfix operations in a row, the limit of this implementation (\302\24723.5)";
const uint8_t gm_s9bnhibq0fug8[5] = " - (";
const uint8_t gm_s9e7jg1nv469k[6] = "gm_ll";
const uint8_t gm_s9ff7kbg5s1vv[10] = " << (int)";
const uint8_t gm_s9i6iljekpsu5[87] = "this value is given by `break`, but a deferred `free` frees it on the way out (\302\24715.6)";
const uint8_t gm_s9iu5gsqog7uc[5] = "hash";
const uint8_t gm_s9lclteeapkg2[3] = "-0";
const uint8_t gm_s9md3pg6vlt5h[3] = "# ";
const uint8_t gm_s9mhd8h7bolj3[48] = "`--older-than` needs a number of days, not `{}`";
const uint8_t gm_s9nk06pmq8hl1[34] = "gamma.toml has no dependency `{}`";
const uint8_t gm_s9ok67plsnbj1[7] = "--refs";
const uint8_t gm_s9pdhp63uj9bd[7] = " s/run";
const uint8_t gm_s9rhhj2j5hs2v[36] = "`{}` is bound twice in this pattern";
const uint8_t gm_sa0ep7oknkrm1[18] = "discard the value";
const uint8_t gm_sa15idp716r2q[12] = "    print(\"";
const uint8_t gm_sa36vve0410hq[7] = "Darwin";
const uint8_t gm_sa3obh41s8f7p[70] = "`, which depends on this value: the declarations form a cycle (\302\2473.4)";
const uint8_t gm_sa42h1oh66nds[9] = "ptr_bits";
const uint8_t gm_sa6br7uea4stj[69] = "    uintptr_t na = {}, nb = {};\012    const uint8_t *pa = a, *pb = b;\012";
const uint8_t gm_sa70lf0p32gn5[28] = "`not` takes a `bool`, not `";
const uint8_t gm_sa9o54tgja188[12] = "powerpc64le";
const uint8_t gm_sa9ukgikn2pki[26] = "`{}` is not a struct type";
const uint8_t gm_saaijhb2us085[61] = "`{}` has a variant `{}`, so `{}.{}` would name both (\302\2477.10)";
const uint8_t gm_sadbpc0umj5ds[129] = "` is declared in another module: a function is declared in the namespace of a type in the module that declares the type (\302\2477.10)";
const uint8_t gm_sah1jmr01nidj[5] = "Free";
const uint8_t gm_sahahh1a40c5c[37] = "missing argument for the parameter `";
const uint8_t gm_sahjmrj1mjf77[8] = "{}{}.gm";
const uint8_t gm_sajbccb18c45d[6] = "Quote";
const uint8_t gm_sajo3kdi51jpa[10] = "bits = {}";
const uint8_t gm_sam1nkbp8dhs9[16] = "if ((uintptr_t)";
const uint8_t gm_samej00h4ubf3[10] = "__clang__";
const uint8_t gm_sao8o4uk8stf6[4] = "{}/";
const uint8_t gm_saq7q763oq882[48] = "{} is not a directory (`gamma new` creates one)";
const uint8_t gm_sar5aak6f8jpo[44] = "internal error: return from a missing frame";
const uint8_t gm_sarlhchtvv77m[13] = "--show-error";
const uint8_t gm_sasg9nroe4gk1[4] = "fma";
const uint8_t gm_sasocllalvlsg[7] = "|{}:{}";
const uint8_t gm_sb02cov56i977[8] = ", cx);\012";
const uint8_t gm_sb2rimopi40u7[39] = "    uint64_t n = GM_LD(uintptr_t, v + ";
const uint8_t gm_sb3m1tn1btt4p[9] = "; if (tl";
const uint8_t gm_sb51su7k16jou[13] = "report_notes";
const uint8_t gm_sb5j6apm5mfoq[31] = "` already exists in gamma.toml";
const uint8_t gm_sb71rivinn7pn[10] = "op {}.{}\012";
const uint8_t gm_sb7kik80lfbge[11] = "{}:{}:{}: ";
const uint8_t gm_sb88rajuutaep[4] = "esc";
const uint8_t gm_sba22t7gjfmfo[29] = " more lines contain all of: ";
const uint8_t gm_sbabluaguu2bc[51] = "invalid template (in an instantiation used here): ";
const uint8_t gm_sbgcf6rjaqh5h[8] = " {\012    ";
const uint8_t gm_sbgepjj6hgjej[4] = "Set";
const uint8_t gm_sbnl5kqr464tc[21] = "default_for_instance";
const uint8_t gm_sbo1c1kpq53tj[31] = "to close the pattern arguments";
const uint8_t gm_sbuhie0vb9t62[9] = "pat-wild";
const uint8_t gm_sc3pq8972q5i0[15] = "is_signed = {}";
const uint8_t gm_sc5qopgd7dm66[8] = "Display";
const uint8_t gm_sce9ak22luehr[27] = "#define GM_FREESTANDING 1\012";
const uint8_t gm_scfama5f5jm1j[25] = "__builtin_unreachable();";
const uint8_t gm_scggaq5euuhe7[19] = "  at <repl>:{}:{}\012";
const uint8_t gm_sciqh24mne54a[4] = "<p>";
const uint8_t gm_sckqm6be9dvme[13] = "[profile.{}]";
const uint8_t gm_scl6is0vlr1m0[62] = "`{}` is not a library name: use letters, digits and `_ . + -`";
const uint8_t gm_scm68iob7m83n[54] = "native back end: block {} is gone to but was not made";
const uint8_t gm_scmcg8350emvu[19] = "invalid template: ";
const uint8_t gm_scq68dvp20iat[38] = "` applies only to a function (\302\24715.7)";
const uint8_t gm_scttf7jtr4fn9[6] = "gm_cs";
const uint8_t gm_scumr3cdeol3i[13] = "grow_mem_buf";
const uint8_t gm_scviua4g9o7rp[62] = "`{}` is a variable, so its value is not known at compile time";
const uint8_t gm_sd0rfmo1vm5au[12] = "alloc_check";
const uint8_t gm_sd2ioiubqiqs5[46] = "({} > {} \077 ({}){} - ({}){} : ({}){} - ({}){})";
const uint8_t gm_sd3aml2dc6u3v[74] = "bool evok{} = gm_env_var((const uint8_t *)np{}.ptr, nn{}, &ev{}, &evn{});";
const uint8_t gm_sd5r0412dj6fb[15] = "unwrap of null";
const uint8_t gm_sd6pco3h20eto[41] = "native back end: {} ({}) after {}: {}\012{}";
const uint8_t gm_sd6t9e70pfcub[29] = "the exponent is larger than ";
const uint8_t gm_sd8fspu6fb893[61] = "`{}` is not needed: the struct embeds the slice with `using`";
const uint8_t gm_sd9regb2pbgv1[8] = "payload";
const uint8_t gm_sdajtpr06648l[6] = " file";
const uint8_t gm_sdbvbbg6vc50j[27] = "-Wl,--thinlto-cache-dir={}";
const uint8_t gm_sdd9j9qgq2abj[29] = "memcpy(&{}, &{}, sizeof {});";
const uint8_t gm_sddmbtkcc2n83[11] = "#simd [{}]";
const uint8_t gm_sdeu8nuc597e8[19] = "__atomic_fetch_sub";
const uint8_t gm_sdft8ov6bb7s6[8] = "Checked";
const uint8_t gm_sdhlphf1ucpbo[18] = "    return GM_LD(";
const uint8_t gm_sdj9af8hu07uk[18] = "constructing `{}`";
const uint8_t gm_sdjfsrjr2b2ke[2] = "r";
const uint8_t gm_sdl2p325mjqbt[63] = "this `return` is not needed: the function ends with this value";
const uint8_t gm_sdod3eg1hkfc3[8] = "` is `@";
const uint8_t gm_sdqn7n16togpr[29] = " must be an array of strings";
const uint8_t gm_sdsb9longvn22[40] = "not supported by the C back end yet: {}";
const uint8_t gm_sdu3h28udk8s9[13] = "gm_mix64(h, ";
const uint8_t gm_sdu7bd5v9q750[65] = "static bool {}(gm_node *cx, const gm_type *d, const void *v, {})";
const uint8_t gm_sduk7s8m3amo6[12] = "intrinsic @";
const uint8_t gm_se04n7tgfgnvh[6] = "[0].f";
const uint8_t gm_se23d1hoq85r1[5] = "data";
const uint8_t gm_se2brnqtr8fht[13] = "  v{} = {}{}";
const uint8_t gm_sear9h0hhleaj[6] = "lc_br";
const uint8_t gm_secneq49c8dtf[36] = "` (`gamma lint --rules` lists them)";
const uint8_t gm_seed2psedl17j[48] = "({} \077 {} : {}({}.code, {}.env, {}, {}, {}, {}))";
const uint8_t gm_seh5nimip6vkm[15] = "function value";
const uint8_t gm_selmtbgalekup[10] = " {} {}{};";
const uint8_t gm_semec5mr3jo2t[73] = "`{}` has no methods; `a[..]` is a slice of its elements, which has `.{}`";
const uint8_t gm_sepu95c7o773o[6] = "Cover";
const uint8_t gm_ser25dconuss7[7] = "header";
const uint8_t gm_serk0pt9jcvpr[14] = "GAMMA_RUNTIME";
const uint8_t gm_serrj3jlgmkb6[243] = "    if (file != NULL) {{ size_t fl = strlen(file); uint64_t cf = gm_safe_stack_push(&fc_f, (void *)file, fl); gm_safe_val_store_ptr(loc.b, loc.c, {}, {}, (gm_sptr){{(uintptr_t)file, cf}}); GM_ST(uintptr_t, loc.b + {} + {}, (uintptr_t)fl); }}\012";
const uint8_t gm_sesqjijoh7km4[9] = " \302\265s/run";
const uint8_t gm_setdfq42nhg1q[5] = "'\\r'";
const uint8_t gm_sf20puqngp9vm[9] = "index.{}";
const uint8_t gm_sf37jkpot59cu[54] = "_Static_assert(sizeof({}) == {} && _Alignof({}) == {}";
const uint8_t gm_sf4qubhm4h2hm[32] = "this use fixed the type as `{}`";
const uint8_t gm_sf5jsgjp29cqn[14] = "thread_detach";
const uint8_t gm_sf93gl3ml6fhc[4] = " y`";
const uint8_t gm_sf95vtk76dt5j[21] = "parse_untagged_union";
const uint8_t gm_sf9nvp09l65v3[17] = "integer too long";
const uint8_t gm_sfcgvtliokb7a[28] = ", so this spread must have ";
const uint8_t gm_sfd2hpva2vj33[20] = "<unprintable error>";
const uint8_t gm_sfeb57kq1r2n4[4] = ".. ";
const uint8_t gm_sfflovsm8rlpo[51] = "`#soa` allocation is missing from the core library";
const uint8_t gm_sfg8mkf2826qa[5] = " += ";
const uint8_t gm_sfggcm2ak7679[20] = "handler-ref {} [{}]";
const uint8_t gm_sfhb5i19r421v[6] = "<h{}>";
const uint8_t gm_sfrcaft0lo33k[60] = "only `@static_assert` may appear as a top-level declaration";
const uint8_t gm_sfrrtib86oiig[23] = "(intptr_t)((uintptr_t)";
const uint8_t gm_sfu9jja65n43a[30] = "compiler/native/lower_inst.gm";
const uint8_t gm_sfvspsnv23gbt[7] = "subdir";
const uint8_t gm_sg07f6nomsq9e[5] = " (C)";
const uint8_t gm_sg1pc6fb3gsqc[26] = "` may free or move what `";
const uint8_t gm_sg25rp8qmrbme[57] = "unknown lint rule `{}` (`gamma lint --rules` lists them)";
const uint8_t gm_sg58j44mq0qb5[61] = "`{}` is a compile-time value parameter, but a type was given";
const uint8_t gm_sg70ne63778bl[10] = " scale {}";
const uint8_t gm_sg90up8jjg51i[15] = "fmt_float_spec";
const uint8_t gm_sg9f179omsuch[12] = "if {} => {}";
const uint8_t gm_sg9p9tqjtk124[21] = "ULL, NULL, 0, 0))(a)";
const uint8_t gm_sgal4nbdtbtvo[18] = "gm_buf_free(&{});";
const uint8_t gm_sgbib360sn2mu[131] = "this conversion gives the literal's variable the type `{}` (\302\2476.5); `.trunc({})` or `.checked({})` would convert from its own type";
const uint8_t gm_sgbklk5omjecv[29] = "` does not apply to a struct";
const uint8_t gm_sgdlkdblgd4tn[32] = "`: file or directory not found\012";
const uint8_t gm_sgemh066sqogf[4] = "<<%";
const uint8_t gm_sghthopsiu72a[10] = "(&{}.ptr)";
const uint8_t gm_sgkuqlapm8vur[12] = "`~` on `{}`";
const uint8_t gm_sgn4b569h4fbi[9] = "gm_sptr ";
const uint8_t gm_sgnt3t4lgofos[35] = "` differ and are not both pointers";
const uint8_t gm_sgooul7ab8sa1[65] = "invalid free of {:#x}: the heap block there has {} bytes, not {}";
const uint8_t gm_sgpahsg79gte4[26] = "expected `{}`, found `{}`";
const uint8_t gm_sgrkf3bk77nul[17] = "__builtin_inf())";
const uint8_t gm_sgrtfciq340r4[42] = "    if (ta == ({}){}) return {}({}, {});\012";
const uint8_t gm_sgrv5qufpkvf8[7] = "</dl>\012";
const uint8_t gm_sgtlutvecf7kf[46] = "cannot run {}: the process cannot be started\012";
const uint8_t gm_sh1e27cf0k9if[6] = "{}:;\012";
const uint8_t gm_sh4hnt2nt83rq[107] = "cannot assign to `{}`: parameters are immutable; to change it, copy it into a variable: `v := {}` (\302\24711.2)";
const uint8_t gm_sh5prd89hpoup[85] = "`@fiber` takes a function pointer, its argument and a stack: `@fiber(f, arg, stack)`";
const uint8_t gm_sh7dg9dli11hk[50] = "`.shuffle` makes a vector of one lane per index: ";
const uint8_t gm_sh7ob55fi0i62[26] = "to close the array length";
const uint8_t gm_sh98n1rjca3dc[130] = "(cx, a, file, line, col);\012        gm_safe_stack_pop(mark);\012    }\012    if (b.data) gm_buf_free(&b);\012    return gm_unw.kind != 0;\012}\012";
const uint8_t gm_sha819aic5lkk[22] = "no element named `{}`";
const uint8_t gm_shakeh6dfb84i[17] = "Content-Length: ";
const uint8_t gm_shesnhdok5fgk[55] = ") gm_trap(\"float to integer conversion out of range\", ";
const uint8_t gm_shg24ogv0rnt4[14] = "the results `";
const uint8_t gm_shjri07u8kc84[27] = "gm_unw.code = (uint8_t){};";
const uint8_t gm_shl5hekt9ba4l[19] = "calling this value";
const uint8_t gm_shmknkannurll[5] = "bind";
const uint8_t gm_shmpls8n0g8h9[4] = " |\012";
const uint8_t gm_shne2m0cj5kgi[6] = "floor";
const uint8_t gm_shnk1stovqggp[5] = "<th>";
const uint8_t gm_shnkfdgrsoopu[4] = "_t ";
const uint8_t gm_shq8f6lkq6s9m[14] = "(uint8_t)({})";
const uint8_t gm_shqein5ip3gpn[19] = "completionProvider";
const uint8_t gm_shqvr1vn78f0b[54] = "typedef struct {{ _Alignas({}) uint8_t b[{}]; }} {};\012";
const uint8_t gm_sht5iivcbi64u[12] = "` requires ";
const uint8_t gm_shtuc6se4lilq[7] = "EnvVar";
const uint8_t gm_shv1k5m05egbe[6] = "<tmp>";
const uint8_t gm_si2pj4mpn1kn5[11] = "for (;;) {";
const uint8_t gm_si3s44ll3u1p2[42] = "cannot infer which `{}` this performs; {}";
const uint8_t gm_si56o26p8hqsl[8] = "ppc64le";
const uint8_t gm_si5gf6931vagv[11] = "type-name ";
const uint8_t gm_si68bogf7eu32[8] = "_result";
const uint8_t gm_si6fvebhspqjd[15] = "</strong></em>";
const uint8_t gm_si6ooauhec559[5] = "lane";
const uint8_t gm_si7vj1dcaqhfd[5] = "[{}]";
const uint8_t gm_sica240oidke0[8] = "({})~{}";
const uint8_t gm_sie82oc0ua5dm[3] = ">\012";
const uint8_t gm_sif4kr35r5dhh[81] = "unknown calling convention `.{}`; the conventions are `.C`, `.SysV` and `.Win64`";
const uint8_t gm_siflgunfq3r7b[11] = "an integer";
const uint8_t gm_sig2nnitvlrl8[140] = "` rounds a float; an integer converts with `.to(T)`, which traps if the value does not fit, or `.wrap(T)`, which keeps the low bits (\302\2476.6)";
const uint8_t gm_sii138mtijnlu[32] = "gm_safe_int_to_ptr((uintptr_t)(";
const uint8_t gm_sijhi2d4gchim[10] = "make_func";
const uint8_t gm_sijpms9e3mhjg[14] = "callees_first";
const uint8_t gm_sik1l49uru5dh[13] = "thread_yield";
const uint8_t gm_sims8gu714a9a[14] = "-Wl,-rpath,{}";
const uint8_t gm_siqgrmkn8n4vn[8] = "FsClose";
const uint8_t gm_siqsbrpca71dl[19] = "` is not (\302\2475.6.4)";
const uint8_t gm_siutthg031g03[63] = "(gm_sptr code, void *env, gm_node *cx, gm_sptr d, uintptr_t n)";
const uint8_t gm_sivqd3ognlec3[6] = " {}{}";
const uint8_t gm_sj0tu4mea4egk[5] = " & ~";
const uint8_t gm_sj21lfdl9q0t4[6] = "#soa ";
const uint8_t gm_sj2f7h0km68ut[32] = "`#trap_hook` takes no arguments";
const uint8_t gm_sj2jft9n0jm50[3] = "\\'";
const uint8_t gm_sj3cmvbmi7cm6[9] = "template";
const uint8_t gm_sj7osq6sb8i2r[108] = ") is not in gamma.lock or the lock is out of date; it cannot be resolved with --offline (run `gamma fetch`)";
const uint8_t gm_sjaapc5hanq0p[5] = " *)a";
const uint8_t gm_sjb713eltfa88[112] = "this call is not an iterator (it returns `{}` and yields nothing), but the parameter takes an iterator (\302\24713.5)";
const uint8_t gm_sjc00l2ljprs2[4] = "~{}";
const uint8_t gm_sjcgs2v314rl7[19] = "gamma: cannot run ";
const uint8_t gm_sjg1ri23hm753[6] = "local";
const uint8_t gm_sjgq6omn7612c[540] = "# Working on {}\012\012{} is a Gamma package (`gamma.toml`). Gamma's rules differ from other languages (effects after\012`needs`, `is` for equality, no shadowing, no implicit conversions), so read `gamma primer` before\012writing code, and look up a rule a diagnostic cites (\302\247N.M) with `gamma spec N.M`.\012\012- Check after every edit: `gamma check .`\012- Run the tests: `gamma test .`\012- Format: `gamma fmt .`\012- Run: `gamma run .`\012- The API of a library module: `gamma doc std/str` (or `std/fs`, `std/io`, ...); signatures only: `gamma doc --brief std/str`\012";
const uint8_t gm_sjl0s4joed61f[15] = "({})({} {} {})";
const uint8_t gm_sjljm9omp36ob[52] = "`{}` is an effect set, not a single effect (\302\24712.3)";
const uint8_t gm_sjvgkv27ovi7g[48] = "`v` and `w` of `{}` together have lanes 0 to {}";
const uint8_t gm_sk0nn1pgdgqac[19] = "gm_safe_heap_remap";
const uint8_t gm_sk2tgsi47prt7[14] = "_Bool is_err;";
const uint8_t gm_sk3ds49kbq6g1[81] = "this value points into {}, which ends with the block it is the value of (\302\24715.6)";
const uint8_t gm_sk6ueggk5ji6v[10] = "operation";
const uint8_t gm_sk8325ro61m75[12] = "HeapPartEnd";
const uint8_t gm_sk8llgi7v27a5[127] = "this value is given by `break`, but a deferred call of `{}` may free or move the memory it points into on the way out (\302\24715.7)";
const uint8_t gm_skapbb3maknat[5] = "Bits";
const uint8_t gm_skdlh41j251c6[8] = ".rodata";
const uint8_t gm_skdv3lmatcupg[21] = "static __attribute__";
const uint8_t gm_skeepuem8d2t1[21] = "unterminated ' quote";
const uint8_t gm_skf282h8e3q1e[49] = "cannot run {}: the process cannot be waited for\012";
const uint8_t gm_skfdav0cuo9ri[14] = "perform {} {}";
const uint8_t gm_skfrgfcfg8vrf[36] = "internal error: a fiber disappeared";
const uint8_t gm_skh4rkm9k1elb[8] = "</code>";
const uint8_t gm_skjltb6l69n5p[11] = "negating `";
const uint8_t gm_skncrb7cb0ivn[22] = "` does not declare it";
const uint8_t gm_skppsju05jjq8[26] = "(const gm_tmpl *)({}.ptr)";
const uint8_t gm_skqca6hfr9kpi[30] = "    if (n == 0) return true;\012";
const uint8_t gm_sktjfeu2a0ava[15] = "union {{ {} }}";
const uint8_t gm_sl0oflhpdomi7[5] = "fast";
const uint8_t gm_sl1vmn7v60mdn[6] = "gm_cr";
const uint8_t gm_sl34v6fvasecs[31] = "to close the clause parameters";
const uint8_t gm_slff7lshtgu6r[42] = "dependency cycle between declarations: {}";
const uint8_t gm_slhllpfip1vpg[3] = " l";
const uint8_t gm_slihpvinlr4pp[30] = "compiler/native/lower_safe.gm";
const uint8_t gm_slipvb5272ocn[4] = ")))";
const uint8_t gm_sll03ulrg0frn[81] = "a second-class function cannot be {}; use a function pointer `^fn(\342\200\246)` (\302\24711.6)";
const uint8_t gm_slpekm89q5lb3[29] = "empty identifier segment in ";
const uint8_t gm_slqkungvid762[15] = "]; uint64_t c[";
const uint8_t gm_sls4i30cdmq9s[26] = "static const void *const ";
const uint8_t gm_sltqebpmj61tp[3] = "us";
const uint8_t gm_sluco9qbar70k[10] = "aggregate";
const uint8_t gm_sm03uudimlmgi[59] = "the operands of `{}` have different types: `{}` and `{}`{}";
const uint8_t gm_sm7p819bg8637[13] = "string_value";
const uint8_t gm_sm8lk58tvpvg6[25] = ")gm_safe_check_fn(code, ";
const uint8_t gm_sm9m81v5v04r9[12] = "gm_node *n;";
const uint8_t gm_smaguor10so8u[12] = "=http,https";
const uint8_t gm_smarqt2mi26ea[7] = "{}.len";
const uint8_t gm_smdjnv4d2cfrh[31] = " through a different allocator";
const uint8_t gm_smenhaait5aek[51] = "the result could be called without a handler for `";
const uint8_t gm_smerqm8g793l6[2] = "&";
const uint8_t gm_smimi08sfrg0n[5] = "path";
const uint8_t gm_smmdc12kfegnc[15] = "parse_enum_lit";
const uint8_t gm_smos9ggka3uc3[10] = "<session>";
const uint8_t gm_smpdttgra9a1b[85] = "a thread runs a `^fn(arg: rawptr) needs Sys` with the C calling convention, not `{}`";
const uint8_t gm_smurk4n2ra6mi[11] = "this index";
const uint8_t gm_smv96er1uehm8[94] = "a function pointer performs only the effects in its type, and `{}` is not among them (\302\24711.7)";
const uint8_t gm_smviu3logd6du[4] = "; i";
const uint8_t gm_sn0785fueq6ki[64] = "internal error: formatting would change token {} ({} became {})";
const uint8_t gm_sn12gub8tjj5h[6] = "zero:";
const uint8_t gm_sn2nv9doqtqt3[5] = "] < ";
const uint8_t gm_sn3tcnrle7f4r[4] = ":\012\012";
const uint8_t gm_sn4gb2qts08ck[14] = ", inclusive: ";
const uint8_t gm_sn6kc8j7viv9e[19] = "uintptr_t {} = {};";
const uint8_t gm_sn6sqlran7h3r[7] = "resume";
const uint8_t gm_snboa22b96bbc[4] = "dir";
const uint8_t gm_snc5ns3akncuq[6] = "count";
const uint8_t gm_snf877edekrff[11] = "  = note: ";
const uint8_t gm_snftglmif3ta2[11] = "underscore";
const uint8_t gm_snh4bqal7ilnv[55] = "    if (n != GM_LD(uintptr_t, {} + {})) return false;\012";
const uint8_t gm_snoq0o06l5uns[15] = "try {} lift {}";
const uint8_t gm_snqbu1qqmr5lp[4] = "sub";
const uint8_t gm_snr2l2v2pqfua[4] = "vec";
const uint8_t gm_snsdttqt02uug[12] = "{} (from C)";
const uint8_t gm_sntddact5d6vp[4] = "*{}";
const uint8_t gm_so1cj5pdd8ana[20] = "unterminated string";
const uint8_t gm_so2pnermu207h[23] = "`{}` is declared twice";
const uint8_t gm_so3hnoui8sg80[12] = "`@variants(";
const uint8_t gm_so3qrsvnd4euf[12] = "nfields = 0";
const uint8_t gm_so4mj8r7k5aek[3] = "0o";
const uint8_t gm_so52klh2mgoce[23] = "cannot download {}: {}";
const uint8_t gm_so597te7oecin[72] = "dependency `{}` of `{}`: the path `{}` does not exist in the repository";
const uint8_t gm_sobnp9i68hvdj[16] = "--no-same-owner";
const uint8_t gm_soddt1qk53ki9[8] = "dv_join";
const uint8_t gm_sodi7jjra685n[6] = "gm_wb";
const uint8_t gm_soeesub7ccc96[31] = "argument {} is not valid UTF-8";
const uint8_t gm_soen72f0a3ekq[19] = "inline_calls again";
const uint8_t gm_sogv4el7uffui[58] = "invalid mode `{}` in {}: use debug, checked, safe or fast";
const uint8_t gm_soi4hbchhjloe[4] = "var";
const uint8_t gm_sok6cqmanrjko[92] = "`#invalidates` names the parameters whose memory a call may free or move: `#invalidates(l)`";
const uint8_t gm_soka1k58t5da3[16] = "a copy of gamma";
const uint8_t gm_soqhrfmr1feii[7] = " run, ";
const uint8_t gm_sovn1qud9dmh0[70] = "` is a compile-time parameter, whose value is not known here (\302\24716.5)";
const uint8_t gm_sp0ag7curvl4o[42] = "internal error: a copy between non-slices";
const uint8_t gm_sp4426g665gvh[53] = "}} else if ({}.event_fiber == {} && !gm_unw.kind) {{";
const uint8_t gm_sp6arm6po2khp[20] = "; uint64_t gm_cap_l";
const uint8_t gm_sp7fbepv94vjk[3] = "es";
const uint8_t gm_sp8ppesjprts0[67] = "), and --locked was given; run `gamma fetch` and commit gamma.lock";
const uint8_t gm_sp8uk3g6rvbme[152] = "checksum mismatch for package {} (expected {}, found {}); gamma.lock was edited or the cached {} {} was modified (`gamma cache clean --all` removes it)";
const uint8_t gm_spa4t2l419v39[14] = " parameter(s)";
const uint8_t gm_spfda095eoqse[34] = "parameter types are required here";
const uint8_t gm_spki3o9t7n682[4] = "own";
const uint8_t gm_spm0cds2upaql[7] = "` are ";
const uint8_t gm_spqmq1ln67me5[79] = "gamma: cannot start the language server process; serving without a supervisor\012";
const uint8_t gm_sps7gfr3iknaa[5] = "let ";
const uint8_t gm_spvfph5mfb023[16] = "(uint8_t)({}{})";
const uint8_t gm_spvg0rt0dloah[9] = "callconv";
const uint8_t gm_spvqf4hejjdbj[7] = "++) r[";
const uint8_t gm_sq0dqiq83b924[9] = "function";
const uint8_t gm_sq5grn4267090[63] = "an assignment target is a place, not a named or spread element";
const uint8_t gm_sq64eqmcuoej6[15] = " values, not `";
const uint8_t gm_sq74d2mm90j1l[12] = "(intptr_t)(";
const uint8_t gm_sq75i0jov46r1[63] = "{}(GM_LD(void *, &{}), GM_LD(uintptr_t, (uint8_t *)&{} + {}));";
const uint8_t gm_sq9jk07jm2tgi[10] = ".align = ";
const uint8_t gm_sq9ngpqr0m7ek[31] = "unterminated character literal";
const uint8_t gm_sqfrv3g5v9m2n[5] = "load";
const uint8_t gm_sqhtkmjf7oi52[24] = "this value points into ";
const uint8_t gm_sqkn3op33hp4i[24] = ", __ATOMIC_RELAXED)) {}";
const uint8_t gm_sql0in48r61nd[5] = " || ";
const uint8_t gm_sql5f30410gqn[20] = "gamma: `--run-test=";
const uint8_t gm_sqlp5qu42o606[11] = "`x.{}({})`";
const uint8_t gm_sqmd0r48ameas[7] = "({}{})";
const uint8_t gm_sqng9e86ibuo8[19] = "{}{}, {}, {}, {});";
const uint8_t gm_sqnhbdef81e90[10] = "(&{}.cap)";
const uint8_t gm_sqo53qdk8p225[8] = ".ptr % ";
const uint8_t gm_sqqlqus41v6vq[12] = "GM_ZERO({})";
const uint8_t gm_sqri8tum3tpfm[3] = "Eq";
const uint8_t gm_squedv51820an[5] = "null";
const uint8_t gm_sr0eglvffdcak[8] = "gm_asm_";
const uint8_t gm_sr2i0hp71qc0v[6] = "ULL, ";
const uint8_t gm_sr2oeunjjbqtf[14] = "fields = {}_f";
const uint8_t gm_sr2qa646easkn[56] = "`: it is declared in a dependency, outside this package";
const uint8_t gm_sr3et5tffndla[28] = "cannot run the C compiler `";
const uint8_t gm_sr486u97qk9sk[13] = "math vectors";
const uint8_t gm_sr54681eccerj[11] = "module {}\012";
const uint8_t gm_sr5hmn4fnbh3s[3] = "_f";
const uint8_t gm_sr82af5e87dso[54] = "internal error: no handler declaration for the effect";
const uint8_t gm_sr8o3r2mb0he1[81] = "this returns {} a temporary array, which dies when the function returns (\302\24715.1)";
const uint8_t gm_srapck7sfu75m[34] = "`.bits` cannot read `{}` here: {}";
const uint8_t gm_srd2ukct5o1qh[6] = ".tmp-";
const uint8_t gm_sri0h4dm5d3ul[17] = "a parameter name";
const uint8_t gm_srjo6vku5gka5[20] = "the other candidate";
const uint8_t gm_srlklqc70q6ju[3] = "_c";
const uint8_t gm_srltb43nuabaq[5] = "item";
const uint8_t gm_srrjdhjujsp18[16] = "for (uint32_t k";
const uint8_t gm_srrqh3pev0igg[9] = "an array";
const uint8_t gm_ss1tfcodfeqeu[3] = "cv";
const uint8_t gm_ss3f6irsroj9l[37] = "does not target {}, which `{}` names";
const uint8_t gm_ss3tptge0i2av[36] = "workspace/didChangeWorkspaceFolders";
const uint8_t gm_ss8lvrvkhracl[21] = " = (gm_node){.eff = ";
const uint8_t gm_ss8mnjves3ogt[12] = "lir_analyze";
const uint8_t gm_ss9fj8tanu5jn[51] = "` is not allowed in an untyped constant expression";
const uint8_t gm_ssernqr4cfhok[32] = " != 0) (void)gm_safe_check_r(np";
const uint8_t gm_ssf1r8m922l8a[16] = "(field: value)`";
const uint8_t gm_ssgnvuivrkqi2[84] = "`continue` finishes the clause with `()`, but the operation returns `{}` (\302\24712.7.1)";
const uint8_t gm_ssj9o3d4o7kbv[43] = "-byte pointers; only 4 and 8 are supported";
const uint8_t gm_ssn1v6q1cq4so[3] = " w";
const uint8_t gm_sso7iusdc4q0g[11] = "gm_pr{}_{}";
const uint8_t gm_sspppdgt1j7r3[29] = "cannot read GAMMA_RUNNER: {}";
const uint8_t gm_ssqg2h6hrn099[9] = "comptime";
const uint8_t gm_ssscpugolo2j1[37] = "bool {} = ({})({} >> (int){}) != {};";
const uint8_t gm_sstr4ffsnqfee[6] = " ^ 1)";
const uint8_t gm_ssvpi8gpvt9jm[10] = "gm_{}({})";
const uint8_t gm_st027n235d4us[45] = "`#fuel(n)` takes a positive integer constant";
const uint8_t gm_st0caaee167rh[24] = ";\012gm_fprop:\012    return ";
const uint8_t gm_st3p5nb1e6cc8[5] = "core";
const uint8_t gm_st5l3qgm06gag[18] = " elements (\302\2477.9)";
const uint8_t gm_st5oflrv0tmc6[21] = "__ORDER_BIG_ENDIAN__";
const uint8_t gm_st7pul9bg6mqu[8] = "no body";
const uint8_t gm_st943craifob3[31] = "duplicate tuple element name `";
const uint8_t gm_stapduvfaru1r[68] = "` and yields nothing), but the parameter takes an iterator (\302\24713.5)";
const uint8_t gm_stc3e0j0moc2h[5] = ") & ";
const uint8_t gm_stclkv4qnta30[9] = "env_args";
const uint8_t gm_stcra6t86qfhh[4] = "]; ";
const uint8_t gm_std3g89n1j9ln[8] = "int16_t";
const uint8_t gm_std91rqsr8j0b[7] = " quote";
const uint8_t gm_stebpdkdauq9p[6] = "--toc";
const uint8_t gm_steedqlnueqqr[8] = "__error";
const uint8_t gm_stf78sip9123r[58] = "` literal takes no postfix operators; parenthesize it: `(";
const uint8_t gm_stfor4qir1ijs[14] = "gm_heap_alloc";
const uint8_t gm_stn0r86gl3sc3[13] = "  import {} ";
const uint8_t gm_stotuneqhj37e[36] = "` on a branch or tag (required by `";
const uint8_t gm_stpdu6olnph3l[33] = "the C back end cannot translate ";
const uint8_t gm_stqiimqtsnd8d[9] = "union { ";
const uint8_t gm_sttp5u65omp7t[15] = "selectionRange";
const uint8_t gm_stvgh52bfcgit[52] = " (`!e` makes an error; logical negation is `not e`)";
const uint8_t gm_su2ndlglvt2c0[11] = ", fb->arg)";
const uint8_t gm_su2vudghakb3u[55] = "a `@write` sink is a `fn(bytes: []const u8)`, not `{}`";
const uint8_t gm_su42nkrseeged[18] = "` has no element ";
const uint8_t gm_su71itml70ikf[5] = "r->a";
const uint8_t gm_su7ft5rc766n4[3] = "eE";
const uint8_t gm_su857f8o8i6a0[13] = "(void *)&F.w";
const uint8_t gm_sua89kt0f2v9n[30] = "struct {} {{\012    gm_frame h;\012";
const uint8_t gm_suatl193icom4[41] = "a function body after the `where` clause";
const uint8_t gm_sufbh0g4mbom0[11] = "end_thread";
const uint8_t gm_suftpl3n8736g[5] = "({})";
const uint8_t gm_suifusi0pb6s0[12] = "the label `";
const uint8_t gm_sujvknhnh5am8[19] = "an `if` expression";
const uint8_t gm_suketc630ddb9[61] = "a constant pattern needs an integer, `bool` or string, not `";
const uint8_t gm_sumd85rpgjjrv[9] = "{}tir {}";
const uint8_t gm_supi6mhbcvtna[5] = "git+";
const uint8_t gm_supobfk7sjp99[48] = "{}: source file is not valid UTF-8 (at byte {})";
const uint8_t gm_suvf0cqih9u7i[17] = "kind = GM_K_BOOL";
const uint8_t gm_suvpgtuh49tp7[20] = "({} < 0 \077 -{} : {})";
const uint8_t gm_sv7lsha1e0i8r[13] = "this builtin";
const uint8_t gm_sv8qamggba7e1[18] = "({})(({}){} & {})";
const uint8_t gm_sv9j89ufns35b[16] = "[dependencies]\012";
const uint8_t gm_svd1idu6ksvnb[90] = "    if (file != NULL) { const void *fp = file; uintptr_t fl = strlen(file); memcpy(loc + ";
const uint8_t gm_svg70al9ibq8e[56] = "`{}(field: value)` names exactly one field of the union";
const uint8_t gm_svhe917rela4j[20] = "` has none (\302\24716.8)";
const uint8_t gm_svksed7nkdegg[25] = "compiler/lsp/features.gm";
const uint8_t gm_svld8cc4ptomt[16] = " does not exist";
const uint8_t gm_svocs6aii9rqg[75] = "`{}` contains itself by value and would be infinitely large; use a pointer";
const uint8_t gm_svvuql4te1jp4[9] = "ptr-type";
void *const gm_hl59qhlpefb8_sso7d0d[] = {(void *)gm_f_for_body_06va7u3_sso7d0d};
void *const gm_hl5aqi4imlms[] = {(void *)gm_f_for_body_vgf3305};
void *const gm_hlbghss76p66[] = {(void *)gm_f_for_body_nn16jt1};
void *const gm_hlcmc42shhek[] = {(void *)gm_f_for_body_h3ujpb1};
void *const gm_hlqm5bbp9520[] = {(void *)gm_f_for_body_jla4pqb};
