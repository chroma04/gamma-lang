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
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct gm_csia7oevr2u0fk { _Bool f0; unsigned __int128 f1; } gm_csia7oevr2u0fk;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t a[16]; } gm_t51b2en4qp02s;
typedef struct { uint8_t f0; uint8_t p1[15]; unsigned __int128 f1; } gm_t86h6hhm6d76n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { __int128 f0; } gm_tpl3q6e8s9qo1;
typedef struct { unsigned __int128 f0; } gm_tsn2omssg6cpf;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
_Static_assert(sizeof(gm_csc7lc6jlkqkuq) == 16 && _Alignof(gm_csc7lc6jlkqkuq) == 8 && offsetof(gm_csc7lc6jlkqkuq, f0) == 0 && offsetof(gm_csc7lc6jlkqkuq, f1) == 8, "layout of `Mark`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
_Static_assert(sizeof(gm_csia7oevr2u0fk) == 32 && _Alignof(gm_csia7oevr2u0fk) == 16 && offsetof(gm_csia7oevr2u0fk, f0) == 0 && offsetof(gm_csia7oevr2u0fk, f1) == 16, "layout of `NumVal`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; uint64_t f2; gm_b16_8 f3; } gm_t2jeg3bg7sfqa;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t51b2en4qp02s) == 16 && _Alignof(gm_t51b2en4qp02s) == 1 && offsetof(gm_t51b2en4qp02s, a) == 0, "layout of `[16]u8`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; gm_tn68el8d14vku v1; gm_tf5srh4mp4b3i v2; uint8_t v3; void * v4; uint32_t v5; } f1; } gm_t76123gfet73g;
_Static_assert(sizeof(gm_t86h6hhm6d76n) == 32 && _Alignof(gm_t86h6hhm6d76n) == 16 && offsetof(gm_t86h6hhm6d76n, f0) == 0 && offsetof(gm_t86h6hhm6d76n, f1) == 16, "layout of `NumVal`");
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_ttovhfee8mf28 f0; uint8_t f1; uint8_t pe[3]; } gm_tg5lql6itufk7;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tpl3q6e8s9qo1) == 16 && _Alignof(gm_tpl3q6e8s9qo1) == 16 && offsetof(gm_tpl3q6e8s9qo1, f0) == 0, "layout of `(i128,)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_tsn2omssg6cpf) == 16 && _Alignof(gm_tsn2omssg6cpf) == 16 && offsetof(gm_tsn2omssg6cpf, f0) == 0, "layout of `(u128,)`");
typedef struct { gm_t86h6hhm6d76n f0; uint8_t f1; uint8_t pe[15]; } gm_tsp9ul70rnkg6;
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(u8, u32)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t2jeg3bg7sfqa) == 40 && _Alignof(gm_t2jeg3bg7sfqa) == 8 && offsetof(gm_t2jeg3bg7sfqa, f0) == 0 && offsetof(gm_t2jeg3bg7sfqa, f1) == 8 && offsetof(gm_t2jeg3bg7sfqa, f2) == 16 && offsetof(gm_t2jeg3bg7sfqa, f3) == 24, "layout of `Seq`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_tcmkompbl09il f0; uint8_t f1; uint8_t pe[7]; } gm_t57euh612ligr;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t76123gfet73g) == 24 && _Alignof(gm_t76123gfet73g) == 8 && offsetof(gm_t76123gfet73g, f0) == 0 && offsetof(gm_t76123gfet73g, f1) == 8, "layout of `Flow`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_t15hmfia7l7vj f0; } gm_t9qn66h8f0ski;
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; } f1; } gm_tcfa6l7reoosn;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tg5lql6itufk7) == 12 && _Alignof(gm_tg5lql6itufk7) == 4 && offsetof(gm_tg5lql6itufk7, f0) == 0 && offsetof(gm_tg5lql6itufk7, f1) == 8, "layout of `?(signed: bool, bits: u32)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; gm_t2jeg3bg7sfqa v1; } f1; } gm_tmc91gv7n9c0i;
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tsp9ul70rnkg6) == 48 && _Alignof(gm_tsp9ul70rnkg6) == 16 && offsetof(gm_tsp9ul70rnkg6, f0) == 0 && offsetof(gm_tsp9ul70rnkg6, f1) == 32, "layout of `?NumVal`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t57euh612ligr) == 32 && _Alignof(gm_t57euh612ligr) == 8 && offsetof(gm_t57euh612ligr, f0) == 0 && offsetof(gm_t57euh612ligr, f1) == 24, "layout of `?BitsLayout`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9qn66h8f0ski) == 12 && _Alignof(gm_t9qn66h8f0ski) == 4 && offsetof(gm_t9qn66h8f0ski, f0) == 0, "layout of `(Builtin,)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tcfa6l7reoosn) == 32 && _Alignof(gm_tcfa6l7reoosn) == 8 && offsetof(gm_tcfa6l7reoosn, f0) == 0 && offsetof(gm_tcfa6l7reoosn, f1) == 8, "layout of `Flow!()`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tmc91gv7n9c0i) == 48 && _Alignof(gm_tmc91gv7n9c0i) == 8 && offsetof(gm_tmc91gv7n9c0i, f0) == 0 && offsetof(gm_tmc91gv7n9c0i, f1) == 8, "layout of `Flow!Seq`");
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbil905j7kv47 f2; } gm_tn8h8p6g79tcs;
_Static_assert(sizeof(gm_tn8h8p6g79tcs) == 72 && _Alignof(gm_tn8h8p6g79tcs) == 8 && offsetof(gm_tn8h8p6g79tcs, f0) == 0 && offsetof(gm_tn8h8p6g79tcs, f1) == 16 && offsetof(gm_tn8h8p6g79tcs, f2) == 24, "layout of `VariantDef`");
typedef struct { uint64_t f0; gm_tn8h8p6g79tcs f1; } gm_tr07c0cocqm1g;
_Static_assert(sizeof(gm_tr07c0cocqm1g) == 80 && _Alignof(gm_tr07c0cocqm1g) == 8 && offsetof(gm_tr07c0cocqm1g, f0) == 0 && offsetof(gm_tr07c0cocqm1g, f1) == 8, "layout of `(usize, VariantDef)`");
struct gm_fr_align_15fjgq1 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_apply_builtin_41dffti {
    gm_frame h;
    gm_tn8h8p6g79tcs l32; /* d */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_array_ptr_to_slice_7dg3m1v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_bits128_jigkui4 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    unsigned __int128 ret;
};
struct gm_fr_coerce_bytes_9kf3u24 {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_convert_is6an2k {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_copy_from_f7j6p05 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fast_23em7sv {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fill_abmf5g5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_46el73v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8k5eh95 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_985clkf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9qvncot {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_fv5tfj6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h8e7ps1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_kj15nqp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l7c15sv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pe0ujmq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ra7pont {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ven7kt5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_int_pg7p4gc {
    gm_frame h;
    unsigned __int128 ret;
};
struct gm_fr_get_u64_tgpb2vh {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_hash_bytes_2qnf0cp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hash_int_26mf5j0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hash_u64_32bripn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hash_val_nr2e99r {
    gm_frame h;
    gm_t2jeg3bg7sfqa l17; /* s */
    gm_tpautr4br7h3l l31; /* def */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_int_text_vrjnuu2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_is_negative_k87pp3n {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    uint8_t ret;
};
struct gm_fr_kind_htv6093 {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mark_kpppm1j {
    gm_frame h;
    gm_t2lqu8jsj511d ret;
};
struct gm_fr_num_bits_onl28vp {
    gm_frame h;
    unsigned __int128 ret;
};
struct gm_fr_num_f16_to_f64_h70suv4 {
    gm_frame h;
    double ret;
};
struct gm_fr_num_f64_to_f16_3g33m05 {
    gm_frame h;
    uint16_t ret;
};
struct gm_fr_num_is_nan_b0ma7mo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_num_round_2pna7m3 {
    gm_frame h;
    double ret;
};
struct gm_fr_offsets_qpt7c30 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_opt_inner_q4ga84u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_payload_offset_la0c8ft {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_ptr_align_lavuopj {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ptr_of_b77b4c9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_rd_word_8flcq6o {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_release_jn5kqdi {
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
struct gm_fr_sign_ifheigi {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    int32_t ret;
};
struct gm_fr_tmp_8k6u9c9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_unsupported_70vvk1e {
    gm_frame h;
    gm_t76123gfet73g ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void * gm_f_adt_of_8k5vqud(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_15fjgq1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_apply_builtin_41dffti(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7);
__attribute__((aligned(4))) gm_b0_1 gm_f_array_ptr_to_slice_7dg3m1v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_struct_ty_22ue20s(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_checked_overflow_ma1bm1g(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_coerce_bytes_9kf3u24(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tmn7n0n9raou5 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) void gm_f_convert_is6an2k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) uint16_t gm_f_f16_bits_2us9irg(double a0);
__attribute__((aligned(4))) double gm_f_f16_value_42vkfhl(uint16_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_fast_23em7sv(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_field_bytes_bhivr4s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, uint32_t a3);
__attribute__((aligned(4))) gm_tfbnciphf3261 gm_f_field_layout_h34salb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46el73v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8k5eh95(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_985clkf(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qvncot(void *env, gm_node *cx, gm_node *inst, gm_tpl3q6e8s9qo1 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_b3uc2q7(void *env, gm_node *cx, gm_node *inst, gm_tpl3q6e8s9qo1 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fv5tfj6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h8e7ps1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_hmhrs8a(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ig8f8pl(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kj15nqp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l7c15sv(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mnuav4d(void *env, gm_node *cx, gm_node *inst, gm_tsn2omssg6cpf a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pe0ujmq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ra7pont(void *env, gm_node *cx, gm_node *inst, gm_tsn2omssg6cpf a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ven7kt5(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) double gm_f_get_float_grmhlm4(void * a0, gm_csguankko4lmhd a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_get_int_pg7p4gc(void * a0, gm_csguankko4lmhd a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_get_uint_bq8c4b7(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_hash_bytes_2qnf0cp(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_hash_int_26mf5j0(void * a0, const void * a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_hash_int_26mf5j0_c(void * a0, gm_csia7oevr2u0fk a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_hash_u64_32bripn(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_hash_val_nr2e99r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, void * a4);
__attribute__((aligned(4))) int32_t gm_f_int_cmp_kb3sm6u(uint8_t a0, unsigned __int128 a1, unsigned __int128 a2);
__attribute__((aligned(4))) gm_tg5lql6itufk7 gm_f_int_info_ulcevdv(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_int_text_vrjnuu2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_invalid_tag_1gif354(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_k87pp3n(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_make_res_085nq6f(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, uint8_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_make_some_tvb9ubk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_make_variant_bn3d74n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, uint32_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_csc7lc6jlkqkuq gm_f_mark_kpppm1j(void * a0);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_num_bits_onl28vp(const void * a0);
__attribute__((aligned(4))) unsigned __int128 gm_f_num_ext_348kmbu(uint8_t a0, uint32_t a1, unsigned __int128 a2);
inline __attribute__((aligned(4))) double gm_f_num_f16_to_f64_h70suv4(uint16_t a0);
inline __attribute__((aligned(4))) uint16_t gm_f_num_f64_to_f16_3g33m05(double a0);
__attribute__((aligned(4))) uint8_t gm_f_num_fits_1n7pcsh(const void * a0, uint8_t a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_num_float_int_ba5kc1t(void *gm_out, double a0, gm_t15hmfia7l7vj a1);
__attribute__((aligned(4))) double gm_f_num_fmax_0qau2jp(double a0, double a1);
__attribute__((aligned(4))) double gm_f_num_fmin_1k5uqp0(double a0, double a1);
__attribute__((aligned(4))) double gm_f_num_int_to_float_4hrvis6(const void * a0, uint16_t a1);
__attribute__((aligned(4))) uint8_t gm_f_num_integral_qbts4a6(double a0);
inline __attribute__((aligned(4))) uint8_t gm_f_num_is_nan_b0ma7mo(double a0);
__attribute__((aligned(4))) unsigned __int128 gm_f_num_mask_do3naah(uint32_t a0);
inline __attribute__((aligned(4))) double gm_f_num_round_2pna7m3(double a0, uint16_t a1);
__attribute__((aligned(4))) void gm_f_num_sat_66dqcpl(void *gm_out, const void * a0, uint8_t a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_num_val_i3upeur(void *gm_out, uint8_t a0, unsigned __int128 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_qpt7c30(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_opt_inner_q4ga84u(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_opt_payload_1pbnobb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_opt_present_lb4i2ip(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_payload_offset_la0c8ft(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_pow_7je2uvi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7, gm_b16_8 a8);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) uint64_t gm_f_ptr_align_lavuopj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_of_b77b4c9(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_put_float_fiad72d(void * a0, gm_csguankko4lmhd a1, double a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_put_slice_ko14loi(void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_put_uint_cddin99(void * a0, gm_b16_8 a1, unsigned __int128 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_release_jn5kqdi(void * a0, gm_csc7lc6jlkqkuq a1);
__attribute__((aligned(4))) uint8_t gm_f_res_is_err_8jbgndp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_res_payload_pb2hcmh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tgglga8ro3isc gm_f_res_types_pg7rvck(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_seq_of_ifahtjs(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) int32_t gm_f_sign_ifheigi(const void * a0);
__attribute__((aligned(4))) uint64_t gm_f_size_hr4b76n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_spread_value_llflohn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((noinline)) gm_b16_8 gm_f_tmp_next_dalgo1f(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_trap_qh84l9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_union_def_h8mvf4t(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_unsupported_70vvk1e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_variant_index_s2p6fs4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_vector_builtin_3fn933h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7);
__attribute__((aligned(4))) unsigned __int128 gm_f_wrap_u128_tai5qlf(const void * a0);
extern const uint8_t gm_s064htvgs8b59[69];
extern const uint8_t gm_s26c80h2pm6a7[26];
extern const uint8_t gm_s2jl146j9vpnj[20];
extern const uint8_t gm_s3ergh2il1tjf[43];
extern const uint8_t gm_s3gnqv0up712m[61];
extern const uint8_t gm_s4bovq0eevpad[23];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s9h8lp3gkedth[29];
extern const uint8_t gm_s9o2c36nosv54[41];
extern const uint8_t gm_sartclcojin4f[52];
extern const uint8_t gm_sb9352gc5i144[21];
extern const uint8_t gm_sbel6qookv0gl[54];
extern const uint8_t gm_sbjj41cb5lph3[60];
extern const uint8_t gm_sbl3pbs9195ho[4];
extern const uint8_t gm_sc6st5mdtp49u[16];
extern const uint8_t gm_sciu02cqahje3[52];
extern const uint8_t gm_sd4ibvv64si9n[45];
extern const uint8_t gm_sge745dj3cnrb[73];
extern const uint8_t gm_sge7ihldgqi49[20];
extern const uint8_t gm_sh01rb1u2jpfs[19];
extern const uint8_t gm_sjrfhni982v07[32];
extern const uint8_t gm_sl9mgk5ho4kmr[29];
extern const uint8_t gm_slnkfiltk5b43[57];
extern const uint8_t gm_spqf88ftq0gqk[29];
extern const uint8_t gm_sq87o4fbigdsl[17];
extern const uint8_t gm_sqofr58g480ri[39];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcl8pn2pjtmj6k[];
extern const char gm_srcnqtpfma6qe4a[];
extern const char gm_srcpit8mdn0781q[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_sti4tkgslrkgo[26];
extern const uint8_t gm_stk678hojgu6q[24];
extern const uint8_t gm_su88ia0hdam4d[66];
extern const gm_tmpl gm_tpl15v8rvh46nek;
extern const gm_tmpl gm_tpl1lj3ah7qeq42;
extern const gm_tmpl gm_tplav8bdvvt8rem;
extern const gm_tmpl gm_tplcktokqd7n6fo;
extern const gm_tmpl gm_tpljicvo0ni8aba;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplmm8hld32929h;
extern const gm_tmpl gm_tplmsb1klg4n6ap;
extern const gm_tmpl gm_tplt1lu36t604pk;
extern const gm_tmpl gm_tplvl1jqbb33ag2;
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b) {
    return (a[0] != 0) == (b[0] != 0);
}
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint16_t, a) == GM_LD(uint16_t, b);
}
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq929lennfd3(a + 0, b + 0)) return false;
    if (!gm_eq9oqmmiu8qc(a + 2, b + 2)) return false;
    return true;
}
inline __attribute__((aligned(4))) uint64_t gm_f_align_15fjgq1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_15fjgq1 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46el73v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_46el73v F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slnkfiltk5b43));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(56));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplav8bdvvt8rem), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8k5eh95(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8k5eh95 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2jl146j9vpnj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(19));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpljicvo0ni8aba), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fv5tfj6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fv5tfj6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl9mgk5ho4kmr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1lj3ah7qeq42), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h8e7ps1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h8e7ps1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc6st5mdtp49u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvl1jqbb33ag2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kj15nqp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_kj15nqp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sge7ihldgqi49));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(19));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmsb1klg4n6ap), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l7c15sv(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_l7c15sv F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_su88ia0hdam4d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(65));
    gm_b16_8 t4 = gm_f_format_ig8f8pl((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmm8hld32929h), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ra7pont(void *env, gm_node *cx, gm_node *inst, gm_tsn2omssg6cpf a0) {
    struct gm_fr_format_ra7pont F;
    gm_tsn2omssg6cpf gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tsn2omssg6cpf t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_mnuav4d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) unsigned __int128 gm_f_get_int_pg7p4gc(void * a0, gm_csguankko4lmhd a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_int_pg7p4gc F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* b */
    unsigned __int128 gm_l3; /* v */
    gm_ttovhfee8mf28 gm_l4; /* info */
    GM_STACK_CHECK_SHALLOW(&F, 222u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_l2 = a2;
    gm_tg5lql6itufk7 gm_l5;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l2;
    unsigned __int128 t4 = gm_f_get_uint_bq8c4b7(t2, t3);
    gm_l3 = t4;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_tg5lql6itufk7 t7 = gm_f_int_info_ulcevdv(t5, GM_CONV(gm_csguankko4lmhd, t6));
    gm_l5 = t7;
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
    if (t8) {
        gm_ttovhfee8mf28 t9 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l5));
        gm_l4 = t9;
    } else {
        unsigned __int128 t10 = gm_l3;
        F.ret = t10;
        goto gm_fret;
    }
    uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)&gm_l4));
    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
    unsigned __int128 t13 = gm_l3;
    unsigned __int128 t14 = gm_f_num_ext_348kmbu(t11, t12, t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_u64_tgpb2vh F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = (t2 <= ((uint64_t)8ULL));
    if (t3) {
        void * t4 = gm_l0;
        gm_b16_8 t5 = gm_l1;
        uint64_t t6 = gm_f_rd_word_8flcq6o(t4, t5);
        gm_l2 = t6;
    } else {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l1;
        unsigned __int128 t9 = gm_f_get_uint_bq8c4b7(t7, t8);
        uint64_t t10 = (uint64_t)t9;
        gm_l2 = t10;
    }
    uint64_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_hash_int_26mf5j0(void * a0, const void * a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_hash_int_26mf5j0 F;
    void * gm_l0; /* h */
    gm_t86h6hhm6d76n gm_l1; /* x */
    uint32_t gm_l2; /* bits */
    unsigned __int128 gm_l3; /* low */
    GM_STACK_CHECK_SHALLOW(&F, 161u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    unsigned __int128 t2 = gm_f_num_bits_onl28vp(&(*(gm_t86h6hhm6d76n *)((uint8_t *)a1)));
    gm_l3 = t2;
    void * t3 = gm_l0;
    unsigned __int128 t4 = gm_l3;
    uint64_t t5 = (uint64_t)t4;
    gm_f_hash_u64_32bripn(t3, t5);
    uint32_t t6 = gm_l2;
    uint8_t t7 = (t6 > ((uint32_t)64ULL));
    if (t7) {
        void * t8 = gm_l0;
        unsigned __int128 t9 = gm_l3;
        unsigned __int128 n10 = (unsigned __int128)((uint64_t)64ULL);
        if (n10 >= 128) gm_trap_shift((uint64_t)n10, "u128", gm_srcl8pn2pjtmj6k, 437, 33);
        unsigned __int128 t11 = (unsigned __int128)(t9 >> (int)n10);
        uint64_t t12 = (uint64_t)t11;
        gm_f_hash_u64_32bripn(t8, t12);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_hash_u64_32bripn(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_hash_u64_32bripn F;
    void * gm_l0; /* h */
    uint64_t gm_l1; /* x */
    unsigned __int128 gm_l2; /* m */
    GM_STACK_CHECK_SHALLOW(&F, 176u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)t2));
    uint64_t t4 = gm_l1;
    uint64_t t5 = (uint64_t)(t3 ^ t4);
    unsigned __int128 t6 = (unsigned __int128)t5;
    unsigned __int128 t7 = (unsigned __int128)((unsigned __int128)t6 * (unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 11400714819323198485ULL)));
    gm_l2 = t7;
    void * t8 = gm_l0;
    unsigned __int128 t9 = gm_l2;
    uint64_t t10 = (uint64_t)t9;
    unsigned __int128 t11 = gm_l2;
    unsigned __int128 n12 = (unsigned __int128)((uint64_t)64ULL);
    if (n12 >= 128) gm_trap_shift((uint64_t)n12, "u128", gm_srcl8pn2pjtmj6k, 417, 25);
    unsigned __int128 t13 = (unsigned __int128)(t11 >> (int)n12);
    uint64_t t14 = (uint64_t)t13;
    uint64_t t15 = (uint64_t)(t10 ^ t14);
    GM_ST(uint64_t, ((uint8_t *)t8), t15);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_htv6093 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&(*(gm_tlehlk3mrhb8h *)gm_out), t4, GM_CONV(gm_csguankko4lmhd, t5));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) unsigned __int128 gm_f_num_bits_onl28vp(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_num_bits_onl28vp F;
    gm_t86h6hhm6d76n gm_l0; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    unsigned __int128 gm_l1;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t2) {
        unsigned __int128 t3 = GM_LD(unsigned __int128, (((uint8_t *)a0) + 16));
        unsigned __int128 t4 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)) - (unsigned __int128)t3);
        gm_l1 = t4;
    } else {
        unsigned __int128 t5 = GM_LD(unsigned __int128, (((uint8_t *)a0) + 16));
        gm_l1 = t5;
    }
    unsigned __int128 t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) double gm_f_num_f16_to_f64_h70suv4(uint16_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_num_f16_to_f64_h70suv4 F;
    uint16_t gm_l0; /* h */
    GM_STACK_CHECK_SHALLOW(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint16_t t2 = gm_l0;
    double t3 = gm_f_f16_value_42vkfhl(t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint16_t gm_f_num_f64_to_f16_3g33m05(double a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_num_f64_to_f16_3g33m05 F;
    double gm_l0; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 22u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    double t2 = gm_l0;
    uint16_t t3 = gm_f_f16_bits_2us9irg(t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_num_is_nan_b0ma7mo(double a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_num_is_nan_b0ma7mo F;
    double gm_l0; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 27u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    double t2 = gm_l0;
    double t3 = gm_l0;
    uint8_t t4 = (!(t2 == t3));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) double gm_f_num_round_2pna7m3(double a0, uint16_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_num_round_2pna7m3 F;
    double gm_l0; /* x */
    uint16_t gm_l1; /* width */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint16_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint16_t)32ULL)));
    if (t3) {
        double t4 = gm_l0;
        float t5 = (float)((double)t4);
        double t6 = (double)t5;
        F.ret = t6;
        goto gm_fret;
    }
    uint16_t t7 = gm_l1;
    uint8_t t8 = ((t7 == ((uint16_t)16ULL)));
    if (t8) {
        double t9 = gm_l0;
        uint16_t t10 = gm_f_num_f64_to_f16_3g33m05(t9);
        double t11 = gm_f_num_f16_to_f64_h70suv4(t10);
        F.ret = t11;
        goto gm_fret;
    }
    double t12 = gm_l0;
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_qpt7c30(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_offsets_qpt7c30 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 16));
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
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_opt_inner_q4ga84u(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_opt_inner_q4ga84u F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* inner */
    GM_STACK_CHECK_SHALLOW(&F, 114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_t88rcucg1b7uk gm_l3;
    gm_tlehlk3mrhb8h gm_l4;
    {
        {
            void * t4 = gm_l0;
            gm_t88rcucg1b7uk t5 = gm_l1;
            gm_f_kind_htv6093((void *)&gm_l4, t4, GM_CONV(gm_csguankko4lmhd, t5));
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)13ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t8 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t8;
            gm_t88rcucg1b7uk t9 = gm_l2;
            gm_l3 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        gm_t88rcucg1b7uk t10 = gm_l1;
        F.ret = t10;
        goto gm_fret;
        gm_l3 = GM_ZERO(gm_t88rcucg1b7uk);
    }
gm_lb1:;
    gm_t88rcucg1b7uk t11 = gm_l3;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
gm_fprop:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
}
inline __attribute__((aligned(4))) uint64_t gm_f_payload_offset_la0c8ft(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_payload_offset_la0c8ft F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* offs */
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t6 = (t5 > ((uint64_t)1ULL));
    if (t6) {
        void * t7 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + (uintptr_t)((uint64_t)1ULL) * 8));
        gm_l3 = t9;
    } else {
        gm_l3 = ((uint64_t)0ULL);
    }
    uint64_t t10 = gm_l3;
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
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_of_b77b4c9(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ptr_of_b77b4c9 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 104));
    uint64_t t7 = gm_f_us_cuv01fp(t6);
    uint64_t t8 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t9 = (uintptr_t)t7;
    if (t8 > t9 || t9 > (uintptr_t)t4) gm_trap_slice(t8, t9, t4, gm_srcnqtpfma6qe4a, 91, 68);
    uint64_t t10 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(((uint8_t *)t3 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(t10));
    uint64_t t12 = gm_f_get_u64_tgpb2vh(t2, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_rd_word_8flcq6o F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    uint64_t gm_l3; /* i */
    uint64_t gm_l4; /* v */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* x */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 17));
    if (t11) {
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t13 = ((t12 == ((uint64_t)8ULL)));
        if (t13) {
            void * t14 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t15, gm_srcnqtpfma6qe4a, 314, 36);
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t17 = (uint64_t)t16;
            void * t18 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t19, gm_srcnqtpfma6qe4a, 314, 49);
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t21 = (uint64_t)t20;
            unsigned __int128 n22 = (unsigned __int128)((uint64_t)8ULL);
            if (n22 >= 64) gm_trap_shift((uint64_t)n22, "u64", gm_srcnqtpfma6qe4a, 314, 45);
            uint64_t r23 = (uint64_t)((uint64_t)t21 << (int)n22);
            bool o24 = (uint64_t)(r23 >> (int)n22) != t21;
            if (o24) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 45);
            uint64_t t25 = r23;
            uint64_t t26 = (uint64_t)(t17 | t25);
            void * t27 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t28, gm_srcnqtpfma6qe4a, 314, 68);
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t27) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t30 = (uint64_t)t29;
            unsigned __int128 n31 = (unsigned __int128)((uint64_t)16ULL);
            if (n31 >= 64) gm_trap_shift((uint64_t)n31, "u64", gm_srcnqtpfma6qe4a, 314, 64);
            uint64_t r32 = (uint64_t)((uint64_t)t30 << (int)n31);
            bool o33 = (uint64_t)(r32 >> (int)n31) != t30;
            if (o33) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 64);
            uint64_t t34 = r32;
            uint64_t t35 = (uint64_t)(t26 | t34);
            void * t36 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t37, gm_srcnqtpfma6qe4a, 314, 88);
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)t36) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t39 = (uint64_t)t38;
            unsigned __int128 n40 = (unsigned __int128)((uint64_t)24ULL);
            if (n40 >= 64) gm_trap_shift((uint64_t)n40, "u64", gm_srcnqtpfma6qe4a, 314, 84);
            uint64_t r41 = (uint64_t)((uint64_t)t39 << (int)n40);
            bool o42 = (uint64_t)(r41 >> (int)n40) != t39;
            if (o42) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 84);
            uint64_t t43 = r41;
            uint64_t t44 = (uint64_t)(t35 | t43);
            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t46, gm_srcnqtpfma6qe4a, 314, 108);
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t45) + (uintptr_t)((uint64_t)4ULL) * 1));
            uint64_t t48 = (uint64_t)t47;
            unsigned __int128 n49 = (unsigned __int128)((uint64_t)32ULL);
            if (n49 >= 64) gm_trap_shift((uint64_t)n49, "u64", gm_srcnqtpfma6qe4a, 314, 104);
            uint64_t r50 = (uint64_t)((uint64_t)t48 << (int)n49);
            bool o51 = (uint64_t)(r50 >> (int)n49) != t48;
            if (o51) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 104);
            uint64_t t52 = r50;
            uint64_t t53 = (uint64_t)(t44 | t52);
            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t55, gm_srcnqtpfma6qe4a, 314, 128);
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t54) + (uintptr_t)((uint64_t)5ULL) * 1));
            uint64_t t57 = (uint64_t)t56;
            unsigned __int128 n58 = (unsigned __int128)((uint64_t)40ULL);
            if (n58 >= 64) gm_trap_shift((uint64_t)n58, "u64", gm_srcnqtpfma6qe4a, 314, 124);
            uint64_t r59 = (uint64_t)((uint64_t)t57 << (int)n58);
            bool o60 = (uint64_t)(r59 >> (int)n58) != t57;
            if (o60) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 124);
            uint64_t t61 = r59;
            uint64_t t62 = (uint64_t)(t53 | t61);
            void * t63 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)6ULL) >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)((uint64_t)6ULL), t64, gm_srcnqtpfma6qe4a, 314, 148);
            uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)t63) + (uintptr_t)((uint64_t)6ULL) * 1));
            uint64_t t66 = (uint64_t)t65;
            unsigned __int128 n67 = (unsigned __int128)((uint64_t)48ULL);
            if (n67 >= 64) gm_trap_shift((uint64_t)n67, "u64", gm_srcnqtpfma6qe4a, 314, 144);
            uint64_t r68 = (uint64_t)((uint64_t)t66 << (int)n67);
            bool o69 = (uint64_t)(r68 >> (int)n67) != t66;
            if (o69) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 144);
            uint64_t t70 = r68;
            uint64_t t71 = (uint64_t)(t62 | t70);
            void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)7ULL) >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)((uint64_t)7ULL), t73, gm_srcnqtpfma6qe4a, 314, 168);
            uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)t72) + (uintptr_t)((uint64_t)7ULL) * 1));
            uint64_t t75 = (uint64_t)t74;
            unsigned __int128 n76 = (unsigned __int128)((uint64_t)56ULL);
            if (n76 >= 64) gm_trap_shift((uint64_t)n76, "u64", gm_srcnqtpfma6qe4a, 314, 164);
            uint64_t r77 = (uint64_t)((uint64_t)t75 << (int)n76);
            bool o78 = (uint64_t)(r77 >> (int)n76) != t75;
            if (o78) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 164);
            uint64_t t79 = r77;
            uint64_t t80 = (uint64_t)(t71 | t79);
            F.ret = t80;
            goto gm_fret;
        }
        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t82 = ((t81 == ((uint64_t)4ULL)));
        if (t82) {
            void * t83 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t84, gm_srcnqtpfma6qe4a, 315, 36);
            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)t83) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t86 = (uint64_t)t85;
            void * t87 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t88, gm_srcnqtpfma6qe4a, 315, 49);
            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)t87) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t90 = (uint64_t)t89;
            unsigned __int128 n91 = (unsigned __int128)((uint64_t)8ULL);
            if (n91 >= 64) gm_trap_shift((uint64_t)n91, "u64", gm_srcnqtpfma6qe4a, 315, 45);
            uint64_t r92 = (uint64_t)((uint64_t)t90 << (int)n91);
            bool o93 = (uint64_t)(r92 >> (int)n91) != t90;
            if (o93) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 315, 45);
            uint64_t t94 = r92;
            uint64_t t95 = (uint64_t)(t86 | t94);
            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t97, gm_srcnqtpfma6qe4a, 315, 68);
            uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)t96) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t99 = (uint64_t)t98;
            unsigned __int128 n100 = (unsigned __int128)((uint64_t)16ULL);
            if (n100 >= 64) gm_trap_shift((uint64_t)n100, "u64", gm_srcnqtpfma6qe4a, 315, 64);
            uint64_t r101 = (uint64_t)((uint64_t)t99 << (int)n100);
            bool o102 = (uint64_t)(r101 >> (int)n100) != t99;
            if (o102) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 315, 64);
            uint64_t t103 = r101;
            uint64_t t104 = (uint64_t)(t95 | t103);
            void * t105 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t106, gm_srcnqtpfma6qe4a, 315, 88);
            uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t108 = (uint64_t)t107;
            unsigned __int128 n109 = (unsigned __int128)((uint64_t)24ULL);
            if (n109 >= 64) gm_trap_shift((uint64_t)n109, "u64", gm_srcnqtpfma6qe4a, 315, 84);
            uint64_t r110 = (uint64_t)((uint64_t)t108 << (int)n109);
            bool o111 = (uint64_t)(r110 >> (int)n109) != t108;
            if (o111) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 315, 84);
            uint64_t t112 = r110;
            uint64_t t113 = (uint64_t)(t104 | t112);
            F.ret = t113;
            goto gm_fret;
        }
        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t115 = ((t114 == ((uint64_t)1ULL)));
        if (t115) {
            void * t116 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t117, gm_srcnqtpfma6qe4a, 316, 36);
            uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t116) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t119 = (uint64_t)t118;
            F.ret = t119;
            goto gm_fret;
        }
        uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t121 = ((t120 == ((uint64_t)2ULL)));
        if (t121) {
            void * t122 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t123, gm_srcnqtpfma6qe4a, 317, 36);
            uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)t122) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t125 = (uint64_t)t124;
            void * t126 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t127)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t127, gm_srcnqtpfma6qe4a, 317, 49);
            uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)t126) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t129 = (uint64_t)t128;
            unsigned __int128 n130 = (unsigned __int128)((uint64_t)8ULL);
            if (n130 >= 64) gm_trap_shift((uint64_t)n130, "u64", gm_srcnqtpfma6qe4a, 317, 45);
            uint64_t r131 = (uint64_t)((uint64_t)t129 << (int)n130);
            bool o132 = (uint64_t)(r131 >> (int)n130) != t129;
            if (o132) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 317, 45);
            uint64_t t133 = r131;
            uint64_t t134 = (uint64_t)(t125 | t133);
            F.ret = t134;
            goto gm_fret;
        }
        gm_l2 = ((uint64_t)0ULL);
        uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l3 = t135;
        {
            for (;;) {
                uint64_t t136 = gm_l3;
                uint8_t t137 = (t136 > ((uint64_t)0ULL));
                if (!t137) {
                    goto gm_lb1;
                }
                {
                    uint64_t t138 = gm_l3;
                    uint64_t x141 = t138;
                    uint64_t r139 = (uint64_t)(x141 - ((uint64_t)1ULL)); bool o140 = r139 > x141;
                    if (o140) gm_trap("integer overflow in `-`", gm_srcnqtpfma6qe4a, 321, 13);
                    uint64_t t142 = r139;
                    gm_l3 = t142;
                    uint64_t t143 = gm_l2;
                    unsigned __int128 n144 = (unsigned __int128)((uint64_t)8ULL);
                    if (n144 >= 64) gm_trap_shift((uint64_t)n144, "u64", gm_srcnqtpfma6qe4a, 322, 18);
                    uint64_t r145 = (uint64_t)((uint64_t)t143 << (int)n144);
                    bool o146 = (uint64_t)(r145 >> (int)n144) != t143;
                    if (o146) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 322, 18);
                    uint64_t t147 = r145;
                    void * t148 = GM_LD(void *, ((uint8_t *)&gm_l1));
                    uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t150 = gm_l3;
                    if ((uintptr_t)t150 >= (uintptr_t)(t149)) gm_trap_index((uintptr_t)t150, t149, gm_srcnqtpfma6qe4a, 322, 32);
                    uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)t148) + (uintptr_t)t150 * 1));
                    uint64_t t152 = (uint64_t)t151;
                    uint64_t t153 = (uint64_t)(t147 | t152);
                    gm_l2 = t153;
                }
gm_lb3:;
            }
        }
gm_lb1:;
        uint64_t t154 = gm_l2;
        F.ret = t154;
        goto gm_fret;
    }
    gm_l4 = ((uint64_t)0ULL);
    gm_b16_8 t155 = gm_l1;
    gm_l5 = t155;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t156 = gm_l6;
            uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t158 = (t156 < t157);
            if (!t158) {
                goto gm_lb4;
            }
            {
                void * t159 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t161 = gm_l6;
                {
                    {
                        uint8_t t162 = GM_LD(uint8_t, (((uint8_t *)t159) + (uintptr_t)t161 * 1));
                        gm_l7 = t162;
                        uint64_t t163 = gm_l4;
                        unsigned __int128 n164 = (unsigned __int128)((uint64_t)8ULL);
                        if (n164 >= 64) gm_trap_shift((uint64_t)n164, "u64", gm_srcnqtpfma6qe4a, 327, 23);
                        uint64_t r165 = (uint64_t)((uint64_t)t163 << (int)n164);
                        bool o166 = (uint64_t)(r165 >> (int)n164) != t163;
                        if (o166) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 23);
                        uint64_t t167 = r165;
                        uint8_t t168 = gm_l7;
                        uint64_t t169 = (uint64_t)t168;
                        uint64_t t170 = (uint64_t)(t167 | t169);
                        gm_l4 = t170;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcnqtpfma6qe4a, 327, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t171 = gm_l6;
            uint64_t t172 = (uint64_t)((uint64_t)t171 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t172;
        }
    }
gm_lb4:;
    uint64_t t173 = gm_l4;
    F.ret = t173;
    goto gm_fret;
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
    if ((uintptr_t)t8 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t8, t6, gm_srcpit8mdn0781q, 391, 14);
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t5) + (uintptr_t)t8 * 16));
    gm_l3 = t9;
    void * t10 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t11 = (uintptr_t)t10;
    gm_l4 = t11;
    uint64_t t12 = gm_l4;
    void * t13 = gm_l2;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 48));
    uint64_t r15; bool o16 = __builtin_add_overflow(t12, t14, &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 395, 14);
    uint64_t t17 = r15;
    uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)7ULL), &r18);
    if (o19) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 395, 14);
    uint64_t t20 = r18;
    uint64_t t21 = gm_f_us_cuv01fp(((uint64_t)7ULL));
    uint64_t t22 = (uint64_t)~t21;
    uint64_t t23 = (uint64_t)(t20 & t22);
    uint64_t t24 = gm_l4;
    uint64_t x27 = t23;
    uint64_t r25 = (uint64_t)(x27 - t24); bool o26 = r25 > x27;
    if (o26) gm_trap("integer overflow in `-`", gm_srcpit8mdn0781q, 395, 12);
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
        if (o36) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 397, 18);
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
    if (o50) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 398, 21);
    uint64_t t51 = r49;
    uint64_t t52 = (uintptr_t)t46;
    uint64_t t53 = (uintptr_t)t51;
    if (t52 > t53 || t53 > (uintptr_t)t45) gm_trap_slice(t52, t53, t45, gm_srcpit8mdn0781q, 398, 10);
    uint64_t t54 = ((uintptr_t)t51) - (uintptr_t)t46;
    gm_b16_8 t55;
    GM_ST(void *, (uint8_t *)&t55, (void *)(((uint8_t *)t44 + (uintptr_t)t46 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(t54));
    gm_l7 = t55;
    void * t56 = gm_l2;
    uint64_t t57 = gm_l5;
    uint64_t t58 = gm_l6;
    uint64_t r59; bool o60 = __builtin_add_overflow(t57, t58, &r59);
    if (o60) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 399, 14);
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
inline __attribute__((aligned(4))) void gm_f_unsupported_70vvk1e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_70vvk1e F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_tnpifv20irnph t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
    gm_b16_8 t6 = gm_f_format_46el73v((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_f_trap_qh84l9d((void *)&(*(gm_t76123gfet73g *)gm_out), (void *)NULL, cx, NULL, t2, t3, t7);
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
__attribute__((aligned(4))) void gm_f_apply_builtin_41dffti(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7) {
    struct gm_fr_apply_builtin_41dffti F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t15hmfia7l7vj gm_l2; /* op */
    gm_t88rcucg1b7uk gm_l3; /* res_ty */
    gm_t88rcucg1b7uk gm_l4; /* t0 */
    gm_t88rcucg1b7uk gm_l5; /* t1 */
    gm_b16_8 gm_l6; /* v */
    gm_b16_8 gm_l7; /* dst */
    uint64_t gm_l8; /* n */
    uint64_t gm_l9; /* addr */
    uint64_t gm_l10; /* al */
    gm_t88rcucg1b7uk gm_l11; /* elem */
    __int128 gm_l12; /* stride */
    __int128 gm_l13; /* p */
    uint64_t gm_l14; /* pbits */
    uint64_t gm_l15; /* mask */
    int64_t gm_l16; /* d */
    int64_t gm_l17; /* q */
    gm_ttovhfee8mf28 gm_l18; /* info */
    unsigned __int128 gm_l19; /* raw */
    __int128 gm_l20; /* n */
    __int128 gm_l21; /* off */
    __int128 gm_l22; /* r */
    gm_tcmkompbl09il gm_l23; /* u */
    uint64_t gm_l24; /* n */
    gm_t88rcucg1b7uk gm_l25; /* u */
    gm_tcmkompbl09il gm_l26; /* def */
    gm_ttovhfee8mf28 gm_l27; /* info */
    gm_t86h6hhm6d76n gm_l28; /* x */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* i */
    unsigned __int128 gm_l33; /* tb */
    unsigned __int128 gm_l34; /* mag */
    gm_t2lqu8jsj511d gm_l35; /* mk */
    gm_b16_8 gm_l36; /* vb */
    double gm_l37; /* x */
    double gm_l38; /* y */
    double gm_l39; /* r */
    gm_ttovhfee8mf28 gm_l40; /* info */
    unsigned __int128 gm_l41; /* x */
    unsigned __int128 gm_l42; /* y */
    uint64_t gm_l43; /* pick */
    unsigned __int128 gm_l44; /* hi */
    gm_ttovhfee8mf28 gm_l45; /* info */
    unsigned __int128 gm_l46; /* x */
    unsigned __int128 gm_l47; /* r */
    gm_ttovhfee8mf28 gm_l48; /* info */
    unsigned __int128 gm_l49; /* x */
    unsigned __int128 gm_l50; /* y */
    unsigned __int128 gm_l51; /* d */
    gm_ttovhfee8mf28 gm_l52; /* r */
    gm_t9qkh0rsooc8d gm_l53; /* fl */
    double gm_l54; /* x */
    uint64_t gm_l55; /* raw */
    uint64_t gm_l56; /* exp */
    uint16_t gm_l57; /* w */
    double gm_l58; /* x */
    double gm_l59; /* y */
    double gm_l60; /* z */
    gm_ttovhfee8mf28 gm_l61; /* info */
    gm_ttovhfee8mf28 gm_l62; /* ainfo */
    uint32_t gm_l63; /* n */
    unsigned __int128 gm_l64; /* x */
    unsigned __int128 gm_l65; /* araw */
    uint32_t gm_l66; /* k */
    unsigned __int128 gm_l67; /* r */
    gm_ttovhfee8mf28 gm_l68; /* info */
    uint32_t gm_l69; /* n */
    unsigned __int128 gm_l70; /* x */
    unsigned __int128 gm_l71; /* r */
    uint32_t gm_l72; /* <tmp> */
    uint32_t gm_l73; /* <tmp> */
    uint32_t gm_l74; /* i */
    uint32_t gm_l75; /* <tmp> */
    uint32_t gm_l76; /* <tmp> */
    uint32_t gm_l77; /* i */
    gm_ttovhfee8mf28 gm_l78; /* info */
    gm_t86h6hhm6d76n gm_l79; /* seed */
    uint64_t gm_l80; /* h */
    GM_STACK_CHECK(&F, 9998u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    gm_tcfa6l7reoosn gm_l81;
    gm_tcfa6l7reoosn gm_l82;
    gm_tlehlk3mrhb8h gm_l83;
    gm_tg5lql6itufk7 gm_l84;
    gm_t57euh612ligr gm_l85;
    gm_t57euh612ligr gm_l86;
    gm_tg5lql6itufk7 gm_l87;
    gm_tr07c0cocqm1g gm_l88;
    uint8_t gm_l89;
    gm_tlehlk3mrhb8h gm_l90;
    gm_tg5lql6itufk7 gm_l91;
    uint64_t gm_l92;
    uint64_t gm_l93;
    gm_tlehlk3mrhb8h gm_l94;
    gm_tg5lql6itufk7 gm_l95;
    uint8_t gm_l96;
    gm_tcfa6l7reoosn gm_l97;
    gm_tg5lql6itufk7 gm_l98;
    gm_tg5lql6itufk7 gm_l99;
    uint8_t gm_l100;
    gm_tlehlk3mrhb8h gm_l101;
    gm_tcfa6l7reoosn gm_l102;
    uint8_t gm_l103;
    uint8_t gm_l104;
    uint8_t gm_l105;
    uint8_t gm_l106;
    gm_tcfa6l7reoosn gm_l107;
    gm_tlehlk3mrhb8h gm_l108;
    gm_tcfa6l7reoosn gm_l109;
    gm_tg5lql6itufk7 gm_l110;
    gm_tg5lql6itufk7 gm_l111;
    uint8_t gm_l112;
    gm_tg5lql6itufk7 gm_l113;
    unsigned __int128 gm_l114;
    gm_tg5lql6itufk7 gm_l115;
    gm_tcfa6l7reoosn gm_l116;
    {
        {
            {
                {
                    {
                        {
                            uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t139 = (uint8_t)(t138 == ((uint8_t)0ULL));
                            if (!t139) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t141 = (uint8_t)(t140 == ((uint8_t)1ULL));
                            if (!t141) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t143 = (uint8_t)(t142 == ((uint8_t)2ULL));
                            if (!t143) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        {
                            uint8_t t144 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t145 = (uint8_t)(t144 == ((uint8_t)3ULL));
                            if (!t145) {
                                goto gm_lb7;
                            }
                            goto gm_lb3;
                        }
gm_lb7:;
                        {
                            uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t147 = (uint8_t)(t146 == ((uint8_t)4ULL));
                            if (!t147) {
                                goto gm_lb8;
                            }
                            goto gm_lb3;
                        }
gm_lb8:;
                        {
                            uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t149 = (uint8_t)(t148 == ((uint8_t)5ULL));
                            if (!t149) {
                                goto gm_lb9;
                            }
                            goto gm_lb3;
                        }
gm_lb9:;
                        {
                            uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t151 = (uint8_t)(t150 == ((uint8_t)6ULL));
                            if (!t151) {
                                goto gm_lb10;
                            }
                            goto gm_lb3;
                        }
gm_lb10:;
                        {
                            uint8_t t152 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t153 = (uint8_t)(t152 == ((uint8_t)7ULL));
                            if (!t153) {
                                goto gm_lb11;
                            }
                            goto gm_lb3;
                        }
gm_lb11:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    void * t154 = gm_l0;
                    gm_tl874t2atnlh3 t155 = gm_l1;
                    gm_t15hmfia7l7vj t156 = gm_l2;
                    gm_t88rcucg1b7uk t157 = gm_l4;
                    gm_t88rcucg1b7uk t158 = gm_l3;
                    void * t159 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t160)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t160, gm_srcl8pn2pjtmj6k, 202, 123);
                    gm_b16_8 t161 = GM_LD(gm_b16_8, (((uint8_t *)t159) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&t161));
                    gm_b16_8 t163 = gm_l7;
                    gm_f_convert_is6an2k((void *)&gm_l81, (void *)NULL, cx, NULL, t154, t155, t156, t157, t158, t162, t163);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t165 = (uint8_t)(t164 == ((uint8_t)8ULL));
                    if (!t165) {
                        goto gm_lb12;
                    }
                    gm_b16_8 t166 = gm_l7;
                    gm_f_fill_abmf5g5(t166, ((uint8_t)0ULL));
                    uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    void * t168 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t169)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t169, gm_srcl8pn2pjtmj6k, 205, 30);
                    uint64_t t170 = GM_LD(uint64_t, ((((uint8_t *)t168) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                    uint64_t t171 = (t167 < t170 ? t167 : t170);
                    gm_l8 = t171;
                    void * t172 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t174 = gm_l8;
                    uint64_t t175 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t176 = (uintptr_t)t174;
                    if (t175 > t176 || t176 > (uintptr_t)t173) gm_trap_slice(t175, t176, t173, gm_srcl8pn2pjtmj6k, 206, 13);
                    uint64_t t177 = ((uintptr_t)t174) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t178;
                    GM_ST(void *, (uint8_t *)&t178, (void *)(((uint8_t *)t172 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t178 + 8, (uintptr_t)(t177));
                    void * t179 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t180)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t180, gm_srcl8pn2pjtmj6k, 206, 33);
                    void * t181 = GM_LD(void *, (((uint8_t *)t179) + (uintptr_t)((uint64_t)0ULL) * 16));
                    uint64_t t182 = GM_LD(uint64_t, ((((uint8_t *)t179) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                    uint64_t t183 = gm_l8;
                    uint64_t t184 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t185 = (uintptr_t)t183;
                    if (t184 > t185 || t185 > (uintptr_t)t182) gm_trap_slice(t184, t185, t182, gm_srcl8pn2pjtmj6k, 206, 33);
                    uint64_t t186 = ((uintptr_t)t183) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t187;
                    GM_ST(void *, (uint8_t *)&t187, (void *)(((uint8_t *)t181 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(t186));
                    gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&t187));
                    gm_f_copy_from_f7j6p05(t178, t188);
                    GM_ST(uint8_t, (uint8_t *)&gm_l81 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l81 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l81 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 24, 0);
                    ((uint8_t *)&gm_l81)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t190 = (uint8_t)(t189 == ((uint8_t)9ULL));
                    if (!t190) {
                        goto gm_lb13;
                    }
                    void * t191 = gm_l0;
                    void * t192 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t193)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t193, gm_srcl8pn2pjtmj6k, 209, 30);
                    gm_b16_8 t194 = GM_LD(gm_b16_8, (((uint8_t *)t192) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&t194));
                    uint64_t t196 = gm_f_ptr_of_b77b4c9(t191, t195);
                    gm_l9 = t196;
                    void * t197 = gm_l0;
                    gm_t88rcucg1b7uk t198 = gm_l3;
                    uint64_t t199 = gm_f_ptr_align_lavuopj((void *)NULL, cx, NULL, t197, t198);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t199;
                    {
                        {
                            uint64_t t200 = gm_l9;
                            uint8_t t201 = (!(t200 == ((uint64_t)0ULL)));
                            if (!t201) {
                                goto gm_lb15;
                            }
                            uint64_t t202 = gm_l10;
                            uint8_t t203 = (t202 > ((uint64_t)1ULL));
                            if (!t203) {
                                goto gm_lb15;
                            }
                            uint64_t t204 = gm_l9;
                            uint64_t t205 = gm_l10;
                            if (t205 == 0) gm_trap("division by zero", gm_srcl8pn2pjtmj6k, 211, 45);
                            uint64_t t206 = (uint64_t)(t204 % t205);
                            uint8_t t207 = (!(t206 == ((uint64_t)0ULL)));
                            if (!t207) {
                                goto gm_lb15;
                            }
                            void * t208 = gm_l0;
                            gm_t88rcucg1b7uk t209 = gm_l4;
                            uint64_t t210 = gm_f_ptr_align_lavuopj((void *)NULL, cx, NULL, t208, t209);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t211 = gm_l10;
                            uint8_t t212 = (t210 < t211);
                            if (!t212) {
                                goto gm_lb15;
                            }
                            void * t213 = gm_l0;
                            uint8_t t214 = gm_f_fast_23em7sv(t213);
                            uint8_t t215 = (uint8_t)!t214;
                            if (!t215) {
                                goto gm_lb15;
                            }
                            {
                                void * t216 = gm_l0;
                                gm_tl874t2atnlh3 t217 = gm_l1;
                                uint64_t t218 = gm_l9;
                                uint64_t t219 = gm_l10;
                                gm_t2lqu8jsj511d t220;
                                GM_ST(uint64_t, ((uint8_t *)&t220 + 0), t218);
                                GM_ST(uint64_t, ((uint8_t *)&t220 + 8), t219);
                                gm_b16_8 t221 = gm_f_format_l7c15sv((void *)NULL, cx, NULL, t220);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
                                gm_t76123gfet73g t223;
                                gm_f_trap_qh84l9d((void *)&t223, (void *)NULL, cx, NULL, t216, t217, t222);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t223);
                                goto gm_fdone;
                            }
                        }
gm_lb15:;
                    }
gm_lb14:;
                    gm_b16_8 t224 = gm_l7;
                    void * t225 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t226, gm_srcl8pn2pjtmj6k, 214, 27);
                    gm_b16_8 t227 = GM_LD(gm_b16_8, (((uint8_t *)t225) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t228 = GM_LD(gm_b16_8, ((uint8_t *)&t227));
                    gm_f_copy_from_f7j6p05(t224, t228);
                    GM_ST(uint8_t, (uint8_t *)&gm_l81 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l81 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l81 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 24, 0);
                    ((uint8_t *)&gm_l81)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    {
                        {
                            uint8_t t229 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t230 = (uint8_t)(t229 == ((uint8_t)10ULL));
                            if (!t230) {
                                goto gm_lb18;
                            }
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            uint8_t t231 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t232 = (uint8_t)(t231 == ((uint8_t)14ULL));
                            if (!t232) {
                                goto gm_lb19;
                            }
                            goto gm_lb17;
                        }
gm_lb19:;
                        {
                            uint8_t t233 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t234 = (uint8_t)(t233 == ((uint8_t)36ULL));
                            if (!t234) {
                                goto gm_lb20;
                            }
                            goto gm_lb17;
                        }
gm_lb20:;
                        goto gm_lb16;
                    }
gm_lb17:;
                    gm_b16_8 t235 = gm_l7;
                    void * t236 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t237 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t237)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t237, gm_srcl8pn2pjtmj6k, 216, 55);
                    gm_b16_8 t238 = GM_LD(gm_b16_8, (((uint8_t *)t236) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t239 = GM_LD(gm_b16_8, ((uint8_t *)&t238));
                    gm_f_copy_from_f7j6p05(t235, t239);
                    GM_ST(uint8_t, (uint8_t *)&gm_l81 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l81 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l81 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 24, 0);
                    ((uint8_t *)&gm_l81)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb16:;
            }
            {
                {
                    {
                        {
                            uint8_t t240 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t241 = (uint8_t)(t240 == ((uint8_t)11ULL));
                            if (!t241) {
                                goto gm_lb23;
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                        {
                            uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t243 = (uint8_t)(t242 == ((uint8_t)12ULL));
                            if (!t243) {
                                goto gm_lb24;
                            }
                            goto gm_lb22;
                        }
gm_lb24:;
                        {
                            uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t245 = (uint8_t)(t244 == ((uint8_t)13ULL));
                            if (!t245) {
                                goto gm_lb25;
                            }
                            goto gm_lb22;
                        }
gm_lb25:;
                        goto gm_lb21;
                    }
gm_lb22:;
                    {
                        {
                            {
                                void * t246 = gm_l0;
                                gm_t88rcucg1b7uk t247 = gm_l4;
                                gm_f_kind_htv6093((void *)&gm_l83, t246, GM_CONV(gm_csguankko4lmhd, t247));
                            }
                            uint8_t t248 = GM_LD(uint8_t, (((uint8_t *)&gm_l83) + 0));
                            uint8_t t249 = (uint8_t)(t248 == ((uint8_t)9ULL));
                            if (!t249) {
                                goto gm_lb27;
                            }
                            gm_t88rcucg1b7uk t250 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l83) + 8) + 4));
                            gm_l11 = t250;
                            void * t251 = gm_l0;
                            gm_t88rcucg1b7uk t252 = gm_l11;
                            uint64_t t253 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t251, t252);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            __int128 t254 = (__int128)t253;
                            gm_l12 = t254;
                            void * t255 = gm_l0;
                            void * t256 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t257 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t257)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t257, gm_srcl8pn2pjtmj6k, 220, 32);
                            gm_b16_8 t258 = GM_LD(gm_b16_8, (((uint8_t *)t256) + (uintptr_t)((uint64_t)0ULL) * 16));
                            gm_b16_8 t259 = GM_LD(gm_b16_8, ((uint8_t *)&t258));
                            uint64_t t260 = gm_f_ptr_of_b77b4c9(t255, t259);
                            __int128 t261 = (__int128)t260;
                            gm_l13 = t261;
                            void * t262 = gm_l0;
                            uint64_t t263 = GM_LD(uint64_t, (((uint8_t *)t262) + 104));
                            uint64_t r264; bool o265 = __builtin_mul_overflow(t263, ((uint64_t)8ULL), &r264);
                            if (o265) gm_trap("integer overflow in `*`", gm_srcl8pn2pjtmj6k, 221, 22);
                            uint64_t t266 = r264;
                            gm_l14 = t266;
                            uint64_t t267 = gm_l14;
                            uint8_t t268 = (t267 >= ((uint64_t)64ULL));
                            if (t268) {
                                uint64_t t269 = (uint64_t)~((uint64_t)0ULL);
                                gm_l15 = t269;
                            } else {
                                uint64_t t270 = gm_l14;
                                unsigned __int128 n271 = (unsigned __int128)t270;
                                if (n271 >= 64) gm_trap_shift((uint64_t)n271, "u64", gm_srcl8pn2pjtmj6k, 222, 57);
                                uint64_t r272 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n271);
                                bool o273 = (uint64_t)(r272 >> (int)n271) != ((uint64_t)1ULL);
                                if (o273) gm_trap("integer overflow in `<<`", gm_srcl8pn2pjtmj6k, 222, 57);
                                uint64_t t274 = r272;
                                uint64_t x277 = t274;
                                uint64_t r275 = (uint64_t)(x277 - ((uint64_t)1ULL)); bool o276 = r275 > x277;
                                if (o276) gm_trap("integer overflow in `-`", gm_srcl8pn2pjtmj6k, 222, 56);
                                uint64_t t278 = r275;
                                gm_l15 = t278;
                            }
                            gm_t15hmfia7l7vj t279 = gm_l2;
                            uint8_t t280 = GM_LD(uint8_t, (((uint8_t *)&t279) + 0));
                            uint8_t t281 = (uint8_t)((t280 == ((uint8_t)13ULL)));
                            gm_t15hmfia7l7vj t282;
                            GM_ST(uint8_t, (uint8_t *)&t282 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t282 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t282 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t282 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t282 + 0), ((uint8_t)13ULL));
                            if (t281) {
                                __int128 t283 = gm_l13;
                                void * t284 = gm_l0;
                                void * t285 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t286)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t286, gm_srcl8pn2pjtmj6k, 224, 41);
                                gm_b16_8 t287 = GM_LD(gm_b16_8, (((uint8_t *)t285) + (uintptr_t)((uint64_t)1ULL) * 16));
                                gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&t287));
                                uint64_t t289 = gm_f_ptr_of_b77b4c9(t284, t288);
                                __int128 t290 = (__int128)t289;
                                __int128 r291; bool o292 = __builtin_sub_overflow(t283, t290, &r291);
                                if (o292) gm_trap("integer overflow in `-`", gm_srcl8pn2pjtmj6k, 224, 23);
                                __int128 t293 = r291;
                                if (!((__int128)(t293) >= ((__int128)(((unsigned __int128)18446744073709551615ULL << 64) | 9223372036854775808ULL)) && ((__int128)(t293) < 0 || (unsigned __int128)(t293) <= (((unsigned __int128)0ULL << 64) | 9223372036854775807ULL)))) gm_trap("integer conversion out of range", gm_srcl8pn2pjtmj6k, 224, 22);
                                int64_t t294 = (int64_t)t293;
                                gm_l16 = t294;
                                __int128 t295 = gm_l12;
                                uint8_t t296 = ((t295 == ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                                if (t296) {
                                    gm_l17 = ((int64_t)0LL);
                                } else {
                                    int64_t t297 = gm_l16;
                                    __int128 t298 = gm_l12;
                                    if (!((__int128)(t298) >= ((__int128)(((unsigned __int128)18446744073709551615ULL << 64) | 9223372036854775808ULL)) && ((__int128)(t298) < 0 || (unsigned __int128)(t298) <= (((unsigned __int128)0ULL << 64) | 9223372036854775807ULL)))) gm_trap("integer conversion out of range", gm_srcl8pn2pjtmj6k, 225, 55);
                                    int64_t t299 = (int64_t)t298;
                                    if (t299 == 0) gm_trap("division by zero", gm_srcl8pn2pjtmj6k, 225, 51);
                                    if (t297 == ((int64_t)(-9223372036854775807LL - 1)) && t299 == (int64_t)-1) gm_trap("integer overflow in `/`", gm_srcl8pn2pjtmj6k, 225, 51);
                                    int64_t t300 = (int64_t)(t297 / t299);
                                    gm_l17 = t300;
                                }
                                void * t301 = gm_l0;
                                gm_b16_8 t302 = gm_l7;
                                int64_t t303 = gm_l17;
                                unsigned __int128 t304 = (unsigned __int128)t303;
                                gm_f_put_uint_cddin99(t301, t302, t304);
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
                            void * t305 = gm_l0;
                            gm_t88rcucg1b7uk t306 = gm_l5;
                            gm_tg5lql6itufk7 t307 = gm_f_int_info_ulcevdv(t305, GM_CONV(gm_csguankko4lmhd, t306));
                            gm_l84 = t307;
                            uint8_t t308 = (uint8_t)((((uint8_t *)&gm_l84))[8] != 0);
                            if (t308) {
                                gm_ttovhfee8mf28 t309 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l84));
                                gm_l18 = t309;
                            } else {
                                void * t310 = gm_l0;
                                gm_tl874t2atnlh3 t311 = gm_l1;
                                gm_b16_8 t312;
                                GM_ST(void *, (uint8_t *)&t312, (void *)(gm_s064htvgs8b59));
                                GM_ST(uintptr_t, (uint8_t *)&t312 + 8, (uintptr_t)(68));
                                gm_t76123gfet73g t313;
                                gm_f_trap_qh84l9d((void *)&t313, (void *)NULL, cx, NULL, t310, t311, t312);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t313);
                                goto gm_fdone;
                            }
                            void * t314 = gm_l0;
                            gm_t88rcucg1b7uk t315 = gm_l5;
                            void * t316 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t317)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t317, gm_srcl8pn2pjtmj6k, 230, 34);
                            gm_b16_8 t318 = GM_LD(gm_b16_8, (((uint8_t *)t316) + (uintptr_t)((uint64_t)1ULL) * 16));
                            gm_b16_8 t319 = GM_LD(gm_b16_8, ((uint8_t *)&t318));
                            unsigned __int128 t320 = gm_f_get_int_pg7p4gc(t314, GM_CONV(gm_csguankko4lmhd, t315), t319);
                            gm_l19 = t320;
                            gm_l20 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            uint8_t t321 = GM_LD(uint8_t, ((uint8_t *)&gm_l18));
                            if (t321) {
                                unsigned __int128 t322 = gm_l19;
                                __int128 t323;
                                memset(&t323, 0, sizeof t323); memcpy(&t323, ((uint8_t *)&t322), sizeof t323 < 16 ? sizeof t323 : 16);
                                gm_l20 = t323;
                            } else {
                                unsigned __int128 t324 = gm_l19;
                                unsigned __int128 t325 = (unsigned __int128)~((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                unsigned __int128 n326 = (unsigned __int128)((uint64_t)1ULL);
                                if (n326 >= 128) gm_trap_shift((uint64_t)n326, "u128", gm_srcl8pn2pjtmj6k, 234, 31);
                                unsigned __int128 t327 = (unsigned __int128)(t325 >> (int)n326);
                                uint8_t t328 = (t324 <= t327);
                                if (t328) {
                                    unsigned __int128 t329 = gm_l19;
                                    __int128 t330;
                                    memset(&t330, 0, sizeof t330); memcpy(&t330, ((uint8_t *)&t329), sizeof t330 < 16 ? sizeof t330 : 16);
                                    gm_l20 = t330;
                                }
                            }
                            __int128 t331 = gm_l20;
                            __int128 t332 = gm_l12;
                            __int128 t333 = (__int128)((unsigned __int128)t331 * (unsigned __int128)t332);
                            gm_l21 = t333;
                            gm_t15hmfia7l7vj t334 = gm_l2;
                            uint8_t t335 = GM_LD(uint8_t, (((uint8_t *)&t334) + 0));
                            uint8_t t336 = (uint8_t)((t335 == ((uint8_t)11ULL)));
                            gm_t15hmfia7l7vj t337;
                            GM_ST(uint8_t, (uint8_t *)&t337 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t337 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t337 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t337 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t337 + 0), ((uint8_t)11ULL));
                            if (t336) {
                                __int128 t338 = gm_l13;
                                __int128 t339 = gm_l21;
                                __int128 t340 = (__int128)((unsigned __int128)t338 + (unsigned __int128)t339);
                                gm_l22 = t340;
                            } else {
                                __int128 t341 = gm_l13;
                                __int128 t342 = gm_l21;
                                __int128 t343 = (__int128)((unsigned __int128)t341 - (unsigned __int128)t342);
                                gm_l22 = t343;
                            }
                            void * t344 = gm_l0;
                            gm_b16_8 t345 = gm_l7;
                            __int128 t346 = gm_l22;
                            uint64_t t347 = (uint64_t)t346;
                            uint64_t t348 = gm_l15;
                            uint64_t t349 = (uint64_t)(t347 & t348);
                            unsigned __int128 t350 = (unsigned __int128)t349;
                            gm_f_put_uint_cddin99(t344, t345, t350);
                            {
                                GM_ST(uint8_t, (uint8_t *)&gm_l82 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l82 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l82 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l82 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l82 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l82 + 24, 0);
                                ((uint8_t *)&gm_l82)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l82 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb26;
                        }
gm_lb27:;
                        {
                            void * t351 = gm_l0;
                            gm_tl874t2atnlh3 t352 = gm_l1;
                            gm_b16_8 t353;
                            GM_ST(void *, (uint8_t *)&t353, (void *)(gm_sge745dj3cnrb));
                            GM_ST(uintptr_t, (uint8_t *)&t353 + 8, (uintptr_t)(72));
                            gm_t76123gfet73g t354;
                            gm_f_trap_qh84l9d((void *)&t354, (void *)NULL, cx, NULL, t351, t352, t353);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t354);
                            goto gm_fdone;
                        }
                        gm_l82 = GM_ZERO(gm_tcfa6l7reoosn);
                    }
gm_lb26:;
                    memmove(((uint8_t *)&gm_l81), ((uint8_t *)&gm_l82), 32);
                    goto gm_lb1;
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t355 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t356 = (uint8_t)(t355 == ((uint8_t)15ULL));
                    if (!t356) {
                        goto gm_lb28;
                    }
                    {
                        void * t357 = gm_l0;
                        gm_t88rcucg1b7uk t358 = gm_l4;
                        gm_f_union_def_h8mvf4t((void *)&gm_l85, t357, GM_CONV(gm_csguankko4lmhd, t358));
                    }
                    uint8_t t359 = (uint8_t)((((uint8_t *)&gm_l85))[24] != 0);
                    if (t359) {
                        memmove(((uint8_t *)&gm_l23), ((uint8_t *)&gm_l85), 24);
                    } else {
                        void * t360 = gm_l0;
                        gm_tl874t2atnlh3 t361 = gm_l1;
                        gm_b16_8 t362;
                        GM_ST(void *, (uint8_t *)&t362, (void *)(gm_sb9352gc5i144));
                        GM_ST(uintptr_t, (uint8_t *)&t362 + 8, (uintptr_t)(20));
                        gm_t76123gfet73g t363;
                        gm_f_trap_qh84l9d((void *)&t363, (void *)NULL, cx, NULL, t360, t361, t362);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t363);
                        goto gm_fdone;
                    }
                    void * t364 = gm_l0;
                    gm_t88rcucg1b7uk t365 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l23));
                    uint64_t t366 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t364, t365);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t367 = gm_f_us_cuv01fp(t366);
                    gm_l24 = t367;
                    gm_b16_8 t368 = gm_l7;
                    gm_f_fill_abmf5g5(t368, ((uint8_t)0ULL));
                    void * t369 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t371 = gm_l24;
                    uint64_t t372 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t373 = (uintptr_t)t371;
                    if (t372 > t373 || t373 > (uintptr_t)t370) gm_trap_slice(t372, t373, t370, gm_srcl8pn2pjtmj6k, 245, 13);
                    uint64_t t374 = ((uintptr_t)t371) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t375;
                    GM_ST(void *, (uint8_t *)&t375, (void *)(((uint8_t *)t369 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t375 + 8, (uintptr_t)(t374));
                    void * t376 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t377 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t377)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t377, gm_srcl8pn2pjtmj6k, 245, 33);
                    void * t378 = GM_LD(void *, (((uint8_t *)t376) + (uintptr_t)((uint64_t)0ULL) * 16));
                    uint64_t t379 = GM_LD(uint64_t, ((((uint8_t *)t376) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                    uint64_t t380 = gm_l24;
                    uint64_t t381 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t382 = (uintptr_t)t380;
                    if (t381 > t382 || t382 > (uintptr_t)t379) gm_trap_slice(t381, t382, t379, gm_srcl8pn2pjtmj6k, 245, 33);
                    uint64_t t383 = ((uintptr_t)t380) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t384;
                    GM_ST(void *, (uint8_t *)&t384, (void *)(((uint8_t *)t378 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t384 + 8, (uintptr_t)(t383));
                    gm_b16_8 t385 = GM_LD(gm_b16_8, ((uint8_t *)&t384));
                    gm_f_copy_from_f7j6p05(t375, t385);
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l81 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l81 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l81 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l81 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l81 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l81 + 24, 0);
                        ((uint8_t *)&gm_l81)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb28:;
                {
                    uint8_t t386 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t387 = (uint8_t)(t386 == ((uint8_t)16ULL));
                    if (!t387) {
                        goto gm_lb29;
                    }
                    void * t388 = gm_l0;
                    gm_t88rcucg1b7uk t389 = gm_l3;
                    gm_t88rcucg1b7uk t390 = GM_CONV(gm_t88rcucg1b7uk, gm_f_opt_inner_q4ga84u(t388, GM_CONV(gm_csguankko4lmhd, t389)));
                    gm_l25 = t390;
                    {
                        void * t391 = gm_l0;
                        gm_t88rcucg1b7uk t392 = gm_l25;
                        gm_f_union_def_h8mvf4t((void *)&gm_l86, t391, GM_CONV(gm_csguankko4lmhd, t392));
                    }
                    uint8_t t393 = (uint8_t)((((uint8_t *)&gm_l86))[24] != 0);
                    if (t393) {
                        memmove(((uint8_t *)&gm_l26), ((uint8_t *)&gm_l86), 24);
                    } else {
                        void * t394 = gm_l0;
                        gm_tl874t2atnlh3 t395 = gm_l1;
                        gm_b16_8 t396;
                        GM_ST(void *, (uint8_t *)&t396, (void *)(gm_stk678hojgu6q));
                        GM_ST(uintptr_t, (uint8_t *)&t396 + 8, (uintptr_t)(23));
                        gm_t76123gfet73g t397;
                        gm_f_trap_qh84l9d((void *)&t397, (void *)NULL, cx, NULL, t394, t395, t396);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t397);
                        goto gm_fdone;
                    }
                    void * t398 = gm_l0;
                    gm_t88rcucg1b7uk t399 = gm_l4;
                    gm_tg5lql6itufk7 t400 = gm_f_int_info_ulcevdv(t398, GM_CONV(gm_csguankko4lmhd, t399));
                    gm_l87 = t400;
                    uint8_t t401 = (uint8_t)((((uint8_t *)&gm_l87))[8] != 0);
                    if (t401) {
                        gm_ttovhfee8mf28 t402 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l87));
                        gm_l27 = t402;
                    } else {
                        void * t403 = gm_l0;
                        gm_tl874t2atnlh3 t404 = gm_l1;
                        gm_b16_8 t405;
                        GM_ST(void *, (uint8_t *)&t405, (void *)(gm_s3ergh2il1tjf));
                        GM_ST(uintptr_t, (uint8_t *)&t405 + 8, (uintptr_t)(42));
                        gm_t76123gfet73g t406;
                        gm_f_trap_qh84l9d((void *)&t406, (void *)NULL, cx, NULL, t403, t404, t405);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t406);
                        goto gm_fdone;
                    }
                    {
                        uint8_t t407 = GM_LD(uint8_t, ((uint8_t *)&gm_l27));
                        void * t408 = gm_l0;
                        gm_t88rcucg1b7uk t409 = gm_l4;
                        void * t410 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t411 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t411)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t411, gm_srcl8pn2pjtmj6k, 251, 53);
                        gm_b16_8 t412 = GM_LD(gm_b16_8, (((uint8_t *)t410) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t413 = GM_LD(gm_b16_8, ((uint8_t *)&t412));
                        unsigned __int128 t414 = gm_f_get_int_pg7p4gc(t408, GM_CONV(gm_csguankko4lmhd, t409), t413);
                        gm_f_num_val_i3upeur((void *)&gm_l28, t407, t414);
                    }
                    gm_b16_8 t415 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l26) + 8));
                    gm_b16_8 t416 = GM_LD(gm_b16_8, ((uint8_t *)&t415));
                    gm_l29 = t416;
                    gm_l30 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t417 = gm_l30;
                            uint64_t t418 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                            uint8_t t419 = (t417 < t418);
                            if (!t419) {
                                goto gm_lb30;
                            }
                            {
                                {
                                    uint64_t t420 = gm_l30;
                                    void * t421 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                    uint64_t t422 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                    uint64_t t423 = gm_l30;
                                    gm_tn8h8p6g79tcs t424 = GM_LD(gm_tn8h8p6g79tcs, (((uint8_t *)t421) + (uintptr_t)t423 * 72));
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l88 + 0), t420);
                                    GM_ST(gm_tn8h8p6g79tcs, ((uint8_t *)&gm_l88 + 8), t424);
                                }
                                {
                                    {
                                        uint64_t t425 = GM_LD(uint64_t, ((uint8_t *)&gm_l88));
                                        gm_l31 = t425;
                                        memmove(((uint8_t *)&F.l32), (((uint8_t *)&gm_l88) + 8), 72);
                                        {
                                            {
                                                {
                                                    {
                                                        uint8_t t426 = (uint8_t)(((((uint8_t *)&F.l32) + 16))[4] != 0);
                                                        if (t426) {
                                                            goto gm_lb38;
                                                        }
                                                        gm_l89 = ((uint8_t)1);
                                                        goto gm_lb37;
                                                    }
gm_lb38:;
                                                    {
                                                        gm_l89 = ((uint8_t)0);
                                                        goto gm_lb37;
                                                    }
gm_lb39:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 253, 20);
                                                }
gm_lb37:;
                                                uint8_t t427 = gm_l89;
                                                if (!t427) {
                                                    goto gm_lb36;
                                                }
                                                {
                                                    uint8_t t428 = gm_f_is_negative_k87pp3n(&(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l32) + 24)));
                                                    uint8_t t429 = GM_LD(uint8_t, ((uint8_t *)&gm_l28));
                                                    uint8_t t430 = ((t428 == t429));
                                                    if (!t430) {
                                                        goto gm_lb36;
                                                    }
                                                }
                                                {
                                                    unsigned __int128 t431 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l32) + 24)));
                                                    gm_l33 = t431;
                                                }
                                                {
                                                    uint8_t t432 = gm_f_is_negative_k87pp3n(&(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l32) + 24)));
                                                    if (t432) {
                                                        unsigned __int128 t433 = gm_l33;
                                                        unsigned __int128 t434 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)) - (unsigned __int128)t433);
                                                        gm_l34 = t434;
                                                    } else {
                                                        unsigned __int128 t435 = gm_l33;
                                                        gm_l34 = t435;
                                                    }
                                                }
                                                unsigned __int128 t436 = gm_l34;
                                                unsigned __int128 t437 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l28) + 16));
                                                uint8_t t438 = ((t436 == t437));
                                                if (t438) {
                                                    void * t439 = gm_l0;
                                                    gm_t2lqu8jsj511d t440 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_kpppm1j(t439));
                                                    gm_l35 = t440;
                                                    void * t441 = gm_l0;
                                                    void * t442 = gm_l0;
                                                    gm_t88rcucg1b7uk t443 = gm_l25;
                                                    uint64_t t444 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t442, t443);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t445 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t441, t444);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l36 = t445;
                                                    void * t446 = gm_l0;
                                                    gm_t88rcucg1b7uk t447 = gm_l25;
                                                    gm_b16_8 t448 = gm_l36;
                                                    uint64_t t449 = gm_l31;
                                                    if (!((uint64_t)(t449) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcl8pn2pjtmj6k, 259, 47);
                                                    uint32_t t450 = (uint32_t)t449;
                                                    gm_b16_8 t451 = gm_f_empty_slice_ijtp9lo();
                                                    gm_b16_8 t452 = GM_LD(gm_b16_8, ((uint8_t *)&t451));
                                                    gm_b0_1 t453 = gm_f_make_variant_bn3d74n((void *)NULL, cx, NULL, t446, t447, t448, t450, t452);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t454 = gm_l0;
                                                    gm_t88rcucg1b7uk t455 = gm_l3;
                                                    gm_b16_8 t456 = gm_l7;
                                                    gm_b16_8 t457 = gm_l36;
                                                    gm_b16_8 t458 = GM_LD(gm_b16_8, ((uint8_t *)&t457));
                                                    gm_b0_1 t459 = gm_f_make_some_tvb9ubk((void *)NULL, cx, NULL, t454, t455, t456, t458);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t460 = gm_l0;
                                                    gm_t2lqu8jsj511d t461 = gm_l35;
                                                    gm_f_release_jn5kqdi(t460, GM_CONV(gm_csc7lc6jlkqkuq, t461));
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
                                                goto gm_lb35;
                                            }
gm_lb36:;
                                        }
gm_lb35:;
                                        goto gm_lb33;
                                    }
gm_lb34:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 252, 13);
                                }
gm_lb33:;
                            }
gm_lb32:;
                            uint64_t t462 = gm_l30;
                            uint64_t t463 = (uint64_t)((uint64_t)t462 + (uint64_t)((uint64_t)1ULL));
                            gm_l30 = t463;
                        }
                    }
gm_lb30:;
                    gm_b16_8 t464 = gm_l7;
                    gm_f_fill_abmf5g5(t464, ((uint8_t)0ULL));
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l81 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l81 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l81 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l81 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l81 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l81 + 24, 0);
                        ((uint8_t *)&gm_l81)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb29:;
            }
            {
                {
                    {
                        {
                            uint8_t t465 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t466 = (uint8_t)(t465 == ((uint8_t)17ULL));
                            if (!t466) {
                                goto gm_lb42;
                            }
                            goto gm_lb41;
                        }
gm_lb42:;
                        {
                            uint8_t t467 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t468 = (uint8_t)(t467 == ((uint8_t)18ULL));
                            if (!t468) {
                                goto gm_lb43;
                            }
                            goto gm_lb41;
                        }
gm_lb43:;
                        {
                            uint8_t t469 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t470 = (uint8_t)(t469 == ((uint8_t)19ULL));
                            if (!t470) {
                                goto gm_lb44;
                            }
                            goto gm_lb41;
                        }
gm_lb44:;
                        goto gm_lb40;
                    }
gm_lb41:;
                    {
                        {
                            {
                                void * t471 = gm_l0;
                                gm_t88rcucg1b7uk t472 = gm_l4;
                                gm_f_kind_htv6093((void *)&gm_l90, t471, GM_CONV(gm_csguankko4lmhd, t472));
                            }
                            uint8_t t473 = GM_LD(uint8_t, (((uint8_t *)&gm_l90) + 0));
                            uint8_t t474 = (uint8_t)(t473 == ((uint8_t)3ULL));
                            if (!t474) {
                                goto gm_lb46;
                            }
                            void * t475 = gm_l0;
                            gm_t88rcucg1b7uk t476 = gm_l4;
                            void * t477 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t478 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t478)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t478, gm_srcl8pn2pjtmj6k, 270, 38);
                            gm_b16_8 t479 = GM_LD(gm_b16_8, (((uint8_t *)t477) + (uintptr_t)((uint64_t)0ULL) * 16));
                            gm_b16_8 t480 = GM_LD(gm_b16_8, ((uint8_t *)&t479));
                            double t481 = gm_f_get_float_grmhlm4(t475, GM_CONV(gm_csguankko4lmhd, t476), t480);
                            gm_l37 = t481;
                            void * t482 = gm_l0;
                            gm_t88rcucg1b7uk t483 = gm_l4;
                            void * t484 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t485 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t485)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t485, gm_srcl8pn2pjtmj6k, 271, 38);
                            gm_b16_8 t486 = GM_LD(gm_b16_8, (((uint8_t *)t484) + (uintptr_t)((uint64_t)1ULL) * 16));
                            gm_b16_8 t487 = GM_LD(gm_b16_8, ((uint8_t *)&t486));
                            double t488 = gm_f_get_float_grmhlm4(t482, GM_CONV(gm_csguankko4lmhd, t483), t487);
                            gm_l38 = t488;
                            {
                                {
                                    uint8_t t489 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                    uint8_t t490 = (uint8_t)(t489 == ((uint8_t)17ULL));
                                    if (!t490) {
                                        goto gm_lb48;
                                    }
                                    double t491 = gm_l37;
                                    double t492 = gm_l38;
                                    double t493 = gm_f_num_fmin_1k5uqp0(t491, t492);
                                    gm_l39 = t493;
                                    goto gm_lb47;
                                }
gm_lb48:;
                                {
                                    uint8_t t494 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                    uint8_t t495 = (uint8_t)(t494 == ((uint8_t)18ULL));
                                    if (!t495) {
                                        goto gm_lb49;
                                    }
                                    double t496 = gm_l37;
                                    double t497 = gm_l38;
                                    double t498 = gm_f_num_fmax_0qau2jp(t496, t497);
                                    gm_l39 = t498;
                                    goto gm_lb47;
                                }
gm_lb49:;
                                {
                                    double t499 = gm_l37;
                                    double t500 = gm_l38;
                                    double t501 = gm_f_num_fmax_0qau2jp(t499, t500);
                                    void * t502 = gm_l0;
                                    gm_t88rcucg1b7uk t503 = gm_l4;
                                    void * t504 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                    uint64_t t505 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t505)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t505, gm_srcl8pn2pjtmj6k, 275, 67);
                                    gm_b16_8 t506 = GM_LD(gm_b16_8, (((uint8_t *)t504) + (uintptr_t)((uint64_t)2ULL) * 16));
                                    gm_b16_8 t507 = GM_LD(gm_b16_8, ((uint8_t *)&t506));
                                    double t508 = gm_f_get_float_grmhlm4(t502, GM_CONV(gm_csguankko4lmhd, t503), t507);
                                    double t509 = gm_f_num_fmin_1k5uqp0(t501, t508);
                                    gm_l39 = t509;
                                    goto gm_lb47;
                                }
gm_lb50:;
                                gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 272, 22);
                            }
gm_lb47:;
                            void * t510 = gm_l0;
                            gm_t88rcucg1b7uk t511 = gm_l4;
                            double t512 = gm_l39;
                            gm_b16_8 t513 = gm_l7;
                            gm_f_put_float_fiad72d(t510, GM_CONV(gm_csguankko4lmhd, t511), t512, t513);
                            {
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
gm_lb46:;
                    }
gm_lb45:;
                    void * t514 = gm_l0;
                    gm_t88rcucg1b7uk t515 = gm_l4;
                    gm_tg5lql6itufk7 t516 = gm_f_int_info_ulcevdv(t514, GM_CONV(gm_csguankko4lmhd, t515));
                    gm_l91 = t516;
                    uint8_t t517 = (uint8_t)((((uint8_t *)&gm_l91))[8] != 0);
                    if (t517) {
                        gm_ttovhfee8mf28 t518 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l91));
                        gm_l40 = t518;
                    } else {
                        void * t519 = gm_l0;
                        gm_tl874t2atnlh3 t520 = gm_l1;
                        void * t521 = gm_l0;
                        void * t522 = GM_LD(void *, (((uint8_t *)t521) + 8));
                        gm_t88rcucg1b7uk t523 = gm_l4;
                        gm_b16_8 t524 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t522, t523);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t525;
                        GM_ST(gm_b16_8, ((uint8_t *)&t525 + 0), t524);
                        gm_b16_8 t526 = gm_f_format_kj15nqp((void *)NULL, cx, NULL, t525);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t527 = GM_LD(gm_b16_8, ((uint8_t *)&t526));
                        gm_t76123gfet73g t528;
                        gm_f_trap_qh84l9d((void *)&t528, (void *)NULL, cx, NULL, t519, t520, t527);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t528);
                        goto gm_fdone;
                    }
                    void * t529 = gm_l0;
                    gm_t88rcucg1b7uk t530 = gm_l4;
                    void * t531 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t532 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t532)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t532, gm_srcl8pn2pjtmj6k, 281, 32);
                    gm_b16_8 t533 = GM_LD(gm_b16_8, (((uint8_t *)t531) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t534 = GM_LD(gm_b16_8, ((uint8_t *)&t533));
                    unsigned __int128 t535 = gm_f_get_int_pg7p4gc(t529, GM_CONV(gm_csguankko4lmhd, t530), t534);
                    gm_l41 = t535;
                    void * t536 = gm_l0;
                    gm_t88rcucg1b7uk t537 = gm_l4;
                    void * t538 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t539 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t539)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t539, gm_srcl8pn2pjtmj6k, 282, 32);
                    gm_b16_8 t540 = GM_LD(gm_b16_8, (((uint8_t *)t538) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t541 = GM_LD(gm_b16_8, ((uint8_t *)&t540));
                    unsigned __int128 t542 = gm_f_get_int_pg7p4gc(t536, GM_CONV(gm_csguankko4lmhd, t537), t541);
                    gm_l42 = t542;
                    gm_l43 = ((uint64_t)0ULL);
                    {
                        {
                            uint8_t t543 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t544 = (uint8_t)(t543 == ((uint8_t)17ULL));
                            if (!t544) {
                                goto gm_lb52;
                            }
                            uint8_t t545 = GM_LD(uint8_t, ((uint8_t *)&gm_l40));
                            unsigned __int128 t546 = gm_l41;
                            unsigned __int128 t547 = gm_l42;
                            int32_t t548 = gm_f_int_cmp_kb3sm6u(t545, t546, t547);
                            uint8_t t549 = (t548 <= ((int32_t)0LL));
                            if (t549) {
                                gm_l92 = ((uint64_t)0ULL);
                            } else {
                                gm_l92 = ((uint64_t)1ULL);
                            }
                            uint64_t t550 = gm_l92;
                            gm_l43 = t550;
                            goto gm_lb51;
                        }
gm_lb52:;
                        {
                            uint8_t t551 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t552 = (uint8_t)(t551 == ((uint8_t)18ULL));
                            if (!t552) {
                                goto gm_lb53;
                            }
                            uint8_t t553 = GM_LD(uint8_t, ((uint8_t *)&gm_l40));
                            unsigned __int128 t554 = gm_l41;
                            unsigned __int128 t555 = gm_l42;
                            int32_t t556 = gm_f_int_cmp_kb3sm6u(t553, t554, t555);
                            uint8_t t557 = (t556 >= ((int32_t)0LL));
                            if (t557) {
                                gm_l93 = ((uint64_t)0ULL);
                            } else {
                                gm_l93 = ((uint64_t)1ULL);
                            }
                            uint64_t t558 = gm_l93;
                            gm_l43 = t558;
                            goto gm_lb51;
                        }
gm_lb53:;
                        {
                            void * t559 = gm_l0;
                            gm_t88rcucg1b7uk t560 = gm_l4;
                            void * t561 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t562 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t562)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t562, gm_srcl8pn2pjtmj6k, 288, 41);
                            gm_b16_8 t563 = GM_LD(gm_b16_8, (((uint8_t *)t561) + (uintptr_t)((uint64_t)2ULL) * 16));
                            gm_b16_8 t564 = GM_LD(gm_b16_8, ((uint8_t *)&t563));
                            unsigned __int128 t565 = gm_f_get_int_pg7p4gc(t559, GM_CONV(gm_csguankko4lmhd, t560), t564);
                            gm_l44 = t565;
                            uint8_t t566 = GM_LD(uint8_t, ((uint8_t *)&gm_l40));
                            unsigned __int128 t567 = gm_l41;
                            unsigned __int128 t568 = gm_l42;
                            int32_t t569 = gm_f_int_cmp_kb3sm6u(t566, t567, t568);
                            uint8_t t570 = (t569 < ((int32_t)0LL));
                            if (t570) {
                                gm_l43 = ((uint64_t)1ULL);
                            } else {
                                uint8_t t571 = GM_LD(uint8_t, ((uint8_t *)&gm_l40));
                                unsigned __int128 t572 = gm_l41;
                                unsigned __int128 t573 = gm_l44;
                                int32_t t574 = gm_f_int_cmp_kb3sm6u(t571, t572, t573);
                                uint8_t t575 = (t574 > ((int32_t)0LL));
                                if (t575) {
                                    gm_l43 = ((uint64_t)2ULL);
                                }
                            }
                            goto gm_lb51;
                        }
gm_lb54:;
                        gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 284, 13);
                    }
gm_lb51:;
                    gm_b16_8 t576 = gm_l7;
                    void * t577 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t578 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t579 = gm_l43;
                    if ((uintptr_t)t579 >= (uintptr_t)(t578)) gm_trap_index((uintptr_t)t579, t578, gm_srcl8pn2pjtmj6k, 296, 27);
                    gm_b16_8 t580 = GM_LD(gm_b16_8, (((uint8_t *)t577) + (uintptr_t)t579 * 16));
                    gm_b16_8 t581 = GM_LD(gm_b16_8, ((uint8_t *)&t580));
                    gm_f_copy_from_f7j6p05(t576, t581);
                    GM_ST(uint8_t, (uint8_t *)&gm_l81 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l81 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l81 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 24, 0);
                    ((uint8_t *)&gm_l81)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb40:;
            }
            {
                {
                    uint8_t t582 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t583 = (uint8_t)(t582 == ((uint8_t)20ULL));
                    if (!t583) {
                        goto gm_lb55;
                    }
                    {
                        {
                            {
                                void * t584 = gm_l0;
                                gm_t88rcucg1b7uk t585 = gm_l4;
                                gm_f_kind_htv6093((void *)&gm_l94, t584, GM_CONV(gm_csguankko4lmhd, t585));
                            }
                            uint8_t t586 = GM_LD(uint8_t, (((uint8_t *)&gm_l94) + 0));
                            uint8_t t587 = (uint8_t)(t586 == ((uint8_t)3ULL));
                            if (!t587) {
                                goto gm_lb57;
                            }
                            void * t588 = gm_l0;
                            gm_t88rcucg1b7uk t589 = gm_l4;
                            void * t590 = gm_l0;
                            gm_t88rcucg1b7uk t591 = gm_l4;
                            void * t592 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t593 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t593)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t593, gm_srcl8pn2pjtmj6k, 300, 50);
                            gm_b16_8 t594 = GM_LD(gm_b16_8, (((uint8_t *)t592) + (uintptr_t)((uint64_t)0ULL) * 16));
                            gm_b16_8 t595 = GM_LD(gm_b16_8, ((uint8_t *)&t594));
                            double t596 = gm_f_get_float_grmhlm4(t590, GM_CONV(gm_csguankko4lmhd, t591), t595);
                            uint64_t t597;
                            memset(&t597, 0, sizeof t597); memcpy(&t597, ((uint8_t *)&t596), sizeof t597 < 8 ? sizeof t597 : 8);
                            uint64_t t598 = (uint64_t)(t597 & ((uint64_t)9223372036854775807ULL));
                            double t599;
                            memset(&t599, 0, sizeof t599); memcpy(&t599, ((uint8_t *)&t598), sizeof t599 < 8 ? sizeof t599 : 8);
                            gm_b16_8 t600 = gm_l7;
                            gm_f_put_float_fiad72d(t588, GM_CONV(gm_csguankko4lmhd, t589), t599, t600);
                            {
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
gm_lb57:;
                    }
gm_lb56:;
                    void * t601 = gm_l0;
                    gm_t88rcucg1b7uk t602 = gm_l4;
                    gm_tg5lql6itufk7 t603 = gm_f_int_info_ulcevdv(t601, GM_CONV(gm_csguankko4lmhd, t602));
                    gm_l95 = t603;
                    uint8_t t604 = (uint8_t)((((uint8_t *)&gm_l95))[8] != 0);
                    if (t604) {
                        gm_ttovhfee8mf28 t605 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l95));
                        gm_l45 = t605;
                    } else {
                        void * t606 = gm_l0;
                        gm_tl874t2atnlh3 t607 = gm_l1;
                        gm_b16_8 t608;
                        GM_ST(void *, (uint8_t *)&t608, (void *)(gm_sbel6qookv0gl));
                        GM_ST(uintptr_t, (uint8_t *)&t608 + 8, (uintptr_t)(53));
                        gm_t76123gfet73g t609;
                        gm_f_trap_qh84l9d((void *)&t609, (void *)NULL, cx, NULL, t606, t607, t608);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t609);
                        goto gm_fdone;
                    }
                    void * t610 = gm_l0;
                    gm_t88rcucg1b7uk t611 = gm_l4;
                    void * t612 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t613 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t613)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t613, gm_srcl8pn2pjtmj6k, 304, 32);
                    gm_b16_8 t614 = GM_LD(gm_b16_8, (((uint8_t *)t612) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t615 = GM_LD(gm_b16_8, ((uint8_t *)&t614));
                    unsigned __int128 t616 = gm_f_get_int_pg7p4gc(t610, GM_CONV(gm_csguankko4lmhd, t611), t615);
                    gm_l46 = t616;
                    uint8_t t617 = GM_LD(uint8_t, ((uint8_t *)&gm_l45));
                    uint8_t t618 = (uint8_t)!t617;
                    if (t618) {
                        gm_l96 = ((uint8_t)1);
                    } else {
                        unsigned __int128 t619 = gm_l46;
                        unsigned __int128 n620 = (unsigned __int128)((uint64_t)127ULL);
                        if (n620 >= 128) gm_trap_shift((uint64_t)n620, "u128", gm_srcl8pn2pjtmj6k, 305, 36);
                        unsigned __int128 t621 = (unsigned __int128)(t619 >> (int)n620);
                        uint8_t t622 = ((t621 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                        gm_l96 = t622;
                    }
                    uint8_t t623 = gm_l96;
                    if (t623) {
                        void * t624 = gm_l0;
                        gm_b16_8 t625 = gm_l7;
                        unsigned __int128 t626 = gm_l46;
                        gm_f_put_uint_cddin99(t624, t625, t626);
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
                    unsigned __int128 t627 = gm_l46;
                    unsigned __int128 t628 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)) - (unsigned __int128)t627);
                    gm_l47 = t628;
                    unsigned __int128 t629 = gm_l47;
                    uint32_t t630 = GM_LD(uint32_t, (((uint8_t *)&gm_l45) + 4));
                    uint32_t x633 = t630;
                    uint32_t r631 = (uint32_t)(x633 - ((uint32_t)1ULL)); bool o632 = r631 > x633;
                    if (o632) gm_trap("integer overflow in `-`", gm_srcl8pn2pjtmj6k, 310, 34);
                    uint32_t t634 = r631;
                    unsigned __int128 n635 = (unsigned __int128)t634;
                    if (n635 >= 128) gm_trap_shift((uint64_t)n635, "u128", gm_srcl8pn2pjtmj6k, 310, 22);
                    unsigned __int128 r636 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n635);
                    bool o637 = (unsigned __int128)(r636 >> (int)n635) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                    if (o637) gm_trap("integer overflow in `<<`", gm_srcl8pn2pjtmj6k, 310, 22);
                    unsigned __int128 t638 = r636;
                    uint8_t t639 = ((t629 == t638));
                    if (t639) {
                        {
                            void * t640 = gm_l0;
                            gm_tl874t2atnlh3 t641 = gm_l1;
                            gm_b16_8 t642;
                            GM_ST(void *, (uint8_t *)&t642, (void *)(gm_sbl3pbs9195ho));
                            GM_ST(uintptr_t, (uint8_t *)&t642 + 8, (uintptr_t)(3));
                            gm_f_checked_overflow_ma1bm1g((void *)&gm_l97, (void *)NULL, cx, NULL, t640, t641, t642);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t643 = (uint8_t)!((((uint8_t *)&gm_l97))[0] != 0);
                        if (t643) {
                        } else {
                            gm_t76123gfet73g t644 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l97) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t644);
                            goto gm_fdone;
                        }
                        void * t645 = gm_l0;
                        gm_b16_8 t646 = gm_l7;
                        unsigned __int128 t647 = gm_l46;
                        gm_f_put_uint_cddin99(t645, t646, t647);
                        {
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
                    void * t648 = gm_l0;
                    gm_b16_8 t649 = gm_l7;
                    unsigned __int128 t650 = gm_l47;
                    gm_f_put_uint_cddin99(t648, t649, t650);
                    GM_ST(uint8_t, (uint8_t *)&gm_l81 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l81 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l81 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 24, 0);
                    ((uint8_t *)&gm_l81)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb55:;
            }
            {
                {
                    uint8_t t651 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t652 = (uint8_t)(t651 == ((uint8_t)21ULL));
                    if (!t652) {
                        goto gm_lb58;
                    }
                    void * t653 = gm_l0;
                    gm_t88rcucg1b7uk t654 = gm_l4;
                    gm_tg5lql6itufk7 t655 = gm_f_int_info_ulcevdv(t653, GM_CONV(gm_csguankko4lmhd, t654));
                    gm_l98 = t655;
                    uint8_t t656 = (uint8_t)((((uint8_t *)&gm_l98))[8] != 0);
                    if (t656) {
                        gm_ttovhfee8mf28 t657 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l98));
                        gm_l48 = t657;
                    } else {
                        void * t658 = gm_l0;
                        gm_tl874t2atnlh3 t659 = gm_l1;
                        gm_b16_8 t660;
                        GM_ST(void *, (uint8_t *)&t660, (void *)(gm_s3gnqv0up712m));
                        GM_ST(uintptr_t, (uint8_t *)&t660 + 8, (uintptr_t)(60));
                        gm_t76123gfet73g t661;
                        gm_f_trap_qh84l9d((void *)&t661, (void *)NULL, cx, NULL, t658, t659, t660);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t661);
                        goto gm_fdone;
                    }
                    void * t662 = gm_l0;
                    gm_t88rcucg1b7uk t663 = gm_l4;
                    void * t664 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t665 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t665)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t665, gm_srcl8pn2pjtmj6k, 319, 32);
                    gm_b16_8 t666 = GM_LD(gm_b16_8, (((uint8_t *)t664) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t667 = GM_LD(gm_b16_8, ((uint8_t *)&t666));
                    unsigned __int128 t668 = gm_f_get_int_pg7p4gc(t662, GM_CONV(gm_csguankko4lmhd, t663), t667);
                    gm_l49 = t668;
                    void * t669 = gm_l0;
                    gm_t88rcucg1b7uk t670 = gm_l5;
                    void * t671 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t672 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t672)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t672, gm_srcl8pn2pjtmj6k, 320, 32);
                    gm_b16_8 t673 = GM_LD(gm_b16_8, (((uint8_t *)t671) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t674 = GM_LD(gm_b16_8, ((uint8_t *)&t673));
                    unsigned __int128 t675 = gm_f_get_int_pg7p4gc(t669, GM_CONV(gm_csguankko4lmhd, t670), t674);
                    gm_l50 = t675;
                    gm_l51 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                    uint8_t t676 = GM_LD(uint8_t, ((uint8_t *)&gm_l48));
                    unsigned __int128 t677 = gm_l49;
                    unsigned __int128 t678 = gm_l50;
                    int32_t t679 = gm_f_int_cmp_kb3sm6u(t676, t677, t678);
                    uint8_t t680 = (t679 >= ((int32_t)0LL));
                    if (t680) {
                        unsigned __int128 t681 = gm_l49;
                        unsigned __int128 t682 = gm_l50;
                        unsigned __int128 t683 = (unsigned __int128)((unsigned __int128)t681 - (unsigned __int128)t682);
                        gm_l51 = t683;
                    } else {
                        unsigned __int128 t684 = gm_l50;
                        unsigned __int128 t685 = gm_l49;
                        unsigned __int128 t686 = (unsigned __int128)((unsigned __int128)t684 - (unsigned __int128)t685);
                        gm_l51 = t686;
                    }
                    {
                        {
                            void * t687 = gm_l0;
                            gm_t88rcucg1b7uk t688 = gm_l3;
                            gm_tg5lql6itufk7 t689 = gm_f_int_info_ulcevdv(t687, GM_CONV(gm_csguankko4lmhd, t688));
                            gm_l99 = t689;
                            uint8_t t690 = (uint8_t)((((uint8_t *)&gm_l99))[8] != 0);
                            if (!t690) {
                                goto gm_lb60;
                            }
                            gm_ttovhfee8mf28 t691 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l99));
                            gm_l52 = t691;
                            uint8_t t692 = GM_LD(uint8_t, ((uint8_t *)&gm_l52));
                            uint32_t t693 = GM_LD(uint32_t, (((uint8_t *)&gm_l52) + 4));
                            unsigned __int128 t694 = gm_l51;
                            unsigned __int128 t695 = gm_f_num_ext_348kmbu(t692, t693, t694);
                            gm_l51 = t695;
                            goto gm_lb59;
                        }
gm_lb60:;
                    }
gm_lb59:;
                    void * t696 = gm_l0;
                    gm_b16_8 t697 = gm_l7;
                    unsigned __int128 t698 = gm_l51;
                    gm_f_put_uint_cddin99(t696, t697, t698);
                    GM_ST(uint8_t, (uint8_t *)&gm_l81 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l81 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l81 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 24, 0);
                    ((uint8_t *)&gm_l81)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb58:;
            }
            {
                {
                    uint8_t t699 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t700 = (uint8_t)(t699 == ((uint8_t)22ULL));
                    if (!t700) {
                        goto gm_lb61;
                    }
                    gm_t9qkh0rsooc8d t701 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 4));
                    gm_l53 = t701;
                    void * t702 = gm_l0;
                    gm_tl874t2atnlh3 t703 = gm_l1;
                    gm_t9qkh0rsooc8d t704 = gm_l53;
                    gm_t88rcucg1b7uk t705 = gm_l4;
                    gm_t88rcucg1b7uk t706 = gm_l3;
                    gm_t88rcucg1b7uk t707 = gm_l5;
                    void * t708 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t709 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t709)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t709, gm_srcl8pn2pjtmj6k, 330, 53);
                    gm_b16_8 t710 = GM_LD(gm_b16_8, (((uint8_t *)t708) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t711 = GM_LD(gm_b16_8, ((uint8_t *)&t710));
                    void * t712 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t713 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t713)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t713, gm_srcl8pn2pjtmj6k, 330, 59);
                    gm_b16_8 t714 = GM_LD(gm_b16_8, (((uint8_t *)t712) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t715 = GM_LD(gm_b16_8, ((uint8_t *)&t714));
                    gm_b16_8 t716 = gm_l7;
                    gm_f_pow_7je2uvi((void *)&gm_l81, (void *)NULL, cx, NULL, t702, t703, t704, t705, t706, t707, t711, t715, t716);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb61:;
                {
                    {
                        {
                            uint8_t t717 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t718 = (uint8_t)(t717 == ((uint8_t)23ULL));
                            if (!t718) {
                                goto gm_lb64;
                            }
                            goto gm_lb63;
                        }
gm_lb64:;
                        {
                            uint8_t t719 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t720 = (uint8_t)(t719 == ((uint8_t)24ULL));
                            if (!t720) {
                                goto gm_lb65;
                            }
                            goto gm_lb63;
                        }
gm_lb65:;
                        {
                            uint8_t t721 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t722 = (uint8_t)(t721 == ((uint8_t)25ULL));
                            if (!t722) {
                                goto gm_lb66;
                            }
                            goto gm_lb63;
                        }
gm_lb66:;
                        {
                            uint8_t t723 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t724 = (uint8_t)(t723 == ((uint8_t)26ULL));
                            if (!t724) {
                                goto gm_lb67;
                            }
                            goto gm_lb63;
                        }
gm_lb67:;
                        {
                            uint8_t t725 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t726 = (uint8_t)(t725 == ((uint8_t)27ULL));
                            if (!t726) {
                                goto gm_lb68;
                            }
                            goto gm_lb63;
                        }
gm_lb68:;
                        goto gm_lb62;
                    }
gm_lb63:;
                    {
                        void * t727 = gm_l0;
                        gm_t88rcucg1b7uk t728 = gm_l4;
                        gm_f_kind_htv6093((void *)&gm_l101, t727, GM_CONV(gm_csguankko4lmhd, t728));
                    }
                    {
                        {
                            uint8_t t729 = GM_LD(uint8_t, (((uint8_t *)&gm_l101) + 0));
                            uint8_t t730 = (uint8_t)(t729 == ((uint8_t)3ULL));
                            if (!t730) {
                                goto gm_lb70;
                            }
                            gm_l100 = ((uint8_t)1);
                            goto gm_lb69;
                        }
gm_lb70:;
                        {
                            gm_l100 = ((uint8_t)0);
                            goto gm_lb69;
                        }
gm_lb71:;
                        gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 332, 21);
                    }
gm_lb69:;
                    uint8_t t731 = gm_l100;
                    uint8_t t732 = (uint8_t)!t731;
                    if (t732) {
                        void * t733 = gm_l0;
                        gm_tl874t2atnlh3 t734 = gm_l1;
                        gm_b16_8 t735;
                        GM_ST(void *, (uint8_t *)&t735, (void *)(gm_s9h8lp3gkedth));
                        GM_ST(uintptr_t, (uint8_t *)&t735 + 8, (uintptr_t)(28));
                        gm_t76123gfet73g t736;
                        gm_f_trap_qh84l9d((void *)&t736, (void *)NULL, cx, NULL, t733, t734, t735);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t736);
                        goto gm_fdone;
                    }
                    void * t737 = gm_l0;
                    gm_t88rcucg1b7uk t738 = gm_l4;
                    void * t739 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t740 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t740)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t740, gm_srcl8pn2pjtmj6k, 333, 34);
                    gm_b16_8 t741 = GM_LD(gm_b16_8, (((uint8_t *)t739) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t742 = GM_LD(gm_b16_8, ((uint8_t *)&t741));
                    double t743 = gm_f_get_float_grmhlm4(t737, GM_CONV(gm_csguankko4lmhd, t738), t742);
                    gm_l54 = t743;
                    double t744 = gm_l54;
                    uint64_t t745;
                    memset(&t745, 0, sizeof t745); memcpy(&t745, ((uint8_t *)&t744), sizeof t745 < 8 ? sizeof t745 : 8);
                    gm_l55 = t745;
                    uint64_t t746 = gm_l55;
                    unsigned __int128 n747 = (unsigned __int128)((uint64_t)52ULL);
                    if (n747 >= 64) gm_trap_shift((uint64_t)n747, "u64", gm_srcl8pn2pjtmj6k, 335, 21);
                    uint64_t t748 = (uint64_t)(t746 >> (int)n747);
                    uint64_t t749 = (uint64_t)(t748 & ((uint64_t)2047ULL));
                    gm_l56 = t749;
                    {
                        {
                            uint8_t t750 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t751 = (uint8_t)(t750 == ((uint8_t)23ULL));
                            if (!t751) {
                                goto gm_lb73;
                            }
                            void * t752 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t753 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t753)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t753, gm_srcl8pn2pjtmj6k, 337, 29);
                            {
                                {
                                    uint64_t t754 = gm_l56;
                                    uint8_t t755 = ((t754 == ((uint64_t)2047ULL)));
                                    if (!t755) {
                                        goto gm_lb75;
                                    }
                                    uint64_t t756 = gm_l55;
                                    uint64_t t757 = (uint64_t)(t756 & ((uint64_t)4503599627370495ULL));
                                    uint8_t t758 = (!(t757 == ((uint64_t)0ULL)));
                                    if (!t758) {
                                        goto gm_lb75;
                                    }
                                    gm_l103 = ((uint8_t)1ULL);
                                    goto gm_lb74;
                                }
gm_lb75:;
                                gm_l103 = ((uint8_t)0ULL);
                            }
gm_lb74:;
                            uint8_t t759 = gm_l103;
                            GM_ST(uint8_t, (((uint8_t *)t752) + (uintptr_t)((uint64_t)0ULL) * 1), t759);
                            GM_ST(uint8_t, (uint8_t *)&gm_l102 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l102 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l102 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l102 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l102 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l102 + 24, 0);
                            ((uint8_t *)&gm_l102)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l102 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb72;
                        }
gm_lb73:;
                        {
                            uint8_t t760 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t761 = (uint8_t)(t760 == ((uint8_t)24ULL));
                            if (!t761) {
                                goto gm_lb76;
                            }
                            void * t762 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t763 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t763)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t763, gm_srcl8pn2pjtmj6k, 338, 29);
                            {
                                {
                                    uint64_t t764 = gm_l56;
                                    uint8_t t765 = ((t764 == ((uint64_t)2047ULL)));
                                    if (!t765) {
                                        goto gm_lb78;
                                    }
                                    uint64_t t766 = gm_l55;
                                    uint64_t t767 = (uint64_t)(t766 & ((uint64_t)4503599627370495ULL));
                                    uint8_t t768 = ((t767 == ((uint64_t)0ULL)));
                                    if (!t768) {
                                        goto gm_lb78;
                                    }
                                    gm_l104 = ((uint8_t)1ULL);
                                    goto gm_lb77;
                                }
gm_lb78:;
                                gm_l104 = ((uint8_t)0ULL);
                            }
gm_lb77:;
                            uint8_t t769 = gm_l104;
                            GM_ST(uint8_t, (((uint8_t *)t762) + (uintptr_t)((uint64_t)0ULL) * 1), t769);
                            GM_ST(uint8_t, (uint8_t *)&gm_l102 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l102 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l102 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l102 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l102 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l102 + 24, 0);
                            ((uint8_t *)&gm_l102)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l102 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb72;
                        }
gm_lb76:;
                        {
                            uint8_t t770 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t771 = (uint8_t)(t770 == ((uint8_t)25ULL));
                            if (!t771) {
                                goto gm_lb79;
                            }
                            void * t772 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t773 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t773)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t773, gm_srcl8pn2pjtmj6k, 339, 32);
                            uint64_t t774 = gm_l56;
                            uint8_t t775 = ((t774 == ((uint64_t)2047ULL)));
                            if (t775) {
                                gm_l105 = ((uint8_t)0ULL);
                            } else {
                                gm_l105 = ((uint8_t)1ULL);
                            }
                            uint8_t t776 = gm_l105;
                            GM_ST(uint8_t, (((uint8_t *)t772) + (uintptr_t)((uint64_t)0ULL) * 1), t776);
                            GM_ST(uint8_t, (uint8_t *)&gm_l102 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l102 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l102 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l102 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l102 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l102 + 24, 0);
                            ((uint8_t *)&gm_l102)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l102 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb72;
                        }
gm_lb79:;
                        {
                            uint8_t t777 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t778 = (uint8_t)(t777 == ((uint8_t)26ULL));
                            if (!t778) {
                                goto gm_lb80;
                            }
                            void * t779 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t780 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t780)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t780, gm_srcl8pn2pjtmj6k, 340, 31);
                            uint64_t t781 = gm_l55;
                            unsigned __int128 n782 = (unsigned __int128)((uint64_t)63ULL);
                            if (n782 >= 64) gm_trap_shift((uint64_t)n782, "u64", gm_srcl8pn2pjtmj6k, 340, 44);
                            uint64_t t783 = (uint64_t)(t781 >> (int)n782);
                            uint8_t t784 = ((t783 == ((uint64_t)1ULL)));
                            if (t784) {
                                gm_l106 = ((uint8_t)1ULL);
                            } else {
                                gm_l106 = ((uint8_t)0ULL);
                            }
                            uint8_t t785 = gm_l106;
                            GM_ST(uint8_t, (((uint8_t *)t779) + (uintptr_t)((uint64_t)0ULL) * 1), t785);
                            GM_ST(uint8_t, (uint8_t *)&gm_l102 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l102 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l102 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l102 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l102 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l102 + 24, 0);
                            ((uint8_t *)&gm_l102)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l102 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb72;
                        }
gm_lb80:;
                        {
                            void * t786 = gm_l0;
                            gm_t88rcucg1b7uk t787 = gm_l4;
                            double t788 = gm_l54;
                            double t789 = (double)(__builtin_sqrt(t788));
                            gm_b16_8 t790 = gm_l7;
                            gm_f_put_float_fiad72d(t786, GM_CONV(gm_csguankko4lmhd, t787), t789, t790);
                            GM_ST(uint8_t, (uint8_t *)&gm_l102 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l102 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l102 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l102 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l102 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l102 + 24, 0);
                            ((uint8_t *)&gm_l102)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l102 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb72;
                        }
gm_lb81:;
                        gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 336, 13);
                    }
gm_lb72:;
                    {
                        memmove(((uint8_t *)&gm_l81), ((uint8_t *)&gm_l102), 32);
                    }
                    goto gm_lb1;
                }
gm_lb62:;
            }
            {
                {
                    uint8_t t791 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t792 = (uint8_t)(t791 == ((uint8_t)28ULL));
                    if (!t792) {
                        goto gm_lb82;
                    }
                    {
                        {
                            {
                                void * t793 = gm_l0;
                                gm_t88rcucg1b7uk t794 = gm_l4;
                                gm_f_kind_htv6093((void *)&gm_l108, t793, GM_CONV(gm_csguankko4lmhd, t794));
                            }
                            uint8_t t795 = GM_LD(uint8_t, (((uint8_t *)&gm_l108) + 0));
                            uint8_t t796 = (uint8_t)(t795 == ((uint8_t)3ULL));
                            if (!t796) {
                                goto gm_lb84;
                            }
                            uint16_t t797 = GM_LD(uint16_t, (((uint8_t *)&gm_l108) + 8));
                            gm_l57 = t797;
                            void * t798 = gm_l0;
                            gm_t88rcucg1b7uk t799 = gm_l4;
                            void * t800 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t801 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t801)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t801, gm_srcl8pn2pjtmj6k, 346, 34);
                            gm_b16_8 t802 = GM_LD(gm_b16_8, (((uint8_t *)t800) + (uintptr_t)((uint64_t)0ULL) * 16));
                            gm_b16_8 t803 = GM_LD(gm_b16_8, ((uint8_t *)&t802));
                            double t804 = gm_f_get_float_grmhlm4(t798, GM_CONV(gm_csguankko4lmhd, t799), t803);
                            gm_l58 = t804;
                            void * t805 = gm_l0;
                            gm_t88rcucg1b7uk t806 = gm_l4;
                            void * t807 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t808 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t808)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t808, gm_srcl8pn2pjtmj6k, 347, 34);
                            gm_b16_8 t809 = GM_LD(gm_b16_8, (((uint8_t *)t807) + (uintptr_t)((uint64_t)1ULL) * 16));
                            gm_b16_8 t810 = GM_LD(gm_b16_8, ((uint8_t *)&t809));
                            double t811 = gm_f_get_float_grmhlm4(t805, GM_CONV(gm_csguankko4lmhd, t806), t810);
                            gm_l59 = t811;
                            void * t812 = gm_l0;
                            gm_t88rcucg1b7uk t813 = gm_l4;
                            void * t814 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t815 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t815)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t815, gm_srcl8pn2pjtmj6k, 348, 34);
                            gm_b16_8 t816 = GM_LD(gm_b16_8, (((uint8_t *)t814) + (uintptr_t)((uint64_t)2ULL) * 16));
                            gm_b16_8 t817 = GM_LD(gm_b16_8, ((uint8_t *)&t816));
                            double t818 = gm_f_get_float_grmhlm4(t812, GM_CONV(gm_csguankko4lmhd, t813), t817);
                            gm_l60 = t818;
                            uint16_t t819 = gm_l57;
                            uint8_t t820 = ((t819 == ((uint16_t)32ULL)));
                            if (t820) {
                                void * t821 = gm_l0;
                                gm_t88rcucg1b7uk t822 = gm_l4;
                                double t823 = gm_l58;
                                float t824 = (float)((double)t823);
                                double t825 = gm_l59;
                                float t826 = (float)((double)t825);
                                double t827 = gm_l60;
                                float t828 = (float)((double)t827);
                                float t829 = (float)(__builtin_fmaf(t824, t826, t828));
                                double t830 = (double)t829;
                                gm_b16_8 t831 = gm_l7;
                                gm_f_put_float_fiad72d(t821, GM_CONV(gm_csguankko4lmhd, t822), t830, t831);
                                GM_ST(uint8_t, (uint8_t *)&gm_l109 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l109 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l109 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l109 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l109 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l109 + 24, 0);
                                ((uint8_t *)&gm_l109)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l109 + 8), GM_ZERO(gm_b0_1));
                            } else {
                                void * t832 = gm_l0;
                                gm_t88rcucg1b7uk t833 = gm_l4;
                                double t834 = gm_l58;
                                double t835 = gm_l59;
                                double t836 = gm_l60;
                                double t837 = (double)(__builtin_fma(t834, t835, t836));
                                gm_b16_8 t838 = gm_l7;
                                gm_f_put_float_fiad72d(t832, GM_CONV(gm_csguankko4lmhd, t833), t837, t838);
                                GM_ST(uint8_t, (uint8_t *)&gm_l109 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l109 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l109 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l109 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l109 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l109 + 24, 0);
                                ((uint8_t *)&gm_l109)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l109 + 8), GM_ZERO(gm_b0_1));
                            }
                            {
                                memmove(((uint8_t *)&gm_l107), ((uint8_t *)&gm_l109), 32);
                            }
                            goto gm_lb83;
                        }
gm_lb84:;
                        {
                            void * t839 = gm_l0;
                            gm_tl874t2atnlh3 t840 = gm_l1;
                            gm_b16_8 t841;
                            GM_ST(void *, (uint8_t *)&t841, (void *)(gm_sh01rb1u2jpfs));
                            GM_ST(uintptr_t, (uint8_t *)&t841 + 8, (uintptr_t)(18));
                            gm_t76123gfet73g t842;
                            gm_f_trap_qh84l9d((void *)&t842, (void *)NULL, cx, NULL, t839, t840, t841);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t842);
                            goto gm_fdone;
                        }
                        gm_l107 = GM_ZERO(gm_tcfa6l7reoosn);
                    }
gm_lb83:;
                    memmove(((uint8_t *)&gm_l81), ((uint8_t *)&gm_l107), 32);
                    goto gm_lb1;
                }
gm_lb82:;
            }
            {
                {
                    {
                        {
                            uint8_t t843 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t844 = (uint8_t)(t843 == ((uint8_t)33ULL));
                            if (!t844) {
                                goto gm_lb87;
                            }
                            goto gm_lb86;
                        }
gm_lb87:;
                        {
                            uint8_t t845 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t846 = (uint8_t)(t845 == ((uint8_t)34ULL));
                            if (!t846) {
                                goto gm_lb88;
                            }
                            goto gm_lb86;
                        }
gm_lb88:;
                        goto gm_lb85;
                    }
gm_lb86:;
                    void * t847 = gm_l0;
                    gm_t88rcucg1b7uk t848 = gm_l4;
                    gm_tg5lql6itufk7 t849 = gm_f_int_info_ulcevdv(t847, GM_CONV(gm_csguankko4lmhd, t848));
                    gm_l110 = t849;
                    uint8_t t850 = (uint8_t)((((uint8_t *)&gm_l110))[8] != 0);
                    if (t850) {
                        gm_ttovhfee8mf28 t851 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l110));
                        gm_l61 = t851;
                    } else {
                        void * t852 = gm_l0;
                        gm_tl874t2atnlh3 t853 = gm_l1;
                        gm_b16_8 t854;
                        GM_ST(void *, (uint8_t *)&t854, (void *)(gm_s26c80h2pm6a7));
                        GM_ST(uintptr_t, (uint8_t *)&t854 + 8, (uintptr_t)(25));
                        gm_t76123gfet73g t855;
                        gm_f_trap_qh84l9d((void *)&t855, (void *)NULL, cx, NULL, t852, t853, t854);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t855);
                        goto gm_fdone;
                    }
                    void * t856 = gm_l0;
                    gm_t88rcucg1b7uk t857 = gm_l5;
                    gm_tg5lql6itufk7 t858 = gm_f_int_info_ulcevdv(t856, GM_CONV(gm_csguankko4lmhd, t857));
                    gm_l111 = t858;
                    uint8_t t859 = (uint8_t)((((uint8_t *)&gm_l111))[8] != 0);
                    if (t859) {
                        gm_ttovhfee8mf28 t860 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l111));
                        gm_l62 = t860;
                    } else {
                        void * t861 = gm_l0;
                        gm_tl874t2atnlh3 t862 = gm_l1;
                        gm_b16_8 t863;
                        GM_ST(void *, (uint8_t *)&t863, (void *)(gm_sti4tkgslrkgo));
                        GM_ST(uintptr_t, (uint8_t *)&t863 + 8, (uintptr_t)(25));
                        gm_t76123gfet73g t864;
                        gm_f_trap_qh84l9d((void *)&t864, (void *)NULL, cx, NULL, t861, t862, t863);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t864);
                        goto gm_fdone;
                    }
                    uint32_t t865 = GM_LD(uint32_t, (((uint8_t *)&gm_l61) + 4));
                    gm_l63 = t865;
                    void * t866 = gm_l0;
                    void * t867 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t868 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t868)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t868, gm_srcl8pn2pjtmj6k, 359, 29);
                    void * t869 = GM_LD(void *, (((uint8_t *)t867) + (uintptr_t)((uint64_t)0ULL) * 16));
                    uint64_t t870 = GM_LD(uint64_t, ((((uint8_t *)t867) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                    void * t871 = gm_l0;
                    gm_t88rcucg1b7uk t872 = gm_l4;
                    uint64_t t873 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t871, t872);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t874 = gm_f_us_cuv01fp(t873);
                    uint64_t t875 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t876 = (uintptr_t)t874;
                    if (t875 > t876 || t876 > (uintptr_t)t870) gm_trap_slice(t875, t876, t870, gm_srcl8pn2pjtmj6k, 359, 29);
                    uint64_t t877 = ((uintptr_t)t874) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t878;
                    GM_ST(void *, (uint8_t *)&t878, (void *)(((uint8_t *)t869 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t878 + 8, (uintptr_t)(t877));
                    gm_b16_8 t879 = GM_LD(gm_b16_8, ((uint8_t *)&t878));
                    unsigned __int128 t880 = gm_f_get_uint_bq8c4b7(t866, t879);
                    uint32_t t881 = gm_l63;
                    unsigned __int128 t882 = gm_f_num_mask_do3naah(t881);
                    unsigned __int128 t883 = (unsigned __int128)(t880 & t882);
                    gm_l64 = t883;
                    void * t884 = gm_l0;
                    gm_t88rcucg1b7uk t885 = gm_l5;
                    void * t886 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t887 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t887)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t887, gm_srcl8pn2pjtmj6k, 360, 35);
                    gm_b16_8 t888 = GM_LD(gm_b16_8, (((uint8_t *)t886) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t889 = GM_LD(gm_b16_8, ((uint8_t *)&t888));
                    unsigned __int128 t890 = gm_f_get_int_pg7p4gc(t884, GM_CONV(gm_csguankko4lmhd, t885), t889);
                    gm_l65 = t890;
                    gm_l66 = ((uint32_t)0ULL);
                    uint8_t t891 = GM_LD(uint8_t, ((uint8_t *)&gm_l62));
                    if (t891) {
                        unsigned __int128 t892 = gm_l65;
                        unsigned __int128 n893 = (unsigned __int128)((uint64_t)127ULL);
                        if (n893 >= 128) gm_trap_shift((uint64_t)n893, "u128", gm_srcl8pn2pjtmj6k, 362, 39);
                        unsigned __int128 t894 = (unsigned __int128)(t892 >> (int)n893);
                        uint8_t t895 = ((t894 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
                        gm_l112 = t895;
                    } else {
                        gm_l112 = ((uint8_t)0);
                    }
                    uint8_t t896 = gm_l112;
                    uint8_t t897 = (uint8_t)!t896;
                    if (t897) {
                        unsigned __int128 t898 = gm_l65;
                        uint32_t t899 = gm_l63;
                        unsigned __int128 t900 = (unsigned __int128)t899;
                        if (t900 == 0) gm_trap("division by zero", gm_srcl8pn2pjtmj6k, 362, 65);
                        unsigned __int128 t901 = (unsigned __int128)(t898 % t900);
                        uint32_t t902 = (uint32_t)t901;
                        gm_l66 = t902;
                    }
                    gm_t15hmfia7l7vj t903 = gm_l2;
                    uint8_t t904 = GM_LD(uint8_t, (((uint8_t *)&t903) + 0));
                    uint8_t t905 = (uint8_t)((t904 == ((uint8_t)34ULL)));
                    gm_t15hmfia7l7vj t906;
                    GM_ST(uint8_t, (uint8_t *)&t906 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t906 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t906 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t906 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t906 + 0), ((uint8_t)34ULL));
                    if (t905) {
                        uint32_t t907 = gm_l63;
                        uint32_t t908 = gm_l66;
                        uint32_t x911 = t907;
                        uint32_t r909 = (uint32_t)(x911 - t908); bool o910 = r909 > x911;
                        if (o910) gm_trap("integer overflow in `-`", gm_srcl8pn2pjtmj6k, 363, 35);
                        uint32_t t912 = r909;
                        uint32_t t913 = gm_l63;
                        if (t913 == 0) gm_trap("division by zero", gm_srcl8pn2pjtmj6k, 363, 34);
                        uint32_t t914 = (uint32_t)(t912 % t913);
                        gm_l66 = t914;
                    }
                    uint32_t t915 = gm_l66;
                    uint8_t t916 = ((t915 == ((uint32_t)0ULL)));
                    if (t916) {
                        unsigned __int128 t917 = gm_l64;
                        gm_l67 = t917;
                    } else {
                        unsigned __int128 t918 = gm_l64;
                        uint32_t t919 = gm_l66;
                        unsigned __int128 t920 = (unsigned __int128)t919;
                        unsigned __int128 n921 = (unsigned __int128)t920;
                        if (n921 >= 128) gm_trap_shift((uint64_t)n921, "u128", gm_srcl8pn2pjtmj6k, 364, 40);
                        unsigned __int128 t922 = (unsigned __int128)((unsigned __int128)t918 << (int)n921);
                        unsigned __int128 t923 = gm_l64;
                        uint32_t t924 = gm_l63;
                        uint32_t t925 = gm_l66;
                        uint32_t x928 = t924;
                        uint32_t r926 = (uint32_t)(x928 - t925); bool o927 = r926 > x928;
                        if (o927) gm_trap("integer overflow in `-`", gm_srcl8pn2pjtmj6k, 364, 68);
                        uint32_t t929 = r926;
                        unsigned __int128 t930 = (unsigned __int128)t929;
                        unsigned __int128 n931 = (unsigned __int128)t930;
                        if (n931 >= 128) gm_trap_shift((uint64_t)n931, "u128", gm_srcl8pn2pjtmj6k, 364, 58);
                        unsigned __int128 t932 = (unsigned __int128)(t923 >> (int)n931);
                        unsigned __int128 t933 = (unsigned __int128)(t922 | t932);
                        uint32_t t934 = gm_l63;
                        unsigned __int128 t935 = gm_f_num_mask_do3naah(t934);
                        unsigned __int128 t936 = (unsigned __int128)(t933 & t935);
                        gm_l67 = t936;
                    }
                    void * t937 = gm_l0;
                    gm_b16_8 t938 = gm_l7;
                    uint8_t t939 = GM_LD(uint8_t, ((uint8_t *)&gm_l61));
                    uint32_t t940 = gm_l63;
                    unsigned __int128 t941 = gm_l67;
                    unsigned __int128 t942 = gm_f_num_ext_348kmbu(t939, t940, t941);
                    gm_f_put_uint_cddin99(t937, t938, t942);
                    GM_ST(uint8_t, (uint8_t *)&gm_l81 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l81 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l81 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 24, 0);
                    ((uint8_t *)&gm_l81)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb85:;
            }
            {
                {
                    {
                        {
                            uint8_t t943 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t944 = (uint8_t)(t943 == ((uint8_t)29ULL));
                            if (!t944) {
                                goto gm_lb91;
                            }
                            goto gm_lb90;
                        }
gm_lb91:;
                        {
                            uint8_t t945 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t946 = (uint8_t)(t945 == ((uint8_t)30ULL));
                            if (!t946) {
                                goto gm_lb92;
                            }
                            goto gm_lb90;
                        }
gm_lb92:;
                        {
                            uint8_t t947 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t948 = (uint8_t)(t947 == ((uint8_t)31ULL));
                            if (!t948) {
                                goto gm_lb93;
                            }
                            goto gm_lb90;
                        }
gm_lb93:;
                        {
                            uint8_t t949 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t950 = (uint8_t)(t949 == ((uint8_t)32ULL));
                            if (!t950) {
                                goto gm_lb94;
                            }
                            goto gm_lb90;
                        }
gm_lb94:;
                        {
                            uint8_t t951 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t952 = (uint8_t)(t951 == ((uint8_t)35ULL));
                            if (!t952) {
                                goto gm_lb95;
                            }
                            goto gm_lb90;
                        }
gm_lb95:;
                        goto gm_lb89;
                    }
gm_lb90:;
                    void * t953 = gm_l0;
                    gm_t88rcucg1b7uk t954 = gm_l4;
                    gm_tg5lql6itufk7 t955 = gm_f_int_info_ulcevdv(t953, GM_CONV(gm_csguankko4lmhd, t954));
                    gm_l113 = t955;
                    uint8_t t956 = (uint8_t)((((uint8_t *)&gm_l113))[8] != 0);
                    if (t956) {
                        gm_ttovhfee8mf28 t957 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l113));
                        gm_l68 = t957;
                    } else {
                        void * t958 = gm_l0;
                        gm_tl874t2atnlh3 t959 = gm_l1;
                        gm_b16_8 t960;
                        GM_ST(void *, (uint8_t *)&t960, (void *)(gm_spqf88ftq0gqk));
                        GM_ST(uintptr_t, (uint8_t *)&t960 + 8, (uintptr_t)(28));
                        gm_t76123gfet73g t961;
                        gm_f_trap_qh84l9d((void *)&t961, (void *)NULL, cx, NULL, t958, t959, t960);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t961);
                        goto gm_fdone;
                    }
                    uint32_t t962 = GM_LD(uint32_t, (((uint8_t *)&gm_l68) + 4));
                    gm_l69 = t962;
                    void * t963 = gm_l0;
                    void * t964 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t965 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t965)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t965, gm_srcl8pn2pjtmj6k, 370, 29);
                    void * t966 = GM_LD(void *, (((uint8_t *)t964) + (uintptr_t)((uint64_t)0ULL) * 16));
                    uint64_t t967 = GM_LD(uint64_t, ((((uint8_t *)t964) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                    void * t968 = gm_l0;
                    gm_t88rcucg1b7uk t969 = gm_l4;
                    uint64_t t970 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t968, t969);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t971 = gm_f_us_cuv01fp(t970);
                    uint64_t t972 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t973 = (uintptr_t)t971;
                    if (t972 > t973 || t973 > (uintptr_t)t967) gm_trap_slice(t972, t973, t967, gm_srcl8pn2pjtmj6k, 370, 29);
                    uint64_t t974 = ((uintptr_t)t971) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t975;
                    GM_ST(void *, (uint8_t *)&t975, (void *)(((uint8_t *)t966 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t975 + 8, (uintptr_t)(t974));
                    gm_b16_8 t976 = GM_LD(gm_b16_8, ((uint8_t *)&t975));
                    unsigned __int128 t977 = gm_f_get_uint_bq8c4b7(t963, t976);
                    uint32_t t978 = gm_l69;
                    unsigned __int128 t979 = gm_f_num_mask_do3naah(t978);
                    unsigned __int128 t980 = (unsigned __int128)(t977 & t979);
                    gm_l70 = t980;
                    gm_l71 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                    {
                        {
                            uint8_t t981 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t982 = (uint8_t)(t981 == ((uint8_t)29ULL));
                            if (!t982) {
                                goto gm_lb97;
                            }
                            void * t983 = gm_l0;
                            gm_b16_8 t984 = gm_l7;
                            unsigned __int128 t985 = gm_l70;
                            uint32_t t986 = (uint32_t)gm_clz((unsigned __int128)(unsigned __int128)(t985), 128);
                            uint32_t t987 = gm_l69;
                            uint32_t x990 = ((uint32_t)128ULL);
                            uint32_t r988 = (uint32_t)(x990 - t987); bool o989 = r988 > x990;
                            if (o989) gm_trap("integer overflow in `-`", gm_srcl8pn2pjtmj6k, 374, 53);
                            uint32_t t991 = r988;
                            uint32_t x994 = t986;
                            uint32_t r992 = (uint32_t)(x994 - t991); bool o993 = r992 > x994;
                            if (o993) gm_trap("integer overflow in `-`", gm_srcl8pn2pjtmj6k, 374, 42);
                            uint32_t t995 = r992;
                            unsigned __int128 t996 = (unsigned __int128)t995;
                            gm_f_put_uint_cddin99(t983, t984, t996);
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
gm_lb97:;
                        {
                            uint8_t t997 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t998 = (uint8_t)(t997 == ((uint8_t)30ULL));
                            if (!t998) {
                                goto gm_lb98;
                            }
                            void * t999 = gm_l0;
                            gm_b16_8 t1000 = gm_l7;
                            unsigned __int128 t1001 = gm_l70;
                            uint8_t t1002 = ((t1001 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                            if (t1002) {
                                uint32_t t1003 = gm_l69;
                                unsigned __int128 t1004 = (unsigned __int128)t1003;
                                gm_l114 = t1004;
                            } else {
                                unsigned __int128 t1005 = gm_l70;
                                uint32_t t1006 = (uint32_t)gm_ctz((unsigned __int128)(unsigned __int128)(t1005), 128);
                                unsigned __int128 t1007 = (unsigned __int128)t1006;
                                gm_l114 = t1007;
                            }
                            unsigned __int128 t1008 = gm_l114;
                            gm_f_put_uint_cddin99(t999, t1000, t1008);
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
gm_lb98:;
                        {
                            uint8_t t1009 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1010 = (uint8_t)(t1009 == ((uint8_t)31ULL));
                            if (!t1010) {
                                goto gm_lb99;
                            }
                            void * t1011 = gm_l0;
                            gm_b16_8 t1012 = gm_l7;
                            unsigned __int128 t1013 = gm_l70;
                            uint32_t t1014 = (uint32_t)gm_popcount((unsigned __int128)(unsigned __int128)(t1013));
                            unsigned __int128 t1015 = (unsigned __int128)t1014;
                            gm_f_put_uint_cddin99(t1011, t1012, t1015);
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
gm_lb99:;
                        {
                            uint8_t t1016 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1017 = (uint8_t)(t1016 == ((uint8_t)32ULL));
                            if (!t1017) {
                                goto gm_lb100;
                            }
                            uint32_t t1018 = gm_l69;
                            if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcl8pn2pjtmj6k, 386, 24);
                            uint32_t t1019 = (uint32_t)(t1018 % ((uint32_t)8ULL));
                            uint8_t t1020 = (!(t1019 == ((uint32_t)0ULL)));
                            if (t1020) {
                                void * t1021 = gm_l0;
                                gm_tl874t2atnlh3 t1022 = gm_l1;
                                uint32_t t1023 = gm_l69;
                                gm_t88rcucg1b7uk t1024;
                                GM_ST(uint32_t, ((uint8_t *)&t1024 + 0), t1023);
                                gm_b16_8 t1025 = gm_f_format_ven7kt5((void *)NULL, cx, NULL, t1024);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t1026 = GM_LD(gm_b16_8, ((uint8_t *)&t1025));
                                gm_t76123gfet73g t1027;
                                gm_f_trap_qh84l9d((void *)&t1027, (void *)NULL, cx, NULL, t1021, t1022, t1026);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t1027);
                                goto gm_fdone;
                            }
                            gm_l73 = ((uint32_t)0ULL);
                            uint32_t t1028 = gm_l69;
                            if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcl8pn2pjtmj6k, 387, 33);
                            uint32_t t1029 = (uint32_t)(t1028 / ((uint32_t)8ULL));
                            gm_l72 = t1029;
                            {
                                for (;;) {
                                    uint32_t t1030 = gm_l73;
                                    uint32_t t1031 = gm_l72;
                                    uint8_t t1032 = (t1030 < t1031);
                                    if (!t1032) {
                                        goto gm_lb101;
                                    }
                                    {
                                        {
                                            {
                                                uint32_t t1033 = gm_l73;
                                                gm_l74 = t1033;
                                                unsigned __int128 t1034 = gm_l71;
                                                unsigned __int128 t1035 = gm_l70;
                                                uint32_t t1036 = gm_l74;
                                                uint32_t r1037; bool o1038 = __builtin_mul_overflow(t1036, ((uint32_t)8ULL), &r1037);
                                                if (o1038) gm_trap("integer overflow in `*`", gm_srcl8pn2pjtmj6k, 387, 58);
                                                uint32_t t1039 = r1037;
                                                unsigned __int128 t1040 = (unsigned __int128)t1039;
                                                unsigned __int128 n1041 = (unsigned __int128)t1040;
                                                if (n1041 >= 128) gm_trap_shift((uint64_t)n1041, "u128", gm_srcl8pn2pjtmj6k, 387, 48);
                                                unsigned __int128 t1042 = (unsigned __int128)(t1035 >> (int)n1041);
                                                unsigned __int128 t1043 = (unsigned __int128)(t1042 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 255ULL)));
                                                uint32_t t1044 = gm_l69;
                                                if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcl8pn2pjtmj6k, 387, 83);
                                                uint32_t t1045 = (uint32_t)(t1044 / ((uint32_t)8ULL));
                                                uint32_t x1048 = t1045;
                                                uint32_t r1046 = (uint32_t)(x1048 - ((uint32_t)1ULL)); bool o1047 = r1046 > x1048;
                                                if (o1047) gm_trap("integer overflow in `-`", gm_srcl8pn2pjtmj6k, 387, 83);
                                                uint32_t t1049 = r1046;
                                                uint32_t t1050 = gm_l74;
                                                uint32_t x1053 = t1049;
                                                uint32_t r1051 = (uint32_t)(x1053 - t1050); bool o1052 = r1051 > x1053;
                                                if (o1052) gm_trap("integer overflow in `-`", gm_srcl8pn2pjtmj6k, 387, 83);
                                                uint32_t t1054 = r1051;
                                                uint32_t r1055; bool o1056 = __builtin_mul_overflow(t1054, ((uint32_t)8ULL), &r1055);
                                                if (o1056) gm_trap("integer overflow in `*`", gm_srcl8pn2pjtmj6k, 387, 82);
                                                uint32_t t1057 = r1055;
                                                unsigned __int128 t1058 = (unsigned __int128)t1057;
                                                unsigned __int128 n1059 = (unsigned __int128)t1058;
                                                if (n1059 >= 128) gm_trap_shift((uint64_t)n1059, "u128", gm_srcl8pn2pjtmj6k, 387, 46);
                                                unsigned __int128 r1060 = (unsigned __int128)((unsigned __int128)t1043 << (int)n1059);
                                                bool o1061 = (unsigned __int128)(r1060 >> (int)n1059) != t1043;
                                                if (o1061) gm_trap("integer overflow in `<<`", gm_srcl8pn2pjtmj6k, 387, 46);
                                                unsigned __int128 t1062 = r1060;
                                                unsigned __int128 t1063 = (unsigned __int128)(t1034 | t1062);
                                                gm_l71 = t1063;
                                                goto gm_lb104;
                                            }
gm_lb105:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 387, 21);
                                        }
gm_lb104:;
                                    }
gm_lb103:;
                                    uint32_t t1064 = gm_l73;
                                    uint32_t t1065 = (uint32_t)((uint32_t)t1064 + (uint32_t)((uint32_t)1ULL));
                                    gm_l73 = t1065;
                                }
                            }
gm_lb101:;
                            goto gm_lb96;
                        }
gm_lb100:;
                        {
                            gm_l76 = ((uint32_t)0ULL);
                            uint32_t t1066 = gm_l69;
                            gm_l75 = t1066;
                            {
                                for (;;) {
                                    uint32_t t1067 = gm_l76;
                                    uint32_t t1068 = gm_l75;
                                    uint8_t t1069 = (t1067 < t1068);
                                    if (!t1069) {
                                        goto gm_lb107;
                                    }
                                    {
                                        {
                                            {
                                                uint32_t t1070 = gm_l76;
                                                gm_l77 = t1070;
                                                unsigned __int128 t1071 = gm_l70;
                                                uint32_t t1072 = gm_l77;
                                                unsigned __int128 t1073 = (unsigned __int128)t1072;
                                                unsigned __int128 n1074 = (unsigned __int128)t1073;
                                                if (n1074 >= 128) gm_trap_shift((uint64_t)n1074, "u128", gm_srcl8pn2pjtmj6k, 391, 29);
                                                unsigned __int128 t1075 = (unsigned __int128)(t1071 >> (int)n1074);
                                                unsigned __int128 t1076 = (unsigned __int128)(t1075 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
                                                uint8_t t1077 = ((t1076 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
                                                if (t1077) {
                                                    unsigned __int128 t1078 = gm_l71;
                                                    uint32_t t1079 = gm_l69;
                                                    uint32_t x1082 = t1079;
                                                    uint32_t r1080 = (uint32_t)(x1082 - ((uint32_t)1ULL)); bool o1081 = r1080 > x1082;
                                                    if (o1081) gm_trap("integer overflow in `-`", gm_srcl8pn2pjtmj6k, 391, 75);
                                                    uint32_t t1083 = r1080;
                                                    uint32_t t1084 = gm_l77;
                                                    uint32_t x1087 = t1083;
                                                    uint32_t r1085 = (uint32_t)(x1087 - t1084); bool o1086 = r1085 > x1087;
                                                    if (o1086) gm_trap("integer overflow in `-`", gm_srcl8pn2pjtmj6k, 391, 75);
                                                    uint32_t t1088 = r1085;
                                                    unsigned __int128 t1089 = (unsigned __int128)t1088;
                                                    unsigned __int128 n1090 = (unsigned __int128)t1089;
                                                    if (n1090 >= 128) gm_trap_shift((uint64_t)n1090, "u128", gm_srcl8pn2pjtmj6k, 391, 59);
                                                    unsigned __int128 r1091 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n1090);
                                                    bool o1092 = (unsigned __int128)(r1091 >> (int)n1090) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                    if (o1092) gm_trap("integer overflow in `<<`", gm_srcl8pn2pjtmj6k, 391, 59);
                                                    unsigned __int128 t1093 = r1091;
                                                    unsigned __int128 t1094 = (unsigned __int128)(t1078 | t1093);
                                                    gm_l71 = t1094;
                                                }
                                                goto gm_lb110;
                                            }
gm_lb111:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 390, 21);
                                        }
gm_lb110:;
                                    }
gm_lb109:;
                                    uint32_t t1095 = gm_l76;
                                    uint32_t t1096 = (uint32_t)((uint32_t)t1095 + (uint32_t)((uint32_t)1ULL));
                                    gm_l76 = t1096;
                                }
                            }
gm_lb107:;
                            goto gm_lb96;
                        }
gm_lb106:;
                        gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 372, 13);
                    }
gm_lb96:;
                    void * t1097 = gm_l0;
                    gm_b16_8 t1098 = gm_l7;
                    uint8_t t1099 = GM_LD(uint8_t, ((uint8_t *)&gm_l68));
                    uint32_t t1100 = gm_l69;
                    unsigned __int128 t1101 = gm_l71;
                    unsigned __int128 t1102 = gm_f_num_ext_348kmbu(t1099, t1100, t1101);
                    gm_f_put_uint_cddin99(t1097, t1098, t1102);
                    GM_ST(uint8_t, (uint8_t *)&gm_l81 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l81 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l81 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l81 + 24, 0);
                    ((uint8_t *)&gm_l81)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb89:;
            }
            {
                {
                    uint8_t t1103 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t1104 = (uint8_t)(t1103 == ((uint8_t)66ULL));
                    if (!t1104) {
                        goto gm_lb112;
                    }
                    void * t1105 = gm_l0;
                    gm_t88rcucg1b7uk t1106 = gm_l5;
                    gm_tg5lql6itufk7 t1107 = gm_f_int_info_ulcevdv(t1105, GM_CONV(gm_csguankko4lmhd, t1106));
                    gm_l115 = t1107;
                    uint8_t t1108 = (uint8_t)((((uint8_t *)&gm_l115))[8] != 0);
                    if (t1108) {
                        gm_ttovhfee8mf28 t1109 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l115));
                        gm_l78 = t1109;
                    } else {
                        void * t1110 = gm_l0;
                        gm_tl874t2atnlh3 t1111 = gm_l1;
                        gm_b16_8 t1112;
                        GM_ST(void *, (uint8_t *)&t1112, (void *)(gm_sartclcojin4f));
                        GM_ST(uintptr_t, (uint8_t *)&t1112 + 8, (uintptr_t)(51));
                        gm_t76123gfet73g t1113;
                        gm_f_trap_qh84l9d((void *)&t1113, (void *)NULL, cx, NULL, t1110, t1111, t1112);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t1113);
                        goto gm_fdone;
                    }
                    {
                        uint8_t t1114 = GM_LD(uint8_t, ((uint8_t *)&gm_l78));
                        void * t1115 = gm_l0;
                        gm_t88rcucg1b7uk t1116 = gm_l5;
                        void * t1117 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t1118 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1118)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1118, gm_srcl8pn2pjtmj6k, 399, 56);
                        gm_b16_8 t1119 = GM_LD(gm_b16_8, (((uint8_t *)t1117) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t1120 = GM_LD(gm_b16_8, ((uint8_t *)&t1119));
                        unsigned __int128 t1121 = gm_f_get_int_pg7p4gc(t1115, GM_CONV(gm_csguankko4lmhd, t1116), t1120);
                        gm_f_num_val_i3upeur((void *)&gm_l79, t1114, t1121);
                    }
                    unsigned __int128 t1122 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l79) + 16));
                    uint64_t t1123 = (uint64_t)t1122;
                    uint64_t t1124 = (uint64_t)(((uint64_t)14695981039346656037ULL) ^ t1123);
                    gm_l80 = t1124;
                    {
                        void * t1125 = gm_l0;
                        gm_tl874t2atnlh3 t1126 = gm_l1;
                        gm_t88rcucg1b7uk t1127 = gm_l4;
                        void * t1128 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t1129 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t1129)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t1129, gm_srcl8pn2pjtmj6k, 401, 38);
                        gm_b16_8 t1130 = GM_LD(gm_b16_8, (((uint8_t *)t1128) + (uintptr_t)((uint64_t)0ULL) * 16));
                        void * t1131 = (void *)((uint8_t *)&gm_l80);
                        gm_f_hash_val_nr2e99r((void *)&gm_l116, (void *)NULL, cx, NULL, t1125, t1126, t1127, t1130, t1131);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t1132 = (uint8_t)!((((uint8_t *)&gm_l116))[0] != 0);
                    if (t1132) {
                    } else {
                        gm_t76123gfet73g t1133 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l116) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t1133);
                        goto gm_fdone;
                    }
                    void * t1134 = gm_l0;
                    gm_b16_8 t1135 = gm_l7;
                    uint64_t t1136 = gm_l80;
                    unsigned __int128 t1137 = (unsigned __int128)t1136;
                    gm_f_put_uint_cddin99(t1134, t1135, t1137);
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l81 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l81 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l81 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l81 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l81 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l81 + 24, 0);
                        ((uint8_t *)&gm_l81)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb112:;
                {
                    {
                        {
                            uint8_t t1138 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1139 = (uint8_t)(t1138 == ((uint8_t)41ULL));
                            if (!t1139) {
                                goto gm_lb115;
                            }
                            goto gm_lb114;
                        }
gm_lb115:;
                        {
                            uint8_t t1140 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1141 = (uint8_t)(t1140 == ((uint8_t)42ULL));
                            if (!t1141) {
                                goto gm_lb116;
                            }
                            goto gm_lb114;
                        }
gm_lb116:;
                        {
                            uint8_t t1142 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1143 = (uint8_t)(t1142 == ((uint8_t)43ULL));
                            if (!t1143) {
                                goto gm_lb117;
                            }
                            goto gm_lb114;
                        }
gm_lb117:;
                        {
                            uint8_t t1144 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1145 = (uint8_t)(t1144 == ((uint8_t)44ULL));
                            if (!t1145) {
                                goto gm_lb118;
                            }
                            goto gm_lb114;
                        }
gm_lb118:;
                        {
                            uint8_t t1146 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1147 = (uint8_t)(t1146 == ((uint8_t)45ULL));
                            if (!t1147) {
                                goto gm_lb119;
                            }
                            goto gm_lb114;
                        }
gm_lb119:;
                        {
                            uint8_t t1148 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1149 = (uint8_t)(t1148 == ((uint8_t)46ULL));
                            if (!t1149) {
                                goto gm_lb120;
                            }
                            goto gm_lb114;
                        }
gm_lb120:;
                        {
                            uint8_t t1150 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1151 = (uint8_t)(t1150 == ((uint8_t)47ULL));
                            if (!t1151) {
                                goto gm_lb121;
                            }
                            goto gm_lb114;
                        }
gm_lb121:;
                        {
                            uint8_t t1152 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1153 = (uint8_t)(t1152 == ((uint8_t)48ULL));
                            if (!t1153) {
                                goto gm_lb122;
                            }
                            goto gm_lb114;
                        }
gm_lb122:;
                        {
                            uint8_t t1154 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1155 = (uint8_t)(t1154 == ((uint8_t)49ULL));
                            if (!t1155) {
                                goto gm_lb123;
                            }
                            goto gm_lb114;
                        }
gm_lb123:;
                        {
                            uint8_t t1156 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1157 = (uint8_t)(t1156 == ((uint8_t)50ULL));
                            if (!t1157) {
                                goto gm_lb124;
                            }
                            goto gm_lb114;
                        }
gm_lb124:;
                        {
                            uint8_t t1158 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1159 = (uint8_t)(t1158 == ((uint8_t)51ULL));
                            if (!t1159) {
                                goto gm_lb125;
                            }
                            goto gm_lb114;
                        }
gm_lb125:;
                        {
                            uint8_t t1160 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1161 = (uint8_t)(t1160 == ((uint8_t)52ULL));
                            if (!t1161) {
                                goto gm_lb126;
                            }
                            goto gm_lb114;
                        }
gm_lb126:;
                        {
                            uint8_t t1162 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1163 = (uint8_t)(t1162 == ((uint8_t)53ULL));
                            if (!t1163) {
                                goto gm_lb127;
                            }
                            goto gm_lb114;
                        }
gm_lb127:;
                        {
                            uint8_t t1164 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1165 = (uint8_t)(t1164 == ((uint8_t)54ULL));
                            if (!t1165) {
                                goto gm_lb128;
                            }
                            goto gm_lb114;
                        }
gm_lb128:;
                        {
                            uint8_t t1166 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1167 = (uint8_t)(t1166 == ((uint8_t)55ULL));
                            if (!t1167) {
                                goto gm_lb129;
                            }
                            goto gm_lb114;
                        }
gm_lb129:;
                        {
                            uint8_t t1168 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1169 = (uint8_t)(t1168 == ((uint8_t)56ULL));
                            if (!t1169) {
                                goto gm_lb130;
                            }
                            goto gm_lb114;
                        }
gm_lb130:;
                        {
                            uint8_t t1170 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1171 = (uint8_t)(t1170 == ((uint8_t)57ULL));
                            if (!t1171) {
                                goto gm_lb131;
                            }
                            goto gm_lb114;
                        }
gm_lb131:;
                        {
                            uint8_t t1172 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1173 = (uint8_t)(t1172 == ((uint8_t)58ULL));
                            if (!t1173) {
                                goto gm_lb132;
                            }
                            goto gm_lb114;
                        }
gm_lb132:;
                        {
                            uint8_t t1174 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1175 = (uint8_t)(t1174 == ((uint8_t)59ULL));
                            if (!t1175) {
                                goto gm_lb133;
                            }
                            goto gm_lb114;
                        }
gm_lb133:;
                        {
                            uint8_t t1176 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1177 = (uint8_t)(t1176 == ((uint8_t)60ULL));
                            if (!t1177) {
                                goto gm_lb134;
                            }
                            goto gm_lb114;
                        }
gm_lb134:;
                        {
                            uint8_t t1178 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t1179 = (uint8_t)(t1178 == ((uint8_t)61ULL));
                            if (!t1179) {
                                goto gm_lb135;
                            }
                            goto gm_lb114;
                        }
gm_lb135:;
                        goto gm_lb113;
                    }
gm_lb114:;
                    void * t1180 = gm_l0;
                    gm_tl874t2atnlh3 t1181 = gm_l1;
                    gm_t15hmfia7l7vj t1182 = gm_l2;
                    gm_t88rcucg1b7uk t1183 = gm_l3;
                    gm_t88rcucg1b7uk t1184 = gm_l4;
                    gm_t88rcucg1b7uk t1185 = gm_l5;
                    gm_b16_8 t1186 = gm_l6;
                    gm_b16_8 t1187 = gm_l7;
                    gm_f_vector_builtin_3fn933h((void *)&gm_l81, (void *)NULL, cx, NULL, t1180, t1181, t1182, t1183, t1184, t1185, t1186, t1187);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb113:;
            }
            {
                {
                    {
                        void * t1188 = gm_l0;
                        gm_tl874t2atnlh3 t1189 = gm_l1;
                        gm_t15hmfia7l7vj t1190 = gm_l2;
                        gm_t9qn66h8f0ski t1191;
                        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t1191 + 0), t1190);
                        gm_b16_8 t1192 = gm_f_format_985clkf((void *)NULL, cx, NULL, t1191);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t1193 = GM_LD(gm_b16_8, ((uint8_t *)&t1192));
                        gm_t76123gfet73g t1194;
                        gm_f_unsupported_70vvk1e((void *)&t1194, (void *)NULL, cx, NULL, t1188, t1189, t1193);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l81 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l81 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l81 + 4, 0);
                        ((uint8_t *)&gm_l81)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l81 + 8), t1194);
                    }
                    goto gm_lb1;
                }
gm_lb136:;
                gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 201, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l81), 32);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_array_ptr_to_slice_7dg3m1v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_array_ptr_to_slice_7dg3m1v F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* ptr_ty */
    gm_b16_8 gm_l2; /* b */
    gm_b16_8 gm_l3; /* dst */
    uint64_t gm_l4; /* len */
    gm_t88rcucg1b7uk gm_l5; /* pointee */
    uint64_t gm_l6; /* n */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tlehlk3mrhb8h gm_l7;
    gm_tlehlk3mrhb8h gm_l8;
    gm_l4 = ((uint64_t)0ULL);
    {
        {
            {
                void * t4 = gm_l0;
                gm_t88rcucg1b7uk t5 = gm_l1;
                gm_f_kind_htv6093((void *)&gm_l7, t4, GM_CONV(gm_csguankko4lmhd, t5));
            }
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)8ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t8 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l7) + 8) + 4));
            gm_l5 = t8;
            {
                void * t9 = gm_l0;
                gm_t88rcucg1b7uk t10 = gm_l5;
                gm_f_kind_htv6093((void *)&gm_l8, t9, GM_CONV(gm_csguankko4lmhd, t10));
            }
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)11ULL));
            if (!t12) {
                goto gm_lb2;
            }
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            gm_l6 = t13;
            uint64_t t14 = gm_l6;
            gm_l4 = t14;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t15 = gm_l0;
    gm_b16_8 t16 = gm_l3;
    void * t17 = gm_l0;
    gm_b16_8 t18 = gm_l2;
    uint64_t t19 = gm_f_ptr_of_b77b4c9(t17, t18);
    uint64_t t20 = gm_l4;
    gm_f_put_slice_ko14loi(t15, t16, t19, t20);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_coerce_bytes_9kf3u24(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tmn7n0n9raou5 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6) {
    struct gm_fr_coerce_bytes_9kf3u24 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_tmn7n0n9raou5 gm_l2; /* kind */
    gm_t88rcucg1b7uk gm_l3; /* from */
    gm_t88rcucg1b7uk gm_l4; /* to */
    gm_b16_8 gm_l5; /* b */
    gm_b16_8 gm_l6; /* dst */
    gm_ttovhfee8mf28 gm_l7; /* info */
    gm_t88rcucg1b7uk gm_l8; /* derr */
    gm_b16_8 gm_l9; /* lifted */
    uint32_t gm_l10; /* variant */
    gm_t88rcucg1b7uk gm_l11; /* derr */
    gm_b16_8 gm_l12; /* lifted */
    gm_t88rcucg1b7uk gm_l13; /* src_in */
    gm_t88rcucg1b7uk gm_l14; /* dst_in */
    gm_b16_8 gm_l15; /* payload */
    gm_t88rcucg1b7uk gm_l16; /* pointee */
    gm_b16_8 gm_l17; /* sl */
    GM_STACK_CHECK(&F, 2652u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_tcfa6l7reoosn gm_l18;
    gm_tcfa6l7reoosn gm_l19;
    gm_tg5lql6itufk7 gm_l20;
    uint8_t gm_l21;
    uint8_t gm_l22;
    gm_tlehlk3mrhb8h gm_l23;
    uint8_t gm_l24;
    gm_tlehlk3mrhb8h gm_l25;
    gm_tcfa6l7reoosn gm_l26;
    gm_tgglga8ro3isc gm_l27;
    gm_tgglga8ro3isc gm_l28;
    gm_tcfa6l7reoosn gm_l29;
    gm_tgglga8ro3isc gm_l30;
    gm_tcfa6l7reoosn gm_l31;
    gm_tlehlk3mrhb8h gm_l32;
    uint8_t gm_l33;
    gm_tlehlk3mrhb8h gm_l34;
    uint8_t gm_l35;
    gm_tlehlk3mrhb8h gm_l36;
    {
        {
            {
                {
                    uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t40 = (uint8_t)(t39 == ((uint8_t)0ULL));
                    if (!t40) {
                        goto gm_lb2;
                    }
                    {
                        {
                            void * t41 = gm_l0;
                            gm_t88rcucg1b7uk t42 = gm_l4;
                            gm_tg5lql6itufk7 t43 = gm_f_int_info_ulcevdv(t41, GM_CONV(gm_csguankko4lmhd, t42));
                            gm_l20 = t43;
                            uint8_t t44 = (uint8_t)((((uint8_t *)&gm_l20))[8] != 0);
                            if (!t44) {
                                goto gm_lb4;
                            }
                            gm_ttovhfee8mf28 t45 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l20));
                            gm_l7 = t45;
                            void * t46 = gm_l0;
                            gm_b16_8 t47 = gm_l6;
                            uint8_t t48 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                            uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                            void * t50 = gm_l0;
                            gm_t88rcucg1b7uk t51 = gm_l3;
                            gm_b16_8 t52 = gm_l5;
                            gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
                            unsigned __int128 t54 = gm_f_get_int_pg7p4gc(t50, GM_CONV(gm_csguankko4lmhd, t51), t53);
                            unsigned __int128 t55 = gm_f_num_ext_348kmbu(t48, t49, t54);
                            gm_f_put_uint_cddin99(t46, t47, t55);
                            GM_ST(uint8_t, (uint8_t *)&gm_l19 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l19 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l19 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l19 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l19 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l19 + 24, 0);
                            ((uint8_t *)&gm_l19)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l19 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb3;
                        }
gm_lb4:;
                        void * t56 = gm_l0;
                        gm_b16_8 t57 = gm_l6;
                        void * t58 = gm_l0;
                        gm_t88rcucg1b7uk t59 = gm_l3;
                        gm_b16_8 t60 = gm_l5;
                        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                        unsigned __int128 t62 = gm_f_get_int_pg7p4gc(t58, GM_CONV(gm_csguankko4lmhd, t59), t61);
                        gm_f_put_uint_cddin99(t56, t57, t62);
                        GM_ST(uint8_t, (uint8_t *)&gm_l19 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l19 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l19 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l19 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l19 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l19 + 24, 0);
                        ((uint8_t *)&gm_l19)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l19 + 8), GM_ZERO(gm_b0_1));
                    }
gm_lb3:;
                    memmove(((uint8_t *)&gm_l18), ((uint8_t *)&gm_l19), 32);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t64 = (uint8_t)(t63 == ((uint8_t)1ULL));
                    if (!t64) {
                        goto gm_lb5;
                    }
                    {
                        void * t65 = gm_l0;
                        gm_t88rcucg1b7uk t66 = gm_l3;
                        gm_f_kind_htv6093((void *)&gm_l23, t65, GM_CONV(gm_csguankko4lmhd, t66));
                    }
                    {
                        {
                            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)3ULL));
                            if (!t68) {
                                goto gm_lb7;
                            }
                            gm_l22 = ((uint8_t)1);
                            goto gm_lb6;
                        }
gm_lb7:;
                        {
                            gm_l22 = ((uint8_t)0);
                            goto gm_lb6;
                        }
gm_lb8:;
                        gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 17, 17);
                    }
gm_lb6:;
                    uint8_t t69 = gm_l22;
                    uint8_t t70 = (uint8_t)!t69;
                    if (t70) {
                        gm_l21 = ((uint8_t)1);
                    } else {
                        void * t71 = gm_l0;
                        gm_t88rcucg1b7uk t72 = gm_l4;
                        gm_f_kind_htv6093((void *)&gm_l25, t71, GM_CONV(gm_csguankko4lmhd, t72));
                        {
                            {
                                uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                                uint8_t t74 = (uint8_t)(t73 == ((uint8_t)3ULL));
                                if (!t74) {
                                    goto gm_lb10;
                                }
                                gm_l24 = ((uint8_t)1);
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                gm_l24 = ((uint8_t)0);
                                goto gm_lb9;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 17, 52);
                        }
gm_lb9:;
                        uint8_t t75 = gm_l24;
                        uint8_t t76 = (uint8_t)!t75;
                        gm_l21 = t76;
                    }
                    uint8_t t77 = gm_l21;
                    if (t77) {
                        void * t78 = gm_l0;
                        gm_tl874t2atnlh3 t79 = gm_l1;
                        gm_b16_8 t80;
                        GM_ST(void *, (uint8_t *)&t80, (void *)(gm_sd4ibvv64si9n));
                        GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(44));
                        gm_t76123gfet73g t81;
                        gm_f_trap_qh84l9d((void *)&t81, (void *)NULL, cx, NULL, t78, t79, t80);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t81);
                        goto gm_fdone;
                    }
                    void * t82 = gm_l0;
                    gm_t88rcucg1b7uk t83 = gm_l4;
                    void * t84 = gm_l0;
                    gm_t88rcucg1b7uk t85 = gm_l3;
                    gm_b16_8 t86 = gm_l5;
                    gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&t86));
                    double t88 = gm_f_get_float_grmhlm4(t84, GM_CONV(gm_csguankko4lmhd, t85), t87);
                    gm_b16_8 t89 = gm_l6;
                    gm_f_put_float_fiad72d(t82, GM_CONV(gm_csguankko4lmhd, t83), t88, t89);
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l18 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l18 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l18 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l18 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l18 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l18 + 24, 0);
                        ((uint8_t *)&gm_l18)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l18 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb5:;
            }
            {
                {
                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t91 = (uint8_t)(t90 == ((uint8_t)2ULL));
                    if (!t91) {
                        goto gm_lb12;
                    }
                    void * t92 = gm_l0;
                    gm_t88rcucg1b7uk t93 = gm_l4;
                    gm_b16_8 t94 = gm_l6;
                    gm_b16_8 t95 = gm_l5;
                    gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
                    gm_b0_1 t97 = gm_f_make_some_tvb9ubk((void *)NULL, cx, NULL, t92, t93, t94, t96);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l18 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l18 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l18 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 24, 0);
                    ((uint8_t *)&gm_l18)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l18 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb12:;
                {
                    uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t99 = (uint8_t)(t98 == ((uint8_t)3ULL));
                    if (!t99) {
                        goto gm_lb13;
                    }
                    void * t100 = gm_l0;
                    gm_t88rcucg1b7uk t101 = gm_l4;
                    gm_b16_8 t102 = gm_l6;
                    gm_b16_8 t103 = gm_l5;
                    gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&t103));
                    gm_b0_1 t105 = gm_f_make_res_085nq6f((void *)NULL, cx, NULL, t100, t101, t102, ((uint8_t)0), t104);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l18 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l18 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l18 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 24, 0);
                    ((uint8_t *)&gm_l18)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l18 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t107 = (uint8_t)(t106 == ((uint8_t)5ULL));
                    if (!t107) {
                        goto gm_lb14;
                    }
                    void * t108 = gm_l0;
                    gm_t88rcucg1b7uk t109 = gm_l3;
                    gm_t88rcucg1b7uk t110 = gm_l4;
                    gm_b16_8 t111 = gm_l5;
                    gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&t111));
                    gm_b16_8 t113 = gm_l6;
                    gm_b0_1 t114 = gm_f_spread_value_llflohn((void *)NULL, cx, NULL, t108, t109, t110, t112, t113);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l18 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l18 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l18 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 24, 0);
                    ((uint8_t *)&gm_l18)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l18 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t116 = (uint8_t)(t115 == ((uint8_t)6ULL));
                    if (!t116) {
                        goto gm_lb15;
                    }
                    void * t117 = gm_l0;
                    gm_t88rcucg1b7uk t118 = gm_l3;
                    gm_b16_8 t119 = gm_l5;
                    gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&t119));
                    uint8_t t121 = gm_f_res_is_err_8jbgndp((void *)NULL, cx, NULL, t117, t118, t120);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t121) {
                        void * t122 = gm_l0;
                        gm_t88rcucg1b7uk t123 = gm_l4;
                        gm_tgglga8ro3isc t124 = gm_f_res_types_pg7rvck(t122, GM_CONV(gm_csguankko4lmhd, t123));
                        gm_l27 = t124;
                        gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l27));
                        gm_l8 = t125;
                        void * t126 = gm_l0;
                        void * t127 = gm_l0;
                        gm_t88rcucg1b7uk t128 = gm_l8;
                        uint64_t t129 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t127, t128);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t130 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t126, t129);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l9 = t130;
                        void * t131 = gm_l0;
                        void * t132 = gm_l0;
                        gm_t88rcucg1b7uk t133 = gm_l3;
                        gm_tgglga8ro3isc t134 = gm_f_res_types_pg7rvck(t132, GM_CONV(gm_csguankko4lmhd, t133));
                        gm_l28 = t134;
                        gm_t88rcucg1b7uk t135 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l28));
                        gm_t88rcucg1b7uk t136 = gm_l8;
                        void * t137 = gm_l0;
                        gm_t88rcucg1b7uk t138 = gm_l3;
                        gm_b16_8 t139 = gm_l5;
                        gm_b16_8 t140 = gm_f_res_payload_pb2hcmh((void *)NULL, cx, NULL, t137, t138, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t141 = GM_LD(gm_b16_8, ((uint8_t *)&t140));
                        gm_b16_8 t142 = gm_l9;
                        gm_b0_1 t143 = gm_f_spread_value_llflohn((void *)NULL, cx, NULL, t131, t135, t136, t141, t142);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t144 = gm_l0;
                        gm_t88rcucg1b7uk t145 = gm_l4;
                        gm_b16_8 t146 = gm_l6;
                        gm_b16_8 t147 = gm_l9;
                        gm_b16_8 t148 = GM_LD(gm_b16_8, ((uint8_t *)&t147));
                        gm_b0_1 t149 = gm_f_make_res_085nq6f((void *)NULL, cx, NULL, t144, t145, t146, ((uint8_t)1), t148);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l26 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l26 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l26 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l26 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l26 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l26 + 24, 0);
                        ((uint8_t *)&gm_l26)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l26 + 8), GM_ZERO(gm_b0_1));
                    } else {
                        void * t150 = gm_l0;
                        gm_t88rcucg1b7uk t151 = gm_l4;
                        gm_b16_8 t152 = gm_l6;
                        void * t153 = gm_l0;
                        gm_t88rcucg1b7uk t154 = gm_l3;
                        gm_b16_8 t155 = gm_l5;
                        gm_b16_8 t156 = gm_f_res_payload_pb2hcmh((void *)NULL, cx, NULL, t153, t154, t155);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t157 = GM_LD(gm_b16_8, ((uint8_t *)&t156));
                        gm_b0_1 t158 = gm_f_make_res_085nq6f((void *)NULL, cx, NULL, t150, t151, t152, ((uint8_t)0), t157);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l26 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l26 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l26 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l26 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l26 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l26 + 24, 0);
                        ((uint8_t *)&gm_l26)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l26 + 8), GM_ZERO(gm_b0_1));
                    }
                    memmove(((uint8_t *)&gm_l18), ((uint8_t *)&gm_l26), 32);
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t159 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t160 = (uint8_t)(t159 == ((uint8_t)7ULL));
                    if (!t160) {
                        goto gm_lb16;
                    }
                    void * t161 = gm_l0;
                    gm_t88rcucg1b7uk t162 = gm_l4;
                    gm_b16_8 t163 = gm_l6;
                    void * t164 = gm_l0;
                    gm_t88rcucg1b7uk t165 = gm_l3;
                    gm_b16_8 t166 = gm_l5;
                    gm_b16_8 t167 = gm_f_res_payload_pb2hcmh((void *)NULL, cx, NULL, t164, t165, t166);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t168 = GM_LD(gm_b16_8, ((uint8_t *)&t167));
                    gm_b0_1 t169 = gm_f_make_res_085nq6f((void *)NULL, cx, NULL, t161, t162, t163, ((uint8_t)0), t168);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l18 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l18 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l18 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 24, 0);
                    ((uint8_t *)&gm_l18)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l18 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb16:;
                {
                    uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t171 = (uint8_t)(t170 == ((uint8_t)4ULL));
                    if (!t171) {
                        goto gm_lb17;
                    }
                    uint32_t t172 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
                    gm_l10 = t172;
                    void * t173 = gm_l0;
                    gm_t88rcucg1b7uk t174 = gm_l3;
                    gm_b16_8 t175 = gm_l5;
                    gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&t175));
                    uint8_t t177 = gm_f_res_is_err_8jbgndp((void *)NULL, cx, NULL, t173, t174, t176);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t177) {
                        void * t178 = gm_l0;
                        gm_t88rcucg1b7uk t179 = gm_l4;
                        gm_tgglga8ro3isc t180 = gm_f_res_types_pg7rvck(t178, GM_CONV(gm_csguankko4lmhd, t179));
                        gm_l30 = t180;
                        gm_t88rcucg1b7uk t181 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l30));
                        gm_l11 = t181;
                        void * t182 = gm_l0;
                        void * t183 = gm_l0;
                        gm_t88rcucg1b7uk t184 = gm_l11;
                        uint64_t t185 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t183, t184);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t186 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t182, t185);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l12 = t186;
                        void * t187 = gm_l0;
                        gm_t88rcucg1b7uk t188 = gm_l11;
                        gm_b16_8 t189 = gm_l12;
                        uint32_t t190 = gm_l10;
                        void * t191 = gm_l0;
                        gm_t88rcucg1b7uk t192 = gm_l3;
                        gm_b16_8 t193 = gm_l5;
                        gm_b16_8 t194 = gm_f_res_payload_pb2hcmh((void *)NULL, cx, NULL, t191, t192, t193);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&t194));
                        gm_b0_1 t196 = gm_f_make_variant_bn3d74n((void *)NULL, cx, NULL, t187, t188, t189, t190, t195);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t197 = gm_l0;
                        gm_t88rcucg1b7uk t198 = gm_l4;
                        gm_b16_8 t199 = gm_l6;
                        gm_b16_8 t200 = gm_l12;
                        gm_b16_8 t201 = GM_LD(gm_b16_8, ((uint8_t *)&t200));
                        gm_b0_1 t202 = gm_f_make_res_085nq6f((void *)NULL, cx, NULL, t197, t198, t199, ((uint8_t)1), t201);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l29 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l29 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l29 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l29 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l29 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l29 + 24, 0);
                        ((uint8_t *)&gm_l29)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l29 + 8), GM_ZERO(gm_b0_1));
                    } else {
                        void * t203 = gm_l0;
                        gm_t88rcucg1b7uk t204 = gm_l4;
                        gm_b16_8 t205 = gm_l6;
                        void * t206 = gm_l0;
                        gm_t88rcucg1b7uk t207 = gm_l3;
                        gm_b16_8 t208 = gm_l5;
                        gm_b16_8 t209 = gm_f_res_payload_pb2hcmh((void *)NULL, cx, NULL, t206, t207, t208);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t210 = GM_LD(gm_b16_8, ((uint8_t *)&t209));
                        gm_b0_1 t211 = gm_f_make_res_085nq6f((void *)NULL, cx, NULL, t203, t204, t205, ((uint8_t)0), t210);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l29 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l29 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l29 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l29 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l29 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l29 + 24, 0);
                        ((uint8_t *)&gm_l29)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l29 + 8), GM_ZERO(gm_b0_1));
                    }
                    memmove(((uint8_t *)&gm_l18), ((uint8_t *)&gm_l29), 32);
                    goto gm_lb1;
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t213 = (uint8_t)(t212 == ((uint8_t)10ULL));
                    if (!t213) {
                        goto gm_lb18;
                    }
                    void * t214 = gm_l0;
                    gm_t88rcucg1b7uk t215 = gm_l3;
                    gm_b16_8 t216 = gm_l5;
                    gm_b16_8 t217 = GM_LD(gm_b16_8, ((uint8_t *)&t216));
                    gm_b16_8 t218 = gm_l6;
                    gm_b0_1 t219 = gm_f_array_ptr_to_slice_7dg3m1v((void *)NULL, cx, NULL, t214, t215, t217, t218);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l18 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l18 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l18 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 24, 0);
                    ((uint8_t *)&gm_l18)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l18 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t220 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t221 = (uint8_t)(t220 == ((uint8_t)14ULL));
                    if (!t221) {
                        goto gm_lb19;
                    }
                    void * t222 = gm_l0;
                    gm_t88rcucg1b7uk t223 = gm_l3;
                    gm_b16_8 t224 = gm_l5;
                    gm_b16_8 t225 = GM_LD(gm_b16_8, ((uint8_t *)&t224));
                    uint8_t t226 = gm_f_opt_present_lb4i2ip((void *)NULL, cx, NULL, t222, t223, t225);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t227 = (uint8_t)!t226;
                    if (t227) {
                        gm_b16_8 t228 = gm_l6;
                        gm_f_fill_abmf5g5(t228, ((uint8_t)0ULL));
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
                    void * t229 = gm_l0;
                    gm_t88rcucg1b7uk t230 = gm_l3;
                    gm_t88rcucg1b7uk t231 = GM_CONV(gm_t88rcucg1b7uk, gm_f_opt_inner_q4ga84u(t229, GM_CONV(gm_csguankko4lmhd, t230)));
                    gm_l13 = t231;
                    void * t232 = gm_l0;
                    gm_t88rcucg1b7uk t233 = gm_l4;
                    gm_t88rcucg1b7uk t234 = GM_CONV(gm_t88rcucg1b7uk, gm_f_opt_inner_q4ga84u(t232, GM_CONV(gm_csguankko4lmhd, t233)));
                    gm_l14 = t234;
                    void * t235 = gm_l0;
                    gm_t88rcucg1b7uk t236 = gm_l3;
                    gm_b16_8 t237 = gm_l5;
                    gm_b16_8 t238 = gm_f_opt_payload_1pbnobb((void *)NULL, cx, NULL, t235, t236, t237);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t238;
                    {
                        {
                            {
                                void * t239 = gm_l0;
                                gm_t88rcucg1b7uk t240 = gm_l13;
                                gm_f_kind_htv6093((void *)&gm_l32, t239, GM_CONV(gm_csguankko4lmhd, t240));
                            }
                            uint8_t t241 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                            uint8_t t242 = (uint8_t)(t241 == ((uint8_t)8ULL));
                            if (!t242) {
                                goto gm_lb21;
                            }
                            gm_t88rcucg1b7uk t243 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l32) + 8) + 4));
                            gm_l16 = t243;
                            {
                                void * t244 = gm_l0;
                                gm_t88rcucg1b7uk t245 = gm_l14;
                                gm_f_kind_htv6093((void *)&gm_l34, t244, GM_CONV(gm_csguankko4lmhd, t245));
                            }
                            {
                                {
                                    uint8_t t246 = GM_LD(uint8_t, (((uint8_t *)&gm_l34) + 0));
                                    uint8_t t247 = (uint8_t)(t246 == ((uint8_t)10ULL));
                                    if (!t247) {
                                        goto gm_lb23;
                                    }
                                    gm_l33 = ((uint8_t)1);
                                    goto gm_lb22;
                                }
gm_lb23:;
                                {
                                    gm_l33 = ((uint8_t)0);
                                    goto gm_lb22;
                                }
gm_lb24:;
                                gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 53, 50);
                            }
gm_lb22:;
                            uint8_t t248 = gm_l33;
                            if (!t248) {
                                goto gm_lb21;
                            }
                            {
                                void * t249 = gm_l0;
                                gm_t88rcucg1b7uk t250 = gm_l16;
                                gm_f_kind_htv6093((void *)&gm_l36, t249, GM_CONV(gm_csguankko4lmhd, t250));
                            }
                            {
                                {
                                    uint8_t t251 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                                    uint8_t t252 = (uint8_t)(t251 == ((uint8_t)11ULL));
                                    if (!t252) {
                                        goto gm_lb26;
                                    }
                                    gm_l35 = ((uint8_t)1);
                                    goto gm_lb25;
                                }
gm_lb26:;
                                {
                                    gm_l35 = ((uint8_t)0);
                                    goto gm_lb25;
                                }
gm_lb27:;
                                gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 53, 85);
                            }
gm_lb25:;
                            uint8_t t253 = gm_l35;
                            if (!t253) {
                                goto gm_lb21;
                            }
                            void * t254 = gm_l0;
                            void * t255 = gm_l0;
                            gm_t88rcucg1b7uk t256 = gm_l14;
                            uint64_t t257 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t255, t256);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t258 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t254, t257);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l17 = t258;
                            void * t259 = gm_l0;
                            gm_t88rcucg1b7uk t260 = gm_l13;
                            gm_b16_8 t261 = gm_l15;
                            gm_b16_8 t262 = GM_LD(gm_b16_8, ((uint8_t *)&t261));
                            gm_b16_8 t263 = gm_l17;
                            gm_b0_1 t264 = gm_f_array_ptr_to_slice_7dg3m1v((void *)NULL, cx, NULL, t259, t260, t262, t263);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t265 = gm_l0;
                            gm_t88rcucg1b7uk t266 = gm_l4;
                            gm_b16_8 t267 = gm_l6;
                            gm_b16_8 t268 = gm_l17;
                            gm_b16_8 t269 = GM_LD(gm_b16_8, ((uint8_t *)&t268));
                            gm_b0_1 t270 = gm_f_make_some_tvb9ubk((void *)NULL, cx, NULL, t265, t266, t267, t269);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                GM_ST(uint8_t, (uint8_t *)&gm_l31 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l31 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l31 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l31 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l31 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l31 + 24, 0);
                                ((uint8_t *)&gm_l31)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l31 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                        void * t271 = gm_l0;
                        gm_t88rcucg1b7uk t272 = gm_l4;
                        gm_b16_8 t273 = gm_l6;
                        gm_b16_8 t274 = gm_l15;
                        gm_b16_8 t275 = GM_LD(gm_b16_8, ((uint8_t *)&t274));
                        gm_b0_1 t276 = gm_f_make_some_tvb9ubk((void *)NULL, cx, NULL, t271, t272, t273, t275);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l31 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l31 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l31 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l31 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l31 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l31 + 24, 0);
                        ((uint8_t *)&gm_l31)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l31 + 8), GM_ZERO(gm_b0_1));
                    }
gm_lb20:;
                    memmove(((uint8_t *)&gm_l18), ((uint8_t *)&gm_l31), 32);
                    goto gm_lb1;
                }
gm_lb19:;
            }
            {
                {
                    {
                        {
                            uint8_t t277 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t278 = (uint8_t)(t277 == ((uint8_t)9ULL));
                            if (!t278) {
                                goto gm_lb30;
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                        {
                            uint8_t t279 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t280 = (uint8_t)(t279 == ((uint8_t)11ULL));
                            if (!t280) {
                                goto gm_lb31;
                            }
                            goto gm_lb29;
                        }
gm_lb31:;
                        {
                            uint8_t t281 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t282 = (uint8_t)(t281 == ((uint8_t)13ULL));
                            if (!t282) {
                                goto gm_lb32;
                            }
                            goto gm_lb29;
                        }
gm_lb32:;
                        goto gm_lb28;
                    }
gm_lb29:;
                    gm_b16_8 t283 = gm_l6;
                    gm_b16_8 t284 = gm_l5;
                    gm_b16_8 t285 = GM_LD(gm_b16_8, ((uint8_t *)&t284));
                    gm_f_copy_from_f7j6p05(t283, t285);
                    GM_ST(uint8_t, (uint8_t *)&gm_l18 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l18 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l18 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 24, 0);
                    ((uint8_t *)&gm_l18)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l18 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb28:;
                {
                    {
                        {
                            uint8_t t286 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t287 = (uint8_t)(t286 == ((uint8_t)8ULL));
                            if (!t287) {
                                goto gm_lb35;
                            }
                            goto gm_lb34;
                        }
gm_lb35:;
                        {
                            uint8_t t288 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t289 = (uint8_t)(t288 == ((uint8_t)12ULL));
                            if (!t289) {
                                goto gm_lb36;
                            }
                            goto gm_lb34;
                        }
gm_lb36:;
                        {
                            uint8_t t290 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t291 = (uint8_t)(t290 == ((uint8_t)15ULL));
                            if (!t291) {
                                goto gm_lb37;
                            }
                            goto gm_lb34;
                        }
gm_lb37:;
                        goto gm_lb33;
                    }
gm_lb34:;
                    {
                        void * t292 = gm_l0;
                        gm_tl874t2atnlh3 t293 = gm_l1;
                        gm_b16_8 t294;
                        GM_ST(void *, (uint8_t *)&t294, (void *)(gm_sbjj41cb5lph3));
                        GM_ST(uintptr_t, (uint8_t *)&t294 + 8, (uintptr_t)(59));
                        gm_t76123gfet73g t295;
                        gm_f_trap_qh84l9d((void *)&t295, (void *)NULL, cx, NULL, t292, t293, t294);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l18 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l18 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l18 + 4, 0);
                        ((uint8_t *)&gm_l18)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l18 + 8), t295);
                    }
                    goto gm_lb1;
                }
gm_lb33:;
                gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 8, 132);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l18), 32);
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
__attribute__((aligned(4))) void gm_f_convert_is6an2k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6) {
    struct gm_fr_convert_is6an2k F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t15hmfia7l7vj gm_l2; /* op */
    gm_t88rcucg1b7uk gm_l3; /* src_ty */
    gm_t88rcucg1b7uk gm_l4; /* dst_ty */
    gm_b16_8 gm_l5; /* b */
    gm_b16_8 gm_l6; /* dst */
    gm_t88rcucg1b7uk gm_l7; /* target */
    uint8_t gm_l8; /* is_float */
    gm_t86h6hhm6d76n gm_l9; /* sv */
    double gm_l10; /* fv */
    gm_ttovhfee8mf28 gm_l11; /* info */
    gm_tcmkompbl09il gm_l12; /* u */
    gm_ttovhfee8mf28 gm_l13; /* info */
    gm_t88rcucg1b7uk gm_l14; /* u */
    gm_ttovhfee8mf28 gm_l15; /* info */
    gm_ttovhfee8mf28 gm_l16; /* tinfo */
    uint8_t gm_l17; /* signed */
    uint32_t gm_l18; /* bits */
    gm_t51b2en4qp02s gm_l19; /* pb */
    uint64_t gm_l20; /* n */
    uint8_t gm_l21; /* finite */
    gm_t86h6hhm6d76n gm_l22; /* n */
    gm_t51b2en4qp02s gm_l23; /* pb */
    uint64_t gm_l24; /* sz */
    uint8_t gm_l25; /* neg */
    gm_t86h6hhm6d76n gm_l26; /* n */
    gm_t86h6hhm6d76n gm_l27; /* n */
    uint16_t gm_l28; /* w */
    double gm_l29; /* x */
    gm_t88rcucg1b7uk gm_l30; /* u */
    gm_ttovhfee8mf28 gm_l31; /* info */
    GM_STACK_CHECK(&F, 3234u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_tlehlk3mrhb8h gm_l32;
    gm_tg5lql6itufk7 gm_l33;
    unsigned __int128 gm_l34;
    gm_t57euh612ligr gm_l35;
    gm_tg5lql6itufk7 gm_l36;
    gm_tkn42u7na3t81 gm_l37;
    gm_tg5lql6itufk7 gm_l38;
    gm_tg5lql6itufk7 gm_l39;
    uint8_t gm_l40;
    gm_tsp9ul70rnkg6 gm_l41;
    gm_t86h6hhm6d76n gm_l42;
    gm_tsp9ul70rnkg6 gm_l43;
    gm_tsp9ul70rnkg6 gm_l44;
    gm_tlehlk3mrhb8h gm_l45;
    gm_tkn42u7na3t81 gm_l46;
    gm_tg5lql6itufk7 gm_l47;
    {
        gm_t15hmfia7l7vj t26 = gm_l2;
        uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&t26) + 0));
        uint8_t t28 = (uint8_t)((t27 == ((uint8_t)6ULL)));
        gm_t15hmfia7l7vj t29;
        GM_ST(uint8_t, (uint8_t *)&t29 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t29 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t29 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t29 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)6ULL));
        if (t28) {
            void * t30 = gm_l0;
            gm_t88rcucg1b7uk t31 = gm_l4;
            gm_t88rcucg1b7uk t32 = GM_CONV(gm_t88rcucg1b7uk, gm_f_opt_inner_q4ga84u(t30, GM_CONV(gm_csguankko4lmhd, t31)));
            gm_l7 = t32;
        } else {
            gm_t88rcucg1b7uk t33 = gm_l4;
            gm_l7 = t33;
        }
        gm_l8 = ((uint8_t)0);
        GM_ST(uint8_t, (uint8_t *)&gm_l9 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l9 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l9 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l9 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&gm_l9 + 0), ((uint8_t)0));
        GM_ST(unsigned __int128, ((uint8_t *)&gm_l9 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
        gm_l10 = ((double)0e0);
        void * t34 = gm_l0;
        gm_t88rcucg1b7uk t35 = gm_l3;
        gm_f_kind_htv6093((void *)&gm_l32, t34, GM_CONV(gm_csguankko4lmhd, t35));
        {
            {
                {
                    {
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                        uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                        if (!t37) {
                            goto gm_lb4;
                        }
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                        uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                        if (!t39) {
                            goto gm_lb5;
                        }
                        goto gm_lb3;
                    }
gm_lb5:;
                    {
                        uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                        uint8_t t41 = (uint8_t)(t40 == ((uint8_t)2ULL));
                        if (!t41) {
                            goto gm_lb6;
                        }
                        goto gm_lb3;
                    }
gm_lb6:;
                    goto gm_lb2;
                }
gm_lb3:;
                void * t42 = gm_l0;
                gm_t88rcucg1b7uk t43 = gm_l3;
                gm_tg5lql6itufk7 t44 = gm_f_int_info_ulcevdv(t42, GM_CONV(gm_csguankko4lmhd, t43));
                gm_l33 = t44;
                uint8_t t45 = (uint8_t)((((uint8_t *)&gm_l33))[8] != 0);
                if (!t45) gm_trap("unwrap of null", gm_srcl8pn2pjtmj6k, 85, 21);
                gm_ttovhfee8mf28 t46 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l33));
                gm_l11 = t46;
                uint8_t t47 = GM_LD(uint8_t, ((uint8_t *)&gm_l11));
                void * t48 = gm_l0;
                gm_t88rcucg1b7uk t49 = gm_l3;
                gm_b16_8 t50 = gm_l5;
                unsigned __int128 t51 = gm_f_get_int_pg7p4gc(t48, GM_CONV(gm_csguankko4lmhd, t49), t50);
                gm_f_num_val_i3upeur((void *)&gm_l9, t47, t51);
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                uint8_t t53 = (uint8_t)(t52 == ((uint8_t)3ULL));
                if (!t53) {
                    goto gm_lb7;
                }
                gm_l8 = ((uint8_t)1);
                void * t54 = gm_l0;
                gm_t88rcucg1b7uk t55 = gm_l3;
                gm_b16_8 t56 = gm_l5;
                double t57 = gm_f_get_float_grmhlm4(t54, GM_CONV(gm_csguankko4lmhd, t55), t56);
                gm_l10 = t57;
                goto gm_lb1;
            }
gm_lb7:;
            {
                uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                uint8_t t59 = (uint8_t)(t58 == ((uint8_t)4ULL));
                if (!t59) {
                    goto gm_lb8;
                }
                void * t60 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t61, gm_srcl8pn2pjtmj6k, 92, 32);
                uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)t60) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t63 = ((t62 == ((uint8_t)0ULL)));
                if (t63) {
                    gm_l34 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                } else {
                    gm_l34 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                }
                unsigned __int128 t64 = gm_l34;
                GM_ST(unsigned __int128, (((uint8_t *)&gm_l9) + 16), t64);
                goto gm_lb1;
            }
gm_lb8:;
            {
                uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                uint8_t t66 = (uint8_t)(t65 == ((uint8_t)17ULL));
                if (!t66) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            void * t67 = gm_l0;
                            gm_t88rcucg1b7uk t68 = gm_l3;
                            gm_f_union_def_h8mvf4t((void *)&gm_l35, t67, GM_CONV(gm_csguankko4lmhd, t68));
                        }
                        uint8_t t69 = (uint8_t)((((uint8_t *)&gm_l35))[24] != 0);
                        if (!t69) {
                            goto gm_lb11;
                        }
                        {
                            memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l35), 24);
                        }
                        void * t70 = gm_l0;
                        gm_t88rcucg1b7uk t71 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l12));
                        gm_tg5lql6itufk7 t72 = gm_f_int_info_ulcevdv(t70, GM_CONV(gm_csguankko4lmhd, t71));
                        gm_l36 = t72;
                        uint8_t t73 = (uint8_t)((((uint8_t *)&gm_l36))[8] != 0);
                        if (!t73) gm_trap("unwrap of null", gm_srcl8pn2pjtmj6k, 95, 25);
                        gm_ttovhfee8mf28 t74 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l36));
                        gm_l13 = t74;
                        {
                            uint8_t t75 = GM_LD(uint8_t, ((uint8_t *)&gm_l13));
                            void * t76 = gm_l0;
                            gm_t88rcucg1b7uk t77 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l12));
                            void * t78 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            void * t80 = gm_l0;
                            gm_t88rcucg1b7uk t81 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l12));
                            uint64_t t82 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t80, t81);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t83 = gm_f_us_cuv01fp(t82);
                            uint64_t t84 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t85 = (uintptr_t)t83;
                            if (t84 > t85 || t85 > (uintptr_t)t79) gm_trap_slice(t84, t85, t79, gm_srcl8pn2pjtmj6k, 96, 60);
                            uint64_t t86 = ((uintptr_t)t83) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t87;
                            GM_ST(void *, (uint8_t *)&t87, (void *)(((uint8_t *)t78 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(t86));
                            unsigned __int128 t88 = gm_f_get_int_pg7p4gc(t76, GM_CONV(gm_csguankko4lmhd, t77), t87);
                            gm_f_num_val_i3upeur((void *)&gm_l9, t75, t88);
                        }
                        goto gm_lb10;
                    }
gm_lb11:;
                    {
                        {
                            void * t89 = gm_l0;
                            gm_t88rcucg1b7uk t90 = gm_l3;
                            gm_tkn42u7na3t81 t91 = gm_f_bits_struct_ty_22ue20s(t89, GM_CONV(gm_csguankko4lmhd, t90));
                            gm_l37 = t91;
                            uint8_t t92 = (uint8_t)((((uint8_t *)&gm_l37))[4] != 0);
                            if (!t92) {
                                goto gm_lb13;
                            }
                            gm_t88rcucg1b7uk t93 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l37));
                            gm_l14 = t93;
                            void * t94 = gm_l0;
                            gm_t88rcucg1b7uk t95 = gm_l14;
                            gm_tg5lql6itufk7 t96 = gm_f_int_info_ulcevdv(t94, GM_CONV(gm_csguankko4lmhd, t95));
                            gm_l38 = t96;
                            uint8_t t97 = (uint8_t)((((uint8_t *)&gm_l38))[8] != 0);
                            if (!t97) gm_trap("unwrap of null", gm_srcl8pn2pjtmj6k, 98, 25);
                            gm_ttovhfee8mf28 t98 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l38));
                            gm_l15 = t98;
                            void * t99 = gm_l0;
                            void * t100 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            void * t102 = gm_l0;
                            gm_t88rcucg1b7uk t103 = gm_l14;
                            uint64_t t104 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t102, t103);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t105 = gm_f_us_cuv01fp(t104);
                            uint64_t t106 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t107 = (uintptr_t)t105;
                            if (t106 > t107 || t107 > (uintptr_t)t101) gm_trap_slice(t106, t107, t101, gm_srcl8pn2pjtmj6k, 99, 57);
                            uint64_t t108 = ((uintptr_t)t105) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t109;
                            GM_ST(void *, (uint8_t *)&t109, (void *)(((uint8_t *)t100 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(t108));
                            unsigned __int128 t110 = gm_f_get_uint_bq8c4b7(t99, t109);
                            uint32_t t111 = GM_LD(uint32_t, (((uint8_t *)&gm_l15) + 4));
                            unsigned __int128 t112 = gm_f_num_mask_do3naah(t111);
                            unsigned __int128 t113 = (unsigned __int128)(t110 & t112);
                            GM_ST(uint8_t, (uint8_t *)&gm_l9 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l9 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l9 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l9 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&gm_l9 + 0), ((uint8_t)0));
                            GM_ST(unsigned __int128, ((uint8_t *)&gm_l9 + 16), t113);
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            void * t114 = gm_l0;
                            gm_tl874t2atnlh3 t115 = gm_l1;
                            void * t116 = gm_l0;
                            void * t117 = GM_LD(void *, (((uint8_t *)t116) + 8));
                            gm_t88rcucg1b7uk t118 = gm_l3;
                            gm_b16_8 t119 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t117, t118);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t120;
                            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 0), t119);
                            gm_b16_8 t121 = gm_f_format_pe0ujmq((void *)NULL, cx, NULL, t120);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t122 = GM_LD(gm_b16_8, ((uint8_t *)&t121));
                            gm_t76123gfet73g t123;
                            gm_f_trap_qh84l9d((void *)&t123, (void *)NULL, cx, NULL, t114, t115, t122);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t123);
                            goto gm_fdone;
                        }
                    }
gm_lb12:;
                }
gm_lb10:;
                goto gm_lb1;
            }
gm_lb9:;
            {
                void * t124 = gm_l0;
                gm_tl874t2atnlh3 t125 = gm_l1;
                void * t126 = gm_l0;
                void * t127 = GM_LD(void *, (((uint8_t *)t126) + 8));
                gm_t88rcucg1b7uk t128 = gm_l3;
                gm_b16_8 t129 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t127, t128);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t130;
                GM_ST(gm_b16_8, ((uint8_t *)&t130 + 0), t129);
                gm_b16_8 t131 = gm_f_format_pe0ujmq((void *)NULL, cx, NULL, t130);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t132 = GM_LD(gm_b16_8, ((uint8_t *)&t131));
                gm_t76123gfet73g t133;
                gm_f_trap_qh84l9d((void *)&t133, (void *)NULL, cx, NULL, t124, t125, t132);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t133);
                goto gm_fdone;
            }
gm_lb14:;
            gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 83, 5);
        }
gm_lb1:;
    }
    {
        {
            {
                {
                    void * t134 = gm_l0;
                    gm_t88rcucg1b7uk t135 = gm_l7;
                    gm_tg5lql6itufk7 t136 = gm_f_int_info_ulcevdv(t134, GM_CONV(gm_csguankko4lmhd, t135));
                    gm_l39 = t136;
                    uint8_t t137 = (uint8_t)((((uint8_t *)&gm_l39))[8] != 0);
                    if (!t137) {
                        goto gm_lb16;
                    }
                    gm_ttovhfee8mf28 t138 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l39));
                    gm_l16 = t138;
                    uint8_t t139 = GM_LD(uint8_t, ((uint8_t *)&gm_l16));
                    gm_l17 = t139;
                    uint32_t t140 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 4));
                    gm_l18 = t140;
                    uint8_t t141 = gm_l8;
                    uint8_t t142 = (uint8_t)!t141;
                    if (t142) {
                        gm_t15hmfia7l7vj t143 = gm_l2;
                        uint8_t t144 = GM_LD(uint8_t, (((uint8_t *)&t143) + 0));
                        uint8_t t145 = (uint8_t)((t144 == ((uint8_t)6ULL)));
                        gm_t15hmfia7l7vj t146;
                        GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t146 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t146 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t146 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)6ULL));
                        if (t145) {
                            uint8_t t147 = gm_l17;
                            uint32_t t148 = gm_l18;
                            uint8_t t149 = gm_f_num_fits_1n7pcsh(&(*(gm_t86h6hhm6d76n *)((uint8_t *)&gm_l9)), t147, t148);
                            if (t149) {
                                memset(((uint8_t *)&gm_l19), 0, 16);
                                void * t150 = gm_l0;
                                gm_t88rcucg1b7uk t151 = gm_l7;
                                uint64_t t152 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t150, t151);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t153 = gm_f_us_cuv01fp(t152);
                                gm_l20 = t153;
                                void * t154 = gm_l0;
                                void * t155 = (void *)((uint8_t *)&gm_l19);
                                uint64_t t156 = gm_l20;
                                uint64_t t157 = (uintptr_t)((uint64_t)0ULL);
                                uint64_t t158 = (uintptr_t)t156;
                                if (t157 > t158 || t158 > (uintptr_t)((uint64_t)16ULL)) gm_trap_slice(t157, t158, ((uint64_t)16ULL), gm_srcl8pn2pjtmj6k, 114, 32);
                                uint64_t t159 = ((uintptr_t)t156) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t160;
                                GM_ST(void *, (uint8_t *)&t160, (void *)(((uint8_t *)t155 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t160 + 8, (uintptr_t)(t159));
                                uint8_t t161 = gm_l17;
                                uint32_t t162 = gm_l18;
                                unsigned __int128 t163 = gm_f_num_bits_onl28vp(&(*(gm_t86h6hhm6d76n *)((uint8_t *)&gm_l9)));
                                unsigned __int128 t164 = gm_f_num_ext_348kmbu(t161, t162, t163);
                                gm_f_put_uint_cddin99(t154, t160, t164);
                                void * t165 = gm_l0;
                                gm_t88rcucg1b7uk t166 = gm_l4;
                                gm_b16_8 t167 = gm_l6;
                                void * t168 = (void *)((uint8_t *)&gm_l19);
                                uint64_t t169 = gm_l20;
                                uint64_t t170 = (uintptr_t)((uint64_t)0ULL);
                                uint64_t t171 = (uintptr_t)t169;
                                if (t170 > t171 || t171 > (uintptr_t)((uint64_t)16ULL)) gm_trap_slice(t170, t171, ((uint64_t)16ULL), gm_srcl8pn2pjtmj6k, 115, 46);
                                uint64_t t172 = ((uintptr_t)t169) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t173;
                                GM_ST(void *, (uint8_t *)&t173, (void *)(((uint8_t *)t168 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(t172));
                                gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&t173));
                                gm_b0_1 t175 = gm_f_make_some_tvb9ubk((void *)NULL, cx, NULL, t165, t166, t167, t174);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                gm_b16_8 t176 = gm_l6;
                                gm_f_fill_abmf5g5(t176, ((uint8_t)0ULL));
                            }
                        } else {
                            gm_t15hmfia7l7vj t177 = gm_l2;
                            uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&t177) + 0));
                            uint8_t t179 = (uint8_t)((t178 == ((uint8_t)7ULL)));
                            gm_t15hmfia7l7vj t180;
                            GM_ST(uint8_t, (uint8_t *)&t180 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t180 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t180 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t180 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t180 + 0), ((uint8_t)7ULL));
                            if (t179) {
                                void * t181 = gm_l0;
                                gm_b16_8 t182 = gm_l6;
                                uint8_t t183 = gm_l17;
                                uint32_t t184 = gm_l18;
                                uint8_t t185 = gm_l17;
                                uint32_t t186 = gm_l18;
                                gm_t86h6hhm6d76n t187;
                                gm_f_num_sat_66dqcpl((void *)&t187, &(*(gm_t86h6hhm6d76n *)((uint8_t *)&gm_l9)), t185, t186);
                                unsigned __int128 t188 = gm_f_num_bits_onl28vp(&t187);
                                unsigned __int128 t189 = gm_f_num_ext_348kmbu(t183, t184, t188);
                                gm_f_put_uint_cddin99(t181, t182, t189);
                            } else {
                                {
                                    {
                                        gm_t15hmfia7l7vj t190 = gm_l2;
                                        uint8_t t191 = GM_LD(uint8_t, (((uint8_t *)&t190) + 0));
                                        uint8_t t192 = (uint8_t)((t191 == ((uint8_t)2ULL)));
                                        if (!t192) {
                                            goto gm_lb18;
                                        }
                                        {
                                            uint8_t t193 = gm_l17;
                                            uint32_t t194 = gm_l18;
                                            uint8_t t195 = gm_f_num_fits_1n7pcsh(&(*(gm_t86h6hhm6d76n *)((uint8_t *)&gm_l9)), t193, t194);
                                            uint8_t t196 = (uint8_t)!t195;
                                            if (!t196) {
                                                goto gm_lb18;
                                            }
                                        }
                                        {
                                            void * t197 = gm_l0;
                                            gm_tl874t2atnlh3 t198 = gm_l1;
                                            gm_b16_8 t199;
                                            GM_ST(void *, (uint8_t *)&t199, (void *)(gm_sjrfhni982v07));
                                            GM_ST(uintptr_t, (uint8_t *)&t199 + 8, (uintptr_t)(31));
                                            gm_t76123gfet73g t200;
                                            gm_f_trap_qh84l9d((void *)&t200, (void *)NULL, cx, NULL, t197, t198, t199);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t200);
                                            goto gm_fdone;
                                        }
                                    }
gm_lb18:;
                                    void * t201 = gm_l0;
                                    gm_b16_8 t202 = gm_l6;
                                    uint8_t t203 = gm_l17;
                                    uint32_t t204 = gm_l18;
                                    unsigned __int128 t205 = gm_f_num_bits_onl28vp(&(*(gm_t86h6hhm6d76n *)((uint8_t *)&gm_l9)));
                                    unsigned __int128 t206 = gm_f_num_ext_348kmbu(t203, t204, t205);
                                    gm_f_put_uint_cddin99(t201, t202, t206);
                                }
gm_lb17:;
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
                    }
                }
                {
                    double t207 = gm_l10;
                    double t208 = gm_l10;
                    double t209 = (t207 - t208);
                    uint8_t t210 = ((t209 == ((double)0e0)));
                    gm_l21 = t210;
                    gm_t15hmfia7l7vj t211 = gm_l2;
                    uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&t211) + 0));
                    uint8_t t213 = (uint8_t)((t212 == ((uint8_t)6ULL)));
                    gm_t15hmfia7l7vj t214;
                    GM_ST(uint8_t, (uint8_t *)&t214 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t214 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t214 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t214 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t214 + 0), ((uint8_t)6ULL));
                    if (t213) {
                        gm_b16_8 t215 = gm_l6;
                        gm_f_fill_abmf5g5(t215, ((uint8_t)0ULL));
                        uint8_t t216 = gm_l21;
                        uint8_t t217 = (uint8_t)!t216;
                        if (t217) {
                            gm_l40 = ((uint8_t)1);
                        } else {
                            double t218 = gm_l10;
                            uint8_t t219 = gm_f_num_integral_qbts4a6(t218);
                            uint8_t t220 = (uint8_t)!t219;
                            gm_l40 = t220;
                        }
                        uint8_t t221 = gm_l40;
                        if (t221) {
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
                            double t222 = gm_l10;
                            gm_t15hmfia7l7vj t223;
                            GM_ST(uint8_t, (uint8_t *)&t223 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t223 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t223 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t223 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t223 + 0), ((uint8_t)1ULL));
                            gm_f_num_float_int_ba5kc1t((void *)&gm_l41, t222, t223);
                        }
                        uint8_t t224 = (uint8_t)((((uint8_t *)&gm_l41))[32] != 0);
                        if (t224) {
                            memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l41), 32);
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
                        {
                            uint8_t t225 = gm_l17;
                            uint32_t t226 = gm_l18;
                            uint8_t t227 = gm_f_num_fits_1n7pcsh(&(*(gm_t86h6hhm6d76n *)((uint8_t *)&gm_l22)), t225, t226);
                            uint8_t t228 = (uint8_t)!t227;
                            if (t228) {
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
                        memset(((uint8_t *)&gm_l23), 0, 16);
                        void * t229 = gm_l0;
                        gm_t88rcucg1b7uk t230 = gm_l7;
                        uint64_t t231 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t229, t230);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t232 = gm_f_us_cuv01fp(t231);
                        gm_l24 = t232;
                        {
                            void * t233 = gm_l0;
                            void * t234 = (void *)((uint8_t *)&gm_l23);
                            uint64_t t235 = gm_l24;
                            uint64_t t236 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t237 = (uintptr_t)t235;
                            if (t236 > t237 || t237 > (uintptr_t)((uint64_t)16ULL)) gm_trap_slice(t236, t237, ((uint64_t)16ULL), gm_srcl8pn2pjtmj6k, 136, 24);
                            uint64_t t238 = ((uintptr_t)t235) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t239;
                            GM_ST(void *, (uint8_t *)&t239, (void *)(((uint8_t *)t234 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t239 + 8, (uintptr_t)(t238));
                            uint8_t t240 = gm_l17;
                            uint32_t t241 = gm_l18;
                            unsigned __int128 t242 = gm_f_num_bits_onl28vp(&(*(gm_t86h6hhm6d76n *)((uint8_t *)&gm_l22)));
                            unsigned __int128 t243 = gm_f_num_ext_348kmbu(t240, t241, t242);
                            gm_f_put_uint_cddin99(t233, t239, t243);
                        }
                        void * t244 = gm_l0;
                        gm_t88rcucg1b7uk t245 = gm_l4;
                        gm_b16_8 t246 = gm_l6;
                        void * t247 = (void *)((uint8_t *)&gm_l23);
                        uint64_t t248 = gm_l24;
                        uint64_t t249 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t250 = (uintptr_t)t248;
                        if (t249 > t250 || t250 > (uintptr_t)((uint64_t)16ULL)) gm_trap_slice(t249, t250, ((uint64_t)16ULL), gm_srcl8pn2pjtmj6k, 137, 38);
                        uint64_t t251 = ((uintptr_t)t248) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t252;
                        GM_ST(void *, (uint8_t *)&t252, (void *)(((uint8_t *)t247 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t252 + 8, (uintptr_t)(t251));
                        gm_b16_8 t253 = GM_LD(gm_b16_8, ((uint8_t *)&t252));
                        gm_b0_1 t254 = gm_f_make_some_tvb9ubk((void *)NULL, cx, NULL, t244, t245, t246, t253);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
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
                }
                {
                    gm_t15hmfia7l7vj t255 = gm_l2;
                    uint8_t t256 = GM_LD(uint8_t, (((uint8_t *)&t255) + 0));
                    uint8_t t257 = (uint8_t)((t256 == ((uint8_t)7ULL)));
                    gm_t15hmfia7l7vj t258;
                    GM_ST(uint8_t, (uint8_t *)&t258 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t258 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t258 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t258 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t258 + 0), ((uint8_t)7ULL));
                    if (t257) {
                        double t259 = gm_l10;
                        uint8_t t260 = gm_f_num_is_nan_b0ma7mo(t259);
                        if (t260) {
                            gm_b16_8 t261 = gm_l6;
                            gm_f_fill_abmf5g5(t261, ((uint8_t)0ULL));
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
                        double t262 = gm_l10;
                        uint64_t t263;
                        memset(&t263, 0, sizeof t263); memcpy(&t263, ((uint8_t *)&t262), sizeof t263 < 8 ? sizeof t263 : 8);
                        unsigned __int128 n264 = (unsigned __int128)((uint64_t)63ULL);
                        if (n264 >= 64) gm_trap_shift((uint64_t)n264, "u64", gm_srcl8pn2pjtmj6k, 145, 21);
                        uint64_t t265 = (uint64_t)(t263 >> (int)n264);
                        uint8_t t266 = ((t265 == ((uint64_t)1ULL)));
                        gm_l25 = t266;
                        {
                            uint8_t t267 = gm_l25;
                            unsigned __int128 t268 = (unsigned __int128)~((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            GM_ST(uint8_t, (uint8_t *)&gm_l26 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l26 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l26 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l26 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&gm_l26 + 0), t267);
                            GM_ST(unsigned __int128, ((uint8_t *)&gm_l26 + 16), t268);
                        }
                        uint8_t t269 = gm_l21;
                        if (t269) {
                            {
                                double t270 = gm_l10;
                                gm_t15hmfia7l7vj t271;
                                GM_ST(uint8_t, (uint8_t *)&t271 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t271 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t271 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t271 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t271 + 0), ((uint8_t)1ULL));
                                gm_f_num_float_int_ba5kc1t((void *)&gm_l43, t270, t271);
                            }
                            uint8_t t272 = (uint8_t)((((uint8_t *)&gm_l43))[32] != 0);
                            if (t272) {
                                memmove(((uint8_t *)&gm_l42), ((uint8_t *)&gm_l43), 32);
                            } else {
                                memmove(((uint8_t *)&gm_l42), ((uint8_t *)&gm_l26), 32);
                            }
                            {
                                memmove(((uint8_t *)&gm_l26), ((uint8_t *)&gm_l42), 32);
                            }
                        }
                        {
                            void * t273 = gm_l0;
                            gm_b16_8 t274 = gm_l6;
                            uint8_t t275 = gm_l17;
                            uint32_t t276 = gm_l18;
                            uint8_t t277 = gm_l17;
                            uint32_t t278 = gm_l18;
                            gm_t86h6hhm6d76n t279;
                            gm_f_num_sat_66dqcpl((void *)&t279, &(*(gm_t86h6hhm6d76n *)((uint8_t *)&gm_l26)), t277, t278);
                            unsigned __int128 t280 = gm_f_num_bits_onl28vp(&t279);
                            unsigned __int128 t281 = gm_f_num_ext_348kmbu(t275, t276, t280);
                            gm_f_put_uint_cddin99(t273, t274, t281);
                        }
                        {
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
                    uint8_t t282 = gm_l21;
                    if (t282) {
                        {
                            {
                                {
                                    double t283 = gm_l10;
                                    gm_t15hmfia7l7vj t284 = gm_l2;
                                    gm_f_num_float_int_ba5kc1t((void *)&gm_l44, t283, t284);
                                }
                                uint8_t t285 = (uint8_t)((((uint8_t *)&gm_l44))[32] != 0);
                                if (!t285) {
                                    goto gm_lb20;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l44), 32);
                                }
                                {
                                    uint8_t t286 = gm_l17;
                                    uint32_t t287 = gm_l18;
                                    uint8_t t288 = gm_f_num_fits_1n7pcsh(&(*(gm_t86h6hhm6d76n *)((uint8_t *)&gm_l27)), t286, t287);
                                    if (t288) {
                                        {
                                            void * t289 = gm_l0;
                                            gm_b16_8 t290 = gm_l6;
                                            uint8_t t291 = gm_l17;
                                            uint32_t t292 = gm_l18;
                                            unsigned __int128 t293 = gm_f_num_bits_onl28vp(&(*(gm_t86h6hhm6d76n *)((uint8_t *)&gm_l27)));
                                            unsigned __int128 t294 = gm_f_num_ext_348kmbu(t291, t292, t293);
                                            gm_f_put_uint_cddin99(t289, t290, t294);
                                        }
                                        {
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
                                }
                                goto gm_lb19;
                            }
gm_lb20:;
                        }
gm_lb19:;
                    }
                }
                {
                    void * t295 = gm_l0;
                    uint8_t t296 = gm_f_fast_23em7sv(t295);
                    if (t296) {
                        gm_b16_8 t297 = gm_l6;
                        gm_f_fill_abmf5g5(t297, ((uint8_t)0ULL));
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
                    void * t298 = gm_l0;
                    gm_tl874t2atnlh3 t299 = gm_l1;
                    gm_b16_8 t300;
                    GM_ST(void *, (uint8_t *)&t300, (void *)(gm_s9o2c36nosv54));
                    GM_ST(uintptr_t, (uint8_t *)&t300 + 8, (uintptr_t)(40));
                    gm_t76123gfet73g t301;
                    gm_f_trap_qh84l9d((void *)&t301, (void *)NULL, cx, NULL, t298, t299, t300);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t301);
                    goto gm_fdone;
                }
            }
gm_lb16:;
        }
gm_lb15:;
    }
    {
        {
            {
                {
                    void * t302 = gm_l0;
                    gm_t88rcucg1b7uk t303 = gm_l7;
                    gm_f_kind_htv6093((void *)&gm_l45, t302, GM_CONV(gm_csguankko4lmhd, t303));
                }
                uint8_t t304 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                uint8_t t305 = (uint8_t)(t304 == ((uint8_t)3ULL));
                if (!t305) {
                    goto gm_lb22;
                }
                uint16_t t306 = GM_LD(uint16_t, (((uint8_t *)&gm_l45) + 8));
                gm_l28 = t306;
                uint8_t t307 = gm_l8;
                if (t307) {
                    double t308 = gm_l10;
                    uint16_t t309 = gm_l28;
                    double t310 = gm_f_num_round_2pna7m3(t308, t309);
                    gm_l29 = t310;
                } else {
                    uint16_t t311 = gm_l28;
                    double t312 = gm_f_num_int_to_float_4hrvis6(&(*(gm_t86h6hhm6d76n *)((uint8_t *)&gm_l9)), t311);
                    gm_l29 = t312;
                }
                void * t313 = gm_l0;
                gm_t88rcucg1b7uk t314 = gm_l7;
                double t315 = gm_l29;
                gm_b16_8 t316 = gm_l6;
                gm_f_put_float_fiad72d(t313, GM_CONV(gm_csguankko4lmhd, t314), t315, t316);
                {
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
gm_lb22:;
        }
gm_lb21:;
        {
            {
                void * t317 = gm_l0;
                gm_t88rcucg1b7uk t318 = gm_l7;
                gm_tkn42u7na3t81 t319 = gm_f_bits_struct_ty_22ue20s(t317, GM_CONV(gm_csguankko4lmhd, t318));
                gm_l46 = t319;
                uint8_t t320 = (uint8_t)((((uint8_t *)&gm_l46))[4] != 0);
                if (!t320) {
                    goto gm_lb24;
                }
                gm_t88rcucg1b7uk t321 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l46));
                gm_l30 = t321;
                uint8_t t322 = gm_l8;
                uint8_t t323 = (uint8_t)!t322;
                if (t323) {
                    void * t324 = gm_l0;
                    gm_t88rcucg1b7uk t325 = gm_l30;
                    gm_tg5lql6itufk7 t326 = gm_f_int_info_ulcevdv(t324, GM_CONV(gm_csguankko4lmhd, t325));
                    gm_l47 = t326;
                    uint8_t t327 = (uint8_t)((((uint8_t *)&gm_l47))[8] != 0);
                    if (!t327) gm_trap("unwrap of null", gm_srcl8pn2pjtmj6k, 172, 21);
                    gm_ttovhfee8mf28 t328 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l47));
                    gm_l31 = t328;
                    {
                        void * t329 = gm_l0;
                        gm_b16_8 t330 = gm_l6;
                        uint32_t t331 = GM_LD(uint32_t, (((uint8_t *)&gm_l31) + 4));
                        unsigned __int128 t332 = gm_f_num_bits_onl28vp(&(*(gm_t86h6hhm6d76n *)((uint8_t *)&gm_l9)));
                        unsigned __int128 t333 = gm_f_num_ext_348kmbu(((uint8_t)0), t331, t332);
                        gm_f_put_uint_cddin99(t329, t330, t333);
                    }
                    {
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
                goto gm_lb23;
            }
gm_lb24:;
        }
gm_lb23:;
    }
    {
        void * t334 = gm_l0;
        gm_tl874t2atnlh3 t335 = gm_l1;
        void * t336 = gm_l0;
        void * t337 = GM_LD(void *, (((uint8_t *)t336) + 8));
        gm_t88rcucg1b7uk t338 = gm_l7;
        gm_b16_8 t339 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t337, t338);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t340;
        GM_ST(gm_b16_8, ((uint8_t *)&t340 + 0), t339);
        gm_b16_8 t341 = gm_f_format_fv5tfj6((void *)NULL, cx, NULL, t340);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t342 = GM_LD(gm_b16_8, ((uint8_t *)&t341));
        gm_t76123gfet73g t343;
        gm_f_trap_qh84l9d((void *)&t343, (void *)NULL, cx, NULL, t334, t335, t342);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t343);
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
__attribute__((aligned(4))) void gm_f_hash_bytes_2qnf0cp(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_hash_bytes_2qnf0cp F;
    void * gm_l0; /* h */
    gm_b16_8 gm_l1; /* bytes */
    uint64_t gm_l2; /* i */
    uint64_t gm_l3; /* w */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 473u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l2;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                gm_l3 = ((uint64_t)0ULL);
                gm_l5 = ((uint64_t)0ULL);
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t19 = gm_l2;
                uint64_t x22 = t18;
                uint64_t r20 = (uint64_t)(x22 - t19); bool o21 = r20 > x22;
                if (o21) gm_trap("integer overflow in `-`", gm_srcl8pn2pjtmj6k, 426, 22);
                uint64_t t23 = r20;
                uint64_t t24 = (t23 < ((uint64_t)8ULL) ? t23 : ((uint64_t)8ULL));
                gm_l4 = t24;
                {
                    {
                        uint64_t t25 = gm_l5;
                        uint64_t t26 = gm_l4;
                        uint8_t t27 = (t25 < t26);
                        if (!t27) {
                            goto gm_lb9;
                        }
                        uint64_t t28 = (uint64_t)((uint64_t)t26 - (uint64_t)((uint64_t)1ULL));
                        uint64_t t29 = gm_l2;
                        uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)t28);
                        uint8_t t31 = (t30 >= t29);
                        if (!t31) {
                            goto gm_lb9;
                        }
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint8_t t33 = (t30 < t32);
                        if (!t33) {
                            goto gm_lb9;
                        }
                        uint8_t t34 = (t28 <= ((uint64_t)2305843009213693951ULL));
                        if (!t34) {
                            goto gm_lb9;
                        }
                        for (;;) {
                            uint64_t t35 = gm_l5;
                            uint64_t t36 = gm_l4;
                            uint8_t t37 = (t35 < t36);
                            if (!t37) {
                                goto gm_lb4;
                            }
                            {
                                {
                                    {
                                        uint64_t t38 = gm_l5;
                                        gm_l6 = t38;
                                        uint64_t t39 = gm_l3;
                                        void * t40 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                        uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                        uint64_t t42 = gm_l2;
                                        uint64_t t43 = gm_l6;
                                        uint64_t t44 = (uint64_t)((uint64_t)t42 + (uint64_t)t43);
                                        uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)t40) + (uintptr_t)t44 * 1));
                                        uint64_t t46 = (uint64_t)t45;
                                        uint64_t t47 = gm_l6;
                                        uint64_t t48 = (uint64_t)((uint64_t)t47 * (uint64_t)((uint64_t)8ULL));
                                        uint64_t t49 = (uint64_t)t48;
                                        unsigned __int128 n50 = (unsigned __int128)t49;
                                        if (n50 >= 64) gm_trap_shift((uint64_t)n50, "u64", gm_srcl8pn2pjtmj6k, 426, 51);
                                        uint64_t r51 = (uint64_t)((uint64_t)t46 << (int)n50);
                                        bool o52 = (uint64_t)(r51 >> (int)n50) != t46;
                                        if (o52) gm_trap("integer overflow in `<<`", gm_srcl8pn2pjtmj6k, 426, 51);
                                        uint64_t t53 = r51;
                                        uint64_t t54 = (uint64_t)(t39 | t53);
                                        gm_l3 = t54;
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 426, 9);
                                }
gm_lb11:;
                            }
gm_lb10:;
                            uint64_t t55 = gm_l5;
                            uint64_t t56 = (uint64_t)((uint64_t)t55 + (uint64_t)((uint64_t)1ULL));
                            gm_l5 = t56;
                        }
                    }
gm_lb9:;
                    for (;;) {
                        uint64_t t57 = gm_l5;
                        uint64_t t58 = gm_l4;
                        uint8_t t59 = (t57 < t58);
                        if (!t59) {
                            goto gm_lb4;
                        }
                        {
                            {
                                {
                                    uint64_t t60 = gm_l5;
                                    gm_l6 = t60;
                                    uint64_t t61 = gm_l3;
                                    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    uint64_t t64 = gm_l2;
                                    uint64_t t65 = gm_l6;
                                    uint64_t r66; bool o67 = __builtin_add_overflow(t64, t65, &r66);
                                    if (o67) gm_trap("integer overflow in `+`", gm_srcl8pn2pjtmj6k, 426, 61);
                                    uint64_t t68 = r66;
                                    if ((uintptr_t)t68 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t68, t63, gm_srcl8pn2pjtmj6k, 426, 55);
                                    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t62) + (uintptr_t)t68 * 1));
                                    uint64_t t70 = (uint64_t)t69;
                                    uint64_t t71 = gm_l6;
                                    uint64_t r72; bool o73 = __builtin_mul_overflow(t71, ((uint64_t)8ULL), &r72);
                                    if (o73) gm_trap("integer overflow in `*`", gm_srcl8pn2pjtmj6k, 426, 76);
                                    uint64_t t74 = r72;
                                    uint64_t t75 = (uint64_t)t74;
                                    unsigned __int128 n76 = (unsigned __int128)t75;
                                    if (n76 >= 64) gm_trap_shift((uint64_t)n76, "u64", gm_srcl8pn2pjtmj6k, 426, 51);
                                    uint64_t r77 = (uint64_t)((uint64_t)t70 << (int)n76);
                                    bool o78 = (uint64_t)(r77 >> (int)n76) != t70;
                                    if (o78) gm_trap("integer overflow in `<<`", gm_srcl8pn2pjtmj6k, 426, 51);
                                    uint64_t t79 = r77;
                                    uint64_t t80 = (uint64_t)(t61 | t79);
                                    gm_l3 = t80;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 426, 9);
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint64_t t81 = gm_l5;
                        uint64_t t82 = (uint64_t)((uint64_t)t81 + (uint64_t)((uint64_t)1ULL));
                        gm_l5 = t82;
                    }
                }
gm_lb4:;
                void * t83 = gm_l0;
                uint64_t t84 = gm_l3;
                gm_f_hash_u64_32bripn(t83, t84);
                uint64_t t85 = gm_l2;
                uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)8ULL), &r86);
                if (o87) gm_trap("integer overflow in `+`", gm_srcl8pn2pjtmj6k, 428, 9);
                uint64_t t88 = r86;
                gm_l2 = t88;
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
extern __attribute__((aligned(4))) void gm_f_hash_int_26mf5j0(void * a0, const void * a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_hash_int_26mf5j0_c(void * a0, gm_csia7oevr2u0fk a1, uint32_t a2) { gm_f_hash_int_26mf5j0(a0, &a1, a2); }
extern __attribute__((aligned(4))) void gm_f_hash_u64_32bripn(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_hash_val_nr2e99r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, void * a4) {
    struct gm_fr_hash_val_nr2e99r F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* b */
    void * gm_l4; /* h */
    gm_ttovhfee8mf28 gm_l5; /* info */
    double gm_l6; /* x */
    gm_b16_8 gm_l7; /* elems */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    uint64_t gm_l11; /* n */
    gm_t88rcucg1b7uk gm_l12; /* elem */
    uint64_t gm_l13; /* esz */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    gm_t88rcucg1b7uk gm_l21; /* inner */
    gm_t88rcucg1b7uk gm_l22; /* err */
    gm_t88rcucg1b7uk gm_l23; /* ok */
    uint8_t gm_l24; /* is_err */
    gm_t88rcucg1b7uk gm_l25; /* u */
    gm_tcmkompbl09il gm_l26; /* u */
    uint32_t gm_l27; /* vi */
    gm_t88rcucg1b7uk gm_l28; /* pt */
    uint64_t gm_l29; /* off */
    void * gm_l30; /* a */
    uint64_t gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* i */
    gm_tfbnciphf3261 gm_l35; /* fl */
    uint64_t gm_l36; /* off */
    GM_STACK_CHECK(&F, 4073u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tcfa6l7reoosn gm_l37;
    gm_tlehlk3mrhb8h gm_l38;
    gm_tg5lql6itufk7 gm_l39;
    uint64_t gm_l40;
    gm_tcfa6l7reoosn gm_l41;
    gm_tcfa6l7reoosn gm_l42;
    gm_tmc91gv7n9c0i gm_l43;
    gm_tcfa6l7reoosn gm_l44;
    gm_tcfa6l7reoosn gm_l45;
    gm_tcfa6l7reoosn gm_l46;
    gm_tcfa6l7reoosn gm_l47;
    uint64_t gm_l48;
    gm_t88rcucg1b7uk gm_l49;
    gm_tcfa6l7reoosn gm_l50;
    gm_tkn42u7na3t81 gm_l51;
    gm_tcfa6l7reoosn gm_l52;
    gm_t57euh612ligr gm_l53;
    gm_t9805qtonbsag gm_l54;
    gm_tcfa6l7reoosn gm_l55;
    void * gm_l56;
    gm_tcfa6l7reoosn gm_l57;
    gm_tcfa6l7reoosn gm_l58;
    {
        void * t52 = gm_l0;
        gm_t88rcucg1b7uk t53 = gm_l2;
        gm_f_kind_htv6093((void *)&gm_l38, t52, GM_CONV(gm_csguankko4lmhd, t53));
        {
            {
                {
                    {
                        {
                            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)0ULL));
                            if (!t55) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)1ULL));
                            if (!t57) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)2ULL));
                            if (!t59) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    void * t60 = gm_l0;
                    gm_t88rcucg1b7uk t61 = gm_l2;
                    gm_tg5lql6itufk7 t62 = gm_f_int_info_ulcevdv(t60, GM_CONV(gm_csguankko4lmhd, t61));
                    gm_l39 = t62;
                    uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l39))[8] != 0);
                    if (!t63) gm_trap("unwrap of null", gm_srcl8pn2pjtmj6k, 443, 17);
                    gm_ttovhfee8mf28 t64 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l39));
                    gm_l5 = t64;
                    {
                        void * t65 = gm_l4;
                        uint8_t t66 = GM_LD(uint8_t, ((uint8_t *)&gm_l5));
                        void * t67 = gm_l0;
                        gm_t88rcucg1b7uk t68 = gm_l2;
                        gm_b16_8 t69 = gm_l3;
                        gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&t69));
                        unsigned __int128 t71 = gm_f_get_int_pg7p4gc(t67, GM_CONV(gm_csguankko4lmhd, t68), t70);
                        gm_t86h6hhm6d76n t72;
                        gm_f_num_val_i3upeur((void *)&t72, t66, t71);
                        uint32_t t73 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
                        gm_f_hash_int_26mf5j0(t65, &t72, t73);
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l37 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l37 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l37 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l37 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l37 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l37 + 24, 0);
                        ((uint8_t *)&gm_l37)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l37 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                    uint8_t t75 = (uint8_t)(t74 == ((uint8_t)3ULL));
                    if (!t75) {
                        goto gm_lb7;
                    }
                    void * t76 = gm_l0;
                    gm_t88rcucg1b7uk t77 = gm_l2;
                    gm_b16_8 t78 = gm_l3;
                    gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
                    double t80 = gm_f_get_float_grmhlm4(t76, GM_CONV(gm_csguankko4lmhd, t77), t79);
                    gm_l6 = t80;
                    double t81 = gm_l6;
                    uint8_t t82 = ((t81 == ((double)0e0)));
                    if (t82) {
                        gm_l6 = ((double)0e0);
                    }
                    void * t83 = gm_l4;
                    double t84 = gm_l6;
                    uint64_t t85;
                    memset(&t85, 0, sizeof t85); memcpy(&t85, ((uint8_t *)&t84), sizeof t85 < 8 ? sizeof t85 : 8);
                    gm_f_hash_u64_32bripn(t83, t85);
                    GM_ST(uint8_t, (uint8_t *)&gm_l37 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l37 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l37 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l37 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l37 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l37 + 24, 0);
                    ((uint8_t *)&gm_l37)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l37 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                    uint8_t t87 = (uint8_t)(t86 == ((uint8_t)4ULL));
                    if (!t87) {
                        goto gm_lb8;
                    }
                    void * t88 = gm_l4;
                    void * t89 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t90)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t90, gm_srcl8pn2pjtmj6k, 451, 29);
                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)t89) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t92 = ((t91 == ((uint8_t)0ULL)));
                    if (t92) {
                        gm_l40 = ((uint64_t)0ULL);
                    } else {
                        gm_l40 = ((uint64_t)1ULL);
                    }
                    uint64_t t93 = gm_l40;
                    gm_f_hash_u64_32bripn(t88, t93);
                    GM_ST(uint8_t, (uint8_t *)&gm_l37 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l37 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l37 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l37 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l37 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l37 + 24, 0);
                    ((uint8_t *)&gm_l37)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l37 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    {
                        {
                            uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                            uint8_t t95 = (uint8_t)(t94 == ((uint8_t)8ULL));
                            if (!t95) {
                                goto gm_lb11;
                            }
                            goto gm_lb10;
                        }
gm_lb11:;
                        {
                            uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                            uint8_t t97 = (uint8_t)(t96 == ((uint8_t)9ULL));
                            if (!t97) {
                                goto gm_lb12;
                            }
                            goto gm_lb10;
                        }
gm_lb12:;
                        {
                            uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                            uint8_t t99 = (uint8_t)(t98 == ((uint8_t)7ULL));
                            if (!t99) {
                                goto gm_lb13;
                            }
                            goto gm_lb10;
                        }
gm_lb13:;
                        {
                            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)16ULL));
                            if (!t101) {
                                goto gm_lb14;
                            }
                            goto gm_lb10;
                        }
gm_lb14:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    void * t102 = gm_l4;
                    void * t103 = gm_l0;
                    gm_b16_8 t104 = gm_l3;
                    gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&t104));
                    uint64_t t106 = gm_f_ptr_of_b77b4c9(t103, t105);
                    gm_f_hash_u64_32bripn(t102, t106);
                    GM_ST(uint8_t, (uint8_t *)&gm_l37 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l37 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l37 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l37 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l37 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l37 + 24, 0);
                    ((uint8_t *)&gm_l37)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l37 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                    uint8_t t108 = (uint8_t)(t107 == ((uint8_t)5ULL));
                    if (!t108) {
                        goto gm_lb15;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l37 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l37 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l37 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l37 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l37 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l37 + 24, 0);
                    ((uint8_t *)&gm_l37)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l37 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                    uint8_t t110 = (uint8_t)(t109 == ((uint8_t)12ULL));
                    if (!t110) {
                        goto gm_lb16;
                    }
                    gm_b16_8 t111 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l38) + 8));
                    gm_l7 = t111;
                    gm_l9 = ((uint64_t)0ULL);
                    uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    gm_l8 = t112;
                    {
                        for (;;) {
                            uint64_t t113 = gm_l9;
                            uint64_t t114 = gm_l8;
                            uint8_t t115 = (t113 < t114);
                            if (!t115) {
                                goto gm_lb17;
                            }
                            {
                                {
                                    {
                                        uint64_t t116 = gm_l9;
                                        gm_l10 = t116;
                                        void * t117 = gm_l0;
                                        gm_tl874t2atnlh3 t118 = gm_l1;
                                        void * t119 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                        uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint64_t t121 = gm_l10;
                                        gm_t88rcucg1b7uk t122 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t119) + (uintptr_t)t121 * 4));
                                        void * t123 = gm_l0;
                                        gm_t88rcucg1b7uk t124 = gm_l2;
                                        gm_b16_8 t125 = gm_l3;
                                        uint64_t t126 = gm_l10;
                                        uint32_t t127 = (uint32_t)t126;
                                        gm_b16_8 t128 = gm_f_field_bytes_bhivr4s((void *)NULL, cx, NULL, t123, t124, t125, t127);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t129 = gm_l4;
                                        gm_f_hash_val_nr2e99r((void *)&gm_l41, (void *)NULL, cx, NULL, t117, t118, t122, t128, t129);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t130 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                                        if (t130) {
                                        } else {
                                            gm_t76123gfet73g t131 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l41) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t131);
                                            goto gm_fdone;
                                        }
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 455, 9);
                                }
gm_lb20:;
                            }
gm_lb19:;
                            uint64_t t132 = gm_l9;
                            uint64_t t133 = (uint64_t)((uint64_t)t132 + (uint64_t)((uint64_t)1ULL));
                            gm_l9 = t133;
                        }
                    }
gm_lb17:;
                    GM_ST(uint8_t, (uint8_t *)&gm_l37 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l37 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l37 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l37 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l37 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l37 + 24, 0);
                    ((uint8_t *)&gm_l37)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l37 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb16:;
            }
            {
                {
                    uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                    uint8_t t135 = (uint8_t)(t134 == ((uint8_t)11ULL));
                    if (!t135) {
                        goto gm_lb22;
                    }
                    uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                    gm_l11 = t136;
                    gm_t88rcucg1b7uk t137 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l38) + 8) + 8));
                    gm_l12 = t137;
                    void * t138 = gm_l0;
                    gm_t88rcucg1b7uk t139 = gm_l12;
                    uint64_t t140 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t138, t139);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t141 = gm_f_us_cuv01fp(t140);
                    gm_l13 = t141;
                    {
                        void * t142 = gm_l0;
                        gm_t88rcucg1b7uk t143 = gm_l12;
                        gm_tlehlk3mrhb8h t144;
                        gm_f_kind_htv6093((void *)&t144, t142, GM_CONV(gm_csguankko4lmhd, t143));
                        gm_tjcj4j2gbh6c8 t145;
                        GM_ST(uint8_t, (uint8_t *)&t145 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)0));
                        GM_ST(uint16_t, ((uint8_t *)&t145 + 2), ((uint16_t)8ULL));
                        uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)&t144) + 0));
                        uint8_t t147 = (uint8_t)(t146 == ((uint8_t)0ULL));
                        if (t147) {
                            gm_tjcj4j2gbh6c8 t148 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t144) + 8));
                            t147 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t148), ((uint8_t *)&t145));
                        }
                        uint8_t t149 = (uint8_t)(t147);
                        gm_tlehlk3mrhb8h t150;
                        memset(&t150, 0, sizeof t150);
                        GM_ST(uint8_t, ((uint8_t *)&t150 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t150 + 8), t145);
                        if (t149) {
                            void * t151 = gm_l4;
                            void * t152 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t154 = gm_l11;
                            uint64_t t155 = gm_f_us_cuv01fp(t154);
                            uint64_t t156 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t157 = (uintptr_t)t155;
                            if (t156 > t157 || t157 > (uintptr_t)t153) gm_trap_slice(t156, t157, t153, gm_srcl8pn2pjtmj6k, 460, 27);
                            uint64_t t158 = ((uintptr_t)t155) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t159;
                            GM_ST(void *, (uint8_t *)&t159, (void *)(((uint8_t *)t152 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(t158));
                            gm_b16_8 t160 = GM_LD(gm_b16_8, ((uint8_t *)&t159));
                            gm_f_hash_bytes_2qnf0cp(t151, t160);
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
                    gm_l15 = ((uint64_t)0ULL);
                    uint64_t t161 = gm_l11;
                    uint64_t t162 = gm_f_us_cuv01fp(t161);
                    gm_l14 = t162;
                    {
                        for (;;) {
                            uint64_t t163 = gm_l15;
                            uint64_t t164 = gm_l14;
                            uint8_t t165 = (t163 < t164);
                            if (!t165) {
                                goto gm_lb23;
                            }
                            {
                                {
                                    {
                                        uint64_t t166 = gm_l15;
                                        gm_l16 = t166;
                                        void * t167 = gm_l0;
                                        gm_tl874t2atnlh3 t168 = gm_l1;
                                        gm_t88rcucg1b7uk t169 = gm_l12;
                                        void * t170 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                        uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        uint64_t t172 = gm_l16;
                                        uint64_t t173 = gm_l13;
                                        uint64_t r174; bool o175 = __builtin_mul_overflow(t172, t173, &r174);
                                        if (o175) gm_trap("integer overflow in `*`", gm_srcl8pn2pjtmj6k, 463, 58);
                                        uint64_t t176 = r174;
                                        uint64_t t177 = gm_l16;
                                        uint64_t r178; bool o179 = __builtin_add_overflow(t177, ((uint64_t)1ULL), &r178);
                                        if (o179) gm_trap("integer overflow in `+`", gm_srcl8pn2pjtmj6k, 463, 68);
                                        uint64_t t180 = r178;
                                        uint64_t t181 = gm_l13;
                                        uint64_t r182; bool o183 = __builtin_mul_overflow(t180, t181, &r182);
                                        if (o183) gm_trap("integer overflow in `*`", gm_srcl8pn2pjtmj6k, 463, 67);
                                        uint64_t t184 = r182;
                                        uint64_t t185 = (uintptr_t)t176;
                                        uint64_t t186 = (uintptr_t)t184;
                                        if (t185 > t186 || t186 > (uintptr_t)t171) gm_trap_slice(t185, t186, t171, gm_srcl8pn2pjtmj6k, 463, 56);
                                        uint64_t t187 = ((uintptr_t)t184) - (uintptr_t)t176;
                                        gm_b16_8 t188;
                                        GM_ST(void *, (uint8_t *)&t188, (void *)(((uint8_t *)t170 + (uintptr_t)t176 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t188 + 8, (uintptr_t)(t187));
                                        void * t189 = gm_l4;
                                        gm_f_hash_val_nr2e99r((void *)&gm_l42, (void *)NULL, cx, NULL, t167, t168, t169, t188, t189);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t190 = (uint8_t)!((((uint8_t *)&gm_l42))[0] != 0);
                                        if (t190) {
                                        } else {
                                            gm_t76123gfet73g t191 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l42) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t191);
                                            goto gm_fdone;
                                        }
                                        goto gm_lb26;
                                    }
gm_lb27:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 463, 9);
                                }
gm_lb26:;
                            }
gm_lb25:;
                            uint64_t t192 = gm_l15;
                            uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                            gm_l15 = t193;
                        }
                    }
gm_lb23:;
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l37 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l37 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l37 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l37 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l37 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l37 + 24, 0);
                        ((uint8_t *)&gm_l37)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l37 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb22:;
            }
            {
                {
                    uint8_t t194 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                    uint8_t t195 = (uint8_t)(t194 == ((uint8_t)10ULL));
                    if (!t195) {
                        goto gm_lb28;
                    }
                    {
                        void * t196 = gm_l0;
                        gm_tl874t2atnlh3 t197 = gm_l1;
                        gm_t88rcucg1b7uk t198 = gm_l2;
                        gm_b16_8 t199 = gm_l3;
                        gm_f_seq_of_ifahtjs((void *)&gm_l43, (void *)NULL, cx, NULL, t196, t197, t198, t199);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t200 = (uint8_t)!((((uint8_t *)&gm_l43))[0] != 0);
                    if (t200) {
                    } else {
                        gm_t76123gfet73g t201 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l43) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t201);
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&F.l17), (((uint8_t *)&gm_l43) + 8), 40);
                    }
                    void * t202 = gm_l4;
                    uint64_t t203 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 16));
                    gm_f_hash_u64_32bripn(t202, t203);
                    {
                        void * t204 = gm_l0;
                        gm_t88rcucg1b7uk t205 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l17));
                        gm_tlehlk3mrhb8h t206;
                        gm_f_kind_htv6093((void *)&t206, t204, GM_CONV(gm_csguankko4lmhd, t205));
                        gm_tjcj4j2gbh6c8 t207;
                        GM_ST(uint8_t, (uint8_t *)&t207 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)0));
                        GM_ST(uint16_t, ((uint8_t *)&t207 + 2), ((uint16_t)8ULL));
                        uint8_t t208 = GM_LD(uint8_t, (((uint8_t *)&t206) + 0));
                        uint8_t t209 = (uint8_t)(t208 == ((uint8_t)0ULL));
                        if (t209) {
                            gm_tjcj4j2gbh6c8 t210 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t206) + 8));
                            t209 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t210), ((uint8_t *)&t207));
                        }
                        uint8_t t211 = (uint8_t)(t209);
                        gm_tlehlk3mrhb8h t212;
                        memset(&t212, 0, sizeof t212);
                        GM_ST(uint8_t, ((uint8_t *)&t212 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t212 + 8), t207);
                        if (t211) {
                            void * t213 = gm_l4;
                            void * t214 = GM_LD(void *, (((uint8_t *)&F.l17) + 24));
                            uint64_t t215 = GM_LD(uint64_t, ((((uint8_t *)&F.l17) + 24) + 8));
                            uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 16));
                            uint64_t t217 = gm_f_us_cuv01fp(t216);
                            uint64_t t218 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t219 = (uintptr_t)t217;
                            if (t218 > t219 || t219 > (uintptr_t)t215) gm_trap_slice(t218, t219, t215, gm_srcl8pn2pjtmj6k, 469, 27);
                            uint64_t t220 = ((uintptr_t)t217) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t221;
                            GM_ST(void *, (uint8_t *)&t221, (void *)(((uint8_t *)t214 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(t220));
                            gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
                            gm_f_hash_bytes_2qnf0cp(t213, t222);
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
                    gm_l19 = ((uint64_t)0ULL);
                    uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 16));
                    uint64_t t224 = gm_f_us_cuv01fp(t223);
                    gm_l18 = t224;
                    {
                        for (;;) {
                            uint64_t t225 = gm_l19;
                            uint64_t t226 = gm_l18;
                            uint8_t t227 = (t225 < t226);
                            if (!t227) {
                                goto gm_lb29;
                            }
                            {
                                {
                                    {
                                        uint64_t t228 = gm_l19;
                                        gm_l20 = t228;
                                        void * t229 = gm_l0;
                                        gm_tl874t2atnlh3 t230 = gm_l1;
                                        gm_t88rcucg1b7uk t231 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l17));
                                        void * t232 = GM_LD(void *, (((uint8_t *)&F.l17) + 24));
                                        uint64_t t233 = GM_LD(uint64_t, ((((uint8_t *)&F.l17) + 24) + 8));
                                        uint64_t t234 = gm_l20;
                                        uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                                        uint64_t r236; bool o237 = __builtin_mul_overflow(t234, t235, &r236);
                                        if (o237) gm_trap("integer overflow in `*`", gm_srcl8pn2pjtmj6k, 472, 67);
                                        uint64_t t238 = r236;
                                        uint64_t t239 = gm_l20;
                                        uint64_t r240; bool o241 = __builtin_add_overflow(t239, ((uint64_t)1ULL), &r240);
                                        if (o241) gm_trap("integer overflow in `+`", gm_srcl8pn2pjtmj6k, 472, 79);
                                        uint64_t t242 = r240;
                                        uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                                        uint64_t r244; bool o245 = __builtin_mul_overflow(t242, t243, &r244);
                                        if (o245) gm_trap("integer overflow in `*`", gm_srcl8pn2pjtmj6k, 472, 78);
                                        uint64_t t246 = r244;
                                        uint64_t t247 = (uintptr_t)t238;
                                        uint64_t t248 = (uintptr_t)t246;
                                        if (t247 > t248 || t248 > (uintptr_t)t233) gm_trap_slice(t247, t248, t233, gm_srcl8pn2pjtmj6k, 472, 60);
                                        uint64_t t249 = ((uintptr_t)t246) - (uintptr_t)t238;
                                        gm_b16_8 t250;
                                        GM_ST(void *, (uint8_t *)&t250, (void *)(((uint8_t *)t232 + (uintptr_t)t238 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t250 + 8, (uintptr_t)(t249));
                                        void * t251 = gm_l4;
                                        gm_f_hash_val_nr2e99r((void *)&gm_l44, (void *)NULL, cx, NULL, t229, t230, t231, t250, t251);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t252 = (uint8_t)!((((uint8_t *)&gm_l44))[0] != 0);
                                        if (t252) {
                                        } else {
                                            gm_t76123gfet73g t253 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l44) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t253);
                                            goto gm_fdone;
                                        }
                                        goto gm_lb32;
                                    }
gm_lb33:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 472, 9);
                                }
gm_lb32:;
                            }
gm_lb31:;
                            uint64_t t254 = gm_l19;
                            uint64_t t255 = (uint64_t)((uint64_t)t254 + (uint64_t)((uint64_t)1ULL));
                            gm_l19 = t255;
                        }
                    }
gm_lb29:;
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l37 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l37 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l37 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l37 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l37 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l37 + 24, 0);
                        ((uint8_t *)&gm_l37)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l37 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb28:;
            }
            {
                {
                    uint8_t t256 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                    uint8_t t257 = (uint8_t)(t256 == ((uint8_t)13ULL));
                    if (!t257) {
                        goto gm_lb34;
                    }
                    gm_t88rcucg1b7uk t258 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l38) + 8));
                    gm_l21 = t258;
                    void * t259 = gm_l0;
                    void * t260 = GM_LD(void *, (((uint8_t *)t259) + 8));
                    gm_t88rcucg1b7uk t261 = gm_l21;
                    uint8_t t262 = gm_f_is_nullable_pointer_nkie06s(t260, GM_CONV(gm_csguankko4lmhd, t261));
                    if (t262) {
                        void * t263 = gm_l4;
                        void * t264 = gm_l0;
                        gm_b16_8 t265 = gm_l3;
                        gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&t265));
                        uint64_t t267 = gm_f_ptr_of_b77b4c9(t264, t266);
                        gm_f_hash_u64_32bripn(t263, t267);
                        GM_ST(uint8_t, (uint8_t *)&gm_l45 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l45 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l45 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l45 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l45 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l45 + 24, 0);
                        ((uint8_t *)&gm_l45)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l45 + 8), GM_ZERO(gm_b0_1));
                    } else {
                        void * t268 = gm_l0;
                        gm_t88rcucg1b7uk t269 = gm_l2;
                        gm_b16_8 t270 = gm_l3;
                        gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
                        uint8_t t272 = gm_f_opt_present_lb4i2ip((void *)NULL, cx, NULL, t268, t269, t271);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        if (t272) {
                            void * t273 = gm_l4;
                            gm_f_hash_u64_32bripn(t273, ((uint64_t)1ULL));
                            {
                                void * t274 = gm_l0;
                                gm_tl874t2atnlh3 t275 = gm_l1;
                                gm_t88rcucg1b7uk t276 = gm_l21;
                                void * t277 = gm_l0;
                                gm_t88rcucg1b7uk t278 = gm_l2;
                                gm_b16_8 t279 = gm_l3;
                                gm_b16_8 t280 = gm_f_opt_payload_1pbnobb((void *)NULL, cx, NULL, t277, t278, t279);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t281 = gm_l4;
                                gm_f_hash_val_nr2e99r((void *)&gm_l47, (void *)NULL, cx, NULL, t274, t275, t276, t280, t281);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t282 = (uint8_t)!((((uint8_t *)&gm_l47))[0] != 0);
                            if (t282) {
                            } else {
                                gm_t76123gfet73g t283 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l47) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t283);
                                goto gm_fdone;
                            }
                            {
                                GM_ST(uint8_t, (uint8_t *)&gm_l46 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l46 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l46 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l46 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l46 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l46 + 24, 0);
                                ((uint8_t *)&gm_l46)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l46 + 8), GM_ZERO(gm_b0_1));
                            }
                        } else {
                            void * t284 = gm_l4;
                            gm_f_hash_u64_32bripn(t284, ((uint64_t)0ULL));
                            GM_ST(uint8_t, (uint8_t *)&gm_l46 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l46 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l46 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l46 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l46 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l46 + 24, 0);
                            ((uint8_t *)&gm_l46)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l46 + 8), GM_ZERO(gm_b0_1));
                        }
                        memmove(((uint8_t *)&gm_l45), ((uint8_t *)&gm_l46), 32);
                    }
                    memmove(((uint8_t *)&gm_l37), ((uint8_t *)&gm_l45), 32);
                    goto gm_lb1;
                }
gm_lb34:;
                {
                    uint8_t t285 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                    uint8_t t286 = (uint8_t)(t285 == ((uint8_t)14ULL));
                    if (!t286) {
                        goto gm_lb35;
                    }
                    gm_t88rcucg1b7uk t287 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l38) + 8));
                    gm_l22 = t287;
                    gm_t88rcucg1b7uk t288 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l38) + 8) + 4));
                    gm_l23 = t288;
                    void * t289 = gm_l0;
                    gm_t88rcucg1b7uk t290 = gm_l2;
                    gm_b16_8 t291 = gm_l3;
                    gm_b16_8 t292 = GM_LD(gm_b16_8, ((uint8_t *)&t291));
                    uint8_t t293 = gm_f_res_is_err_8jbgndp((void *)NULL, cx, NULL, t289, t290, t292);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l24 = t293;
                    void * t294 = gm_l4;
                    uint8_t t295 = gm_l24;
                    if (t295) {
                        gm_l48 = ((uint64_t)1ULL);
                    } else {
                        gm_l48 = ((uint64_t)0ULL);
                    }
                    uint64_t t296 = gm_l48;
                    gm_f_hash_u64_32bripn(t294, t296);
                    {
                        void * t297 = gm_l0;
                        gm_tl874t2atnlh3 t298 = gm_l1;
                        uint8_t t299 = gm_l24;
                        if (t299) {
                            gm_t88rcucg1b7uk t300 = gm_l22;
                            gm_l49 = t300;
                        } else {
                            gm_t88rcucg1b7uk t301 = gm_l23;
                            gm_l49 = t301;
                        }
                        gm_t88rcucg1b7uk t302 = gm_l49;
                        void * t303 = gm_l0;
                        gm_t88rcucg1b7uk t304 = gm_l2;
                        gm_b16_8 t305 = gm_l3;
                        gm_b16_8 t306 = gm_f_res_payload_pb2hcmh((void *)NULL, cx, NULL, t303, t304, t305);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t307 = gm_l4;
                        gm_f_hash_val_nr2e99r((void *)&gm_l50, (void *)NULL, cx, NULL, t297, t298, t302, t306, t307);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t308 = (uint8_t)!((((uint8_t *)&gm_l50))[0] != 0);
                    if (t308) {
                    } else {
                        gm_t76123gfet73g t309 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l50) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t309);
                        goto gm_fdone;
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l37 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l37 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l37 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l37 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l37 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l37 + 24, 0);
                        ((uint8_t *)&gm_l37)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l37 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb35:;
            }
            {
                {
                    uint8_t t310 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                    uint8_t t311 = (uint8_t)(t310 == ((uint8_t)17ULL));
                    if (!t311) {
                        goto gm_lb36;
                    }
                    {
                        {
                            void * t312 = gm_l0;
                            gm_t88rcucg1b7uk t313 = gm_l2;
                            gm_tkn42u7na3t81 t314 = gm_f_bits_struct_ty_22ue20s(t312, GM_CONV(gm_csguankko4lmhd, t313));
                            gm_l51 = t314;
                            uint8_t t315 = (uint8_t)((((uint8_t *)&gm_l51))[4] != 0);
                            if (!t315) {
                                goto gm_lb38;
                            }
                            gm_t88rcucg1b7uk t316 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l51));
                            gm_l25 = t316;
                            {
                                void * t317 = gm_l0;
                                gm_tl874t2atnlh3 t318 = gm_l1;
                                gm_t88rcucg1b7uk t319 = gm_l25;
                                gm_b16_8 t320 = gm_l3;
                                void * t321 = gm_l4;
                                gm_f_hash_val_nr2e99r((void *)&gm_l52, (void *)NULL, cx, NULL, t317, t318, t319, t320, t321);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t322 = (uint8_t)!((((uint8_t *)&gm_l52))[0] != 0);
                            if (t322) {
                            } else {
                                gm_t76123gfet73g t323 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l52) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t323);
                                goto gm_fdone;
                            }
                            {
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
gm_lb38:;
                    }
gm_lb37:;
                    {
                        {
                            {
                                void * t324 = gm_l0;
                                gm_t88rcucg1b7uk t325 = gm_l2;
                                gm_f_union_def_h8mvf4t((void *)&gm_l53, t324, GM_CONV(gm_csguankko4lmhd, t325));
                            }
                            uint8_t t326 = (uint8_t)((((uint8_t *)&gm_l53))[24] != 0);
                            if (!t326) {
                                goto gm_lb40;
                            }
                            {
                                memmove(((uint8_t *)&gm_l26), ((uint8_t *)&gm_l53), 24);
                            }
                            void * t327 = gm_l0;
                            gm_t88rcucg1b7uk t328 = gm_l2;
                            gm_b16_8 t329 = gm_l3;
                            gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&t329));
                            gm_t9805qtonbsag t331 = gm_f_variant_index_s2p6fs4((void *)NULL, cx, NULL, t327, t328, t330);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l54 = t331;
                            uint8_t t332 = (uint8_t)((((uint8_t *)&gm_l54))[4] != 0);
                            if (t332) {
                                uint32_t t333 = GM_LD(uint32_t, ((uint8_t *)&gm_l54));
                                gm_l27 = t333;
                            } else {
                                void * t334 = gm_l0;
                                gm_tl874t2atnlh3 t335 = gm_l1;
                                gm_t88rcucg1b7uk t336 = gm_l2;
                                gm_b16_8 t337 = gm_l3;
                                gm_b16_8 t338 = GM_LD(gm_b16_8, ((uint8_t *)&t337));
                                gm_t76123gfet73g t339;
                                gm_f_invalid_tag_1gif354((void *)&t339, (void *)NULL, cx, NULL, t334, t335, t336, t338);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t339);
                                goto gm_fdone;
                            }
                            void * t340 = gm_l4;
                            uint32_t t341 = gm_l27;
                            uint64_t t342 = (uint64_t)t341;
                            gm_f_hash_u64_32bripn(t340, t342);
                            {
                                {
                                    void * t343 = GM_LD(void *, (((uint8_t *)&gm_l26) + 8));
                                    uint64_t t344 = GM_LD(uint64_t, ((((uint8_t *)&gm_l26) + 8) + 8));
                                    uint32_t t345 = gm_l27;
                                    uint64_t t346 = (uint64_t)t345;
                                    uint64_t t347 = gm_f_us_cuv01fp(t346);
                                    if ((uintptr_t)t347 >= (uintptr_t)(t344)) gm_trap_index((uintptr_t)t347, t344, gm_srcl8pn2pjtmj6k, 497, 22);
                                    uint8_t t348 = (uint8_t)((((((uint8_t *)t343) + (uintptr_t)t347 * 72) + 16))[4] != 0);
                                    if (!t348) {
                                        goto gm_lb42;
                                    }
                                    gm_t88rcucg1b7uk t349 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t343) + (uintptr_t)t347 * 72) + 16));
                                    gm_l28 = t349;
                                    void * t350 = gm_l0;
                                    gm_t88rcucg1b7uk t351 = gm_l2;
                                    uint64_t t352 = gm_f_payload_offset_la0c8ft((void *)NULL, cx, NULL, t350, t351);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t353 = gm_f_us_cuv01fp(t352);
                                    gm_l29 = t353;
                                    void * t354 = gm_l0;
                                    gm_tl874t2atnlh3 t355 = gm_l1;
                                    gm_t88rcucg1b7uk t356 = gm_l28;
                                    void * t357 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                    uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                    uint64_t t359 = gm_l29;
                                    uint64_t t360 = gm_l29;
                                    void * t361 = gm_l0;
                                    gm_t88rcucg1b7uk t362 = gm_l28;
                                    uint64_t t363 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t361, t362);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t364 = gm_f_us_cuv01fp(t363);
                                    uint64_t r365; bool o366 = __builtin_add_overflow(t360, t364, &r365);
                                    if (o366) gm_trap("integer overflow in `+`", gm_srcl8pn2pjtmj6k, 499, 49);
                                    uint64_t t367 = r365;
                                    uint64_t t368 = (uintptr_t)t359;
                                    uint64_t t369 = (uintptr_t)t367;
                                    if (t368 > t369 || t369 > (uintptr_t)t358) gm_trap_slice(t368, t369, t358, gm_srcl8pn2pjtmj6k, 499, 42);
                                    uint64_t t370 = ((uintptr_t)t367) - (uintptr_t)t359;
                                    gm_b16_8 t371;
                                    GM_ST(void *, (uint8_t *)&t371, (void *)(((uint8_t *)t357 + (uintptr_t)t359 * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t371 + 8, (uintptr_t)(t370));
                                    void * t372 = gm_l4;
                                    gm_f_hash_val_nr2e99r((void *)&gm_l55, (void *)NULL, cx, NULL, t354, t355, t356, t371, t372);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t373 = (uint8_t)!((((uint8_t *)&gm_l55))[0] != 0);
                                    if (t373) {
                                    } else {
                                        gm_t76123gfet73g t374 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l55) + 8));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t374);
                                        goto gm_fdone;
                                    }
                                    goto gm_lb41;
                                }
gm_lb42:;
                            }
gm_lb41:;
                            {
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
gm_lb40:;
                    }
gm_lb39:;
                    void * t375 = gm_l0;
                    gm_t88rcucg1b7uk t376 = gm_l2;
                    void * t377 = gm_f_adt_of_8k5vqud(t375, GM_CONV(gm_csguankko4lmhd, t376));
                    gm_l56 = t377;
                    uint8_t t378 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l56)) != 0);
                    if (t378) {
                        void * t379 = GM_LD(void *, ((uint8_t *)&gm_l56));
                        gm_l30 = t379;
                    } else {
                        void * t380 = gm_l0;
                        gm_tl874t2atnlh3 t381 = gm_l1;
                        void * t382 = gm_l0;
                        void * t383 = GM_LD(void *, (((uint8_t *)t382) + 8));
                        gm_t88rcucg1b7uk t384 = gm_l2;
                        gm_b16_8 t385 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t383, t384);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t386;
                        GM_ST(gm_b16_8, ((uint8_t *)&t386 + 0), t385);
                        gm_b16_8 t387 = gm_f_format_h8e7ps1((void *)NULL, cx, NULL, t386);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t388 = GM_LD(gm_b16_8, ((uint8_t *)&t387));
                        gm_t76123gfet73g t389;
                        gm_f_trap_qh84l9d((void *)&t389, (void *)NULL, cx, NULL, t380, t381, t388);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t389);
                        goto gm_fdone;
                    }
                    {
                        {
                            {
                                void * t390 = gm_l30;
                                uint8_t t391 = GM_LD(uint8_t, ((((uint8_t *)t390) + 24) + 0));
                                uint8_t t392 = (uint8_t)(t391 == ((uint8_t)0ULL));
                                if (!t392) {
                                    goto gm_lb44;
                                }
                                memmove(((uint8_t *)&F.l31), ((((uint8_t *)t390) + 24) + 8), 48);
                            }
                            gm_l33 = ((uint64_t)0ULL);
                            uint64_t t393 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                            gm_l32 = t393;
                            {
                                for (;;) {
                                    uint64_t t394 = gm_l33;
                                    uint64_t t395 = gm_l32;
                                    uint8_t t396 = (t394 < t395);
                                    if (!t396) {
                                        goto gm_lb45;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t397 = gm_l33;
                                                gm_l34 = t397;
                                                void * t398 = gm_l0;
                                                gm_t88rcucg1b7uk t399 = gm_l2;
                                                uint64_t t400 = gm_l34;
                                                if (!((uint64_t)(t400) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcl8pn2pjtmj6k, 506, 37);
                                                uint32_t t401 = (uint32_t)t400;
                                                gm_tfbnciphf3261 t402 = gm_f_field_layout_h34salb((void *)NULL, cx, NULL, t398, t399, t401);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l35 = t402;
                                                uint64_t t403 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                                uint64_t t404 = gm_f_us_cuv01fp(t403);
                                                gm_l36 = t404;
                                                void * t405 = gm_l0;
                                                gm_tl874t2atnlh3 t406 = gm_l1;
                                                gm_t88rcucg1b7uk t407 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l35));
                                                void * t408 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                                uint64_t t409 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                                uint64_t t410 = gm_l36;
                                                uint64_t t411 = gm_l36;
                                                void * t412 = gm_l0;
                                                gm_t88rcucg1b7uk t413 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l35));
                                                uint64_t t414 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t412, t413);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint64_t t415 = gm_f_us_cuv01fp(t414);
                                                uint64_t r416; bool o417 = __builtin_add_overflow(t411, t415, &r416);
                                                if (o417) gm_trap("integer overflow in `+`", gm_srcl8pn2pjtmj6k, 508, 48);
                                                uint64_t t418 = r416;
                                                uint64_t t419 = (uintptr_t)t410;
                                                uint64_t t420 = (uintptr_t)t418;
                                                if (t419 > t420 || t420 > (uintptr_t)t409) gm_trap_slice(t419, t420, t409, gm_srcl8pn2pjtmj6k, 508, 41);
                                                uint64_t t421 = ((uintptr_t)t418) - (uintptr_t)t410;
                                                gm_b16_8 t422;
                                                GM_ST(void *, (uint8_t *)&t422, (void *)(((uint8_t *)t408 + (uintptr_t)t410 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t422 + 8, (uintptr_t)(t421));
                                                void * t423 = gm_l4;
                                                gm_f_hash_val_nr2e99r((void *)&gm_l58, (void *)NULL, cx, NULL, t405, t406, t407, t422, t423);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t424 = (uint8_t)!((((uint8_t *)&gm_l58))[0] != 0);
                                                if (t424) {
                                                } else {
                                                    gm_t76123gfet73g t425 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l58) + 8));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t425);
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb48;
                                            }
gm_lb49:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 505, 9);
                                        }
gm_lb48:;
                                    }
gm_lb47:;
                                    uint64_t t426 = gm_l33;
                                    uint64_t t427 = (uint64_t)((uint64_t)t426 + (uint64_t)((uint64_t)1ULL));
                                    gm_l33 = t427;
                                }
                            }
gm_lb45:;
                            {
                                GM_ST(uint8_t, (uint8_t *)&gm_l57 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l57 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l57 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l57 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l57 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l57 + 24, 0);
                                ((uint8_t *)&gm_l57)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb43;
                        }
gm_lb44:;
                        {
                            void * t428 = gm_l0;
                            gm_tl874t2atnlh3 t429 = gm_l1;
                            void * t430 = gm_l0;
                            void * t431 = GM_LD(void *, (((uint8_t *)t430) + 8));
                            gm_t88rcucg1b7uk t432 = gm_l2;
                            gm_b16_8 t433 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t431, t432);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t434;
                            GM_ST(gm_b16_8, ((uint8_t *)&t434 + 0), t433);
                            gm_b16_8 t435 = gm_f_format_8k5eh95((void *)NULL, cx, NULL, t434);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t436 = GM_LD(gm_b16_8, ((uint8_t *)&t435));
                            gm_t76123gfet73g t437;
                            gm_f_trap_qh84l9d((void *)&t437, (void *)NULL, cx, NULL, t428, t429, t436);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t437);
                            goto gm_fdone;
                        }
                        gm_l57 = GM_ZERO(gm_tcfa6l7reoosn);
                    }
gm_lb43:;
                    memmove(((uint8_t *)&gm_l37), ((uint8_t *)&gm_l57), 32);
                    goto gm_lb1;
                }
gm_lb36:;
            }
            {
                {
                    {
                        void * t438 = gm_l0;
                        gm_tl874t2atnlh3 t439 = gm_l1;
                        void * t440 = gm_l0;
                        void * t441 = GM_LD(void *, (((uint8_t *)t440) + 8));
                        gm_t88rcucg1b7uk t442 = gm_l2;
                        gm_b16_8 t443 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t441, t442);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t444;
                        GM_ST(gm_b16_8, ((uint8_t *)&t444 + 0), t443);
                        gm_b16_8 t445 = gm_f_format_8k5eh95((void *)NULL, cx, NULL, t444);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t446 = GM_LD(gm_b16_8, ((uint8_t *)&t445));
                        gm_t76123gfet73g t447;
                        gm_f_trap_qh84l9d((void *)&t447, (void *)NULL, cx, NULL, t438, t439, t446);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l37 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l37 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l37 + 4, 0);
                        ((uint8_t *)&gm_l37)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l37 + 8), t447);
                    }
                    goto gm_lb1;
                }
gm_lb50:;
                gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 441, 99);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l37), 32);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_int_text_vrjnuu2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_int_text_vrjnuu2 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* b */
    unsigned __int128 gm_l3; /* v */
    gm_ttovhfee8mf28 gm_l4; /* info */
    GM_STACK_CHECK(&F, 366u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tg5lql6itufk7 gm_l5;
    gm_b16_8 gm_l6;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    unsigned __int128 t5 = gm_f_get_int_pg7p4gc(t2, GM_CONV(gm_csguankko4lmhd, t3), t4);
    gm_l3 = t5;
    void * t6 = gm_l0;
    gm_t88rcucg1b7uk t7 = gm_l1;
    gm_tg5lql6itufk7 t8 = gm_f_int_info_ulcevdv(t6, GM_CONV(gm_csguankko4lmhd, t7));
    gm_l5 = t8;
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
    if (t9) {
        gm_ttovhfee8mf28 t10 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l5));
        gm_l4 = t10;
    } else {
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(0));
        F.ret = t11;
        goto gm_fret;
    }
    uint8_t t12 = GM_LD(uint8_t, ((uint8_t *)&gm_l4));
    if (t12) {
        unsigned __int128 t13 = gm_l3;
        __int128 t14;
        memset(&t14, 0, sizeof t14); memcpy(&t14, ((uint8_t *)&t13), sizeof t14 < 16 ? sizeof t14 : 16);
        gm_tpl3q6e8s9qo1 t15;
        GM_ST(__int128, ((uint8_t *)&t15 + 0), t14);
        gm_b16_8 t16 = gm_f_format_9qvncot((void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
        gm_l6 = t17;
    } else {
        unsigned __int128 t18 = gm_l3;
        gm_tsn2omssg6cpf t19;
        GM_ST(unsigned __int128, ((uint8_t *)&t19 + 0), t18);
        gm_b16_8 t20 = gm_f_format_ra7pont((void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
        gm_l6 = t21;
    }
    gm_b16_8 t22 = gm_l6;
    F.ret = t22;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_align_lavuopj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_ptr_align_lavuopj F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* p */
    gm_t88rcucg1b7uk gm_l3; /* p */
    gm_t88rcucg1b7uk gm_l4; /* inner */
    GM_STACK_CHECK(&F, 219u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l5;
    gm_tlehlk3mrhb8h gm_l6;
    uint64_t gm_l7;
    void * t9 = gm_l0;
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_f_kind_htv6093((void *)&gm_l6, t9, GM_CONV(gm_csguankko4lmhd, t10));
    {
        {
            {
                {
                    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t12 = (uint8_t)(t11 == ((uint8_t)8ULL));
                    if (!t12) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l6) + 8) + 4));
                    gm_l2 = t13;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)9ULL));
                    if (!t15) {
                        goto gm_lb5;
                    }
                    gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l6) + 8) + 4));
                    gm_l2 = t16;
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            void * t17 = gm_l0;
            gm_t88rcucg1b7uk t18 = gm_l2;
            uint64_t t19 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t17, t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t20 = ((t19 == ((uint64_t)0ULL)));
            if (t20) {
                gm_l7 = ((uint64_t)1ULL);
            } else {
                void * t21 = gm_l0;
                gm_t88rcucg1b7uk t22 = gm_l2;
                uint64_t t23 = gm_f_align_15fjgq1((void *)NULL, cx, NULL, t21, t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t23;
            }
            uint64_t t24 = gm_l7;
            gm_l5 = t24;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)13ULL));
            if (!t26) {
                goto gm_lb6;
            }
            gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
            gm_l4 = t27;
            void * t28 = gm_l0;
            gm_t88rcucg1b7uk t29 = gm_l4;
            uint64_t t30 = gm_f_ptr_align_lavuopj((void *)NULL, cx, NULL, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t30;
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_l5 = ((uint64_t)1ULL);
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcl8pn2pjtmj6k, 185, 59);
    }
gm_lb1:;
    uint64_t t31 = gm_l5;
    F.ret = t31;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
