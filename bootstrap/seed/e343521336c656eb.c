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
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[16]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[16]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[16]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[16]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[16]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[16]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[16]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[16]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[16]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[16]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[16]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[16]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[16]; const void *f52; uint8_t f53[8]; const void *f54; uint8_t f55[16]; const void *f56; uint8_t f57[8]; const void *f58; uint8_t f59[16]; const void *f60; uint8_t f61[8]; const void *f62; uint8_t f63[16]; const void *f64; uint8_t f65[8]; const void *f66; uint8_t f67[16]; const void *f68; uint8_t f69[8]; const void *f70; uint8_t f71[16]; const void *f72; uint8_t f73[8]; const void *f74; uint8_t f75[16]; const void *f76; uint8_t f77[8]; const void *f78; uint8_t f79[16]; const void *f80; uint8_t f81[8]; const void *f82; uint8_t f83[16]; const void *f84; uint8_t f85[8]; const void *f86; uint8_t f87[16]; const void *f88; uint8_t f89[8]; const void *f90; uint8_t f91[16]; const void *f92; uint8_t f93[8]; const void *f94; uint8_t f95[16]; const void *f96; uint8_t f97[8]; const void *f98; uint8_t f99[16]; const void *f100; uint8_t f101[8]; const void *f102; uint8_t f103[16]; const void *f104; uint8_t f105[8]; const void *f106; uint8_t f107[16]; const void *f108; uint8_t f109[8]; const void *f110; uint8_t f111[16]; const void *f112; uint8_t f113[8]; const void *f114; uint8_t f115[16]; const void *f116; uint8_t f117[8]; const void *f118; uint8_t f119[16]; const void *f120; uint8_t f121[8]; const void *f122; uint8_t f123[16]; const void *f124; uint8_t f125[8]; const void *f126; uint8_t f127[16]; const void *f128; uint8_t f129[8]; const void *f130; uint8_t f131[16]; } gm_c6anb1t9mbm_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; } gm_c8ntip3shof_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; } gm_cev3sfhfj2p_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; } gm_cfcggcra0bi_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[8]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[8]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[8]; const void *f52; uint8_t f53[8]; const void *f54; uint8_t f55[8]; const void *f56; uint8_t f57[8]; const void *f58; uint8_t f59[8]; const void *f60; uint8_t f61[8]; const void *f62; uint8_t f63[8]; } gm_cka4oohkshv_t;
typedef struct gm_csc7lc6jlkqkuq { uint64_t f0; uint64_t f1; } gm_csc7lc6jlkqkuq;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ksapcmqujqi_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kt9q4ej0ohh_t;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { int16_t f0; uint8_t f1; uint8_t pe[1]; } gm_t407o7g9g56uv;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { int32_t f0; uint8_t f1; uint8_t f2; uint8_t pe[2]; } gm_teamvef8a65le;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t p3[1]; uint32_t f3; } gm_tglsobi2b8441;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
_Static_assert(sizeof(gm_csc7lc6jlkqkuq) == 16 && _Alignof(gm_csc7lc6jlkqkuq) == 8 && offsetof(gm_csc7lc6jlkqkuq, f0) == 0 && offsetof(gm_csc7lc6jlkqkuq, f1) == 8, "layout of `Mark`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
typedef struct { gm_tglsobi2b8441 f0; uint8_t f1; uint8_t pe[3]; } gm_t1ndeq366i37e;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t407o7g9g56uv) == 4 && _Alignof(gm_t407o7g9g56uv) == 2 && offsetof(gm_t407o7g9g56uv, f0) == 0 && offsetof(gm_t407o7g9g56uv, f1) == 2, "layout of `?i16`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { gm_b16_8 a[3]; } gm_t9bmh80edou9c;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { gm_b16_8 a[4]; } gm_tdmi4fk9nhqa7;
_Static_assert(sizeof(gm_teamvef8a65le) == 8 && _Alignof(gm_teamvef8a65le) == 4 && offsetof(gm_teamvef8a65le, f0) == 0 && offsetof(gm_teamvef8a65le, f1) == 4 && offsetof(gm_teamvef8a65le, f2) == 5, "layout of `Date`");
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; } gm_tftksr4op114e;
_Static_assert(sizeof(gm_tglsobi2b8441) == 8 && _Alignof(gm_tglsobi2b8441) == 4 && offsetof(gm_tglsobi2b8441, f0) == 0 && offsetof(gm_tglsobi2b8441, f1) == 1 && offsetof(gm_tglsobi2b8441, f2) == 2 && offsetof(gm_tglsobi2b8441, f3) == 4, "layout of `Time`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tk9n3vlila9qg;
typedef struct { gm_teamvef8a65le f0; uint8_t f1; uint8_t pe[3]; } gm_tmj88sb67iu07;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tu1089hhijadf;
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `(string, string, string, string)`");
_Static_assert(sizeof(gm_t1ndeq366i37e) == 12 && _Alignof(gm_t1ndeq366i37e) == 4 && offsetof(gm_t1ndeq366i37e, f0) == 0 && offsetof(gm_t1ndeq366i37e, f1) == 8, "layout of `?Time`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbccvikg6b96e v0; gm_b16_8 v1; } f1; } gm_t26btp89ipqmq;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf1bjg81u0glv v0; } f1; } gm_t6h2b31csotun;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t9bmh80edou9c) == 48 && _Alignof(gm_t9bmh80edou9c) == 8 && offsetof(gm_t9bmh80edou9c, a) == 0, "layout of `[3]string`");
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf1bjg81u0glv v0; uint8_t v1; } f1; } gm_takt4d7gemfrp;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf1bjg81u0glv v0; gm_th2lqbo77pvsc v1; } f1; } gm_tccklsmdasd9s;
_Static_assert(sizeof(gm_tdmi4fk9nhqa7) == 64 && _Alignof(gm_tdmi4fk9nhqa7) == 8 && offsetof(gm_tdmi4fk9nhqa7, a) == 0, "layout of `[4]string`");
typedef struct { gm_tmj88sb67iu07 f0; gm_t1ndeq366i37e f1; gm_t407o7g9g56uv f2; } gm_tdt8gkqcl7b0m;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tftksr4op114e) == 40 && _Alignof(gm_tftksr4op114e) == 8 && offsetof(gm_tftksr4op114e, f0) == 0 && offsetof(gm_tftksr4op114e, f1) == 16 && offsetof(gm_tftksr4op114e, f2) == 32, "layout of `(string, string, usize)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_taari1s0m51a7 f0; gm_tqs5p4n2tq19v f1; uint8_t p2[4]; gm_th2lqbo77pvsc f2; gm_th2lqbo77pvsc f3; gm_th2lqbo77pvsc f4; gm_th2lqbo77pvsc f5; gm_th2lqbo77pvsc f6; gm_th2lqbo77pvsc f7; } gm_ti0g3bmheuq9o;
typedef struct { gm_trqfvmjtt4sij f0; } gm_tin97tt4ud0s1;
_Static_assert(sizeof(gm_tk9n3vlila9qg) == 40 && _Alignof(gm_tk9n3vlila9qg) == 8 && offsetof(gm_tk9n3vlila9qg, f0) == 0 && offsetof(gm_tk9n3vlila9qg, f1) == 16 && offsetof(gm_tk9n3vlila9qg, f2) == 32, "layout of `(lib: string, link_name: string, variadic: bool)`");
_Static_assert(sizeof(gm_tmj88sb67iu07) == 12 && _Alignof(gm_tmj88sb67iu07) == 4 && offsetof(gm_tmj88sb67iu07, f0) == 0 && offsetof(gm_tmj88sb67iu07, f1) == 8, "layout of `?Date`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { uint64_t f0; gm_tk9n3vlila9qg f1; } gm_toa5kh9gm9738;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf1bjg81u0glv v0; gm_b16_8 v1; } f1; } gm_tptmds653bni0;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; gm_th2lqbo77pvsc f2; } gm_tt008mgut8glb;
_Static_assert(sizeof(gm_tu1089hhijadf) == 56 && _Alignof(gm_tu1089hhijadf) == 8 && offsetof(gm_tu1089hhijadf, f0) == 0 && offsetof(gm_tu1089hhijadf, f1) == 8 && offsetof(gm_tu1089hhijadf, f2) == 16 && offsetof(gm_tu1089hhijadf, f3) == 24 && offsetof(gm_tu1089hhijadf, f4) == 40, "layout of `Version`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tu1089hhijadf v1; } f1; } gm_tvtl3n8qta358;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_ti0g3bmheuq9o v1; } f1; } gm_t171adjpb0m86;
_Static_assert(sizeof(gm_t26btp89ipqmq) == 40 && _Alignof(gm_t26btp89ipqmq) == 8 && offsetof(gm_t26btp89ipqmq, f0) == 0 && offsetof(gm_t26btp89ipqmq, f1) == 8, "layout of `TomlError![]Entry`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tin97tt4ud0s1 v1; } f1; } gm_t62efos6ssciq;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_ti0g3bmheuq9o f2; } gm_t6b36gvdk984b;
_Static_assert(sizeof(gm_t6h2b31csotun) == 32 && _Alignof(gm_t6h2b31csotun) == 8 && offsetof(gm_t6h2b31csotun, f0) == 0 && offsetof(gm_t6h2b31csotun, f1) == 8, "layout of `ManifestError!()`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf1bjg81u0glv v0; gm_ti0g3bmheuq9o v1; } f1; } gm_tacj1cskem694;
_Static_assert(sizeof(gm_takt4d7gemfrp) == 32 && _Alignof(gm_takt4d7gemfrp) == 8 && offsetof(gm_takt4d7gemfrp, f0) == 0 && offsetof(gm_takt4d7gemfrp, f1) == 8, "layout of `ManifestError!bool`");
_Static_assert(sizeof(gm_tccklsmdasd9s) == 32 && _Alignof(gm_tccklsmdasd9s) == 8 && offsetof(gm_tccklsmdasd9s, f0) == 0 && offsetof(gm_tccklsmdasd9s, f1) == 8, "layout of `ManifestError!?string`");
_Static_assert(sizeof(gm_tdt8gkqcl7b0m) == 28 && _Alignof(gm_tdt8gkqcl7b0m) == 4 && offsetof(gm_tdt8gkqcl7b0m, f0) == 0 && offsetof(gm_tdt8gkqcl7b0m, f1) == 12 && offsetof(gm_tdt8gkqcl7b0m, f2) == 24, "layout of `Datetime`");
_Static_assert(sizeof(gm_ti0g3bmheuq9o) == 152 && _Alignof(gm_ti0g3bmheuq9o) == 8 && offsetof(gm_ti0g3bmheuq9o, f0) == 0 && offsetof(gm_ti0g3bmheuq9o, f1) == 2 && offsetof(gm_ti0g3bmheuq9o, f2) == 8 && offsetof(gm_ti0g3bmheuq9o, f3) == 32 && offsetof(gm_ti0g3bmheuq9o, f4) == 56 && offsetof(gm_ti0g3bmheuq9o, f5) == 80 && offsetof(gm_ti0g3bmheuq9o, f6) == 104 && offsetof(gm_ti0g3bmheuq9o, f7) == 128, "layout of `BuildSettings`");
_Static_assert(sizeof(gm_tin97tt4ud0s1) == 40 && _Alignof(gm_tin97tt4ud0s1) == 8 && offsetof(gm_tin97tt4ud0s1, f0) == 0, "layout of `SourceMap`");
typedef struct { gm_th2lqbo77pvsc f0; gm_th2lqbo77pvsc f1; gm_trqfvmjtt4sij f2; gm_ti0g3bmheuq9o f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; } gm_tm43kqe3e8b4a;
_Static_assert(sizeof(gm_toa5kh9gm9738) == 48 && _Alignof(gm_toa5kh9gm9738) == 8 && offsetof(gm_toa5kh9gm9738, f0) == 0 && offsetof(gm_toa5kh9gm9738, f1) == 8, "layout of `(usize, LintRule)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tin97tt4ud0s1 v0; gm_b16_8 v1; gm_b16_8 v2; gm_b16_8 v3; } f1; } gm_toq2f2q4opoa3;
_Static_assert(sizeof(gm_tptmds653bni0) == 32 && _Alignof(gm_tptmds653bni0) == 8 && offsetof(gm_tptmds653bni0, f0) == 0 && offsetof(gm_tptmds653bni0, f1) == 8, "layout of `ManifestError![]const string`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; int64_t v1; double v2; uint8_t v3; gm_tdt8gkqcl7b0m v4; gm_b16_8 v5; gm_b16_8 v6; } f1; } gm_ts70rdvc2i1hf;
_Static_assert(sizeof(gm_tt008mgut8glb) == 64 && _Alignof(gm_tt008mgut8glb) == 8 && offsetof(gm_tt008mgut8glb, f0) == 0 && offsetof(gm_tt008mgut8glb, f1) == 16 && offsetof(gm_tt008mgut8glb, f2) == 40, "layout of `UrlSource`");
_Static_assert(sizeof(gm_tvtl3n8qta358) == 64 && _Alignof(gm_tvtl3n8qta358) == 8 && offsetof(gm_tvtl3n8qta358, f0) == 0 && offsetof(gm_tvtl3n8qta358, f1) == 8, "layout of `string!Version`");
_Static_assert(sizeof(gm_t171adjpb0m86) == 160 && _Alignof(gm_t171adjpb0m86) == 8 && offsetof(gm_t171adjpb0m86, f0) == 0 && offsetof(gm_t171adjpb0m86, f1) == 8, "layout of `string!BuildSettings`");
_Static_assert(sizeof(gm_t62efos6ssciq) == 48 && _Alignof(gm_t62efos6ssciq) == 8 && offsetof(gm_t62efos6ssciq, f0) == 0 && offsetof(gm_t62efos6ssciq, f1) == 8, "layout of `string!VersionReq`");
_Static_assert(sizeof(gm_t6b36gvdk984b) == 176 && _Alignof(gm_t6b36gvdk984b) == 8 && offsetof(gm_t6b36gvdk984b, f0) == 0 && offsetof(gm_t6b36gvdk984b, f1) == 16 && offsetof(gm_t6b36gvdk984b, f2) == 24, "layout of `Profile`");
_Static_assert(sizeof(gm_tacj1cskem694) == 160 && _Alignof(gm_tacj1cskem694) == 8 && offsetof(gm_tacj1cskem694, f0) == 0 && offsetof(gm_tacj1cskem694, f1) == 8, "layout of `ManifestError!BuildSettings`");
typedef struct { gm_b16_8 f0; gm_toq2f2q4opoa3 f1; gm_th2lqbo77pvsc f2; } gm_te5jk64pjl28k;
typedef struct { gm_b16_8 f0; gm_ts70rdvc2i1hf f1; uint64_t f2; } gm_tep2d78qpo8mq;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf1bjg81u0glv v0; gm_tm43kqe3e8b4a v1; } f1; } gm_tjgmtdrk88t7m;
_Static_assert(sizeof(gm_tm43kqe3e8b4a) == 320 && _Alignof(gm_tm43kqe3e8b4a) == 8 && offsetof(gm_tm43kqe3e8b4a, f0) == 0 && offsetof(gm_tm43kqe3e8b4a, f1) == 24 && offsetof(gm_tm43kqe3e8b4a, f2) == 48 && offsetof(gm_tm43kqe3e8b4a, f3) == 88 && offsetof(gm_tm43kqe3e8b4a, f4) == 240 && offsetof(gm_tm43kqe3e8b4a, f5) == 280, "layout of `Manifest`");
_Static_assert(sizeof(gm_toq2f2q4opoa3) == 48 && _Alignof(gm_toq2f2q4opoa3) == 8 && offsetof(gm_toq2f2q4opoa3, f0) == 0 && offsetof(gm_toq2f2q4opoa3, f1) == 8, "layout of `GitSpec`");
_Static_assert(sizeof(gm_ts70rdvc2i1hf) == 40 && _Alignof(gm_ts70rdvc2i1hf) == 8 && offsetof(gm_ts70rdvc2i1hf, f0) == 0 && offsetof(gm_ts70rdvc2i1hf, f1) == 8, "layout of `Value`");
typedef struct { gm_tep2d78qpo8mq f0; uint8_t f1; uint8_t pe[7]; } gm_tc5kq8ijf8v7q;
_Static_assert(sizeof(gm_te5jk64pjl28k) == 88 && _Alignof(gm_te5jk64pjl28k) == 8 && offsetof(gm_te5jk64pjl28k, f0) == 0 && offsetof(gm_te5jk64pjl28k, f1) == 16 && offsetof(gm_te5jk64pjl28k, f2) == 64, "layout of `GitSource`");
_Static_assert(sizeof(gm_tep2d78qpo8mq) == 64 && _Alignof(gm_tep2d78qpo8mq) == 8 && offsetof(gm_tep2d78qpo8mq, f0) == 0 && offsetof(gm_tep2d78qpo8mq, f1) == 16 && offsetof(gm_tep2d78qpo8mq, f2) == 56, "layout of `Entry`");
_Static_assert(sizeof(gm_tjgmtdrk88t7m) == 328 && _Alignof(gm_tjgmtdrk88t7m) == 8 && offsetof(gm_tjgmtdrk88t7m, f0) == 0 && offsetof(gm_tjgmtdrk88t7m, f1) == 8, "layout of `ManifestError!Manifest`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_te5jk64pjl28k v1; gm_tt008mgut8glb v2; } f1; } gm_tnlfbo6r4vlhg;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_tnlfbo6r4vlhg f2; uint8_t f3; uint8_t pe[7]; } gm_t26avjnecktqo;
_Static_assert(sizeof(gm_tc5kq8ijf8v7q) == 72 && _Alignof(gm_tc5kq8ijf8v7q) == 8 && offsetof(gm_tc5kq8ijf8v7q, f0) == 0 && offsetof(gm_tc5kq8ijf8v7q, f1) == 64, "layout of `?Entry`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf1bjg81u0glv v0; gm_tnlfbo6r4vlhg v1; } f1; } gm_tmn9qm2bp7f46;
_Static_assert(sizeof(gm_tnlfbo6r4vlhg) == 96 && _Alignof(gm_tnlfbo6r4vlhg) == 8 && offsetof(gm_tnlfbo6r4vlhg, f0) == 0 && offsetof(gm_tnlfbo6r4vlhg, f1) == 8, "layout of `Source`");
_Static_assert(sizeof(gm_t26avjnecktqo) == 128 && _Alignof(gm_t26avjnecktqo) == 8 && offsetof(gm_t26avjnecktqo, f0) == 0 && offsetof(gm_t26avjnecktqo, f1) == 16 && offsetof(gm_t26avjnecktqo, f2) == 24 && offsetof(gm_t26avjnecktqo, f3) == 120, "layout of `Dependency`");
_Static_assert(sizeof(gm_tmn9qm2bp7f46) == 104 && _Alignof(gm_tmn9qm2bp7f46) == 8 && offsetof(gm_tmn9qm2bp7f46, f0) == 0 && offsetof(gm_tmn9qm2bp7f46, f1) == 8, "layout of `ManifestError!Source`");
struct gm_fr_as_bool_rq7u2li {
    gm_frame h;
    gm_ts70rdvc2i1hf l0; /* v */
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_as_string_ueek2kh {
    gm_frame h;
    gm_ts70rdvc2i1hf l0; /* v */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_as_table_njgivq6 {
    gm_frame h;
    gm_ts70rdvc2i1hf l0; /* v */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_build_list_f41mb8u {
    gm_frame h;
    gm_tep2d78qpo8mq l1; /* e */
    gm_tptmds653bni0 ret;
};
struct gm_fr_build_settings_brkieib {
    gm_frame h;
    gm_t6b36gvdk984b l5; /* p */
    gm_trqfvmjtt4sij l6; /* known */
    gm_t6b36gvdk984b l9; /* p */
    gm_t171adjpb0m86 ret;
};
struct gm_fr_byte_text_9ib4q2b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_check_subdir_2uljb06 {
    gm_frame h;
    gm_t6h2b31csotun ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_debug_char_p6i205h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_debug_escape_t8t1h0j {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_dep_foreign_5bjnfm3 {
    gm_frame h;
    gm_ts70rdvc2i1hf l2; /* item */
    gm_tep2d78qpo8mq l4; /* e */
    gm_takt4d7gemfrp ret;
};
struct gm_fr_dep_string_mmgrsgi {
    gm_frame h;
    gm_tep2d78qpo8mq l4; /* e */
    gm_tccklsmdasd9s ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lqrk916 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lrh8b84 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qmhr0p3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_vgf3305 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_1ncs69t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_23qvjoj {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_3aass3a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4af676s {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_4eslq57 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4pbmdvl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_55igra0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5bo63p7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_64tgs30 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6cnv7j9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6ld92gp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_79gt991 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_7duae7m {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_7p2ook8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_7sbr40s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_850ujed {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_86t06at {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_97etovl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9d8u2dd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_aome4un {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_dd3t0vb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_fn68qf0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_fqmocq1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_gs0k8gk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h0dnf9n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_hvnghft {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_i3a6tth {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ivhanlp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_je4jsfp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jh4rfvo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jrdns83 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jv6n7oh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ll295o3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_llhsr0b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mcrh28a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mvlqlcp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_nidl0hm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_nll5o74 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p73hfi0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p8qi5m3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pah1p62 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_qjfu8g6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_rlu0tid {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_rp4le08 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_uqgrksh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_usjmuj4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_is_alnum_n81ervr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_alpha_12215ga {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_control_65ubfpo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_digit_2hoggnj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_hex_digit_q8s6utq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_ident_cont_317fpdb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_ident_start_rjefpfm {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_identifier_kvlcjjo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_lower_4ebokoh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_space_or_control_3uo6i3o {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_space_uen38t5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_subdir_sjdvkdc {
    gm_frame h;
    uint8_t ret;
    gm_b0_1 w0;
};
struct gm_fr_is_upper_iekrftp {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_line_of_c75gu2o {
    gm_frame h;
    gm_tep2d78qpo8mq l1; /* e */
    uint64_t ret;
};
struct gm_fr_lint_rule_o3ccae1 {
    gm_frame h;
    gm_tk9n3vlila9qg l4; /* r */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_list_7393u00 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7mv9vi7 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_hs66gbq {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lower_ascii_uggh3ca {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_make_2ip78bj {
    gm_frame h;
    gm_tb40qn7hk0tl9 l1; /* site */
    gm_b16_8 ret;
};
struct gm_fr_mfail_uqq7o7g {
    gm_frame h;
    gm_tf1bjg81u0glv ret;
};
struct gm_fr_name_problem_6r4mp11 {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_normalize_url_faghdja {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_overlay_pjf5fej {
    gm_frame h;
    gm_ti0g3bmheuq9o l0; /* base */
    gm_ti0g3bmheuq9o l1; /* over */
    gm_ti0g3bmheuq9o ret;
};
struct gm_fr_parse_build_c2teosa {
    gm_frame h;
    gm_ti0g3bmheuq9o l3; /* b */
    gm_tep2d78qpo8mq l6; /* e */
    gm_tacj1cskem694 ret;
};
struct gm_fr_parse_dependency_8qmcjrm {
    gm_frame h;
    gm_ts70rdvc2i1hf l2; /* item */
    gm_tep2d78qpo8mq l7; /* e */
    gm_trqfvmjtt4sij l12; /* sources */
    gm_tfeab279c16rr l13; /* <tmp> */
    gm_t9bmh80edou9c l14; /* <tmp> */
    gm_t0uuhaljsf410 l19; /* <tmp> */
    gm_tdmi4fk9nhqa7 l20; /* <tmp> */
    gm_t0uuhaljsf410 l38; /* <tmp> */
    gm_tdmi4fk9nhqa7 l39; /* <tmp> */
    gm_trqfvmjtt4sij l45; /* present */
    gm_t0uuhaljsf410 l46; /* <tmp> */
    gm_tdmi4fk9nhqa7 l47; /* <tmp> */
    gm_toq2f2q4opoa3 l51; /* spec */
    gm_tin97tt4ud0s1 l54; /* req */
    gm_tmn9qm2bp7f46 ret;
};
struct gm_fr_parse_manifest_b61s3ln {
    gm_frame h;
    gm_tm43kqe3e8b4a l3; /* m */
    gm_tep2d78qpo8mq l4; /* pkg */
    gm_tep2d78qpo8mq l6; /* item */
    gm_tep2d78qpo8mq l9; /* item */
    gm_tep2d78qpo8mq l12; /* deps */
    gm_tep2d78qpo8mq l16; /* e */
    gm_tnlfbo6r4vlhg l19; /* source */
    gm_tep2d78qpo8mq l20; /* b */
    gm_tep2d78qpo8mq l22; /* l */
    gm_tep2d78qpo8mq l26; /* e */
    gm_tep2d78qpo8mq l28; /* ps */
    gm_tep2d78qpo8mq l32; /* e */
    gm_ti0g3bmheuq9o l41; /* settings */
    gm_tjgmtdrk88t7m ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_7hnmra3 {
    gm_frame h;
    gm_t6b36gvdk984b l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_dob2kfb {
    gm_frame h;
    gm_tftksr4op114e l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_pdknc9g {
    gm_frame h;
    gm_t26avjnecktqo l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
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
struct gm_fr_regrow_c7q5gk0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_na50r9m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ngq1kvf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_spec_equal_foa1umn {
    gm_frame h;
    gm_toq2f2q4opoa3 l0; /* a */
    gm_toq2f2q4opoa3 l1; /* b */
    gm_tin97tt4ud0s1 l2; /* x */
    gm_tin97tt4ud0s1 l3; /* y */
    uint8_t ret;
};
struct gm_fr_spec_text_9k2gjft {
    gm_frame h;
    gm_toq2f2q4opoa3 l0; /* s */
    gm_tin97tt4ud0s1 l1; /* r */
    gm_b16_8 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_string_array_bn13c0i {
    gm_frame h;
    gm_ts70rdvc2i1hf l0; /* v */
    gm_trqfvmjtt4sij l2; /* out */
    gm_ts70rdvc2i1hf l5; /* it */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_to_lower_0fu6efk {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_trim_ascii_c9j36d1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_url_problem_38kdh3a {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_write_kki8q0t {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b16_8 gm_f_alloc_slice_o3rkdn6(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_alloc_slice_o3rkdn6_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_as_bool_rq7u2li(const void * a0);
inline __attribute__((aligned(4))) void gm_f_as_string_ueek2kh(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) void gm_f_as_table_njgivq6(void *gm_out, const void * a0);
__attribute__((aligned(4))) void gm_f_build_list_f41mb8u(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_build_list_f41mb8u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_build_settings_brkieib(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_build_settings_brkieib_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_byte_text_9ib4q2b(void *env, gm_node *cx, gm_node *inst, uint8_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_byte_text_9ib4q2b_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint8_t a0);
__attribute__((aligned(4))) void gm_f_check_subdir_2uljb06(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_check_subdir_2uljb06_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_debug_char_p6i205h(void *env, gm_node *cx, gm_node *inst, uint8_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_debug_char_p6i205h_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint8_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_debug_escape_t8t1h0j(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_debug_escape_t8t1h0j_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_dep_foreign_5bjnfm3(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_dep_foreign_5bjnfm3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_dep_string_mmgrsgi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_dep_string_mmgrsgi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lqrk916(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lrh8b84(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qmhr0p3(void);
__attribute__((aligned(4))) uint8_t gm_f_ends_with_biriu5l(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_find_2uh93hs(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vgf3305(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_0dva8tv(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_0dva8tv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_15426cv(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_15426cv_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1ncs69t(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1ncs69t_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_23qvjoj(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_23qvjoj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3aass3a(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3aass3a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4af676s(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4af676s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4eslq57(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4eslq57_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4pbmdvl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4pbmdvl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_55igra0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_55igra0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5bo63p7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5bo63p7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_64tgs30(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_64tgs30_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6cnv7j9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6cnv7j9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6ld92gp(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6ld92gp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_79gt991(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_79gt991_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7duae7m(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7duae7m_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7p2ook8(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7p2ook8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7sbr40s(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7sbr40s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_850ujed(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_850ujed_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_86t06at(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_86t06at_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97etovl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97etovl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9d8u2dd(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9d8u2dd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aome4un(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aome4un_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dd3t0vb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dd3t0vb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fn68qf0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fn68qf0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fqmocq1(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fqmocq1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gs0k8gk(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gs0k8gk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h0dnf9n(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h0dnf9n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hvnghft(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hvnghft_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i3a6tth(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i3a6tth_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ivhanlp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ivhanlp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_je4jsfp(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_je4jsfp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jh4rfvo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jh4rfvo_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jrdns83(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jrdns83_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jv6n7oh(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jv6n7oh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ll295o3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ll295o3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_llhsr0b(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_llhsr0b_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mcrh28a(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mcrh28a_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mvlqlcp(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mvlqlcp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nidl0hm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nidl0hm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nll5o74(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nll5o74_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p73hfi0(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p73hfi0_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8qi5m3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8qi5m3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pah1p62(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pah1p62_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qjfu8g6(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qjfu8g6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rlu0tid(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rlu0tid_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rp4le08(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rp4le08_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uqgrksh(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uqgrksh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_usjmuj4(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_usjmuj4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_alnum_n81ervr(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_alpha_12215ga(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_control_65ubfpo(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_digit_2hoggnj(uint8_t a0);
__attribute__((aligned(4))) uint8_t gm_f_is_hex_digit_q8s6utq(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_ident_cont_317fpdb(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_ident_start_rjefpfm(uint8_t a0);
__attribute__((aligned(4))) uint8_t gm_f_is_identifier_kvlcjjo(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_lower_4ebokoh(uint8_t a0);
__attribute__((aligned(4))) uint8_t gm_f_is_reserved_type_name_tuq4qsj(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_space_or_control_3uo6i3o(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_space_uen38t5(uint8_t a0);
__attribute__((aligned(4))) uint8_t gm_f_is_subdir_sjdvkdc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_is_subdir_sjdvkdc_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_upper_iekrftp(uint8_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint64_t gm_f_line_of_c75gu2o(gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lint_rule_o3ccae1(gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_list_7393u00(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7393u00_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7mv9vi7(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7mv9vi7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hs66gbq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hs66gbq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_lower_ascii_uggh3ca(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_lower_ascii_uggh3ca_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_mfail_uqq7o7g(void *gm_out, uint64_t a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf1bjg81u0glv gm_f_mfail_uqq7o7g_c(uint64_t a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_name_problem_6r4mp11(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_name_problem_6r4mp11_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_normalize_url_faghdja(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_overlay_pjf5fej(void *gm_out, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_ti0g3bmheuq9o gm_f_overlay_pjf5fej_c(gm_ti0g3bmheuq9o a0, gm_ti0g3bmheuq9o a1);
__attribute__((aligned(4))) void gm_f_parse_build_c2teosa(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_parse_build_c2teosa_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_parse_dependency_8qmcjrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, const void * a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_parse_dependency_8qmcjrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, const void * a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_parse_manifest_b61s3ln(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_manifest_b61s3ln_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_toml_gjtmf79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_toml_gjtmf79_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_version_9a6ns50(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_version_9a6ns50_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_version_req_alipvfi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_version_req_alipvfi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_csc7lc6jlkqkuq gm_f_position_raui1lv(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7hnmra3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7hnmra3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_dob2kfb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_dob2kfb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pdknc9g(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pdknc9g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c7q5gk0(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c7q5gk0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_na50r9m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_na50r9m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ngq1kvf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ngq1kvf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) uint8_t gm_f_req_equal_7ia8ip6(void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_req_string_fk059jr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_req_string_fk059jr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_spec_equal_foa1umn(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_spec_equal_foa1umn_c(gm_toq2f2q4opoa3 a0, gm_toq2f2q4opoa3 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_spec_text_9k2gjft(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_spec_text_9k2gjft_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s7d377q(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_string_array_bn13c0i(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_string_array_bn13c0i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_strip_prefix_b4949s8(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_to_lower_0fu6efk(uint8_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_ascii_c9j36d1(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_url_problem_38kdh3a(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_url_problem_38kdh3a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kki8q0t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kki8q0t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
extern const gm_c6anb1t9mbm_t gm_c6anb1t9mbm[1] __attribute__((aligned(8)));
extern const gm_c8ntip3shof_t gm_c8ntip3shof[1] __attribute__((aligned(8)));
extern const uint8_t gm_cb60tlkkq8o[152] __attribute__((aligned(8)));
extern const gm_cev3sfhfj2p_t gm_cev3sfhfj2p[1] __attribute__((aligned(8)));
extern const gm_cfcggcra0bi_t gm_cfcggcra0bi[1] __attribute__((aligned(8)));
extern const gm_cka4oohkshv_t gm_cka4oohkshv[1] __attribute__((aligned(8)));
extern void *const gm_hl5aqi4imlms[];
extern const gm_ksapcmqujqi_t gm_ksapcmqujqi[1] __attribute__((aligned(8)));
extern const gm_kt9q4ej0ohh_t gm_kt9q4ej0ohh[1] __attribute__((aligned(8)));
extern const uint8_t gm_s02419ud122hi[8];
extern const uint8_t gm_s0i05enq0tmg0[44];
extern const uint8_t gm_s0iqiubfm7e7e[7];
extern const uint8_t gm_s0jho24omhfui[7];
extern const uint8_t gm_s0k6ioi39f878[4];
extern const uint8_t gm_s0nf1rg04f3m5[4];
extern const uint8_t gm_s0ri8hi6r25m8[37];
extern const uint8_t gm_s22g482qk7a40[3];
extern const uint8_t gm_s230fdcusa4us[33];
extern const uint8_t gm_s2568a81aaotm[70];
extern const uint8_t gm_s2go8ju7rh9bh[38];
extern const uint8_t gm_s2nmq6ak9nl9d[5];
extern const uint8_t gm_s3dj47j0skrv7[60];
extern const uint8_t gm_s3p8gug7bvl1p[3];
extern const uint8_t gm_s419erk5rpblh[39];
extern const uint8_t gm_s41sp7ht9l505[67];
extern const uint8_t gm_s420tm9ua7ggg[4];
extern const uint8_t gm_s460n81rl2c9c[5];
extern const uint8_t gm_s47llp68ptjgu[8];
extern const uint8_t gm_s4b0873bt7c1q[5];
extern const uint8_t gm_s4cdme6b7eogn[56];
extern const uint8_t gm_s4k7tmsh4glbh[77];
extern const uint8_t gm_s4m15r14tbnat[61];
extern const uint8_t gm_s5ojatldfpfs2[8];
extern const uint8_t gm_s5oredgotak9m[58];
extern const uint8_t gm_s5pgobtluqp1f[29];
extern const uint8_t gm_s5tee1epg2e5a[24];
extern const uint8_t gm_s6f1t1a0knpo4[82];
extern const uint8_t gm_s6gt8b7hsisgu[3];
extern const uint8_t gm_s6iuue4hdrbt9[5];
extern const uint8_t gm_s6m48vdr7h6mr[77];
extern const uint8_t gm_s6v08aos37nfe[8];
extern const uint8_t gm_s7j1ioljmsuka[19];
extern const uint8_t gm_s8f9rv6hrr024[11];
extern const uint8_t gm_s8ok287s0vtoq[38];
extern const uint8_t gm_s8sv6qdepk5ba[4];
extern const uint8_t gm_s920j0georape[5];
extern const uint8_t gm_s9cb6j5ok7bdk[3];
extern const uint8_t gm_s9eqqrnq18n3l[31];
extern const uint8_t gm_s9r72jgd5hb05[5];
extern const uint8_t gm_sa2h9vonan0ma[4];
extern const uint8_t gm_sagc0kltjb8fc[12];
extern const uint8_t gm_saja8vc684oud[41];
extern const uint8_t gm_sb21gep34rmm9[36];
extern const uint8_t gm_sbcjfjm1sdn3u[42];
extern const uint8_t gm_sckqm6be9dvme[13];
extern const uint8_t gm_scs7jonv1denn[64];
extern const uint8_t gm_sd1smnnii4cig[7];
extern const uint8_t gm_sd1tvohjm34vg[37];
extern const uint8_t gm_sdbqk29a3n8jm[13];
extern const uint8_t gm_sdru6cvprml58[29];
extern const uint8_t gm_setdfq42nhg1q[5];
extern const uint8_t gm_sf9ilivr4c86m[4];
extern const uint8_t gm_sfag3nu74qn7r[31];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sflee3fpg0btv[5];
extern const uint8_t gm_sfvspsnv23gbt[7];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg9l06oo908p3[45];
extern const uint8_t gm_sgdafdv2n5c25[5];
extern const uint8_t gm_sh4f06c2ecgj1[5];
extern const uint8_t gm_shc8a6qgqrqaf[42];
extern const uint8_t gm_shl9ceh0q5tpe[6];
extern const uint8_t gm_sitcmrrnvoedc[55];
extern const uint8_t gm_sius9pki5u4e3[5];
extern const uint8_t gm_sj2jft9n0jm50[3];
extern const uint8_t gm_sjqf7m3o9alo0[9];
extern const uint8_t gm_sjrtlfuv3os00[75];
extern const uint8_t gm_skbosgm06mmhc[57];
extern const uint8_t gm_skeo8nnnc4o7f[40];
extern const uint8_t gm_skki6c17jgbtj[30];
extern const uint8_t gm_sknsei1oiabnd[13];
extern const uint8_t gm_skof48dte1s1o[13];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_skp2amifebhq6[41];
extern const uint8_t gm_sl0oflhpdomi7[5];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sla3alt5340mf[8];
extern const uint8_t gm_slb6cj7ndgvdm[6];
extern const uint8_t gm_slc3n2ku5uff5[55];
extern const uint8_t gm_slfpvqm0f02j6[8];
extern const uint8_t gm_slllafvm0pbeb[6];
extern const uint8_t gm_sm294gmh9789j[39];
extern const uint8_t gm_smee1janbl2t9[3];
extern const uint8_t gm_smimi08sfrg0n[5];
extern const uint8_t gm_sn4utba4jl66l[9];
extern const uint8_t gm_sn57nkh1rblgd[62];
extern const uint8_t gm_sn5ntorhqodmg[39];
extern const uint8_t gm_sn674iiiekfov[74];
extern const uint8_t gm_sna94ju8c8em3[48];
extern const uint8_t gm_snenkhfev166s[3];
extern const uint8_t gm_snja7imrvdfb7[11];
extern const uint8_t gm_snqvo5bgc2fch[8];
extern const uint8_t gm_sob5t135sl7q9[34];
extern const uint8_t gm_sogv4el7uffui[58];
extern const uint8_t gm_son0j0k0t10ro[8];
extern const uint8_t gm_soofuqhnovv5o[5];
extern const uint8_t gm_sp6f2rgoi8toe[7];
extern const uint8_t gm_sp7ec3ksfdilk[5];
extern const uint8_t gm_spuk9sqnoo3ai[13];
extern const uint8_t gm_sq3r7vbcbs4ll[26];
extern const uint8_t gm_sq6e9d3107t3s[11];
extern const uint8_t gm_sqmifqg6egoj0[41];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src8rnfmstvlnko[];
extern const char gm_srcf5u59b6eh8ac[];
extern const uint8_t gm_srcf8l485c5uq[10];
extern const char gm_srcg0ns322676oc[];
extern const char gm_srci5ni72s6oj5f[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ssfvfb9ueufk5[51];
extern const uint8_t gm_st3ja0nqi37bv[2];
extern const uint8_t gm_st3p5nb1e6cc8[5];
extern const uint8_t gm_su0gvqh5vvvlj[37];
extern const uint8_t gm_sukjjfkvr8401[40];
extern const uint8_t gm_sv0fbf330lmcd[8];
extern const uint8_t gm_sv1gci5lo7scg[5];
extern const uint8_t gm_svkmjs6p8bhtg[9];
extern const gm_tmpl gm_tpl0scna75sco5f;
extern const gm_tmpl gm_tpl1dleoebfmvhp;
extern const gm_tmpl gm_tpl21i1s6vvb3m4;
extern const gm_tmpl gm_tpl2d7ij9b2sa2u;
extern const gm_tmpl gm_tpl2n8jqp2rhn52;
extern const gm_tmpl gm_tpl5qm9nkkj1gjg;
extern const gm_tmpl gm_tpl63iuq3je4sbr;
extern const gm_tmpl gm_tpl726l5jbs5bmh;
extern const gm_tmpl gm_tpl80egqk8smgev;
extern const gm_tmpl gm_tpl8ro9atn5p92f;
extern const gm_tmpl gm_tpl8s6ujt4ukpnr;
extern const gm_tmpl gm_tpl9d1siq0c9pir;
extern const gm_tmpl gm_tpl9fvss98clvrp;
extern const gm_tmpl gm_tpl9qc0voknsp7g;
extern const gm_tmpl gm_tplbk1k026jl879;
extern const gm_tmpl gm_tplcilp3mvhfo4n;
extern const gm_tmpl gm_tplde4760b0jcjn;
extern const gm_tmpl gm_tpldi9jj8a80irn;
extern const gm_tmpl gm_tpled61een8fpfm;
extern const gm_tmpl gm_tplf2ivserdf4ic;
extern const gm_tmpl gm_tplfm1jmgsrn2ua;
extern const gm_tmpl gm_tplfqju53pb0vaj;
extern const gm_tmpl gm_tplhghj93ore8u2;
extern const gm_tmpl gm_tplhrqv5p3pfbh5;
extern const gm_tmpl gm_tpli9uflldtkfq3;
extern const gm_tmpl gm_tplibsdn3f4sfh0;
extern const gm_tmpl gm_tpll60ng9eo3ai8;
extern const gm_tmpl gm_tpllg65m2i6jvjk;
extern const gm_tmpl gm_tplllolcurrktr6;
extern const gm_tmpl gm_tplmo1fik79j6ea;
extern const gm_tmpl gm_tplmsd0sfgf2v66;
extern const gm_tmpl gm_tplnokap11rv9jr;
extern const gm_tmpl gm_tplns4e3al0r331;
extern const gm_tmpl gm_tplo203818ggfa8;
extern const gm_tmpl gm_tplod1bbc3c9s5j;
extern const gm_tmpl gm_tplp3rnngb19vkd;
extern const gm_tmpl gm_tplq85e99v067d0;
extern const gm_tmpl gm_tplq8t63lu2docj;
extern const gm_tmpl gm_tplqnufra7h2p1s;
extern const gm_tmpl gm_tplr9kq0pku58q3;
extern const gm_tmpl gm_tpls4ecclriepmb;
extern const gm_tmpl gm_tpltdoamgi2k9f9;
extern const gm_tmpl gm_tplto3kksb9sot8;
extern const gm_tmpl gm_tplucd2r10hh63v;
extern const gm_tmpl gm_tplv2usruqglqv9;
extern const gm_tmpl gm_tplvi7pmohm1ihu;
extern const gm_tmpl gm_tplvqfop4uu1u5q;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_as_bool_rq7u2li(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_as_bool_rq7u2li F;
    uint8_t gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 17u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tqs5p4n2tq19v gm_l2;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)3ULL));
            if (!t6) {
                goto gm_lb2;
            }
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)a0) + 8));
            gm_l1 = t7;
            uint8_t t8 = gm_l1;
            gm_tqs5p4n2tq19v t9;
            GM_ST(uint8_t, ((uint8_t *)&t9), t8);
            ((uint8_t *)&t9)[1] = 1;
            gm_l2 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_tqs5p4n2tq19v t10;
            memset(&t10, 0, sizeof t10);
            gm_l2 = t10;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src8rnfmstvlnko, 253, 41);
    }
gm_lb1:;
    gm_tqs5p4n2tq19v t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_as_string_ueek2kh(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_as_string_ueek2kh F;
    gm_b16_8 gm_l1; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 74u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_th2lqbo77pvsc gm_l2;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)0ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l1 = t7;
            gm_b16_8 t8 = gm_l1;
            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l2), t8);
            ((uint8_t *)&gm_l2)[16] = 1;
            goto gm_lb1;
        }
gm_lb2:;
        {
            memset(&gm_l2, 0, sizeof gm_l2);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src8rnfmstvlnko, 233, 45);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 24);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_as_table_njgivq6(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_as_table_njgivq6 F;
    gm_b16_8 gm_l1; /* entries */
    GM_STACK_CHECK_SHALLOW(&F, 74u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_th2lqbo77pvsc gm_l2;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)6ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l1 = t7;
            gm_b16_8 t8 = gm_l1;
            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l2), t8);
            ((uint8_t *)&gm_l2)[16] = 1;
            goto gm_lb1;
        }
gm_lb2:;
        {
            memset(&gm_l2, 0, sizeof gm_l2);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src8rnfmstvlnko, 271, 45);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 24);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_byte_text_9ib4q2b(void *env, gm_node *cx, gm_node *inst, uint8_t a0) {
    struct gm_fr_byte_text_9ib4q2b F;
    uint8_t gm_l0; /* c */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK(&F, 114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_f_make_2ip78bj((void *)NULL, cx, NULL, ((uint64_t)1ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ksapcmqujqi)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t2;
    void * t3 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t4, gm_srcg0ns322676oc, 199, 5);
    uint8_t t5 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t3) + (uintptr_t)((uint64_t)0ULL) * 1), t5);
    gm_b16_8 t6 = gm_l1;
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_byte_text_9ib4q2b_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint8_t a0) {
    struct gm_fr_byte_text_9ib4q2b F;
    uint8_t gm_l0; /* c */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK(&F, 114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_f_make_2ip78bj_sso7d0d((void *)NULL, cx, NULL, ((uint64_t)1ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ksapcmqujqi)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t2;
    void * t3 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t4, gm_srcg0ns322676oc, 199, 5);
    uint8_t t5 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t3) + (uintptr_t)((uint64_t)0ULL) * 1), t5);
    gm_b16_8 t6 = gm_l1;
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lqrk916(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lqrk916 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 128)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lrh8b84(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lrh8b84 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 176)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qmhr0p3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qmhr0p3 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1ncs69t(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_1ncs69t F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sckqm6be9dvme));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl21i1s6vvb3m4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1ncs69t_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_1ncs69t F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sckqm6be9dvme));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl21i1s6vvb3m4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_23qvjoj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_23qvjoj F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0i05enq0tmg0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(43));
    gm_b16_8 t3 = gm_f_format_15426cv((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplhrqv5p3pfbh5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_23qvjoj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_23qvjoj F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0i05enq0tmg0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(43));
    gm_b16_8 t3 = gm_f_format_15426cv_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplhrqv5p3pfbh5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3aass3a(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3aass3a F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9r72jgd5hb05));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl80egqk8smgev), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3aass3a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3aass3a F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9r72jgd5hb05));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl80egqk8smgev), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4af676s(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4af676s F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s6f1t1a0knpo4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(81));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplod1bbc3c9s5j), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4af676s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4af676s F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s6f1t1a0knpo4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(81));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplod1bbc3c9s5j), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4eslq57(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_4eslq57 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skki6c17jgbtj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq85e99v067d0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4eslq57_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_4eslq57 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skki6c17jgbtj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq85e99v067d0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4pbmdvl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_4pbmdvl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sagc0kltjb8fc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpll60ng9eo3ai8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4pbmdvl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_4pbmdvl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sagc0kltjb8fc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpll60ng9eo3ai8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_55igra0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_55igra0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s41sp7ht9l505));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(66));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl2d7ij9b2sa2u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_55igra0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_55igra0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s41sp7ht9l505));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(66));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl2d7ij9b2sa2u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5bo63p7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_5bo63p7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjrtlfuv3os00));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(74));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqnufra7h2p1s), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5bo63p7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_5bo63p7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjrtlfuv3os00));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(74));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqnufra7h2p1s), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_64tgs30(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_64tgs30 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb21gep34rmm9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl2n8jqp2rhn52), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_64tgs30_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_64tgs30 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb21gep34rmm9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl2n8jqp2rhn52), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6cnv7j9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_6cnv7j9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skp2amifebhq6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9fvss98clvrp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6cnv7j9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_6cnv7j9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skp2amifebhq6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9fvss98clvrp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6ld92gp(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6ld92gp F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9eqqrnq18n3l));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl0scna75sco5f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6ld92gp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6ld92gp F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9eqqrnq18n3l));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl0scna75sco5f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_79gt991(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_79gt991 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjqf7m3o9alo0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplto3kksb9sot8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_79gt991_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_79gt991 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjqf7m3o9alo0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplto3kksb9sot8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7duae7m(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7duae7m F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s230fdcusa4us));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplv2usruqglqv9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7duae7m_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7duae7m F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s230fdcusa4us));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplv2usruqglqv9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7p2ook8(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7p2ook8 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_shc8a6qgqrqaf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_01lon97((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplfm1jmgsrn2ua), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7p2ook8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7p2ook8 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_shc8a6qgqrqaf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_01lon97_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplfm1jmgsrn2ua), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7sbr40s(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7sbr40s F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_saja8vc684oud));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(40));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpls4ecclriepmb), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7sbr40s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7sbr40s F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_saja8vc684oud));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(40));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpls4ecclriepmb), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_850ujed(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_850ujed F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3dj47j0skrv7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(59));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq8t63lu2docj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_850ujed_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_850ujed F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3dj47j0skrv7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(59));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq8t63lu2docj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_86t06at(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_86t06at F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn674iiiekfov));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(73));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplp3rnngb19vkd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_86t06at_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_86t06at F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn674iiiekfov));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(73));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplp3rnngb19vkd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aome4un(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_aome4un F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4cdme6b7eogn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(55));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplr9kq0pku58q3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aome4un_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_aome4un F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4cdme6b7eogn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(55));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplr9kq0pku58q3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dd3t0vb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dd3t0vb F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn5ntorhqodmg));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfqju53pb0vaj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dd3t0vb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dd3t0vb F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn5ntorhqodmg));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfqju53pb0vaj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fn68qf0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fn68qf0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbcjfjm1sdn3u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(41));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplns4e3al0r331), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fn68qf0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fn68qf0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbcjfjm1sdn3u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(41));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplns4e3al0r331), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fqmocq1(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_fqmocq1 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqmifqg6egoj0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(40));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplde4760b0jcjn), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fqmocq1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_fqmocq1 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqmifqg6egoj0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(40));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplde4760b0jcjn), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gs0k8gk(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_gs0k8gk F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4m15r14tbnat));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(60));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl8ro9atn5p92f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gs0k8gk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_gs0k8gk F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4m15r14tbnat));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(60));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl8ro9atn5p92f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h0dnf9n(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h0dnf9n F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn4utba4jl66l));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpled61een8fpfm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h0dnf9n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h0dnf9n F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn4utba4jl66l));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpled61een8fpfm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hvnghft(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hvnghft F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn57nkh1rblgd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvi7pmohm1ihu), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hvnghft_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hvnghft F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn57nkh1rblgd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvi7pmohm1ihu), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i3a6tth(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_i3a6tth F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg9l06oo908p3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(44));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplllolcurrktr6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i3a6tth_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_i3a6tth F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg9l06oo908p3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(44));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplllolcurrktr6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ivhanlp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ivhanlp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5pgobtluqp1f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9qc0voknsp7g), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ivhanlp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ivhanlp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5pgobtluqp1f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9qc0voknsp7g), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_je4jsfp(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_je4jsfp F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sukjjfkvr8401));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(39));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplmsd0sfgf2v66), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_je4jsfp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_je4jsfp F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sukjjfkvr8401));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(39));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplmsd0sfgf2v66), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jh4rfvo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jh4rfvo F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdru6cvprml58));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldi9jj8a80irn), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jh4rfvo_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jh4rfvo F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdru6cvprml58));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldi9jj8a80irn), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jrdns83(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jrdns83 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2568a81aaotm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(69));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl63iuq3je4sbr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jrdns83_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jrdns83 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2568a81aaotm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(69));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl63iuq3je4sbr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jv6n7oh(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jv6n7oh F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_scs7jonv1denn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(63));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplucd2r10hh63v), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jv6n7oh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jv6n7oh F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_scs7jonv1denn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(63));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplucd2r10hh63v), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ll295o3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ll295o3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skbosgm06mmhc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(56));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplo203818ggfa8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ll295o3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ll295o3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skbosgm06mmhc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(56));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplo203818ggfa8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_llhsr0b(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0) {
    struct gm_fr_format_llhsr0b F;
    gm_t9qkh0rsooc8d gm_l0; /* args */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spuk9sqnoo3ai));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_0dva8tv((void *)NULL, cx, NULL, t2, ((void *)&gm_tplcilp3mvhfo4n), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_llhsr0b_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0) {
    struct gm_fr_format_llhsr0b F;
    gm_t9qkh0rsooc8d gm_l0; /* args */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spuk9sqnoo3ai));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_0dva8tv_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplcilp3mvhfo4n), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mcrh28a(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mcrh28a F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sogv4el7uffui));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(57));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplbk1k026jl879), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mcrh28a_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mcrh28a F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sogv4el7uffui));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(57));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplbk1k026jl879), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mvlqlcp(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mvlqlcp F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sitcmrrnvoedc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(54));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpltdoamgi2k9f9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mvlqlcp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mvlqlcp F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sitcmrrnvoedc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(54));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpltdoamgi2k9f9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nidl0hm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nidl0hm F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssfvfb9ueufk5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl8s6ujt4ukpnr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nidl0hm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nidl0hm F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssfvfb9ueufk5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl8s6ujt4ukpnr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nll5o74(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nll5o74 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5oredgotak9m));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(57));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnokap11rv9jr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nll5o74_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nll5o74 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5oredgotak9m));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(57));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnokap11rv9jr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qjfu8g6(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_qjfu8g6 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sd1tvohjm34vg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpli9uflldtkfq3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qjfu8g6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_qjfu8g6 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sd1tvohjm34vg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpli9uflldtkfq3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rlu0tid(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_rlu0tid F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sknsei1oiabnd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl726l5jbs5bmh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rlu0tid_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_rlu0tid F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sknsei1oiabnd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl726l5jbs5bmh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rp4le08(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_rp4le08 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s6m48vdr7h6mr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(76));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5qm9nkkj1gjg), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rp4le08_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_rp4le08 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s6m48vdr7h6mr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(76));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5qm9nkkj1gjg), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uqgrksh(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_uqgrksh F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sm294gmh9789j));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllg65m2i6jvjk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uqgrksh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_uqgrksh F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sm294gmh9789j));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllg65m2i6jvjk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_usjmuj4(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_usjmuj4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2go8ju7rh9bh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(37));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplvqfop4uu1u5q), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_usjmuj4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_usjmuj4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2go8ju7rh9bh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(37));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplvqfop4uu1u5q), t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_alnum_n81ervr(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_alnum_n81ervr F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_alpha_12215ga(t2);
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = gm_f_is_digit_2hoggnj(t4);
        gm_l1 = t5;
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_alpha_12215ga(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_alpha_12215ga F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_upper_iekrftp(t2);
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = gm_f_is_lower_4ebokoh(t4);
        gm_l1 = t5;
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_control_65ubfpo(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_control_65ubfpo F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (t2 < ((uint8_t)32ULL));
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = ((t4 == ((uint8_t)127ULL)));
        gm_l1 = t5;
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_digit_2hoggnj(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_digit_2hoggnj F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint8_t)48ULL));
    if (t3) {
        uint8_t t4 = gm_l0;
        uint8_t t5 = (t4 <= ((uint8_t)57ULL));
        gm_l1 = t5;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_ident_cont_317fpdb(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_ident_cont_317fpdb F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_alnum_n81ervr(t2);
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = ((t4 == ((uint8_t)95ULL)));
        gm_l1 = t5;
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_ident_start_rjefpfm(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_ident_start_rjefpfm F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_alpha_12215ga(t2);
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = ((t4 == ((uint8_t)95ULL)));
        gm_l1 = t5;
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_lower_4ebokoh(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_lower_4ebokoh F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint8_t)97ULL));
    if (t3) {
        uint8_t t4 = gm_l0;
        uint8_t t5 = (t4 <= ((uint8_t)122ULL));
        gm_l1 = t5;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_space_or_control_3uo6i3o(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_space_or_control_3uo6i3o F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = ((t2 == ((uint8_t)32ULL)));
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = gm_f_is_control_65ubfpo(t4);
        gm_l1 = t5;
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_space_uen38t5(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_space_uen38t5 F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 25u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t t2 = gm_l0;
    uint8_t t3 = ((t2 == ((uint8_t)32ULL)));
    if (t3) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = ((t4 == ((uint8_t)9ULL)));
        gm_l5 = t5;
    }
    uint8_t t6 = gm_l5;
    if (t6) {
        gm_l4 = ((uint8_t)1);
    } else {
        uint8_t t7 = gm_l0;
        uint8_t t8 = ((t7 == ((uint8_t)10ULL)));
        gm_l4 = t8;
    }
    uint8_t t9 = gm_l4;
    if (t9) {
        gm_l3 = ((uint8_t)1);
    } else {
        uint8_t t10 = gm_l0;
        uint8_t t11 = ((t10 == ((uint8_t)13ULL)));
        gm_l3 = t11;
    }
    uint8_t t12 = gm_l3;
    if (t12) {
        gm_l2 = ((uint8_t)1);
    } else {
        uint8_t t13 = gm_l0;
        uint8_t t14 = ((t13 == ((uint8_t)11ULL)));
        gm_l2 = t14;
    }
    uint8_t t15 = gm_l2;
    if (t15) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t16 = gm_l0;
        uint8_t t17 = ((t16 == ((uint8_t)12ULL)));
        gm_l1 = t17;
    }
    uint8_t t18 = gm_l1;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_upper_iekrftp(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_upper_iekrftp F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint8_t)65ULL));
    if (t3) {
        uint8_t t4 = gm_l0;
        uint8_t t5 = (t4 <= ((uint8_t)90ULL));
        gm_l1 = t5;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_line_of_c75gu2o(gm_b16_8 a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_line_of_c75gu2o F;
    gm_b16_8 gm_l0; /* text */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d gm_l2;
    gm_b16_8 t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)a1) + 56));
    gm_t2lqu8jsj511d t4 = GM_CONV(gm_t2lqu8jsj511d, gm_f_position_raui1lv(t2, t3));
    gm_l2 = t4;
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_list_7393u00(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7393u00 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lqrk916();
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
inline __attribute__((aligned(4))) void gm_f_list_7393u00_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7393u00 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lqrk916();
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
inline __attribute__((aligned(4))) void gm_f_list_7mv9vi7(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7mv9vi7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qmhr0p3();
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
inline __attribute__((aligned(4))) void gm_f_list_7mv9vi7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7mv9vi7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qmhr0p3();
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
inline __attribute__((aligned(4))) void gm_f_list_hs66gbq(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hs66gbq F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lrh8b84();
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
inline __attribute__((aligned(4))) void gm_f_list_hs66gbq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hs66gbq F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lrh8b84();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1) {
    struct gm_fr_make_2ip78bj F;
    uint64_t gm_l0; /* n */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_b16_8 t3 = gm_f_alloc_slice_o3rkdn6((void *)NULL, cx, NULL, t2, ((uint64_t)1ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1) {
    struct gm_fr_make_2ip78bj F;
    uint64_t gm_l0; /* n */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_b16_8 t3 = gm_f_alloc_slice_o3rkdn6_sso7d0d((void *)NULL, cx, NULL, t2, ((uint64_t)1ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) void gm_f_mfail_uqq7o7g(void *gm_out, uint64_t a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mfail_uqq7o7g F;
    uint64_t gm_l0; /* line */
    gm_b16_8 gm_l1; /* msg */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tf1bjg81u0glv *)gm_out) + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tf1bjg81u0glv *)gm_out) + 8), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7hnmra3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7hnmra3 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lrh8b84();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_na50r9m((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 176), ((uint8_t *)a1), 176);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 176)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7hnmra3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7hnmra3 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lrh8b84();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_na50r9m_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 176), ((uint8_t *)a1), 176);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 176)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_dob2kfb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_dob2kfb F;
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
        gm_b16_8 t9 = gm_f_empty_slice_qmhr0p3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ngq1kvf((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_dob2kfb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_dob2kfb F;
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
        gm_b16_8 t9 = gm_f_empty_slice_qmhr0p3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ngq1kvf_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pdknc9g(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_pdknc9g F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lqrk916();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_c7q5gk0((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 128), ((uint8_t *)a1), 128);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 128)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pdknc9g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_pdknc9g F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lqrk916();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_c7q5gk0_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 128), ((uint8_t *)a1), 128);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 128)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c7q5gk0(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_c7q5gk0 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)128ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c7q5gk0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_c7q5gk0 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)128ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_na50r9m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_na50r9m F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)176ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_na50r9m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_na50r9m F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)176ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ngq1kvf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ngq1kvf F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ngq1kvf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ngq1kvf F;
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
inline __attribute__((aligned(4))) uint8_t gm_f_to_lower_0fu6efk(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_lower_0fu6efk F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 10u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_upper_iekrftp(t2);
    if (t3) {
        uint8_t t4 = gm_l0;
        uint8_t r5; bool o6 = __builtin_add_overflow(t4, ((uint8_t)32ULL), &r5);
        if (o6) gm_trap("integer overflow in `+`", gm_srci5ni72s6oj5f, 52, 54);
        uint8_t t7 = r5;
        gm_l1 = t7;
    } else {
        uint8_t t8 = gm_l0;
        gm_l1 = t8;
    }
    uint8_t t9 = gm_l1;
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kki8q0t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_kki8q0t F;
    void * gm_l0; /* l */
    gm_t9qkh0rsooc8d gm_l1; /* args */
    GM_STACK_CHECK(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_snja7imrvdfb7));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_write_uqn5uk3((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl9d1siq0c9pir), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kki8q0t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_kki8q0t F;
    void * gm_l0; /* l */
    gm_t9qkh0rsooc8d gm_l1; /* args */
    GM_STACK_CHECK(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_snja7imrvdfb7));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_write_uqn5uk3_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl9d1siq0c9pir), t4);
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
inline __attribute__((aligned(4))) void gm_f_build_list_f41mb8u(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, gm_b16_8 a2) {
    struct gm_fr_build_list_f41mb8u F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 289u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_tptmds653bni0 gm_l3;
    gm_th2lqbo77pvsc gm_l4;
    {
        gm_ts70rdvc2i1hf t2 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)a1) + 16));
        gm_f_string_array_bn13c0i((void *)&gm_l4, (void *)NULL, cx, NULL, &t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
        GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l3 + 24, 0);
        ((uint8_t *)&gm_l3)[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l3 + 8), t4);
    } else {
        gm_b16_8 t5 = gm_l0;
        uint64_t t6 = gm_f_line_of_c75gu2o(t5, &(*(gm_tep2d78qpo8mq *)((uint8_t *)a1)));
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_b16_8 t8 = gm_l2;
        gm_t6j6smj7qoctu t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t7);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        gm_b16_8 t10 = gm_f_format_p73hfi0((void *)NULL, cx, NULL, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_tf1bjg81u0glv t12;
        gm_f_mfail_uqq7o7g((void *)&t12, t6, t11);
        GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
        ((uint8_t *)&gm_l3)[0] = 1;
        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&gm_l3 + 8), t12);
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l3), 32);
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
inline __attribute__((aligned(4))) void gm_f_build_list_f41mb8u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, gm_b16_8 a2) {
    struct gm_fr_build_list_f41mb8u F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 289u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_tptmds653bni0 gm_l3;
    gm_th2lqbo77pvsc gm_l4;
    {
        gm_ts70rdvc2i1hf t2 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)a1) + 16));
        gm_f_string_array_bn13c0i_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, &t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
        GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l3 + 24, 0);
        ((uint8_t *)&gm_l3)[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l3 + 8), t4);
    } else {
        gm_b16_8 t5 = gm_l0;
        uint64_t t6 = gm_f_line_of_c75gu2o(t5, &(*(gm_tep2d78qpo8mq *)((uint8_t *)a1)));
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_b16_8 t8 = gm_l2;
        gm_t6j6smj7qoctu t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t7);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        gm_b16_8 t10 = gm_f_format_p73hfi0_sso7d0d((void *)NULL, cx, NULL, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_tf1bjg81u0glv t12;
        gm_f_mfail_uqq7o7g((void *)&t12, t6, t11);
        GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
        ((uint8_t *)&gm_l3)[0] = 1;
        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&gm_l3 + 8), t12);
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l3), 32);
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
inline __attribute__((aligned(4))) void gm_f_build_settings_brkieib(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_build_settings_brkieib F;
    void * gm_l0; /* m */
    gm_th2lqbo77pvsc gm_l1; /* profile */
    gm_b16_8 gm_l2; /* name */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 917u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l1))[16] != 0);
    if (t12) {
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l1));
        gm_l2 = t13;
    } else {
        void * t14 = gm_l0;
        gm_ti0g3bmheuq9o t15 = GM_LD(gm_ti0g3bmheuq9o, (((uint8_t *)t14) + 88));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out))[0] = 0;
        GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 8), t15);
        goto gm_fdone;
    }
    void * t16 = gm_l0;
    gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)t16) + 240));
    gm_l3 = t17;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l4;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t23 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t21) + (uintptr_t)t23 * 176), 176);
                        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                        gm_b16_8 t25 = gm_l2;
                        uint8_t t26 = (gm_eq0iqiubfm7e(((uint8_t *)&t24), ((uint8_t *)&t25)));
                        if (t26) {
                            void * t27 = gm_l0;
                            gm_ti0g3bmheuq9o t28;
                            gm_f_overlay_pjf5fej((void *)&t28, &(*(gm_ti0g3bmheuq9o *)(((uint8_t *)t27) + 88)), &(*(gm_ti0g3bmheuq9o *)(((uint8_t *)&F.l5) + 24)));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out))[0] = 0;
                            GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 8), t28);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 398, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l4;
            uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t30;
        }
    }
gm_lb1:;
    void * t31 = gm_l0;
    uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t31) + 240) + 8));
    uint8_t t33 = ((t32 == ((uint64_t)0ULL)));
    if (t33) {
        gm_b16_8 t34 = gm_l2;
        gm_tnpifv20irnph t35;
        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 0), t34);
        gm_b16_8 t36 = gm_f_format_jrdns83((void *)NULL, cx, NULL, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
        memset(&(*(gm_t171adjpb0m86 *)gm_out), 0, sizeof (*(gm_t171adjpb0m86 *)gm_out));
        ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 8), t37);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t38;
        gm_f_list_epvducg((void *)&t38, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t38;
    }
    void * t39 = gm_l0;
    gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)t39) + 240));
    gm_l7 = t40;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t41 = gm_l8;
            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t43 = (t41 < t42);
            if (!t43) {
                goto gm_lb6;
            }
            {
                void * t44 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t46 = gm_l8;
                {
                    {
                        memmove(((uint8_t *)&F.l9), (((uint8_t *)t44) + (uintptr_t)t46 * 176), 176);
                        void * t47 = (void *)((uint8_t *)&F.l6);
                        gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                        gm_b0_1 t49 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t47, t48);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 405, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t50 = gm_l8;
            uint64_t t51 = (uint64_t)((uint64_t)t50 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t51;
        }
    }
gm_lb6:;
    {
        gm_b16_8 t52 = gm_l2;
        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&t53));
        gm_b16_8 t55;
        GM_ST(void *, (uint8_t *)&t55, (void *)(gm_sg5gdnrith2i6));
        GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(2));
        gm_b16_8 t56 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t54, t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t57;
        GM_ST(gm_b16_8, ((uint8_t *)&t57 + 0), t52);
        GM_ST(gm_b16_8, ((uint8_t *)&t57 + 16), t56);
        gm_b16_8 t58 = gm_f_format_7p2ook8((void *)NULL, cx, NULL, &t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
        memset(&(*(gm_t171adjpb0m86 *)gm_out), 0, sizeof (*(gm_t171adjpb0m86 *)gm_out));
        ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 8), t59);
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
inline __attribute__((aligned(4))) void gm_f_build_settings_brkieib_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_build_settings_brkieib F;
    void * gm_l0; /* m */
    gm_th2lqbo77pvsc gm_l1; /* profile */
    gm_b16_8 gm_l2; /* name */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 917u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l1))[16] != 0);
    if (t12) {
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l1));
        gm_l2 = t13;
    } else {
        void * t14 = gm_l0;
        gm_ti0g3bmheuq9o t15 = GM_LD(gm_ti0g3bmheuq9o, (((uint8_t *)t14) + 88));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out))[0] = 0;
        GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 8), t15);
        goto gm_fdone;
    }
    void * t16 = gm_l0;
    gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)t16) + 240));
    gm_l3 = t17;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l4;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t23 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t21) + (uintptr_t)t23 * 176), 176);
                        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                        gm_b16_8 t25 = gm_l2;
                        uint8_t t26 = (gm_eq0iqiubfm7e(((uint8_t *)&t24), ((uint8_t *)&t25)));
                        if (t26) {
                            void * t27 = gm_l0;
                            gm_ti0g3bmheuq9o t28;
                            gm_f_overlay_pjf5fej((void *)&t28, &(*(gm_ti0g3bmheuq9o *)(((uint8_t *)t27) + 88)), &(*(gm_ti0g3bmheuq9o *)(((uint8_t *)&F.l5) + 24)));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out))[0] = 0;
                            GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 8), t28);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 398, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l4;
            uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t30;
        }
    }
gm_lb1:;
    void * t31 = gm_l0;
    uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t31) + 240) + 8));
    uint8_t t33 = ((t32 == ((uint64_t)0ULL)));
    if (t33) {
        gm_b16_8 t34 = gm_l2;
        gm_tnpifv20irnph t35;
        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 0), t34);
        gm_b16_8 t36 = gm_f_format_jrdns83_sso7d0d((void *)NULL, cx, NULL, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
        memset(&(*(gm_t171adjpb0m86 *)gm_out), 0, sizeof (*(gm_t171adjpb0m86 *)gm_out));
        ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 8), t37);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t38;
        gm_f_list_epvducg_sso7d0d((void *)&t38, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t38;
    }
    void * t39 = gm_l0;
    gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)t39) + 240));
    gm_l7 = t40;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t41 = gm_l8;
            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t43 = (t41 < t42);
            if (!t43) {
                goto gm_lb6;
            }
            {
                void * t44 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t46 = gm_l8;
                {
                    {
                        memmove(((uint8_t *)&F.l9), (((uint8_t *)t44) + (uintptr_t)t46 * 176), 176);
                        void * t47 = (void *)((uint8_t *)&F.l6);
                        gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                        gm_b0_1 t49 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t47, t48);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 405, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t50 = gm_l8;
            uint64_t t51 = (uint64_t)((uint64_t)t50 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t51;
        }
    }
gm_lb6:;
    {
        gm_b16_8 t52 = gm_l2;
        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&t53));
        gm_b16_8 t55;
        GM_ST(void *, (uint8_t *)&t55, (void *)(gm_sg5gdnrith2i6));
        GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(2));
        gm_b16_8 t56 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t54, t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t57;
        GM_ST(gm_b16_8, ((uint8_t *)&t57 + 0), t52);
        GM_ST(gm_b16_8, ((uint8_t *)&t57 + 16), t56);
        gm_b16_8 t58 = gm_f_format_7p2ook8_sso7d0d((void *)NULL, cx, NULL, &t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
        memset(&(*(gm_t171adjpb0m86 *)gm_out), 0, sizeof (*(gm_t171adjpb0m86 *)gm_out));
        ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 8), t59);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_byte_text_9ib4q2b(void *env, gm_node *cx, gm_node *inst, uint8_t a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_byte_text_9ib4q2b_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint8_t a0);
inline __attribute__((aligned(4))) void gm_f_check_subdir_2uljb06(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, uint64_t a2) {
    struct gm_fr_check_subdir_2uljb06 F;
    gm_b16_8 gm_l0; /* name */
    gm_th2lqbo77pvsc gm_l1; /* subdir */
    uint64_t gm_l2; /* line */
    gm_b16_8 gm_l3; /* s */
    GM_STACK_CHECK(&F, 195u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)a1))[16] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)a1));
            gm_l3 = t5;
            gm_b16_8 t6 = gm_l3;
            uint8_t t7 = gm_f_is_subdir_sjdvkdc((void *)NULL, cx, NULL, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t8 = (uint8_t)!t7;
            if (t8) {
                uint64_t t9 = gm_l2;
                gm_b16_8 t10 = gm_l0;
                gm_tnpifv20irnph t11;
                GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t10);
                gm_b16_8 t12 = gm_f_format_86t06at((void *)NULL, cx, NULL, t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
                gm_tf1bjg81u0glv t14;
                gm_f_mfail_uqq7o7g((void *)&t14, t9, t13);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t6h2b31csotun *)gm_out))[0] = 1;
                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 8), t14);
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 24, 0);
    ((uint8_t *)&(*(gm_t6h2b31csotun *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_check_subdir_2uljb06_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, uint64_t a2) {
    struct gm_fr_check_subdir_2uljb06 F;
    gm_b16_8 gm_l0; /* name */
    gm_th2lqbo77pvsc gm_l1; /* subdir */
    uint64_t gm_l2; /* line */
    gm_b16_8 gm_l3; /* s */
    GM_STACK_CHECK(&F, 195u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)a1))[16] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)a1));
            gm_l3 = t5;
            gm_b16_8 t6 = gm_l3;
            uint8_t t7 = gm_f_is_subdir_sjdvkdc_sso7d0d((void *)NULL, cx, NULL, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t8 = (uint8_t)!t7;
            if (t8) {
                uint64_t t9 = gm_l2;
                gm_b16_8 t10 = gm_l0;
                gm_tnpifv20irnph t11;
                GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t10);
                gm_b16_8 t12 = gm_f_format_86t06at_sso7d0d((void *)NULL, cx, NULL, t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
                gm_tf1bjg81u0glv t14;
                gm_f_mfail_uqq7o7g((void *)&t14, t9, t13);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t6h2b31csotun *)gm_out))[0] = 1;
                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 8), t14);
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 24, 0);
    ((uint8_t *)&(*(gm_t6h2b31csotun *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_debug_char_p6i205h(void *env, gm_node *cx, gm_node *inst, uint8_t a0) {
    struct gm_fr_debug_char_p6i205h F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK(&F, 292u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 gm_l2;
    uint8_t gm_l3;
    {
        {
            uint8_t t9 = gm_l0;
            uint8_t t10 = ((t9 == ((uint8_t)10ULL)));
            if (!t10) {
                goto gm_lb2;
            }
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_s460n81rl2c9c));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(4));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t12 = gm_l0;
            uint8_t t13 = ((t12 == ((uint8_t)9ULL)));
            if (!t13) {
                goto gm_lb3;
            }
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sh4f06c2ecgj1));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(4));
            gm_l1 = t14;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t15 = gm_l0;
            uint8_t t16 = ((t15 == ((uint8_t)13ULL)));
            if (!t16) {
                goto gm_lb4;
            }
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_setdfq42nhg1q));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(4));
            gm_l1 = t17;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t18 = gm_l0;
            uint8_t t19 = ((t18 == ((uint8_t)39ULL)));
            if (!t19) {
                goto gm_lb5;
            }
            gm_b16_8 t20;
            GM_ST(void *, (uint8_t *)&t20, (void *)(gm_s2nmq6ak9nl9d));
            GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(4));
            gm_l1 = t20;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t21 = gm_l0;
            uint8_t t22 = ((t21 == ((uint8_t)92ULL)));
            if (!t22) {
                goto gm_lb6;
            }
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s4b0873bt7c1q));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(4));
            gm_l1 = t23;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t24 = gm_l0;
            uint8_t t25 = (t24 < ((uint8_t)32ULL));
            if (t25) {
                gm_l3 = ((uint8_t)1);
            } else {
                uint8_t t26 = gm_l0;
                uint8_t t27 = ((t26 == ((uint8_t)127ULL)));
                gm_l3 = t27;
            }
            uint8_t t28 = gm_l3;
            if (t28) {
                uint8_t t29 = gm_l0;
                gm_t9qkh0rsooc8d t30;
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), t29);
                gm_b16_8 t31 = gm_f_format_llhsr0b((void *)NULL, cx, NULL, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
                gm_l2 = t32;
            } else {
                uint8_t t33 = gm_l0;
                gm_b16_8 t34 = gm_f_byte_text_9ib4q2b((void *)NULL, cx, NULL, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t35;
                GM_ST(gm_b16_8, ((uint8_t *)&t35 + 0), t34);
                gm_b16_8 t36 = gm_f_format_3aass3a((void *)NULL, cx, NULL, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
                gm_l2 = t37;
            }
            gm_b16_8 t38 = gm_l2;
            gm_l1 = t38;
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 187, 50);
    }
gm_lb1:;
    gm_b16_8 t39 = gm_l1;
    F.ret = t39;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_debug_char_p6i205h_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint8_t a0) {
    struct gm_fr_debug_char_p6i205h F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK(&F, 292u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 gm_l2;
    uint8_t gm_l3;
    {
        {
            uint8_t t9 = gm_l0;
            uint8_t t10 = ((t9 == ((uint8_t)10ULL)));
            if (!t10) {
                goto gm_lb2;
            }
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_s460n81rl2c9c));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(4));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t12 = gm_l0;
            uint8_t t13 = ((t12 == ((uint8_t)9ULL)));
            if (!t13) {
                goto gm_lb3;
            }
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sh4f06c2ecgj1));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(4));
            gm_l1 = t14;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t15 = gm_l0;
            uint8_t t16 = ((t15 == ((uint8_t)13ULL)));
            if (!t16) {
                goto gm_lb4;
            }
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_setdfq42nhg1q));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(4));
            gm_l1 = t17;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t18 = gm_l0;
            uint8_t t19 = ((t18 == ((uint8_t)39ULL)));
            if (!t19) {
                goto gm_lb5;
            }
            gm_b16_8 t20;
            GM_ST(void *, (uint8_t *)&t20, (void *)(gm_s2nmq6ak9nl9d));
            GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(4));
            gm_l1 = t20;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t21 = gm_l0;
            uint8_t t22 = ((t21 == ((uint8_t)92ULL)));
            if (!t22) {
                goto gm_lb6;
            }
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s4b0873bt7c1q));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(4));
            gm_l1 = t23;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t24 = gm_l0;
            uint8_t t25 = (t24 < ((uint8_t)32ULL));
            if (t25) {
                gm_l3 = ((uint8_t)1);
            } else {
                uint8_t t26 = gm_l0;
                uint8_t t27 = ((t26 == ((uint8_t)127ULL)));
                gm_l3 = t27;
            }
            uint8_t t28 = gm_l3;
            if (t28) {
                uint8_t t29 = gm_l0;
                gm_t9qkh0rsooc8d t30;
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), t29);
                gm_b16_8 t31 = gm_f_format_llhsr0b_sso7d0d((void *)NULL, cx, NULL, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
                gm_l2 = t32;
            } else {
                uint8_t t33 = gm_l0;
                gm_b16_8 t34 = gm_f_byte_text_9ib4q2b_sso7d0d((void *)NULL, cx, NULL, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t35;
                GM_ST(gm_b16_8, ((uint8_t *)&t35 + 0), t34);
                gm_b16_8 t36 = gm_f_format_3aass3a_sso7d0d((void *)NULL, cx, NULL, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
                gm_l2 = t37;
            }
            gm_b16_8 t38 = gm_l2;
            gm_l1 = t38;
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 187, 50);
    }
gm_lb1:;
    gm_b16_8 t39 = gm_l1;
    F.ret = t39;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_debug_escape_t8t1h0j(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_debug_escape_t8t1h0j F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    gm_trqfvmjtt4sij t15;
    gm_f_list_uvfu1k1((void *)&t15, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t15;
    gm_b16_8 t16 = gm_l0;
    gm_l2 = t16;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t17 = gm_l3;
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                void * t20 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t22 = gm_l3;
                {
                    {
                        uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)t22 * 1));
                        gm_l4 = t23;
                        {
                            {
                                uint8_t t24 = gm_l4;
                                uint8_t t25 = ((t24 == ((uint8_t)10ULL)));
                                if (!t25) {
                                    goto gm_lb7;
                                }
                                void * t26 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t27;
                                GM_ST(void *, (uint8_t *)&t27, (void *)(gm_s6gt8b7hsisgu));
                                GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(2));
                                gm_b0_1 t28 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t26, t27);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t29 = gm_l4;
                                uint8_t t30 = ((t29 == ((uint8_t)9ULL)));
                                if (!t30) {
                                    goto gm_lb8;
                                }
                                void * t31 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t32;
                                GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s22g482qk7a40));
                                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(2));
                                gm_b0_1 t33 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t31, t32);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t34 = gm_l4;
                                uint8_t t35 = ((t34 == ((uint8_t)13ULL)));
                                if (!t35) {
                                    goto gm_lb9;
                                }
                                void * t36 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t37;
                                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s9cb6j5ok7bdk));
                                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(2));
                                gm_b0_1 t38 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t36, t37);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            {
                                uint8_t t39 = gm_l4;
                                uint8_t t40 = ((t39 == ((uint8_t)34ULL)));
                                if (!t40) {
                                    goto gm_lb10;
                                }
                                void * t41 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t42;
                                GM_ST(void *, (uint8_t *)&t42, (void *)(gm_smee1janbl2t9));
                                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(2));
                                gm_b0_1 t43 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t41, t42);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                uint8_t t44 = gm_l4;
                                uint8_t t45 = ((t44 == ((uint8_t)39ULL)));
                                if (!t45) {
                                    goto gm_lb11;
                                }
                                void * t46 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t47;
                                GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sj2jft9n0jm50));
                                GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(2));
                                gm_b0_1 t48 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t46, t47);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t49 = gm_l4;
                                uint8_t t50 = ((t49 == ((uint8_t)92ULL)));
                                if (!t50) {
                                    goto gm_lb12;
                                }
                                void * t51 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t52;
                                GM_ST(void *, (uint8_t *)&t52, (void *)(gm_s3p8gug7bvl1p));
                                GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(2));
                                gm_b0_1 t53 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t51, t52);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb12:;
                            {
                                uint8_t t54 = gm_l4;
                                uint8_t t55 = (t54 < ((uint8_t)32ULL));
                                if (t55) {
                                    gm_l5 = ((uint8_t)1);
                                } else {
                                    uint8_t t56 = gm_l4;
                                    uint8_t t57 = ((t56 == ((uint8_t)127ULL)));
                                    gm_l5 = t57;
                                }
                                uint8_t t58 = gm_l5;
                                if (t58) {
                                    void * t59 = (void *)((uint8_t *)&F.l1);
                                    uint8_t t60 = gm_l4;
                                    gm_t9qkh0rsooc8d t61;
                                    GM_ST(uint8_t, ((uint8_t *)&t61 + 0), t60);
                                    gm_b0_1 t62 = gm_f_write_kki8q0t((void *)NULL, cx, NULL, t59, t61);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                } else {
                                    void * t63 = (void *)((uint8_t *)&F.l1);
                                    uint8_t t64 = gm_l4;
                                    gm_b0_1 t65 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t63, t64);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 207, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 206, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t66 = gm_l3;
            uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t67;
        }
    }
gm_lb1:;
    gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
    F.ret = t69;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_debug_escape_t8t1h0j_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_debug_escape_t8t1h0j F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    gm_trqfvmjtt4sij t15;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t15;
    gm_b16_8 t16 = gm_l0;
    gm_l2 = t16;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t17 = gm_l3;
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                void * t20 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t22 = gm_l3;
                {
                    {
                        uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)t22 * 1));
                        gm_l4 = t23;
                        {
                            {
                                uint8_t t24 = gm_l4;
                                uint8_t t25 = ((t24 == ((uint8_t)10ULL)));
                                if (!t25) {
                                    goto gm_lb7;
                                }
                                void * t26 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t27;
                                GM_ST(void *, (uint8_t *)&t27, (void *)(gm_s6gt8b7hsisgu));
                                GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(2));
                                gm_b0_1 t28 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t26, t27);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t29 = gm_l4;
                                uint8_t t30 = ((t29 == ((uint8_t)9ULL)));
                                if (!t30) {
                                    goto gm_lb8;
                                }
                                void * t31 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t32;
                                GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s22g482qk7a40));
                                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(2));
                                gm_b0_1 t33 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t31, t32);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t34 = gm_l4;
                                uint8_t t35 = ((t34 == ((uint8_t)13ULL)));
                                if (!t35) {
                                    goto gm_lb9;
                                }
                                void * t36 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t37;
                                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s9cb6j5ok7bdk));
                                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(2));
                                gm_b0_1 t38 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t36, t37);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            {
                                uint8_t t39 = gm_l4;
                                uint8_t t40 = ((t39 == ((uint8_t)34ULL)));
                                if (!t40) {
                                    goto gm_lb10;
                                }
                                void * t41 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t42;
                                GM_ST(void *, (uint8_t *)&t42, (void *)(gm_smee1janbl2t9));
                                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(2));
                                gm_b0_1 t43 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t41, t42);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                uint8_t t44 = gm_l4;
                                uint8_t t45 = ((t44 == ((uint8_t)39ULL)));
                                if (!t45) {
                                    goto gm_lb11;
                                }
                                void * t46 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t47;
                                GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sj2jft9n0jm50));
                                GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(2));
                                gm_b0_1 t48 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t46, t47);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t49 = gm_l4;
                                uint8_t t50 = ((t49 == ((uint8_t)92ULL)));
                                if (!t50) {
                                    goto gm_lb12;
                                }
                                void * t51 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t52;
                                GM_ST(void *, (uint8_t *)&t52, (void *)(gm_s3p8gug7bvl1p));
                                GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(2));
                                gm_b0_1 t53 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t51, t52);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb12:;
                            {
                                uint8_t t54 = gm_l4;
                                uint8_t t55 = (t54 < ((uint8_t)32ULL));
                                if (t55) {
                                    gm_l5 = ((uint8_t)1);
                                } else {
                                    uint8_t t56 = gm_l4;
                                    uint8_t t57 = ((t56 == ((uint8_t)127ULL)));
                                    gm_l5 = t57;
                                }
                                uint8_t t58 = gm_l5;
                                if (t58) {
                                    void * t59 = (void *)((uint8_t *)&F.l1);
                                    uint8_t t60 = gm_l4;
                                    gm_t9qkh0rsooc8d t61;
                                    GM_ST(uint8_t, ((uint8_t *)&t61 + 0), t60);
                                    gm_b0_1 t62 = gm_f_write_kki8q0t_sso7d0d((void *)NULL, cx, NULL, t59, t61);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                } else {
                                    void * t63 = (void *)((uint8_t *)&F.l1);
                                    uint8_t t64 = gm_l4;
                                    gm_b0_1 t65 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t63, t64);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 207, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 206, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t66 = gm_l3;
            uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t67;
        }
    }
gm_lb1:;
    gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
    F.ret = t69;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_dep_foreign_5bjnfm3(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_dep_foreign_5bjnfm3 F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l3; /* t */
    GM_STACK_CHECK(&F, 400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l5;
    gm_tc5kq8ijf8v7q gm_l6;
    gm_takt4d7gemfrp gm_l7;
    gm_tqs5p4n2tq19v gm_l8;
    {
        gm_ts70rdvc2i1hf t2 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)a2));
        gm_f_as_table_njgivq6((void *)&gm_l5, &t2);
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        gm_l3 = t4;
    } else {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out))[0] = 0;
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 8), ((uint8_t)0));
        goto gm_fdone;
    }
    {
        gm_b16_8 t5 = gm_l3;
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sv0fbf330lmcd));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(7));
        gm_f_find_2uh93hs((void *)&gm_l6, t6, t7);
    }
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l6))[64] != 0);
    if (t8) {
        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l6), 64);
    } else {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out))[0] = 0;
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 8), ((uint8_t)0));
        goto gm_fdone;
    }
    {
        gm_tqs5p4n2tq19v t9 = gm_f_as_bool_rq7u2li(&(*(gm_ts70rdvc2i1hf *)(((uint8_t *)&F.l4) + 16)));
        gm_l8 = t9;
    }
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l8))[1] != 0);
    if (t10) {
        uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
        GM_ST(uint8_t, (uint8_t *)&gm_l7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l7 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&gm_l7 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l7 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l7 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l7 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l7 + 24, 0);
        ((uint8_t *)&gm_l7)[0] = 0;
        GM_ST(uint8_t, ((uint8_t *)&gm_l7 + 8), t11);
    } else {
        gm_b16_8 t12 = gm_l0;
        uint64_t t13 = gm_f_line_of_c75gu2o(t12, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l4)));
        gm_b16_8 t14 = gm_l1;
        gm_tnpifv20irnph t15;
        GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t14);
        gm_b16_8 t16 = gm_f_format_nidl0hm((void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
        gm_tf1bjg81u0glv t18;
        gm_f_mfail_uqq7o7g((void *)&t18, t13, t17);
        GM_ST(uint8_t, (uint8_t *)&gm_l7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l7 + 4, 0);
        ((uint8_t *)&gm_l7)[0] = 1;
        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&gm_l7 + 8), t18);
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l7), 32);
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
inline __attribute__((aligned(4))) void gm_f_dep_foreign_5bjnfm3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_dep_foreign_5bjnfm3 F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l3; /* t */
    GM_STACK_CHECK(&F, 400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l5;
    gm_tc5kq8ijf8v7q gm_l6;
    gm_takt4d7gemfrp gm_l7;
    gm_tqs5p4n2tq19v gm_l8;
    {
        gm_ts70rdvc2i1hf t2 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)a2));
        gm_f_as_table_njgivq6((void *)&gm_l5, &t2);
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        gm_l3 = t4;
    } else {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out))[0] = 0;
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 8), ((uint8_t)0));
        goto gm_fdone;
    }
    {
        gm_b16_8 t5 = gm_l3;
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sv0fbf330lmcd));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(7));
        gm_f_find_2uh93hs((void *)&gm_l6, t6, t7);
    }
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l6))[64] != 0);
    if (t8) {
        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l6), 64);
    } else {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out))[0] = 0;
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_takt4d7gemfrp *)gm_out) + 8), ((uint8_t)0));
        goto gm_fdone;
    }
    {
        gm_tqs5p4n2tq19v t9 = gm_f_as_bool_rq7u2li(&(*(gm_ts70rdvc2i1hf *)(((uint8_t *)&F.l4) + 16)));
        gm_l8 = t9;
    }
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l8))[1] != 0);
    if (t10) {
        uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
        GM_ST(uint8_t, (uint8_t *)&gm_l7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l7 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&gm_l7 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l7 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l7 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l7 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l7 + 24, 0);
        ((uint8_t *)&gm_l7)[0] = 0;
        GM_ST(uint8_t, ((uint8_t *)&gm_l7 + 8), t11);
    } else {
        gm_b16_8 t12 = gm_l0;
        uint64_t t13 = gm_f_line_of_c75gu2o(t12, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l4)));
        gm_b16_8 t14 = gm_l1;
        gm_tnpifv20irnph t15;
        GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t14);
        gm_b16_8 t16 = gm_f_format_nidl0hm_sso7d0d((void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
        gm_tf1bjg81u0glv t18;
        gm_f_mfail_uqq7o7g((void *)&t18, t13, t17);
        GM_ST(uint8_t, (uint8_t *)&gm_l7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l7 + 4, 0);
        ((uint8_t *)&gm_l7)[0] = 1;
        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&gm_l7 + 8), t18);
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l7), 32);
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
inline __attribute__((aligned(4))) void gm_f_dep_string_mmgrsgi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_dep_string_mmgrsgi F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l1; /* t */
    gm_b16_8 gm_l2; /* key */
    gm_b16_8 gm_l3; /* name */
    gm_b16_8 gm_l5; /* s */
    GM_STACK_CHECK(&F, 474u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tc5kq8ijf8v7q gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    {
        gm_b16_8 t2 = gm_l1;
        gm_b16_8 t3 = gm_l2;
        gm_f_find_2uh93hs((void *)&gm_l6, t2, t3);
    }
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l6))[64] != 0);
    if (t4) {
        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l6), 64);
    } else {
        gm_th2lqbo77pvsc t5;
        memset(&t5, 0, sizeof t5);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 8), t5);
        goto gm_fdone;
    }
    {
        gm_ts70rdvc2i1hf t6 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l4) + 16));
        gm_f_as_string_ueek2kh((void *)&gm_l7, &t6);
    }
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
    if (t7) {
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
        gm_l5 = t8;
    } else {
        gm_b16_8 t9 = gm_l0;
        uint64_t t10 = gm_f_line_of_c75gu2o(t9, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l4)));
        gm_b16_8 t11 = gm_l2;
        gm_b16_8 t12 = gm_l3;
        gm_t6j6smj7qoctu t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t11);
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 16), t12);
        gm_b16_8 t14 = gm_f_format_fqmocq1((void *)NULL, cx, NULL, &t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        gm_tf1bjg81u0glv t16;
        gm_f_mfail_uqq7o7g((void *)&t16, t10, t15);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out))[0] = 1;
        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 8), t16);
        goto gm_fdone;
    }
    {
        gm_b16_8 t17 = gm_l5;
        gm_th2lqbo77pvsc t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t18), t17);
        ((uint8_t *)&t18)[16] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 8), t18);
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
inline __attribute__((aligned(4))) void gm_f_dep_string_mmgrsgi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_dep_string_mmgrsgi F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l1; /* t */
    gm_b16_8 gm_l2; /* key */
    gm_b16_8 gm_l3; /* name */
    gm_b16_8 gm_l5; /* s */
    GM_STACK_CHECK(&F, 474u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tc5kq8ijf8v7q gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    {
        gm_b16_8 t2 = gm_l1;
        gm_b16_8 t3 = gm_l2;
        gm_f_find_2uh93hs((void *)&gm_l6, t2, t3);
    }
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l6))[64] != 0);
    if (t4) {
        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l6), 64);
    } else {
        gm_th2lqbo77pvsc t5;
        memset(&t5, 0, sizeof t5);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 8), t5);
        goto gm_fdone;
    }
    {
        gm_ts70rdvc2i1hf t6 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l4) + 16));
        gm_f_as_string_ueek2kh((void *)&gm_l7, &t6);
    }
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
    if (t7) {
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
        gm_l5 = t8;
    } else {
        gm_b16_8 t9 = gm_l0;
        uint64_t t10 = gm_f_line_of_c75gu2o(t9, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l4)));
        gm_b16_8 t11 = gm_l2;
        gm_b16_8 t12 = gm_l3;
        gm_t6j6smj7qoctu t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t11);
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 16), t12);
        gm_b16_8 t14 = gm_f_format_fqmocq1_sso7d0d((void *)NULL, cx, NULL, &t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        gm_tf1bjg81u0glv t16;
        gm_f_mfail_uqq7o7g((void *)&t16, t10, t15);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out))[0] = 1;
        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 8), t16);
        goto gm_fdone;
    }
    {
        gm_b16_8 t17 = gm_l5;
        gm_th2lqbo77pvsc t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t18), t17);
        ((uint8_t *)&t18)[16] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 8), t18);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vgf3305(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_vgf3305 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 174u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t6 = ((t5 == ((uint64_t)0ULL)));
            if (t6) {
                gm_l2 = ((uint8_t)1);
            } else {
                gm_b16_8 t7 = gm_l1;
                gm_b16_8 t8;
                GM_ST(void *, (uint8_t *)&t8, (void *)(gm_snenkhfev166s));
                GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(2));
                gm_b16_8 t9;
                GM_ST(void *, (uint8_t *)&t9, (void *)(gm_sl3q52ep6aa53));
                GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(1));
                gm_b16_8 t10;
                GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sp7ec3ksfdilk));
                GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(4));
                gm_tfeab279c16rr t11;
                GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t8);
                GM_ST(gm_b16_8, ((uint8_t *)&t11 + 16), t9);
                GM_ST(gm_b16_8, ((uint8_t *)&t11 + 32), t10);
                uint8_t t12 = 0;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t11) + 0, ((uint8_t *)&t7))) t12 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t11) + 16, ((uint8_t *)&t7))) t12 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t11) + 32, ((uint8_t *)&t7))) t12 = 1;
                uint8_t t13 = (uint8_t)(t12);
                gm_l2 = t13;
            }
            uint8_t t14 = gm_l2;
            if (t14) {
                uint8_t t15 = 0;
                ((struct gm_fr_is_subdir_sjdvkdc *)((&F.h)->up))->ret = ((uint8_t)0);
                gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = t15;
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 269, 5);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_hex_digit_q8s6utq(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_hex_digit_q8s6utq F;
    uint8_t gm_l0; /* c */
    uint8_t gm_l1; /* <tmp> */
    uint8_t gm_l2; /* <tmp> */
    uint8_t gm_l3; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 31u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t t2 = gm_l0;
    gm_l1 = t2;
    uint8_t t3 = gm_l1;
    uint8_t t4 = (((uint8_t)48ULL) <= t3);
    if (t4) {
        uint8_t t5 = gm_l1;
        uint8_t t6 = (t5 <= ((uint8_t)57ULL));
        gm_l6 = t6;
    } else {
        gm_l6 = ((uint8_t)0);
    }
    uint8_t t7 = gm_l6;
    if (t7) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint8_t t8 = gm_l0;
        gm_l2 = t8;
        uint8_t t9 = gm_l2;
        uint8_t t10 = (((uint8_t)97ULL) <= t9);
        if (t10) {
            uint8_t t11 = gm_l2;
            uint8_t t12 = (t11 <= ((uint8_t)102ULL));
            gm_l7 = t12;
        } else {
            gm_l7 = ((uint8_t)0);
        }
        uint8_t t13 = gm_l7;
        gm_l5 = t13;
    }
    uint8_t t14 = gm_l5;
    if (t14) {
        gm_l4 = ((uint8_t)1);
    } else {
        uint8_t t15 = gm_l0;
        gm_l3 = t15;
        uint8_t t16 = gm_l3;
        uint8_t t17 = (((uint8_t)65ULL) <= t16);
        if (t17) {
            uint8_t t18 = gm_l3;
            uint8_t t19 = (t18 <= ((uint8_t)70ULL));
            gm_l8 = t19;
        } else {
            gm_l8 = ((uint8_t)0);
        }
        uint8_t t20 = gm_l8;
        gm_l4 = t20;
    }
    uint8_t t21 = gm_l4;
    F.ret = t21;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_identifier_kvlcjjo(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_identifier_kvlcjjo F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint8_t gm_l3; /* d */
    GM_STACK_CHECK(&F, 148u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t9 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t10, gm_srcg0ns322676oc, 152, 34);
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t9) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint8_t t12 = gm_f_is_ident_start_rjefpfm(t11);
    uint8_t t13 = (uint8_t)!t12;
    if (t13) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t14 = gm_l0;
    gm_l1 = t14;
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
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t20 = gm_l2;
                {
                    {
                        uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t20 * 1));
                        gm_l3 = t21;
                        uint8_t t22 = gm_l3;
                        uint8_t t23 = gm_f_is_ident_cont_317fpdb(t22);
                        uint8_t t24 = (uint8_t)!t23;
                        if (t24) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 153, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t25 = gm_l2;
            uint64_t t26 = (uint64_t)((uint64_t)t25 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t26;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_is_space_or_control_3uo6i3o(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_subdir_sjdvkdc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_subdir_sjdvkdc F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* <tmp> */
    GM_STACK_CHECK(&F, 126u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t4 = ((t3 == ((uint64_t)0ULL)));
    if (t4) {
        gm_l2 = ((uint8_t)1);
    } else {
        gm_b16_8 t5 = gm_l0;
        gm_b16_8 t6;
        GM_ST(void *, (uint8_t *)&t6, (void *)(gm_st3ja0nqi37bv));
        GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(1));
        uint8_t t7 = gm_f_starts_with_6vvt01e(t5, t6);
        gm_l2 = t7;
    }
    uint8_t t8 = gm_l2;
    if (t8) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t9 = gm_l0;
    gm_l1 = t9;
    {
        gm_node wn10 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl5aqi4imlms, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t13 = gm_l1;
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(gm_st3ja0nqi37bv));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(1));
        gm_b0_1 t15 = gm_f_split_obtinjv_s7d377q((void *)NULL, (&wn10), NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_ll12;
        }
    }
    goto gm_ls16;
gm_ll12:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we11; }
    goto gm_lad;
gm_ls16:;
gm_lb1:;
we11:;
    F.ret = ((uint8_t)1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_subdir_sjdvkdc_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_subdir_sjdvkdc F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* <tmp> */
    GM_STACK_CHECK(&F, 126u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t4 = ((t3 == ((uint64_t)0ULL)));
    if (t4) {
        gm_l2 = ((uint8_t)1);
    } else {
        gm_b16_8 t5 = gm_l0;
        gm_b16_8 t6;
        GM_ST(void *, (uint8_t *)&t6, (void *)(gm_st3ja0nqi37bv));
        GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(1));
        uint8_t t7 = gm_f_starts_with_6vvt01e(t5, t6);
        gm_l2 = t7;
    }
    uint8_t t8 = gm_l2;
    if (t8) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t9 = gm_l0;
    gm_l1 = t9;
    {
        gm_node wn10 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl5aqi4imlms, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t13 = gm_l1;
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(gm_st3ja0nqi37bv));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(1));
        gm_b0_1 t15 = gm_f_split_obtinjv_s7d377q((void *)NULL, (&wn10), NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_ll12;
        }
    }
    goto gm_ls16;
gm_ll12:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we11; }
    goto gm_lad;
gm_ls16:;
gm_lb1:;
we11:;
    F.ret = ((uint8_t)1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lint_rule_o3ccae1(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lint_rule_o3ccae1 F;
    gm_b16_8 gm_l0; /* name */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 346u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toa5kh9gm9738 gm_l5;
    void * t7 = (void *)((uint8_t *)gm_c6anb1t9mbm);
    uint64_t t8 = ((uintptr_t)((uint64_t)33ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t7 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    gm_l1 = t9;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l2;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t13 = gm_l2;
                    void * t14 = GM_LD(void *, ((uint8_t *)&gm_l1));
                    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t16 = gm_l2;
                    gm_tk9n3vlila9qg t17 = GM_LD(gm_tk9n3vlila9qg, (((uint8_t *)t14) + (uintptr_t)t16 * 40));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l5 + 0), t13);
                    GM_ST(gm_tk9n3vlila9qg, ((uint8_t *)&gm_l5 + 8), t17);
                }
                {
                    {
                        uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                        gm_l3 = t18;
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l5) + 8), 40);
                        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                        gm_b16_8 t20 = gm_l0;
                        uint8_t t21 = (gm_eq0iqiubfm7e(((uint8_t *)&t19), ((uint8_t *)&t20)));
                        if (t21) {
                            uint64_t t22 = gm_l3;
                            gm_tf5srh4mp4b3i t23;
                            GM_ST(uint8_t, (uint8_t *)&t23 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t23 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t23 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t23), t22);
                            ((uint8_t *)&t23)[8] = 1;
                            F.ret = t23;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 388, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l2;
            uint64_t t25 = (uint64_t)((uint64_t)t24 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t25;
        }
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t26;
    memset(&t26, 0, sizeof t26);
    F.ret = t26;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_lower_ascii_uggh3ca(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lower_ascii_uggh3ca F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* out */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    uint8_t gm_l5; /* c */
    GM_STACK_CHECK(&F, 302u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l6;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b16_8 t8 = gm_f_make_2ip78bj((void *)NULL, cx, NULL, t7, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kt9q4ej0ohh)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t8;
    gm_b16_8 t9 = gm_l0;
    gm_l2 = t9;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l3;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l3;
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t16 = gm_l3;
                uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
                gm_tf5srh4mp4b3i t18;
                GM_ST(uint8_t, (uint8_t *)&t18 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t18 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t18 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t18 + 0), t13);
                GM_ST(uint8_t, ((uint8_t *)&t18 + 8), t17);
                gm_l6 = t18;
                {
                    {
                        uint64_t t19 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t19;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 8));
                        gm_l5 = t20;
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t23 = gm_l4;
                        if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcg0ns322676oc, 258, 32);
                        uint8_t t24 = gm_l5;
                        uint8_t t25 = gm_f_to_lower_0fu6efk(t24);
                        GM_ST(uint8_t, (((uint8_t *)t21) + (uintptr_t)t23 * 1), t25);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 258, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t26 = gm_l3;
            uint64_t t27 = (uint64_t)((uint64_t)t26 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t27;
        }
    }
gm_lb1:;
    gm_b16_8 t28 = gm_l1;
    gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
    F.ret = t29;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_lower_ascii_uggh3ca_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lower_ascii_uggh3ca F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* out */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    uint8_t gm_l5; /* c */
    GM_STACK_CHECK(&F, 302u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l6;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b16_8 t8 = gm_f_make_2ip78bj_sso7d0d((void *)NULL, cx, NULL, t7, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kt9q4ej0ohh)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t8;
    gm_b16_8 t9 = gm_l0;
    gm_l2 = t9;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l3;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l3;
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t16 = gm_l3;
                uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
                gm_tf5srh4mp4b3i t18;
                GM_ST(uint8_t, (uint8_t *)&t18 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t18 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t18 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t18 + 0), t13);
                GM_ST(uint8_t, ((uint8_t *)&t18 + 8), t17);
                gm_l6 = t18;
                {
                    {
                        uint64_t t19 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t19;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 8));
                        gm_l5 = t20;
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t23 = gm_l4;
                        if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcg0ns322676oc, 258, 32);
                        uint8_t t24 = gm_l5;
                        uint8_t t25 = gm_f_to_lower_0fu6efk(t24);
                        GM_ST(uint8_t, (((uint8_t *)t21) + (uintptr_t)t23 * 1), t25);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 258, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t26 = gm_l3;
            uint64_t t27 = (uint64_t)((uint64_t)t26 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t27;
        }
    }
gm_lb1:;
    gm_b16_8 t28 = gm_l1;
    gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
    F.ret = t29;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_mfail_uqq7o7g(void *gm_out, uint64_t a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf1bjg81u0glv gm_f_mfail_uqq7o7g_c(uint64_t a0, gm_b16_8 a1) { gm_tf1bjg81u0glv gm_r; gm_f_mfail_uqq7o7g(&gm_r, a0, a1); return gm_r; }
__attribute__((aligned(4))) void gm_f_name_problem_6r4mp11(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_name_problem_6r4mp11 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* what */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_b16_8 gm_l4; /* k */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* k */
    GM_STACK_CHECK(&F, 1198u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    gm_b16_8 t12 = gm_l0;
    uint8_t t13 = gm_f_is_identifier_kvlcjjo(t12);
    uint8_t t14 = (uint8_t)!t13;
    if (t14) {
        gm_b16_8 t15 = gm_l1;
        gm_b16_8 t16 = gm_l0;
        gm_t6j6smj7qoctu t17;
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
        gm_b16_8 t18 = gm_f_format_rp4le08((void *)NULL, cx, NULL, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t19);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    gm_b16_8 t20 = gm_l0;
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(gm_sfdbfrv46lihd));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(1));
    uint8_t t22 = (gm_eq0iqiubfm7e(((uint8_t *)&t20), ((uint8_t *)&t21)));
    if (t22) {
        gm_b16_8 t23 = gm_l1;
        gm_tnpifv20irnph t24;
        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t23);
        gm_b16_8 t25 = gm_f_format_i3a6tth((void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t26);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    void * t27 = (void *)((uint8_t *)gm_cka4oohkshv);
    uint64_t t28 = ((uintptr_t)((uint64_t)32ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t29;
    GM_ST(void *, (uint8_t *)&t29, (void *)(((uint8_t *)t27 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(t28));
    gm_l2 = t29;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l3;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t35 = gm_l3;
                {
                    {
                        gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)t33) + (uintptr_t)t35 * 16));
                        gm_l4 = t36;
                        gm_b16_8 t37 = gm_l4;
                        gm_b16_8 t38 = gm_l0;
                        uint8_t t39 = (gm_eq0iqiubfm7e(((uint8_t *)&t37), ((uint8_t *)&t38)));
                        if (t39) {
                            gm_b16_8 t40 = gm_l1;
                            gm_b16_8 t41 = gm_l0;
                            gm_t6j6smj7qoctu t42;
                            GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t40);
                            GM_ST(gm_b16_8, ((uint8_t *)&t42 + 16), t41);
                            gm_b16_8 t43 = gm_f_format_usjmuj4((void *)NULL, cx, NULL, &t42);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t44);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 170, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t45 = gm_l3;
            uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t46;
        }
    }
gm_lb1:;
    void * t47 = (void *)((uint8_t *)gm_cev3sfhfj2p);
    uint64_t t48 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t49;
    GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t47 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
    gm_l5 = t49;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t50 = gm_l6;
            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t52 = (t50 < t51);
            if (!t52) {
                goto gm_lb6;
            }
            {
                void * t53 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t55 = gm_l6;
                {
                    {
                        gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)t53) + (uintptr_t)t55 * 16));
                        gm_l7 = t56;
                        gm_b16_8 t57 = gm_l7;
                        gm_b16_8 t58 = gm_l0;
                        uint8_t t59 = (gm_eq0iqiubfm7e(((uint8_t *)&t57), ((uint8_t *)&t58)));
                        if (t59) {
                            gm_b16_8 t60 = gm_l1;
                            gm_b16_8 t61 = gm_l0;
                            gm_t6j6smj7qoctu t62;
                            GM_ST(gm_b16_8, ((uint8_t *)&t62 + 0), t60);
                            GM_ST(gm_b16_8, ((uint8_t *)&t62 + 16), t61);
                            gm_b16_8 t63 = gm_f_format_usjmuj4((void *)NULL, cx, NULL, &t62);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t64);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 173, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t65 = gm_l6;
            uint64_t t66 = (uint64_t)((uint64_t)t65 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t66;
        }
    }
gm_lb6:;
    gm_b16_8 t67 = gm_l0;
    uint8_t t68 = gm_f_is_reserved_type_name_tuq4qsj(t67);
    if (t68) {
        gm_l8 = ((uint8_t)1);
    } else {
        gm_b16_8 t69 = gm_l0;
        gm_b16_8 t70;
        GM_ST(void *, (uint8_t *)&t70, (void *)(gm_s0iqiubfm7e7e));
        GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(6));
        gm_b16_8 t71;
        GM_ST(void *, (uint8_t *)&t71, (void *)(gm_s47llp68ptjgu));
        GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(7));
        gm_b16_8 t72;
        GM_ST(void *, (uint8_t *)&t72, (void *)(gm_sflee3fpg0btv));
        GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(4));
        gm_tfeab279c16rr t73;
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 0), t70);
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 16), t71);
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 32), t72);
        uint8_t t74 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t73) + 0, ((uint8_t *)&t69))) t74 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t73) + 16, ((uint8_t *)&t69))) t74 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t73) + 32, ((uint8_t *)&t69))) t74 = 1;
        uint8_t t75 = (uint8_t)(t74);
        gm_l8 = t75;
    }
    uint8_t t76 = gm_l8;
    if (t76) {
        gm_b16_8 t77 = gm_l1;
        gm_b16_8 t78 = gm_l0;
        gm_t6j6smj7qoctu t79;
        GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t77);
        GM_ST(gm_b16_8, ((uint8_t *)&t79 + 16), t78);
        gm_b16_8 t80 = gm_f_format_mvlqlcp((void *)NULL, cx, NULL, &t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&t80));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t81);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    {
        gm_b16_8 t82 = gm_l0;
        gm_b16_8 t83;
        GM_ST(void *, (uint8_t *)&t83, (void *)(gm_s8sv6qdepk5ba));
        GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(3));
        gm_b16_8 t84;
        GM_ST(void *, (uint8_t *)&t84, (void *)(gm_st3p5nb1e6cc8));
        GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(4));
        gm_t6j6smj7qoctu t85;
        GM_ST(gm_b16_8, ((uint8_t *)&t85 + 0), t83);
        GM_ST(gm_b16_8, ((uint8_t *)&t85 + 16), t84);
        uint8_t t86 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t85) + 0, ((uint8_t *)&t82))) t86 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t85) + 16, ((uint8_t *)&t82))) t86 = 1;
        uint8_t t87 = (uint8_t)(t86);
        if (t87) {
            gm_b16_8 t88 = gm_l1;
            gm_b16_8 t89 = gm_l0;
            gm_t6j6smj7qoctu t90;
            GM_ST(gm_b16_8, ((uint8_t *)&t90 + 0), t88);
            GM_ST(gm_b16_8, ((uint8_t *)&t90 + 16), t89);
            gm_b16_8 t91 = gm_f_format_gs0k8gk((void *)NULL, cx, NULL, &t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)&t91));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t92);
            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
            goto gm_fdone;
        }
    }
    {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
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
__attribute__((aligned(4))) void gm_f_name_problem_6r4mp11_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_name_problem_6r4mp11 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* what */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_b16_8 gm_l4; /* k */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* k */
    GM_STACK_CHECK(&F, 1198u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    gm_b16_8 t12 = gm_l0;
    uint8_t t13 = gm_f_is_identifier_kvlcjjo(t12);
    uint8_t t14 = (uint8_t)!t13;
    if (t14) {
        gm_b16_8 t15 = gm_l1;
        gm_b16_8 t16 = gm_l0;
        gm_t6j6smj7qoctu t17;
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
        gm_b16_8 t18 = gm_f_format_rp4le08_sso7d0d((void *)NULL, cx, NULL, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t19);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    gm_b16_8 t20 = gm_l0;
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(gm_sfdbfrv46lihd));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(1));
    uint8_t t22 = (gm_eq0iqiubfm7e(((uint8_t *)&t20), ((uint8_t *)&t21)));
    if (t22) {
        gm_b16_8 t23 = gm_l1;
        gm_tnpifv20irnph t24;
        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t23);
        gm_b16_8 t25 = gm_f_format_i3a6tth_sso7d0d((void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t26);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    void * t27 = (void *)((uint8_t *)gm_cka4oohkshv);
    uint64_t t28 = ((uintptr_t)((uint64_t)32ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t29;
    GM_ST(void *, (uint8_t *)&t29, (void *)(((uint8_t *)t27 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(t28));
    gm_l2 = t29;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l3;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t35 = gm_l3;
                {
                    {
                        gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)t33) + (uintptr_t)t35 * 16));
                        gm_l4 = t36;
                        gm_b16_8 t37 = gm_l4;
                        gm_b16_8 t38 = gm_l0;
                        uint8_t t39 = (gm_eq0iqiubfm7e(((uint8_t *)&t37), ((uint8_t *)&t38)));
                        if (t39) {
                            gm_b16_8 t40 = gm_l1;
                            gm_b16_8 t41 = gm_l0;
                            gm_t6j6smj7qoctu t42;
                            GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t40);
                            GM_ST(gm_b16_8, ((uint8_t *)&t42 + 16), t41);
                            gm_b16_8 t43 = gm_f_format_usjmuj4_sso7d0d((void *)NULL, cx, NULL, &t42);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t44);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 170, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t45 = gm_l3;
            uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t46;
        }
    }
gm_lb1:;
    void * t47 = (void *)((uint8_t *)gm_cev3sfhfj2p);
    uint64_t t48 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t49;
    GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t47 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
    gm_l5 = t49;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t50 = gm_l6;
            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t52 = (t50 < t51);
            if (!t52) {
                goto gm_lb6;
            }
            {
                void * t53 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t55 = gm_l6;
                {
                    {
                        gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)t53) + (uintptr_t)t55 * 16));
                        gm_l7 = t56;
                        gm_b16_8 t57 = gm_l7;
                        gm_b16_8 t58 = gm_l0;
                        uint8_t t59 = (gm_eq0iqiubfm7e(((uint8_t *)&t57), ((uint8_t *)&t58)));
                        if (t59) {
                            gm_b16_8 t60 = gm_l1;
                            gm_b16_8 t61 = gm_l0;
                            gm_t6j6smj7qoctu t62;
                            GM_ST(gm_b16_8, ((uint8_t *)&t62 + 0), t60);
                            GM_ST(gm_b16_8, ((uint8_t *)&t62 + 16), t61);
                            gm_b16_8 t63 = gm_f_format_usjmuj4_sso7d0d((void *)NULL, cx, NULL, &t62);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t64);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 173, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t65 = gm_l6;
            uint64_t t66 = (uint64_t)((uint64_t)t65 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t66;
        }
    }
gm_lb6:;
    gm_b16_8 t67 = gm_l0;
    uint8_t t68 = gm_f_is_reserved_type_name_tuq4qsj(t67);
    if (t68) {
        gm_l8 = ((uint8_t)1);
    } else {
        gm_b16_8 t69 = gm_l0;
        gm_b16_8 t70;
        GM_ST(void *, (uint8_t *)&t70, (void *)(gm_s0iqiubfm7e7e));
        GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(6));
        gm_b16_8 t71;
        GM_ST(void *, (uint8_t *)&t71, (void *)(gm_s47llp68ptjgu));
        GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(7));
        gm_b16_8 t72;
        GM_ST(void *, (uint8_t *)&t72, (void *)(gm_sflee3fpg0btv));
        GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(4));
        gm_tfeab279c16rr t73;
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 0), t70);
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 16), t71);
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 32), t72);
        uint8_t t74 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t73) + 0, ((uint8_t *)&t69))) t74 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t73) + 16, ((uint8_t *)&t69))) t74 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t73) + 32, ((uint8_t *)&t69))) t74 = 1;
        uint8_t t75 = (uint8_t)(t74);
        gm_l8 = t75;
    }
    uint8_t t76 = gm_l8;
    if (t76) {
        gm_b16_8 t77 = gm_l1;
        gm_b16_8 t78 = gm_l0;
        gm_t6j6smj7qoctu t79;
        GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t77);
        GM_ST(gm_b16_8, ((uint8_t *)&t79 + 16), t78);
        gm_b16_8 t80 = gm_f_format_mvlqlcp_sso7d0d((void *)NULL, cx, NULL, &t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&t80));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t81);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    {
        gm_b16_8 t82 = gm_l0;
        gm_b16_8 t83;
        GM_ST(void *, (uint8_t *)&t83, (void *)(gm_s8sv6qdepk5ba));
        GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(3));
        gm_b16_8 t84;
        GM_ST(void *, (uint8_t *)&t84, (void *)(gm_st3p5nb1e6cc8));
        GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(4));
        gm_t6j6smj7qoctu t85;
        GM_ST(gm_b16_8, ((uint8_t *)&t85 + 0), t83);
        GM_ST(gm_b16_8, ((uint8_t *)&t85 + 16), t84);
        uint8_t t86 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t85) + 0, ((uint8_t *)&t82))) t86 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t85) + 16, ((uint8_t *)&t82))) t86 = 1;
        uint8_t t87 = (uint8_t)(t86);
        if (t87) {
            gm_b16_8 t88 = gm_l1;
            gm_b16_8 t89 = gm_l0;
            gm_t6j6smj7qoctu t90;
            GM_ST(gm_b16_8, ((uint8_t *)&t90 + 0), t88);
            GM_ST(gm_b16_8, ((uint8_t *)&t90 + 16), t89);
            gm_b16_8 t91 = gm_f_format_gs0k8gk_sso7d0d((void *)NULL, cx, NULL, &t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)&t91));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t92);
            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
            goto gm_fdone;
        }
    }
    {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_normalize_url_faghdja(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_normalize_url_faghdja F;
    gm_b16_8 gm_l0; /* url */
    gm_b16_8 gm_l1; /* u */
    GM_STACK_CHECK_SHALLOW(&F, 427u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t8 = gm_l0;
    gm_b16_8 t9 = gm_f_trim_ascii_c9j36d1(t8);
    gm_l1 = t9;
    {
        for (;;) {
            gm_b16_8 t10 = gm_l1;
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_st3ja0nqi37bv));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(1));
            uint8_t t12 = gm_f_ends_with_biriu5l(t10, t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t x18 = t15;
                uint64_t r16 = (uint64_t)(x18 - ((uint64_t)1ULL)); bool o17 = r16 > x18;
                if (o17) gm_trap("integer overflow in `-`", gm_srcg0ns322676oc, 238, 39);
                uint64_t t19 = r16;
                uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t21 = (uintptr_t)t19;
                if (t20 > t21 || t21 > (uintptr_t)t14) gm_trap_slice(t20, t21, t14, gm_srcg0ns322676oc, 238, 34);
                uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t13 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                gm_l1 = t23;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_b16_8 t24 = gm_l1;
    gm_b16_8 t25;
    GM_ST(void *, (uint8_t *)&t25, (void *)(gm_sp7ec3ksfdilk));
    GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(4));
    uint8_t t26 = gm_f_ends_with_biriu5l(t24, t25);
    if (t26) {
        void * t27 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t x32 = t29;
        uint64_t r30 = (uint64_t)(x32 - ((uint64_t)4ULL)); bool o31 = r30 > x32;
        if (o31) gm_trap("integer overflow in `-`", gm_srcg0ns322676oc, 240, 18);
        uint64_t t33 = r30;
        uint64_t t34 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t35 = (uintptr_t)t33;
        if (t34 > t35 || t35 > (uintptr_t)t28) gm_trap_slice(t34, t35, t28, gm_srcg0ns322676oc, 240, 13);
        uint64_t t36 = ((uintptr_t)t33) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t27 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
        gm_l1 = t37;
        {
            for (;;) {
                gm_b16_8 t38 = gm_l1;
                gm_b16_8 t39;
                GM_ST(void *, (uint8_t *)&t39, (void *)(gm_st3ja0nqi37bv));
                GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(1));
                uint8_t t40 = gm_f_ends_with_biriu5l(t38, t39);
                if (!t40) {
                    goto gm_lb4;
                }
                {
                    void * t41 = GM_LD(void *, ((uint8_t *)&gm_l1));
                    uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t x46 = t43;
                    uint64_t r44 = (uint64_t)(x46 - ((uint64_t)1ULL)); bool o45 = r44 > x46;
                    if (o45) gm_trap("integer overflow in `-`", gm_srcg0ns322676oc, 241, 43);
                    uint64_t t47 = r44;
                    uint64_t t48 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t49 = (uintptr_t)t47;
                    if (t48 > t49 || t49 > (uintptr_t)t42) gm_trap_slice(t48, t49, t42, gm_srcg0ns322676oc, 241, 38);
                    uint64_t t50 = ((uintptr_t)t47) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t51;
                    GM_ST(void *, (uint8_t *)&t51, (void *)(((uint8_t *)t41 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(t50));
                    gm_l1 = t51;
                }
gm_lb6:;
            }
        }
gm_lb4:;
    }
    gm_b16_8 t52 = gm_l1;
    F.ret = t52;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_overlay_pjf5fej(void *gm_out, const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_overlay_pjf5fej F;
    GM_STACK_CHECK_SHALLOW(&F, 312u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_taari1s0m51a7 gm_l2;
    gm_tqs5p4n2tq19v gm_l3;
    gm_th2lqbo77pvsc gm_l4;
    gm_th2lqbo77pvsc gm_l5;
    gm_th2lqbo77pvsc gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    gm_th2lqbo77pvsc gm_l8;
    gm_th2lqbo77pvsc gm_l9;
    uint8_t t2 = (uint8_t)((((uint8_t *)a1))[1] != 0);
    if (t2) {
        gm_taari1s0m51a7 t3 = GM_LD(gm_taari1s0m51a7, ((uint8_t *)a1));
        gm_l2 = t3;
    } else {
        gm_taari1s0m51a7 t4 = GM_LD(gm_taari1s0m51a7, ((uint8_t *)a0));
        gm_l2 = t4;
    }
    {
        gm_taari1s0m51a7 t5 = gm_l2;
        uint8_t t6 = (uint8_t)(((((uint8_t *)a1) + 2))[1] != 0);
        if (t6) {
            gm_tqs5p4n2tq19v t7 = GM_LD(gm_tqs5p4n2tq19v, (((uint8_t *)a1) + 2));
            gm_l3 = t7;
        } else {
            gm_tqs5p4n2tq19v t8 = GM_LD(gm_tqs5p4n2tq19v, (((uint8_t *)a0) + 2));
            gm_l3 = t8;
        }
        gm_tqs5p4n2tq19v t9 = gm_l3;
        uint8_t t10 = (uint8_t)(((((uint8_t *)a1) + 8))[16] != 0);
        if (t10) {
            memmove(((uint8_t *)&gm_l4), (((uint8_t *)a1) + 8), 24);
        } else {
            memmove(((uint8_t *)&gm_l4), (((uint8_t *)a0) + 8), 24);
        }
        uint8_t t11 = (uint8_t)(((((uint8_t *)a1) + 32))[16] != 0);
        gm_th2lqbo77pvsc t12 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l4));
        if (t11) {
            memmove(((uint8_t *)&gm_l5), (((uint8_t *)a1) + 32), 24);
        } else {
            memmove(((uint8_t *)&gm_l5), (((uint8_t *)a0) + 32), 24);
        }
        uint8_t t13 = (uint8_t)(((((uint8_t *)a1) + 56))[16] != 0);
        gm_th2lqbo77pvsc t14 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l5));
        if (t13) {
            memmove(((uint8_t *)&gm_l6), (((uint8_t *)a1) + 56), 24);
        } else {
            memmove(((uint8_t *)&gm_l6), (((uint8_t *)a0) + 56), 24);
        }
        uint8_t t15 = (uint8_t)(((((uint8_t *)a1) + 80))[16] != 0);
        gm_th2lqbo77pvsc t16 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l6));
        if (t15) {
            memmove(((uint8_t *)&gm_l7), (((uint8_t *)a1) + 80), 24);
        } else {
            memmove(((uint8_t *)&gm_l7), (((uint8_t *)a0) + 80), 24);
        }
        uint8_t t17 = (uint8_t)(((((uint8_t *)a1) + 104))[16] != 0);
        gm_th2lqbo77pvsc t18 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l7));
        if (t17) {
            memmove(((uint8_t *)&gm_l8), (((uint8_t *)a1) + 104), 24);
        } else {
            memmove(((uint8_t *)&gm_l8), (((uint8_t *)a0) + 104), 24);
        }
        uint8_t t19 = (uint8_t)(((((uint8_t *)a1) + 128))[16] != 0);
        gm_th2lqbo77pvsc t20 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l8));
        if (t19) {
            memmove(((uint8_t *)&gm_l9), (((uint8_t *)a1) + 128), 24);
        } else {
            memmove(((uint8_t *)&gm_l9), (((uint8_t *)a0) + 128), 24);
        }
        gm_th2lqbo77pvsc t21 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l9));
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 4, 0);
        GM_ST(gm_taari1s0m51a7, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 0), t5);
        GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 2), t9);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 8), t12);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 32), t14);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 56), t16);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 80), t18);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 104), t20);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 128), t21);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_ti0g3bmheuq9o gm_f_overlay_pjf5fej_c(gm_ti0g3bmheuq9o a0, gm_ti0g3bmheuq9o a1) { gm_ti0g3bmheuq9o gm_r; gm_f_overlay_pjf5fej(&gm_r, &a0, &a1); return gm_r; }
__attribute__((aligned(4))) void gm_f_parse_build_c2teosa(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_parse_build_c2teosa F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l1; /* t */
    gm_b16_8 gm_l2; /* what */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l7; /* line */
    gm_b16_8 gm_l8; /* k */
    uint8_t gm_l9; /* known */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l12; /* x */
    gm_b16_8 gm_l13; /* s */
    uint8_t gm_l14; /* v */
    gm_b16_8 gm_l15; /* l */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_b16_8 gm_l18; /* p */
    gm_b16_8 gm_l19; /* l */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    gm_b16_8 gm_l22; /* n */
    uint8_t gm_l23; /* bad */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint8_t gm_l26; /* c */
    GM_STACK_CHECK(&F, 3357u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l27;
    gm_taari1s0m51a7 gm_l28;
    gm_tptmds653bni0 gm_l29;
    gm_tptmds653bni0 gm_l30;
    gm_tptmds653bni0 gm_l31;
    gm_tptmds653bni0 gm_l32;
    uint8_t gm_l33;
    uint8_t gm_l34;
    {
        gm_taari1s0m51a7 t50;
        memset(&t50, 0, sizeof t50);
        gm_tqs5p4n2tq19v t51;
        memset(&t51, 0, sizeof t51);
        gm_th2lqbo77pvsc t52;
        memset(&t52, 0, sizeof t52);
        gm_th2lqbo77pvsc t53;
        memset(&t53, 0, sizeof t53);
        gm_th2lqbo77pvsc t54;
        memset(&t54, 0, sizeof t54);
        gm_th2lqbo77pvsc t55;
        memset(&t55, 0, sizeof t55);
        gm_th2lqbo77pvsc t56;
        memset(&t56, 0, sizeof t56);
        gm_th2lqbo77pvsc t57;
        memset(&t57, 0, sizeof t57);
        GM_ST(uint32_t, (uint8_t *)&F.l3 + 4, 0);
        GM_ST(gm_taari1s0m51a7, ((uint8_t *)&F.l3 + 0), t50);
        GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&F.l3 + 2), t51);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 8), t52);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 32), t53);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 56), t54);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 80), t55);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 104), t56);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 128), t57);
        gm_b16_8 t58 = gm_l1;
        gm_l4 = t58;
        gm_l5 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t59 = gm_l5;
                    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t61 = (t59 < t60);
                    if (!t61) {
                        goto gm_lb1;
                    }
                    {
                        {
                            void * t62 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t64 = gm_l5;
                            {
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t62) + (uintptr_t)t64 * 64), 64);
                                            gm_b16_8 t65 = gm_l0;
                                            uint64_t t66 = gm_f_line_of_c75gu2o(t65, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l6)));
                                            gm_l7 = t66;
                                            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                                            gm_l8 = t67;
                                            gm_l9 = ((uint8_t)0);
                                            void * t68 = (void *)((uint8_t *)gm_cfcggcra0bi);
                                            uint64_t t69 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
                                            gm_b16_8 t70;
                                            GM_ST(void *, (uint8_t *)&t70, (void *)(((uint8_t *)t68 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                            GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(t69));
                                            gm_l10 = t70;
                                            gm_l11 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t71 = gm_l11;
                                                    uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                    uint8_t t73 = (t71 < t72);
                                                    if (!t73) {
                                                        goto gm_lb6;
                                                    }
                                                    {
                                                        void * t74 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                        uint64_t t76 = gm_l11;
                                                        {
                                                            {
                                                                gm_b16_8 t77 = GM_LD(gm_b16_8, (((uint8_t *)t74) + (uintptr_t)t76 * 16));
                                                                gm_l12 = t77;
                                                                gm_b16_8 t78 = gm_l12;
                                                                gm_b16_8 t79 = gm_l8;
                                                                uint8_t t80 = (gm_eq0iqiubfm7e(((uint8_t *)&t78), ((uint8_t *)&t79)));
                                                                if (t80) {
                                                                    gm_l9 = ((uint8_t)1);
                                                                }
                                                                goto gm_lb9;
                                                            }
gm_lb10:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 428, 9);
                                                        }
gm_lb9:;
                                                    }
gm_lb8:;
                                                    uint64_t t81 = gm_l11;
                                                    uint64_t t82 = (uint64_t)((uint64_t)t81 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l11 = t82;
                                                }
                                            }
gm_lb6:;
                                            uint8_t t83 = gm_l9;
                                            uint8_t t84 = (uint8_t)!t83;
                                            if (t84) {
                                                uint64_t t85 = gm_l7;
                                                gm_b16_8 t86 = gm_l2;
                                                gm_b16_8 t87 = gm_l8;
                                                void * t88 = (void *)((uint8_t *)gm_cfcggcra0bi);
                                                uint64_t t89 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                gm_b16_8 t90;
                                                GM_ST(void *, (uint8_t *)&t90, (void *)(((uint8_t *)t88 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                                GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(t89));
                                                gm_b16_8 t91;
                                                GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sg5gdnrith2i6));
                                                GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(2));
                                                gm_b16_8 t92 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t90, t91);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tfeab279c16rr t93;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t86);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 16), t87);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 32), t92);
                                                gm_b16_8 t94 = gm_f_format_23qvjoj((void *)NULL, cx, NULL, &t93);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&t94));
                                                gm_tf1bjg81u0glv t96;
                                                gm_f_mfail_uqq7o7g((void *)&t96, t85, t95);
                                                memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t96);
                                                goto gm_fdone;
                                            }
                                            {
                                                {
                                                    {
                                                        gm_b16_8 t97 = gm_l8;
                                                        gm_b16_8 t98;
                                                        GM_ST(void *, (uint8_t *)&t98, (void *)(gm_sgdafdv2n5c25));
                                                        GM_ST(uintptr_t, (uint8_t *)&t98 + 8, (uintptr_t)(4));
                                                        uint8_t t99 = (gm_eq0iqiubfm7e(((uint8_t *)&t97), ((uint8_t *)&t98)));
                                                        if (!t99) {
                                                            goto gm_lb12;
                                                        }
                                                        {
                                                            gm_ts70rdvc2i1hf t100 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l6) + 16));
                                                            gm_f_as_string_ueek2kh((void *)&gm_l27, &t100);
                                                        }
                                                        uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l27))[16] != 0);
                                                        if (t101) {
                                                            gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                                            gm_l13 = t102;
                                                        } else {
                                                            uint64_t t103 = gm_l7;
                                                            gm_b16_8 t104 = gm_l2;
                                                            gm_tnpifv20irnph t105;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t104);
                                                            gm_b16_8 t106 = gm_f_format_4eslq57((void *)NULL, cx, NULL, t105);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                                                            gm_tf1bjg81u0glv t108;
                                                            gm_f_mfail_uqq7o7g((void *)&t108, t103, t107);
                                                            memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                            ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t108);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            {
                                                                gm_b16_8 t109 = gm_l13;
                                                                gm_b16_8 t110;
                                                                GM_ST(void *, (uint8_t *)&t110, (void *)(gm_shl9ceh0q5tpe));
                                                                GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(5));
                                                                uint8_t t111 = (gm_eq0iqiubfm7e(((uint8_t *)&t109), ((uint8_t *)&t110)));
                                                                if (!t111) {
                                                                    goto gm_lb14;
                                                                }
                                                                gm_t9qkh0rsooc8d t112;
                                                                GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)0ULL));
                                                                gm_taari1s0m51a7 t113;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t113), t112);
                                                                ((uint8_t *)&t113)[1] = 1;
                                                                gm_l28 = t113;
                                                                goto gm_lb13;
                                                            }
gm_lb14:;
                                                            {
                                                                gm_b16_8 t114 = gm_l13;
                                                                gm_b16_8 t115;
                                                                GM_ST(void *, (uint8_t *)&t115, (void *)(gm_s02419ud122hi));
                                                                GM_ST(uintptr_t, (uint8_t *)&t115 + 8, (uintptr_t)(7));
                                                                uint8_t t116 = (gm_eq0iqiubfm7e(((uint8_t *)&t114), ((uint8_t *)&t115)));
                                                                if (!t116) {
                                                                    goto gm_lb15;
                                                                }
                                                                gm_t9qkh0rsooc8d t117;
                                                                GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)1ULL));
                                                                gm_taari1s0m51a7 t118;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t118), t117);
                                                                ((uint8_t *)&t118)[1] = 1;
                                                                gm_l28 = t118;
                                                                goto gm_lb13;
                                                            }
gm_lb15:;
                                                            {
                                                                gm_b16_8 t119 = gm_l13;
                                                                gm_b16_8 t120;
                                                                GM_ST(void *, (uint8_t *)&t120, (void *)(gm_s6iuue4hdrbt9));
                                                                GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(4));
                                                                uint8_t t121 = (gm_eq0iqiubfm7e(((uint8_t *)&t119), ((uint8_t *)&t120)));
                                                                if (!t121) {
                                                                    goto gm_lb16;
                                                                }
                                                                gm_t9qkh0rsooc8d t122;
                                                                GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)2ULL));
                                                                gm_taari1s0m51a7 t123;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t123), t122);
                                                                ((uint8_t *)&t123)[1] = 1;
                                                                gm_l28 = t123;
                                                                goto gm_lb13;
                                                            }
gm_lb16:;
                                                            {
                                                                gm_b16_8 t124 = gm_l13;
                                                                gm_b16_8 t125;
                                                                GM_ST(void *, (uint8_t *)&t125, (void *)(gm_sl0oflhpdomi7));
                                                                GM_ST(uintptr_t, (uint8_t *)&t125 + 8, (uintptr_t)(4));
                                                                uint8_t t126 = (gm_eq0iqiubfm7e(((uint8_t *)&t124), ((uint8_t *)&t125)));
                                                                if (!t126) {
                                                                    goto gm_lb17;
                                                                }
                                                                gm_t9qkh0rsooc8d t127;
                                                                GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)3ULL));
                                                                gm_taari1s0m51a7 t128;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t128), t127);
                                                                ((uint8_t *)&t128)[1] = 1;
                                                                gm_l28 = t128;
                                                                goto gm_lb13;
                                                            }
gm_lb17:;
                                                            {
                                                                uint64_t t129 = gm_l7;
                                                                gm_b16_8 t130 = gm_l13;
                                                                gm_b16_8 t131 = gm_l2;
                                                                gm_t6j6smj7qoctu t132;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t132 + 0), t130);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t132 + 16), t131);
                                                                gm_b16_8 t133 = gm_f_format_mcrh28a((void *)NULL, cx, NULL, &t132);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)&t133));
                                                                gm_tf1bjg81u0glv t135;
                                                                gm_f_mfail_uqq7o7g((void *)&t135, t129, t134);
                                                                memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                                ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t135);
                                                                goto gm_fdone;
                                                            }
gm_lb18:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 437, 26);
                                                        }
gm_lb13:;
                                                        gm_taari1s0m51a7 t136 = gm_l28;
                                                        GM_ST(gm_taari1s0m51a7, ((uint8_t *)&F.l3), t136);
                                                        goto gm_lb11;
                                                    }
gm_lb12:;
                                                }
                                                {
                                                    {
                                                        gm_b16_8 t137 = gm_l8;
                                                        gm_b16_8 t138;
                                                        GM_ST(void *, (uint8_t *)&t138, (void *)(gm_sq6e9d3107t3s));
                                                        GM_ST(uintptr_t, (uint8_t *)&t138 + 8, (uintptr_t)(10));
                                                        uint8_t t139 = (gm_eq0iqiubfm7e(((uint8_t *)&t137), ((uint8_t *)&t138)));
                                                        if (!t139) {
                                                            goto gm_lb19;
                                                        }
                                                        {
                                                            {
                                                                uint8_t t140 = GM_LD(uint8_t, ((((uint8_t *)&F.l6) + 16) + 0));
                                                                uint8_t t141 = (uint8_t)(t140 == ((uint8_t)3ULL));
                                                                if (!t141) {
                                                                    goto gm_lb21;
                                                                }
                                                                uint8_t t142 = GM_LD(uint8_t, ((((uint8_t *)&F.l6) + 16) + 8));
                                                                gm_l14 = t142;
                                                                uint8_t t143 = gm_l14;
                                                                gm_tqs5p4n2tq19v t144;
                                                                GM_ST(uint8_t, ((uint8_t *)&t144), t143);
                                                                ((uint8_t *)&t144)[1] = 1;
                                                                GM_ST(gm_tqs5p4n2tq19v, (((uint8_t *)&F.l3) + 2), t144);
                                                                goto gm_lb20;
                                                            }
gm_lb21:;
                                                            {
                                                                uint64_t t145 = gm_l7;
                                                                gm_b16_8 t146 = gm_l2;
                                                                gm_tnpifv20irnph t147;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t147 + 0), t146);
                                                                gm_b16_8 t148 = gm_f_format_6cnv7j9((void *)NULL, cx, NULL, t147);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&t148));
                                                                gm_tf1bjg81u0glv t150;
                                                                gm_f_mfail_uqq7o7g((void *)&t150, t145, t149);
                                                                memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                                ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t150);
                                                                goto gm_fdone;
                                                            }
                                                        }
gm_lb20:;
                                                        goto gm_lb11;
                                                    }
gm_lb19:;
                                                    {
                                                        gm_b16_8 t151 = gm_l8;
                                                        gm_b16_8 t152;
                                                        GM_ST(void *, (uint8_t *)&t152, (void *)(gm_sp6f2rgoi8toe));
                                                        GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(6));
                                                        uint8_t t153 = (gm_eq0iqiubfm7e(((uint8_t *)&t151), ((uint8_t *)&t152)));
                                                        if (!t153) {
                                                            goto gm_lb22;
                                                        }
                                                        {
                                                            gm_b16_8 t154 = gm_l0;
                                                            gm_b16_8 t155 = gm_l2;
                                                            gm_tep2d78qpo8mq t156 = GM_LD(gm_tep2d78qpo8mq, ((uint8_t *)&F.l6));
                                                            gm_f_build_list_f41mb8u((void *)&gm_l29, (void *)NULL, cx, NULL, t154, &t156, t155);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t157 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                                                        if (t157) {
                                                        } else {
                                                            gm_tf1bjg81u0glv t158 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l29) + 8));
                                                            memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                            ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t158);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            gm_b16_8 t159 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                                                            gm_th2lqbo77pvsc t160;
                                                            GM_ST(uint8_t, (uint8_t *)&t160 + 17, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t160 + 18, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t160 + 20, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t160), t159);
                                                            ((uint8_t *)&t160)[16] = 1;
                                                            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 8), t160);
                                                        }
                                                        goto gm_lb11;
                                                    }
gm_lb22:;
                                                    {
                                                        gm_b16_8 t161 = gm_l8;
                                                        gm_b16_8 t162;
                                                        GM_ST(void *, (uint8_t *)&t162, (void *)(gm_slfpvqm0f02j6));
                                                        GM_ST(uintptr_t, (uint8_t *)&t162 + 8, (uintptr_t)(7));
                                                        uint8_t t163 = (gm_eq0iqiubfm7e(((uint8_t *)&t161), ((uint8_t *)&t162)));
                                                        if (!t163) {
                                                            goto gm_lb23;
                                                        }
                                                        {
                                                            gm_b16_8 t164 = gm_l0;
                                                            gm_b16_8 t165 = gm_l2;
                                                            gm_tep2d78qpo8mq t166 = GM_LD(gm_tep2d78qpo8mq, ((uint8_t *)&F.l6));
                                                            gm_f_build_list_f41mb8u((void *)&gm_l30, (void *)NULL, cx, NULL, t164, &t166, t165);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t167 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                                                        if (t167) {
                                                        } else {
                                                            gm_tf1bjg81u0glv t168 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l30) + 8));
                                                            memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                            ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t168);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            gm_b16_8 t169 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l30) + 8));
                                                            gm_th2lqbo77pvsc t170;
                                                            GM_ST(uint8_t, (uint8_t *)&t170 + 17, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t170 + 18, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t170 + 20, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t170), t169);
                                                            ((uint8_t *)&t170)[16] = 1;
                                                            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 32), t170);
                                                        }
                                                        goto gm_lb11;
                                                    }
gm_lb23:;
                                                    {
                                                        {
                                                            {
                                                                gm_b16_8 t171 = gm_l8;
                                                                gm_b16_8 t172;
                                                                GM_ST(void *, (uint8_t *)&t172, (void *)(gm_srcf8l485c5uq));
                                                                GM_ST(uintptr_t, (uint8_t *)&t172 + 8, (uintptr_t)(9));
                                                                uint8_t t173 = (gm_eq0iqiubfm7e(((uint8_t *)&t171), ((uint8_t *)&t172)));
                                                                if (!t173) {
                                                                    goto gm_lb26;
                                                                }
                                                                goto gm_lb25;
                                                            }
gm_lb26:;
                                                            {
                                                                gm_b16_8 t174 = gm_l8;
                                                                gm_b16_8 t175;
                                                                GM_ST(void *, (uint8_t *)&t175, (void *)(gm_sdbqk29a3n8jm));
                                                                GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(12));
                                                                uint8_t t176 = (gm_eq0iqiubfm7e(((uint8_t *)&t174), ((uint8_t *)&t175)));
                                                                if (!t176) {
                                                                    goto gm_lb27;
                                                                }
                                                                goto gm_lb25;
                                                            }
gm_lb27:;
                                                            {
                                                                gm_b16_8 t177 = gm_l8;
                                                                gm_b16_8 t178;
                                                                GM_ST(void *, (uint8_t *)&t178, (void *)(gm_svkmjs6p8bhtg));
                                                                GM_ST(uintptr_t, (uint8_t *)&t178 + 8, (uintptr_t)(8));
                                                                uint8_t t179 = (gm_eq0iqiubfm7e(((uint8_t *)&t177), ((uint8_t *)&t178)));
                                                                if (!t179) {
                                                                    goto gm_lb28;
                                                                }
                                                                goto gm_lb25;
                                                            }
gm_lb28:;
                                                            goto gm_lb24;
                                                        }
gm_lb25:;
                                                        {
                                                            gm_b16_8 t180 = gm_l0;
                                                            gm_b16_8 t181 = gm_l2;
                                                            gm_tep2d78qpo8mq t182 = GM_LD(gm_tep2d78qpo8mq, ((uint8_t *)&F.l6));
                                                            gm_f_build_list_f41mb8u((void *)&gm_l31, (void *)NULL, cx, NULL, t180, &t182, t181);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t183 = (uint8_t)!((((uint8_t *)&gm_l31))[0] != 0);
                                                        if (t183) {
                                                        } else {
                                                            gm_tf1bjg81u0glv t184 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l31) + 8));
                                                            memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                            ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t184);
                                                            goto gm_fdone;
                                                        }
                                                        gm_b16_8 t185 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l31) + 8));
                                                        gm_l15 = t185;
                                                        gm_b16_8 t186 = gm_l15;
                                                        gm_l16 = t186;
                                                        gm_l17 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t187 = gm_l17;
                                                                uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                uint8_t t189 = (t187 < t188);
                                                                if (!t189) {
                                                                    goto gm_lb29;
                                                                }
                                                                {
                                                                    void * t190 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                    uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                    uint64_t t192 = gm_l17;
                                                                    {
                                                                        {
                                                                            gm_b16_8 t193 = GM_LD(gm_b16_8, (((uint8_t *)t190) + (uintptr_t)t192 * 16));
                                                                            gm_l18 = t193;
                                                                            uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                                            uint8_t t195 = ((t194 == ((uint64_t)0ULL)));
                                                                            if (t195) {
                                                                                uint64_t t196 = gm_l7;
                                                                                gm_b16_8 t197 = gm_l8;
                                                                                gm_b16_8 t198 = gm_l2;
                                                                                gm_t6j6smj7qoctu t199;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t199 + 0), t197);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t199 + 16), t198);
                                                                                gm_b16_8 t200 = gm_f_format_6ld92gp((void *)NULL, cx, NULL, &t199);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_b16_8 t201 = GM_LD(gm_b16_8, ((uint8_t *)&t200));
                                                                                gm_tf1bjg81u0glv t202;
                                                                                gm_f_mfail_uqq7o7g((void *)&t202, t196, t201);
                                                                                memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                                                ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t202);
                                                                                goto gm_fdone;
                                                                            }
                                                                            goto gm_lb32;
                                                                        }
gm_lb33:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 453, 17);
                                                                    }
gm_lb32:;
                                                                }
gm_lb31:;
                                                                uint64_t t203 = gm_l17;
                                                                uint64_t t204 = (uint64_t)((uint64_t)t203 + (uint64_t)((uint64_t)1ULL));
                                                                gm_l17 = t204;
                                                            }
                                                        }
gm_lb29:;
                                                        {
                                                            {
                                                                gm_b16_8 t205 = gm_l8;
                                                                gm_b16_8 t206;
                                                                GM_ST(void *, (uint8_t *)&t206, (void *)(gm_srcf8l485c5uq));
                                                                GM_ST(uintptr_t, (uint8_t *)&t206 + 8, (uintptr_t)(9));
                                                                uint8_t t207 = (gm_eq0iqiubfm7e(((uint8_t *)&t205), ((uint8_t *)&t206)));
                                                                if (!t207) {
                                                                    goto gm_lb35;
                                                                }
                                                                gm_b16_8 t208 = gm_l15;
                                                                gm_th2lqbo77pvsc t209;
                                                                GM_ST(uint8_t, (uint8_t *)&t209 + 17, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t209 + 18, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t209 + 20, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t209), t208);
                                                                ((uint8_t *)&t209)[16] = 1;
                                                                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 56), t209);
                                                                goto gm_lb34;
                                                            }
gm_lb35:;
                                                            {
                                                                gm_b16_8 t210 = gm_l8;
                                                                gm_b16_8 t211;
                                                                GM_ST(void *, (uint8_t *)&t211, (void *)(gm_sdbqk29a3n8jm));
                                                                GM_ST(uintptr_t, (uint8_t *)&t211 + 8, (uintptr_t)(12));
                                                                uint8_t t212 = (gm_eq0iqiubfm7e(((uint8_t *)&t210), ((uint8_t *)&t211)));
                                                                if (!t212) {
                                                                    goto gm_lb36;
                                                                }
                                                                gm_b16_8 t213 = gm_l15;
                                                                gm_th2lqbo77pvsc t214;
                                                                GM_ST(uint8_t, (uint8_t *)&t214 + 17, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t214 + 18, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t214 + 20, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t214), t213);
                                                                ((uint8_t *)&t214)[16] = 1;
                                                                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 80), t214);
                                                                goto gm_lb34;
                                                            }
gm_lb36:;
                                                            {
                                                                gm_b16_8 t215 = gm_l15;
                                                                gm_th2lqbo77pvsc t216;
                                                                GM_ST(uint8_t, (uint8_t *)&t216 + 17, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t216 + 18, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t216 + 20, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t216), t215);
                                                                ((uint8_t *)&t216)[16] = 1;
                                                                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 128), t216);
                                                                goto gm_lb34;
                                                            }
gm_lb37:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 456, 17);
                                                        }
gm_lb34:;
                                                        goto gm_lb11;
                                                    }
gm_lb24:;
                                                }
                                                {
                                                    {
                                                        {
                                                            gm_b16_8 t217 = gm_l0;
                                                            gm_b16_8 t218 = gm_l2;
                                                            gm_tep2d78qpo8mq t219 = GM_LD(gm_tep2d78qpo8mq, ((uint8_t *)&F.l6));
                                                            gm_f_build_list_f41mb8u((void *)&gm_l32, (void *)NULL, cx, NULL, t217, &t219, t218);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t220 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
                                                        if (t220) {
                                                        } else {
                                                            gm_tf1bjg81u0glv t221 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l32) + 8));
                                                            memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                            ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t221);
                                                            goto gm_fdone;
                                                        }
                                                        gm_b16_8 t222 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l32) + 8));
                                                        gm_l19 = t222;
                                                        gm_b16_8 t223 = gm_l19;
                                                        gm_l20 = t223;
                                                        gm_l21 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t224 = gm_l21;
                                                                uint64_t t225 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                uint8_t t226 = (t224 < t225);
                                                                if (!t226) {
                                                                    goto gm_lb39;
                                                                }
                                                                {
                                                                    void * t227 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                                                    uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                    uint64_t t229 = gm_l21;
                                                                    {
                                                                        {
                                                                            gm_b16_8 t230 = GM_LD(gm_b16_8, (((uint8_t *)t227) + (uintptr_t)t229 * 16));
                                                                            gm_l22 = t230;
                                                                            uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                            uint8_t t232 = ((t231 == ((uint64_t)0ULL)));
                                                                            if (t232) {
                                                                                gm_l33 = ((uint8_t)1);
                                                                            } else {
                                                                                gm_b16_8 t233 = gm_l22;
                                                                                gm_b16_8 t234;
                                                                                GM_ST(void *, (uint8_t *)&t234, (void *)(gm_skolmnfc0ccbd));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(1));
                                                                                uint8_t t235 = gm_f_starts_with_6vvt01e(t233, t234);
                                                                                gm_l33 = t235;
                                                                            }
                                                                            uint8_t t236 = gm_l33;
                                                                            gm_l23 = t236;
                                                                            gm_b16_8 t237 = gm_l22;
                                                                            gm_l24 = t237;
                                                                            gm_l25 = ((uint64_t)0ULL);
                                                                            {
                                                                                for (;;) {
                                                                                    uint64_t t238 = gm_l25;
                                                                                    uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                                                    uint8_t t240 = (t238 < t239);
                                                                                    if (!t240) {
                                                                                        goto gm_lb44;
                                                                                    }
                                                                                    {
                                                                                        void * t241 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                                                                        uint64_t t242 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                                                        uint64_t t243 = gm_l25;
                                                                                        {
                                                                                            {
                                                                                                uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)t241) + (uintptr_t)t243 * 1));
                                                                                                gm_l26 = t244;
                                                                                                uint8_t t245 = gm_l26;
                                                                                                uint8_t t246 = gm_f_is_space_uen38t5(t245);
                                                                                                if (t246) {
                                                                                                    gm_l34 = ((uint8_t)1);
                                                                                                } else {
                                                                                                    uint8_t t247 = gm_l26;
                                                                                                    uint8_t t248 = ((t247 == ((uint8_t)47ULL)));
                                                                                                    gm_l34 = t248;
                                                                                                }
                                                                                                uint8_t t249 = gm_l34;
                                                                                                if (t249) {
                                                                                                    gm_l23 = ((uint8_t)1);
                                                                                                }
                                                                                                goto gm_lb47;
                                                                                            }
gm_lb48:;
                                                                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 466, 21);
                                                                                        }
gm_lb47:;
                                                                                    }
gm_lb46:;
                                                                                    uint64_t t250 = gm_l25;
                                                                                    uint64_t t251 = (uint64_t)((uint64_t)t250 + (uint64_t)((uint64_t)1ULL));
                                                                                    gm_l25 = t251;
                                                                                }
                                                                            }
gm_lb44:;
                                                                            uint8_t t252 = gm_l23;
                                                                            if (t252) {
                                                                                uint64_t t253 = gm_l7;
                                                                                gm_b16_8 t254 = gm_l22;
                                                                                gm_b16_8 t255 = gm_l2;
                                                                                gm_t6j6smj7qoctu t256;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t256 + 0), t254);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t256 + 16), t255);
                                                                                gm_b16_8 t257 = gm_f_format_jv6n7oh((void *)NULL, cx, NULL, &t256);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_b16_8 t258 = GM_LD(gm_b16_8, ((uint8_t *)&t257));
                                                                                gm_tf1bjg81u0glv t259;
                                                                                gm_f_mfail_uqq7o7g((void *)&t259, t253, t258);
                                                                                memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                                                ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t259);
                                                                                goto gm_fdone;
                                                                            }
                                                                            goto gm_lb42;
                                                                        }
gm_lb43:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 464, 17);
                                                                    }
gm_lb42:;
                                                                }
gm_lb41:;
                                                                uint64_t t260 = gm_l21;
                                                                uint64_t t261 = (uint64_t)((uint64_t)t260 + (uint64_t)((uint64_t)1ULL));
                                                                gm_l21 = t261;
                                                            }
                                                        }
gm_lb39:;
                                                        {
                                                            gm_b16_8 t262 = gm_l19;
                                                            gm_th2lqbo77pvsc t263;
                                                            GM_ST(uint8_t, (uint8_t *)&t263 + 17, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t263 + 18, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t263 + 20, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t263), t262);
                                                            ((uint8_t *)&t263)[16] = 1;
                                                            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 104), t263);
                                                        }
                                                        goto gm_lb11;
                                                    }
gm_lb38:;
                                                }
                                                {
                                                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 434, 9);
                                                }
                                            }
gm_lb11:;
                                        }
                                        {
                                            goto gm_lb4;
                                        }
                                    }
gm_lb5:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 424, 5);
                                }
                            }
gm_lb4:;
                        }
                    }
gm_lb3:;
                }
                {
                    uint64_t t264 = gm_l5;
                    uint64_t t265 = (uint64_t)((uint64_t)t264 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t265;
                }
            }
        }
gm_lb1:;
    }
    {
        gm_ti0g3bmheuq9o t266 = GM_LD(gm_ti0g3bmheuq9o, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 0;
        GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t266);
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
__attribute__((aligned(4))) void gm_f_parse_build_c2teosa_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_parse_build_c2teosa F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l1; /* t */
    gm_b16_8 gm_l2; /* what */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l7; /* line */
    gm_b16_8 gm_l8; /* k */
    uint8_t gm_l9; /* known */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l12; /* x */
    gm_b16_8 gm_l13; /* s */
    uint8_t gm_l14; /* v */
    gm_b16_8 gm_l15; /* l */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_b16_8 gm_l18; /* p */
    gm_b16_8 gm_l19; /* l */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    gm_b16_8 gm_l22; /* n */
    uint8_t gm_l23; /* bad */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint8_t gm_l26; /* c */
    GM_STACK_CHECK(&F, 3357u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l27;
    gm_taari1s0m51a7 gm_l28;
    gm_tptmds653bni0 gm_l29;
    gm_tptmds653bni0 gm_l30;
    gm_tptmds653bni0 gm_l31;
    gm_tptmds653bni0 gm_l32;
    uint8_t gm_l33;
    uint8_t gm_l34;
    {
        gm_taari1s0m51a7 t50;
        memset(&t50, 0, sizeof t50);
        gm_tqs5p4n2tq19v t51;
        memset(&t51, 0, sizeof t51);
        gm_th2lqbo77pvsc t52;
        memset(&t52, 0, sizeof t52);
        gm_th2lqbo77pvsc t53;
        memset(&t53, 0, sizeof t53);
        gm_th2lqbo77pvsc t54;
        memset(&t54, 0, sizeof t54);
        gm_th2lqbo77pvsc t55;
        memset(&t55, 0, sizeof t55);
        gm_th2lqbo77pvsc t56;
        memset(&t56, 0, sizeof t56);
        gm_th2lqbo77pvsc t57;
        memset(&t57, 0, sizeof t57);
        GM_ST(uint32_t, (uint8_t *)&F.l3 + 4, 0);
        GM_ST(gm_taari1s0m51a7, ((uint8_t *)&F.l3 + 0), t50);
        GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&F.l3 + 2), t51);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 8), t52);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 32), t53);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 56), t54);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 80), t55);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 104), t56);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 128), t57);
        gm_b16_8 t58 = gm_l1;
        gm_l4 = t58;
        gm_l5 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t59 = gm_l5;
                    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t61 = (t59 < t60);
                    if (!t61) {
                        goto gm_lb1;
                    }
                    {
                        {
                            void * t62 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t64 = gm_l5;
                            {
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t62) + (uintptr_t)t64 * 64), 64);
                                            gm_b16_8 t65 = gm_l0;
                                            uint64_t t66 = gm_f_line_of_c75gu2o(t65, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l6)));
                                            gm_l7 = t66;
                                            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                                            gm_l8 = t67;
                                            gm_l9 = ((uint8_t)0);
                                            void * t68 = (void *)((uint8_t *)gm_cfcggcra0bi);
                                            uint64_t t69 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
                                            gm_b16_8 t70;
                                            GM_ST(void *, (uint8_t *)&t70, (void *)(((uint8_t *)t68 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                            GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(t69));
                                            gm_l10 = t70;
                                            gm_l11 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t71 = gm_l11;
                                                    uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                    uint8_t t73 = (t71 < t72);
                                                    if (!t73) {
                                                        goto gm_lb6;
                                                    }
                                                    {
                                                        void * t74 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                        uint64_t t76 = gm_l11;
                                                        {
                                                            {
                                                                gm_b16_8 t77 = GM_LD(gm_b16_8, (((uint8_t *)t74) + (uintptr_t)t76 * 16));
                                                                gm_l12 = t77;
                                                                gm_b16_8 t78 = gm_l12;
                                                                gm_b16_8 t79 = gm_l8;
                                                                uint8_t t80 = (gm_eq0iqiubfm7e(((uint8_t *)&t78), ((uint8_t *)&t79)));
                                                                if (t80) {
                                                                    gm_l9 = ((uint8_t)1);
                                                                }
                                                                goto gm_lb9;
                                                            }
gm_lb10:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 428, 9);
                                                        }
gm_lb9:;
                                                    }
gm_lb8:;
                                                    uint64_t t81 = gm_l11;
                                                    uint64_t t82 = (uint64_t)((uint64_t)t81 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l11 = t82;
                                                }
                                            }
gm_lb6:;
                                            uint8_t t83 = gm_l9;
                                            uint8_t t84 = (uint8_t)!t83;
                                            if (t84) {
                                                uint64_t t85 = gm_l7;
                                                gm_b16_8 t86 = gm_l2;
                                                gm_b16_8 t87 = gm_l8;
                                                void * t88 = (void *)((uint8_t *)gm_cfcggcra0bi);
                                                uint64_t t89 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                gm_b16_8 t90;
                                                GM_ST(void *, (uint8_t *)&t90, (void *)(((uint8_t *)t88 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                                GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(t89));
                                                gm_b16_8 t91;
                                                GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sg5gdnrith2i6));
                                                GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(2));
                                                gm_b16_8 t92 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t90, t91);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tfeab279c16rr t93;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t86);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 16), t87);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 32), t92);
                                                gm_b16_8 t94 = gm_f_format_23qvjoj_sso7d0d((void *)NULL, cx, NULL, &t93);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&t94));
                                                gm_tf1bjg81u0glv t96;
                                                gm_f_mfail_uqq7o7g((void *)&t96, t85, t95);
                                                memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t96);
                                                goto gm_fdone;
                                            }
                                            {
                                                {
                                                    {
                                                        gm_b16_8 t97 = gm_l8;
                                                        gm_b16_8 t98;
                                                        GM_ST(void *, (uint8_t *)&t98, (void *)(gm_sgdafdv2n5c25));
                                                        GM_ST(uintptr_t, (uint8_t *)&t98 + 8, (uintptr_t)(4));
                                                        uint8_t t99 = (gm_eq0iqiubfm7e(((uint8_t *)&t97), ((uint8_t *)&t98)));
                                                        if (!t99) {
                                                            goto gm_lb12;
                                                        }
                                                        {
                                                            gm_ts70rdvc2i1hf t100 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l6) + 16));
                                                            gm_f_as_string_ueek2kh((void *)&gm_l27, &t100);
                                                        }
                                                        uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l27))[16] != 0);
                                                        if (t101) {
                                                            gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                                            gm_l13 = t102;
                                                        } else {
                                                            uint64_t t103 = gm_l7;
                                                            gm_b16_8 t104 = gm_l2;
                                                            gm_tnpifv20irnph t105;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t104);
                                                            gm_b16_8 t106 = gm_f_format_4eslq57_sso7d0d((void *)NULL, cx, NULL, t105);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                                                            gm_tf1bjg81u0glv t108;
                                                            gm_f_mfail_uqq7o7g((void *)&t108, t103, t107);
                                                            memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                            ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t108);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            {
                                                                gm_b16_8 t109 = gm_l13;
                                                                gm_b16_8 t110;
                                                                GM_ST(void *, (uint8_t *)&t110, (void *)(gm_shl9ceh0q5tpe));
                                                                GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(5));
                                                                uint8_t t111 = (gm_eq0iqiubfm7e(((uint8_t *)&t109), ((uint8_t *)&t110)));
                                                                if (!t111) {
                                                                    goto gm_lb14;
                                                                }
                                                                gm_t9qkh0rsooc8d t112;
                                                                GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)0ULL));
                                                                gm_taari1s0m51a7 t113;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t113), t112);
                                                                ((uint8_t *)&t113)[1] = 1;
                                                                gm_l28 = t113;
                                                                goto gm_lb13;
                                                            }
gm_lb14:;
                                                            {
                                                                gm_b16_8 t114 = gm_l13;
                                                                gm_b16_8 t115;
                                                                GM_ST(void *, (uint8_t *)&t115, (void *)(gm_s02419ud122hi));
                                                                GM_ST(uintptr_t, (uint8_t *)&t115 + 8, (uintptr_t)(7));
                                                                uint8_t t116 = (gm_eq0iqiubfm7e(((uint8_t *)&t114), ((uint8_t *)&t115)));
                                                                if (!t116) {
                                                                    goto gm_lb15;
                                                                }
                                                                gm_t9qkh0rsooc8d t117;
                                                                GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)1ULL));
                                                                gm_taari1s0m51a7 t118;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t118), t117);
                                                                ((uint8_t *)&t118)[1] = 1;
                                                                gm_l28 = t118;
                                                                goto gm_lb13;
                                                            }
gm_lb15:;
                                                            {
                                                                gm_b16_8 t119 = gm_l13;
                                                                gm_b16_8 t120;
                                                                GM_ST(void *, (uint8_t *)&t120, (void *)(gm_s6iuue4hdrbt9));
                                                                GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(4));
                                                                uint8_t t121 = (gm_eq0iqiubfm7e(((uint8_t *)&t119), ((uint8_t *)&t120)));
                                                                if (!t121) {
                                                                    goto gm_lb16;
                                                                }
                                                                gm_t9qkh0rsooc8d t122;
                                                                GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)2ULL));
                                                                gm_taari1s0m51a7 t123;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t123), t122);
                                                                ((uint8_t *)&t123)[1] = 1;
                                                                gm_l28 = t123;
                                                                goto gm_lb13;
                                                            }
gm_lb16:;
                                                            {
                                                                gm_b16_8 t124 = gm_l13;
                                                                gm_b16_8 t125;
                                                                GM_ST(void *, (uint8_t *)&t125, (void *)(gm_sl0oflhpdomi7));
                                                                GM_ST(uintptr_t, (uint8_t *)&t125 + 8, (uintptr_t)(4));
                                                                uint8_t t126 = (gm_eq0iqiubfm7e(((uint8_t *)&t124), ((uint8_t *)&t125)));
                                                                if (!t126) {
                                                                    goto gm_lb17;
                                                                }
                                                                gm_t9qkh0rsooc8d t127;
                                                                GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)3ULL));
                                                                gm_taari1s0m51a7 t128;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t128), t127);
                                                                ((uint8_t *)&t128)[1] = 1;
                                                                gm_l28 = t128;
                                                                goto gm_lb13;
                                                            }
gm_lb17:;
                                                            {
                                                                uint64_t t129 = gm_l7;
                                                                gm_b16_8 t130 = gm_l13;
                                                                gm_b16_8 t131 = gm_l2;
                                                                gm_t6j6smj7qoctu t132;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t132 + 0), t130);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t132 + 16), t131);
                                                                gm_b16_8 t133 = gm_f_format_mcrh28a_sso7d0d((void *)NULL, cx, NULL, &t132);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)&t133));
                                                                gm_tf1bjg81u0glv t135;
                                                                gm_f_mfail_uqq7o7g((void *)&t135, t129, t134);
                                                                memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                                ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t135);
                                                                goto gm_fdone;
                                                            }
gm_lb18:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 437, 26);
                                                        }
gm_lb13:;
                                                        gm_taari1s0m51a7 t136 = gm_l28;
                                                        GM_ST(gm_taari1s0m51a7, ((uint8_t *)&F.l3), t136);
                                                        goto gm_lb11;
                                                    }
gm_lb12:;
                                                }
                                                {
                                                    {
                                                        gm_b16_8 t137 = gm_l8;
                                                        gm_b16_8 t138;
                                                        GM_ST(void *, (uint8_t *)&t138, (void *)(gm_sq6e9d3107t3s));
                                                        GM_ST(uintptr_t, (uint8_t *)&t138 + 8, (uintptr_t)(10));
                                                        uint8_t t139 = (gm_eq0iqiubfm7e(((uint8_t *)&t137), ((uint8_t *)&t138)));
                                                        if (!t139) {
                                                            goto gm_lb19;
                                                        }
                                                        {
                                                            {
                                                                uint8_t t140 = GM_LD(uint8_t, ((((uint8_t *)&F.l6) + 16) + 0));
                                                                uint8_t t141 = (uint8_t)(t140 == ((uint8_t)3ULL));
                                                                if (!t141) {
                                                                    goto gm_lb21;
                                                                }
                                                                uint8_t t142 = GM_LD(uint8_t, ((((uint8_t *)&F.l6) + 16) + 8));
                                                                gm_l14 = t142;
                                                                uint8_t t143 = gm_l14;
                                                                gm_tqs5p4n2tq19v t144;
                                                                GM_ST(uint8_t, ((uint8_t *)&t144), t143);
                                                                ((uint8_t *)&t144)[1] = 1;
                                                                GM_ST(gm_tqs5p4n2tq19v, (((uint8_t *)&F.l3) + 2), t144);
                                                                goto gm_lb20;
                                                            }
gm_lb21:;
                                                            {
                                                                uint64_t t145 = gm_l7;
                                                                gm_b16_8 t146 = gm_l2;
                                                                gm_tnpifv20irnph t147;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t147 + 0), t146);
                                                                gm_b16_8 t148 = gm_f_format_6cnv7j9_sso7d0d((void *)NULL, cx, NULL, t147);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&t148));
                                                                gm_tf1bjg81u0glv t150;
                                                                gm_f_mfail_uqq7o7g((void *)&t150, t145, t149);
                                                                memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                                ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t150);
                                                                goto gm_fdone;
                                                            }
                                                        }
gm_lb20:;
                                                        goto gm_lb11;
                                                    }
gm_lb19:;
                                                    {
                                                        gm_b16_8 t151 = gm_l8;
                                                        gm_b16_8 t152;
                                                        GM_ST(void *, (uint8_t *)&t152, (void *)(gm_sp6f2rgoi8toe));
                                                        GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(6));
                                                        uint8_t t153 = (gm_eq0iqiubfm7e(((uint8_t *)&t151), ((uint8_t *)&t152)));
                                                        if (!t153) {
                                                            goto gm_lb22;
                                                        }
                                                        {
                                                            gm_b16_8 t154 = gm_l0;
                                                            gm_b16_8 t155 = gm_l2;
                                                            gm_tep2d78qpo8mq t156 = GM_LD(gm_tep2d78qpo8mq, ((uint8_t *)&F.l6));
                                                            gm_f_build_list_f41mb8u_sso7d0d((void *)&gm_l29, (void *)NULL, cx, NULL, t154, &t156, t155);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t157 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                                                        if (t157) {
                                                        } else {
                                                            gm_tf1bjg81u0glv t158 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l29) + 8));
                                                            memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                            ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t158);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            gm_b16_8 t159 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                                                            gm_th2lqbo77pvsc t160;
                                                            GM_ST(uint8_t, (uint8_t *)&t160 + 17, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t160 + 18, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t160 + 20, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t160), t159);
                                                            ((uint8_t *)&t160)[16] = 1;
                                                            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 8), t160);
                                                        }
                                                        goto gm_lb11;
                                                    }
gm_lb22:;
                                                    {
                                                        gm_b16_8 t161 = gm_l8;
                                                        gm_b16_8 t162;
                                                        GM_ST(void *, (uint8_t *)&t162, (void *)(gm_slfpvqm0f02j6));
                                                        GM_ST(uintptr_t, (uint8_t *)&t162 + 8, (uintptr_t)(7));
                                                        uint8_t t163 = (gm_eq0iqiubfm7e(((uint8_t *)&t161), ((uint8_t *)&t162)));
                                                        if (!t163) {
                                                            goto gm_lb23;
                                                        }
                                                        {
                                                            gm_b16_8 t164 = gm_l0;
                                                            gm_b16_8 t165 = gm_l2;
                                                            gm_tep2d78qpo8mq t166 = GM_LD(gm_tep2d78qpo8mq, ((uint8_t *)&F.l6));
                                                            gm_f_build_list_f41mb8u_sso7d0d((void *)&gm_l30, (void *)NULL, cx, NULL, t164, &t166, t165);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t167 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                                                        if (t167) {
                                                        } else {
                                                            gm_tf1bjg81u0glv t168 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l30) + 8));
                                                            memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                            ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t168);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            gm_b16_8 t169 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l30) + 8));
                                                            gm_th2lqbo77pvsc t170;
                                                            GM_ST(uint8_t, (uint8_t *)&t170 + 17, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t170 + 18, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t170 + 20, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t170), t169);
                                                            ((uint8_t *)&t170)[16] = 1;
                                                            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 32), t170);
                                                        }
                                                        goto gm_lb11;
                                                    }
gm_lb23:;
                                                    {
                                                        {
                                                            {
                                                                gm_b16_8 t171 = gm_l8;
                                                                gm_b16_8 t172;
                                                                GM_ST(void *, (uint8_t *)&t172, (void *)(gm_srcf8l485c5uq));
                                                                GM_ST(uintptr_t, (uint8_t *)&t172 + 8, (uintptr_t)(9));
                                                                uint8_t t173 = (gm_eq0iqiubfm7e(((uint8_t *)&t171), ((uint8_t *)&t172)));
                                                                if (!t173) {
                                                                    goto gm_lb26;
                                                                }
                                                                goto gm_lb25;
                                                            }
gm_lb26:;
                                                            {
                                                                gm_b16_8 t174 = gm_l8;
                                                                gm_b16_8 t175;
                                                                GM_ST(void *, (uint8_t *)&t175, (void *)(gm_sdbqk29a3n8jm));
                                                                GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(12));
                                                                uint8_t t176 = (gm_eq0iqiubfm7e(((uint8_t *)&t174), ((uint8_t *)&t175)));
                                                                if (!t176) {
                                                                    goto gm_lb27;
                                                                }
                                                                goto gm_lb25;
                                                            }
gm_lb27:;
                                                            {
                                                                gm_b16_8 t177 = gm_l8;
                                                                gm_b16_8 t178;
                                                                GM_ST(void *, (uint8_t *)&t178, (void *)(gm_svkmjs6p8bhtg));
                                                                GM_ST(uintptr_t, (uint8_t *)&t178 + 8, (uintptr_t)(8));
                                                                uint8_t t179 = (gm_eq0iqiubfm7e(((uint8_t *)&t177), ((uint8_t *)&t178)));
                                                                if (!t179) {
                                                                    goto gm_lb28;
                                                                }
                                                                goto gm_lb25;
                                                            }
gm_lb28:;
                                                            goto gm_lb24;
                                                        }
gm_lb25:;
                                                        {
                                                            gm_b16_8 t180 = gm_l0;
                                                            gm_b16_8 t181 = gm_l2;
                                                            gm_tep2d78qpo8mq t182 = GM_LD(gm_tep2d78qpo8mq, ((uint8_t *)&F.l6));
                                                            gm_f_build_list_f41mb8u_sso7d0d((void *)&gm_l31, (void *)NULL, cx, NULL, t180, &t182, t181);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t183 = (uint8_t)!((((uint8_t *)&gm_l31))[0] != 0);
                                                        if (t183) {
                                                        } else {
                                                            gm_tf1bjg81u0glv t184 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l31) + 8));
                                                            memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                            ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t184);
                                                            goto gm_fdone;
                                                        }
                                                        gm_b16_8 t185 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l31) + 8));
                                                        gm_l15 = t185;
                                                        gm_b16_8 t186 = gm_l15;
                                                        gm_l16 = t186;
                                                        gm_l17 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t187 = gm_l17;
                                                                uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                uint8_t t189 = (t187 < t188);
                                                                if (!t189) {
                                                                    goto gm_lb29;
                                                                }
                                                                {
                                                                    void * t190 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                    uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                    uint64_t t192 = gm_l17;
                                                                    {
                                                                        {
                                                                            gm_b16_8 t193 = GM_LD(gm_b16_8, (((uint8_t *)t190) + (uintptr_t)t192 * 16));
                                                                            gm_l18 = t193;
                                                                            uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                                            uint8_t t195 = ((t194 == ((uint64_t)0ULL)));
                                                                            if (t195) {
                                                                                uint64_t t196 = gm_l7;
                                                                                gm_b16_8 t197 = gm_l8;
                                                                                gm_b16_8 t198 = gm_l2;
                                                                                gm_t6j6smj7qoctu t199;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t199 + 0), t197);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t199 + 16), t198);
                                                                                gm_b16_8 t200 = gm_f_format_6ld92gp_sso7d0d((void *)NULL, cx, NULL, &t199);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_b16_8 t201 = GM_LD(gm_b16_8, ((uint8_t *)&t200));
                                                                                gm_tf1bjg81u0glv t202;
                                                                                gm_f_mfail_uqq7o7g((void *)&t202, t196, t201);
                                                                                memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                                                ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t202);
                                                                                goto gm_fdone;
                                                                            }
                                                                            goto gm_lb32;
                                                                        }
gm_lb33:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 453, 17);
                                                                    }
gm_lb32:;
                                                                }
gm_lb31:;
                                                                uint64_t t203 = gm_l17;
                                                                uint64_t t204 = (uint64_t)((uint64_t)t203 + (uint64_t)((uint64_t)1ULL));
                                                                gm_l17 = t204;
                                                            }
                                                        }
gm_lb29:;
                                                        {
                                                            {
                                                                gm_b16_8 t205 = gm_l8;
                                                                gm_b16_8 t206;
                                                                GM_ST(void *, (uint8_t *)&t206, (void *)(gm_srcf8l485c5uq));
                                                                GM_ST(uintptr_t, (uint8_t *)&t206 + 8, (uintptr_t)(9));
                                                                uint8_t t207 = (gm_eq0iqiubfm7e(((uint8_t *)&t205), ((uint8_t *)&t206)));
                                                                if (!t207) {
                                                                    goto gm_lb35;
                                                                }
                                                                gm_b16_8 t208 = gm_l15;
                                                                gm_th2lqbo77pvsc t209;
                                                                GM_ST(uint8_t, (uint8_t *)&t209 + 17, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t209 + 18, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t209 + 20, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t209), t208);
                                                                ((uint8_t *)&t209)[16] = 1;
                                                                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 56), t209);
                                                                goto gm_lb34;
                                                            }
gm_lb35:;
                                                            {
                                                                gm_b16_8 t210 = gm_l8;
                                                                gm_b16_8 t211;
                                                                GM_ST(void *, (uint8_t *)&t211, (void *)(gm_sdbqk29a3n8jm));
                                                                GM_ST(uintptr_t, (uint8_t *)&t211 + 8, (uintptr_t)(12));
                                                                uint8_t t212 = (gm_eq0iqiubfm7e(((uint8_t *)&t210), ((uint8_t *)&t211)));
                                                                if (!t212) {
                                                                    goto gm_lb36;
                                                                }
                                                                gm_b16_8 t213 = gm_l15;
                                                                gm_th2lqbo77pvsc t214;
                                                                GM_ST(uint8_t, (uint8_t *)&t214 + 17, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t214 + 18, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t214 + 20, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t214), t213);
                                                                ((uint8_t *)&t214)[16] = 1;
                                                                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 80), t214);
                                                                goto gm_lb34;
                                                            }
gm_lb36:;
                                                            {
                                                                gm_b16_8 t215 = gm_l15;
                                                                gm_th2lqbo77pvsc t216;
                                                                GM_ST(uint8_t, (uint8_t *)&t216 + 17, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t216 + 18, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t216 + 20, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t216), t215);
                                                                ((uint8_t *)&t216)[16] = 1;
                                                                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 128), t216);
                                                                goto gm_lb34;
                                                            }
gm_lb37:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 456, 17);
                                                        }
gm_lb34:;
                                                        goto gm_lb11;
                                                    }
gm_lb24:;
                                                }
                                                {
                                                    {
                                                        {
                                                            gm_b16_8 t217 = gm_l0;
                                                            gm_b16_8 t218 = gm_l2;
                                                            gm_tep2d78qpo8mq t219 = GM_LD(gm_tep2d78qpo8mq, ((uint8_t *)&F.l6));
                                                            gm_f_build_list_f41mb8u_sso7d0d((void *)&gm_l32, (void *)NULL, cx, NULL, t217, &t219, t218);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t220 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
                                                        if (t220) {
                                                        } else {
                                                            gm_tf1bjg81u0glv t221 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l32) + 8));
                                                            memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                            ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t221);
                                                            goto gm_fdone;
                                                        }
                                                        gm_b16_8 t222 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l32) + 8));
                                                        gm_l19 = t222;
                                                        gm_b16_8 t223 = gm_l19;
                                                        gm_l20 = t223;
                                                        gm_l21 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t224 = gm_l21;
                                                                uint64_t t225 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                uint8_t t226 = (t224 < t225);
                                                                if (!t226) {
                                                                    goto gm_lb39;
                                                                }
                                                                {
                                                                    void * t227 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                                                    uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                    uint64_t t229 = gm_l21;
                                                                    {
                                                                        {
                                                                            gm_b16_8 t230 = GM_LD(gm_b16_8, (((uint8_t *)t227) + (uintptr_t)t229 * 16));
                                                                            gm_l22 = t230;
                                                                            uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                            uint8_t t232 = ((t231 == ((uint64_t)0ULL)));
                                                                            if (t232) {
                                                                                gm_l33 = ((uint8_t)1);
                                                                            } else {
                                                                                gm_b16_8 t233 = gm_l22;
                                                                                gm_b16_8 t234;
                                                                                GM_ST(void *, (uint8_t *)&t234, (void *)(gm_skolmnfc0ccbd));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(1));
                                                                                uint8_t t235 = gm_f_starts_with_6vvt01e(t233, t234);
                                                                                gm_l33 = t235;
                                                                            }
                                                                            uint8_t t236 = gm_l33;
                                                                            gm_l23 = t236;
                                                                            gm_b16_8 t237 = gm_l22;
                                                                            gm_l24 = t237;
                                                                            gm_l25 = ((uint64_t)0ULL);
                                                                            {
                                                                                for (;;) {
                                                                                    uint64_t t238 = gm_l25;
                                                                                    uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                                                    uint8_t t240 = (t238 < t239);
                                                                                    if (!t240) {
                                                                                        goto gm_lb44;
                                                                                    }
                                                                                    {
                                                                                        void * t241 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                                                                        uint64_t t242 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                                                        uint64_t t243 = gm_l25;
                                                                                        {
                                                                                            {
                                                                                                uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)t241) + (uintptr_t)t243 * 1));
                                                                                                gm_l26 = t244;
                                                                                                uint8_t t245 = gm_l26;
                                                                                                uint8_t t246 = gm_f_is_space_uen38t5(t245);
                                                                                                if (t246) {
                                                                                                    gm_l34 = ((uint8_t)1);
                                                                                                } else {
                                                                                                    uint8_t t247 = gm_l26;
                                                                                                    uint8_t t248 = ((t247 == ((uint8_t)47ULL)));
                                                                                                    gm_l34 = t248;
                                                                                                }
                                                                                                uint8_t t249 = gm_l34;
                                                                                                if (t249) {
                                                                                                    gm_l23 = ((uint8_t)1);
                                                                                                }
                                                                                                goto gm_lb47;
                                                                                            }
gm_lb48:;
                                                                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 466, 21);
                                                                                        }
gm_lb47:;
                                                                                    }
gm_lb46:;
                                                                                    uint64_t t250 = gm_l25;
                                                                                    uint64_t t251 = (uint64_t)((uint64_t)t250 + (uint64_t)((uint64_t)1ULL));
                                                                                    gm_l25 = t251;
                                                                                }
                                                                            }
gm_lb44:;
                                                                            uint8_t t252 = gm_l23;
                                                                            if (t252) {
                                                                                uint64_t t253 = gm_l7;
                                                                                gm_b16_8 t254 = gm_l22;
                                                                                gm_b16_8 t255 = gm_l2;
                                                                                gm_t6j6smj7qoctu t256;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t256 + 0), t254);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t256 + 16), t255);
                                                                                gm_b16_8 t257 = gm_f_format_jv6n7oh_sso7d0d((void *)NULL, cx, NULL, &t256);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_b16_8 t258 = GM_LD(gm_b16_8, ((uint8_t *)&t257));
                                                                                gm_tf1bjg81u0glv t259;
                                                                                gm_f_mfail_uqq7o7g((void *)&t259, t253, t258);
                                                                                memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                                                ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t259);
                                                                                goto gm_fdone;
                                                                            }
                                                                            goto gm_lb42;
                                                                        }
gm_lb43:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 464, 17);
                                                                    }
gm_lb42:;
                                                                }
gm_lb41:;
                                                                uint64_t t260 = gm_l21;
                                                                uint64_t t261 = (uint64_t)((uint64_t)t260 + (uint64_t)((uint64_t)1ULL));
                                                                gm_l21 = t261;
                                                            }
                                                        }
gm_lb39:;
                                                        {
                                                            gm_b16_8 t262 = gm_l19;
                                                            gm_th2lqbo77pvsc t263;
                                                            GM_ST(uint8_t, (uint8_t *)&t263 + 17, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t263 + 18, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t263 + 20, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t263), t262);
                                                            ((uint8_t *)&t263)[16] = 1;
                                                            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 104), t263);
                                                        }
                                                        goto gm_lb11;
                                                    }
gm_lb38:;
                                                }
                                                {
                                                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 434, 9);
                                                }
                                            }
gm_lb11:;
                                        }
                                        {
                                            goto gm_lb4;
                                        }
                                    }
gm_lb5:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 424, 5);
                                }
                            }
gm_lb4:;
                        }
                    }
gm_lb3:;
                }
                {
                    uint64_t t264 = gm_l5;
                    uint64_t t265 = (uint64_t)((uint64_t)t264 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t265;
                }
            }
        }
gm_lb1:;
    }
    {
        gm_ti0g3bmheuq9o t266 = GM_LD(gm_ti0g3bmheuq9o, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 0;
        GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t266);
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
__attribute__((aligned(4))) void gm_f_parse_dependency_8qmcjrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, const void * a2, uint64_t a3) {
    struct gm_fr_parse_dependency_8qmcjrm F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l1; /* name */
    uint64_t gm_l3; /* line */
    gm_b16_8 gm_l4; /* t */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l8; /* known */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l11; /* k */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_b16_8 gm_l17; /* k */
    gm_b16_8 gm_l18; /* url0 */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    gm_b16_8 gm_l23; /* k */
    gm_b16_8 gm_l24; /* url */
    gm_b16_8 gm_l25; /* p */
    gm_th2lqbo77pvsc gm_l26; /* sha */
    gm_b16_8 gm_l27; /* h0 */
    gm_b16_8 gm_l28; /* h1 */
    gm_b16_8 gm_l29; /* h */
    uint8_t gm_l30; /* ok */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint8_t gm_l33; /* c */
    gm_th2lqbo77pvsc gm_l34; /* subdir */
    gm_th2lqbo77pvsc gm_l35; /* path */
    gm_th2lqbo77pvsc gm_l36; /* git_url */
    gm_b16_8 gm_l37; /* p */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    gm_b16_8 gm_l42; /* k */
    gm_b16_8 gm_l43; /* url */
    gm_b16_8 gm_l44; /* p */
    gm_b16_8 gm_l48; /* <tmp> */
    uint64_t gm_l49; /* <tmp> */
    gm_b16_8 gm_l50; /* k */
    gm_b16_8 gm_l52; /* v */
    gm_b16_8 gm_l53; /* e */
    gm_b16_8 gm_l55; /* v */
    gm_b16_8 gm_l56; /* v */
    gm_b16_8 gm_l57; /* v */
    uint8_t gm_l58; /* ok */
    gm_b16_8 gm_l59; /* <tmp> */
    uint64_t gm_l60; /* <tmp> */
    uint8_t gm_l61; /* c */
    gm_th2lqbo77pvsc gm_l62; /* subdir */
    GM_STACK_CHECK(&F, 8556u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_th2lqbo77pvsc gm_l63;
    uint8_t gm_l64;
    gm_tc5kq8ijf8v7q gm_l65;
    gm_tccklsmdasd9s gm_l66;
    gm_th2lqbo77pvsc gm_l67;
    uint8_t gm_l68;
    gm_tc5kq8ijf8v7q gm_l69;
    gm_b16_8 gm_l70;
    gm_th2lqbo77pvsc gm_l71;
    gm_tccklsmdasd9s gm_l72;
    gm_th2lqbo77pvsc gm_l73;
    gm_b16_8 gm_l74;
    gm_th2lqbo77pvsc gm_l75;
    gm_tc5kq8ijf8v7q gm_l76;
    gm_tccklsmdasd9s gm_l77;
    gm_t6h2b31csotun gm_l78;
    uint8_t gm_l79;
    gm_tc5kq8ijf8v7q gm_l80;
    gm_tccklsmdasd9s gm_l81;
    gm_tccklsmdasd9s gm_l82;
    uint8_t gm_l83;
    uint8_t gm_l84;
    uint8_t gm_l85;
    gm_tc5kq8ijf8v7q gm_l86;
    gm_tccklsmdasd9s gm_l87;
    gm_b16_8 gm_l88;
    gm_th2lqbo77pvsc gm_l89;
    uint8_t gm_l90;
    gm_tc5kq8ijf8v7q gm_l91;
    gm_tccklsmdasd9s gm_l92;
    gm_th2lqbo77pvsc gm_l93;
    gm_t62efos6ssciq gm_l94;
    gm_tc5kq8ijf8v7q gm_l95;
    gm_tccklsmdasd9s gm_l96;
    gm_th2lqbo77pvsc gm_l97;
    gm_tccklsmdasd9s gm_l98;
    gm_th2lqbo77pvsc gm_l99;
    gm_tccklsmdasd9s gm_l100;
    gm_th2lqbo77pvsc gm_l101;
    gm_tccklsmdasd9s gm_l102;
    gm_t6h2b31csotun gm_l103;
    {
        gm_ts70rdvc2i1hf t83 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)a2));
        gm_f_as_table_njgivq6((void *)&gm_l63, &t83);
        uint8_t t84 = (uint8_t)((((uint8_t *)&gm_l63))[16] != 0);
        if (t84) {
            gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l63));
            gm_l4 = t85;
        } else {
            uint64_t t86 = gm_l3;
            gm_b16_8 t87 = gm_l1;
            gm_tnpifv20irnph t88;
            GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t87);
            gm_b16_8 t89 = gm_f_format_9d8u2dd((void *)NULL, cx, NULL, t88);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
            gm_tf1bjg81u0glv t91;
            gm_f_mfail_uqq7o7g((void *)&t91, t86, t90);
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t91);
            goto gm_fdone;
        }
        gm_b16_8 t92 = gm_l4;
        gm_l5 = t92;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t93 = gm_l6;
                uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t95 = (t93 < t94);
                if (!t95) {
                    goto gm_lb1;
                }
                {
                    void * t96 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t98 = gm_l6;
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t96) + (uintptr_t)t98 * 64), 64);
                            gm_l8 = ((uint8_t)0);
                            void * t99 = (void *)((uint8_t *)gm_c8ntip3shof);
                            uint64_t t100 = ((uintptr_t)((uint64_t)10ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t101;
                            GM_ST(void *, (uint8_t *)&t101, (void *)(((uint8_t *)t99 + (uintptr_t)((uint64_t)0ULL) * 16)));
                            GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(t100));
                            gm_l9 = t101;
                            gm_l10 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t102 = gm_l10;
                                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                    uint8_t t104 = (t102 < t103);
                                    if (!t104) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t105 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                        uint64_t t107 = gm_l10;
                                        {
                                            {
                                                gm_b16_8 t108 = GM_LD(gm_b16_8, (((uint8_t *)t105) + (uintptr_t)t107 * 16));
                                                gm_l11 = t108;
                                                gm_b16_8 t109 = gm_l11;
                                                gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                                uint8_t t111 = (gm_eq0iqiubfm7e(((uint8_t *)&t109), ((uint8_t *)&t110)));
                                                if (t111) {
                                                    gm_l8 = ((uint8_t)1);
                                                }
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 505, 9);
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    uint64_t t112 = gm_l10;
                                    uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
                                    gm_l10 = t113;
                                }
                            }
gm_lb6:;
                            uint8_t t114 = gm_l8;
                            uint8_t t115 = (uint8_t)!t114;
                            if (t115) {
                                gm_b16_8 t116 = gm_l0;
                                uint64_t t117 = gm_f_line_of_c75gu2o(t116, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l7)));
                                gm_b16_8 t118 = gm_l1;
                                gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                gm_t6j6smj7qoctu t120;
                                GM_ST(gm_b16_8, ((uint8_t *)&t120 + 0), t118);
                                GM_ST(gm_b16_8, ((uint8_t *)&t120 + 16), t119);
                                gm_b16_8 t121 = gm_f_format_je4jsfp((void *)NULL, cx, NULL, &t120);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t122 = GM_LD(gm_b16_8, ((uint8_t *)&t121));
                                gm_tf1bjg81u0glv t123;
                                gm_f_mfail_uqq7o7g((void *)&t123, t117, t122);
                                memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                                ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t123);
                                goto gm_fdone;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 503, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t124 = gm_l6;
                uint64_t t125 = (uint64_t)((uint64_t)t124 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t125;
            }
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t126;
        gm_f_list_epvducg((void *)&t126, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t126;
        gm_b16_8 t127;
        GM_ST(void *, (uint8_t *)&t127, (void *)(gm_smimi08sfrg0n));
        GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(4));
        gm_b16_8 t128;
        GM_ST(void *, (uint8_t *)&t128, (void *)(gm_s0k6ioi39f878));
        GM_ST(uintptr_t, (uint8_t *)&t128 + 8, (uintptr_t)(3));
        gm_b16_8 t129;
        GM_ST(void *, (uint8_t *)&t129, (void *)(gm_sa2h9vonan0ma));
        GM_ST(uintptr_t, (uint8_t *)&t129 + 8, (uintptr_t)(3));
        GM_ST(gm_b16_8, ((uint8_t *)&F.l13 + 0), t127);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l13 + 16), t128);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l13 + 32), t129);
        gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
        gm_b16_8 t131 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 16));
        gm_b16_8 t132 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 32));
        gm_t9bmh80edou9c t133;
        GM_ST(gm_b16_8, ((uint8_t *)&t133 + 0), t130);
        GM_ST(gm_b16_8, ((uint8_t *)&t133 + 16), t131);
        GM_ST(gm_b16_8, ((uint8_t *)&t133 + 32), t132);
        F.l14 = t133;
        void * t134 = (void *)((uint8_t *)&F.l14);
        uint64_t t135 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t136;
        GM_ST(void *, (uint8_t *)&t136, (void *)(((uint8_t *)t134 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t136 + 8, (uintptr_t)(t135));
        gm_l15 = t136;
        gm_l16 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t137 = gm_l16;
                uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint8_t t139 = (t137 < t138);
                if (!t139) {
                    goto gm_lb11;
                }
                {
                    void * t140 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint64_t t142 = gm_l16;
                    {
                        {
                            gm_b16_8 t143 = GM_LD(gm_b16_8, (((uint8_t *)t140) + (uintptr_t)t142 * 16));
                            gm_l17 = t143;
                            gm_b16_8 t144 = gm_l4;
                            gm_b16_8 t145 = GM_LD(gm_b16_8, ((uint8_t *)&t144));
                            gm_b16_8 t146 = gm_l17;
                            gm_f_find_2uh93hs((void *)&gm_l65, t145, t146);
                            {
                                {
                                    uint8_t t147 = (uint8_t)((((uint8_t *)&gm_l65))[64] != 0);
                                    if (t147) {
                                        goto gm_lb17;
                                    }
                                    gm_l64 = ((uint8_t)0);
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    gm_l64 = ((uint8_t)1);
                                    goto gm_lb16;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 512, 12);
                            }
gm_lb16:;
                            uint8_t t148 = gm_l64;
                            if (t148) {
                                void * t149 = (void *)((uint8_t *)&F.l12);
                                gm_b16_8 t150 = gm_l17;
                                gm_b0_1 t151 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t149, t150);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 511, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t152 = gm_l16;
                uint64_t t153 = (uint64_t)((uint64_t)t152 + (uint64_t)((uint64_t)1ULL));
                gm_l16 = t153;
            }
        }
gm_lb11:;
        uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
        uint8_t t155 = (t154 > ((uint64_t)1ULL));
        if (t155) {
            uint64_t t156 = gm_l3;
            gm_b16_8 t157 = gm_l1;
            void * t158 = GM_LD(void *, ((uint8_t *)&F.l12));
            uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t159, gm_srcg0ns322676oc, 515, 105);
            gm_b16_8 t160 = GM_LD(gm_b16_8, (((uint8_t *)t158) + (uintptr_t)((uint64_t)0ULL) * 16));
            void * t161 = GM_LD(void *, ((uint8_t *)&F.l12));
            uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t162)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t162, gm_srcg0ns322676oc, 515, 117);
            gm_b16_8 t163 = GM_LD(gm_b16_8, (((uint8_t *)t161) + (uintptr_t)((uint64_t)1ULL) * 16));
            gm_tfeab279c16rr t164;
            GM_ST(gm_b16_8, ((uint8_t *)&t164 + 0), t157);
            GM_ST(gm_b16_8, ((uint8_t *)&t164 + 16), t160);
            GM_ST(gm_b16_8, ((uint8_t *)&t164 + 32), t163);
            gm_b16_8 t165 = gm_f_format_aome4un((void *)NULL, cx, NULL, &t164);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)&t165));
            gm_tf1bjg81u0glv t167;
            gm_f_mfail_uqq7o7g((void *)&t167, t156, t166);
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t167);
            goto gm_fdone;
        }
    }
    {
        {
            {
                {
                    gm_b16_8 t168 = gm_l0;
                    gm_b16_8 t169 = gm_l4;
                    gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&t169));
                    gm_b16_8 t171;
                    GM_ST(void *, (uint8_t *)&t171, (void *)(gm_sa2h9vonan0ma));
                    GM_ST(uintptr_t, (uint8_t *)&t171 + 8, (uintptr_t)(3));
                    gm_b16_8 t172 = gm_l1;
                    gm_f_dep_string_mmgrsgi((void *)&gm_l66, (void *)NULL, cx, NULL, t168, t170, t171, t172);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t173 = (uint8_t)!((((uint8_t *)&gm_l66))[0] != 0);
                if (t173) {
                } else {
                    gm_tf1bjg81u0glv t174 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l66) + 8));
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t174);
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l67), (((uint8_t *)&gm_l66) + 8), 24);
                }
                uint8_t t175 = (uint8_t)((((uint8_t *)&gm_l67))[16] != 0);
                if (!t175) {
                    goto gm_lb20;
                }
                gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l67));
                gm_l18 = t176;
                {
                    gm_b16_8 t177;
                    GM_ST(void *, (uint8_t *)&t177, (void *)(gm_sla3alt5340mf));
                    GM_ST(uintptr_t, (uint8_t *)&t177 + 8, (uintptr_t)(7));
                    gm_b16_8 t178;
                    GM_ST(void *, (uint8_t *)&t178, (void *)(gm_s420tm9ua7ggg));
                    GM_ST(uintptr_t, (uint8_t *)&t178 + 8, (uintptr_t)(3));
                    gm_b16_8 t179;
                    GM_ST(void *, (uint8_t *)&t179, (void *)(gm_s0jho24omhfui));
                    GM_ST(uintptr_t, (uint8_t *)&t179 + 8, (uintptr_t)(6));
                    gm_b16_8 t180;
                    GM_ST(void *, (uint8_t *)&t180, (void *)(gm_sf9ilivr4c86m));
                    GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(3));
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l19 + 0), t177);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l19 + 16), t178);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l19 + 32), t179);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l19 + 48), t180);
                }
                {
                    gm_b16_8 t181 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                    gm_b16_8 t182 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 16));
                    gm_b16_8 t183 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 32));
                    gm_b16_8 t184 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 48));
                    gm_tdmi4fk9nhqa7 t185;
                    GM_ST(gm_b16_8, ((uint8_t *)&t185 + 0), t181);
                    GM_ST(gm_b16_8, ((uint8_t *)&t185 + 16), t182);
                    GM_ST(gm_b16_8, ((uint8_t *)&t185 + 32), t183);
                    GM_ST(gm_b16_8, ((uint8_t *)&t185 + 48), t184);
                    F.l20 = t185;
                }
                void * t186 = (void *)((uint8_t *)&F.l20);
                uint64_t t187 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t188;
                GM_ST(void *, (uint8_t *)&t188, (void *)(((uint8_t *)t186 + (uintptr_t)((uint64_t)0ULL) * 16)));
                GM_ST(uintptr_t, (uint8_t *)&t188 + 8, (uintptr_t)(t187));
                gm_l21 = t188;
                gm_l22 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t189 = gm_l22;
                        uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                        uint8_t t191 = (t189 < t190);
                        if (!t191) {
                            goto gm_lb21;
                        }
                        {
                            void * t192 = GM_LD(void *, ((uint8_t *)&gm_l21));
                            uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                            uint64_t t194 = gm_l22;
                            {
                                {
                                    gm_b16_8 t195 = GM_LD(gm_b16_8, (((uint8_t *)t192) + (uintptr_t)t194 * 16));
                                    gm_l23 = t195;
                                    gm_b16_8 t196 = gm_l4;
                                    gm_b16_8 t197 = GM_LD(gm_b16_8, ((uint8_t *)&t196));
                                    gm_b16_8 t198 = gm_l23;
                                    gm_f_find_2uh93hs((void *)&gm_l69, t197, t198);
                                    {
                                        {
                                            uint8_t t199 = (uint8_t)((((uint8_t *)&gm_l69))[64] != 0);
                                            if (t199) {
                                                goto gm_lb27;
                                            }
                                            gm_l68 = ((uint8_t)0);
                                            goto gm_lb26;
                                        }
gm_lb27:;
                                        {
                                            gm_l68 = ((uint8_t)1);
                                            goto gm_lb26;
                                        }
gm_lb28:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 519, 16);
                                    }
gm_lb26:;
                                    uint8_t t200 = gm_l68;
                                    if (t200) {
                                        uint64_t t201 = gm_l3;
                                        gm_b16_8 t202 = gm_l23;
                                        gm_b16_8 t203 = gm_l1;
                                        gm_t6j6smj7qoctu t204;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t204 + 0), t202);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t204 + 16), t203);
                                        gm_b16_8 t205 = gm_f_format_64tgs30((void *)NULL, cx, NULL, &t204);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t206 = GM_LD(gm_b16_8, ((uint8_t *)&t205));
                                        gm_tf1bjg81u0glv t207;
                                        gm_f_mfail_uqq7o7g((void *)&t207, t201, t206);
                                        memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                                        ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t207);
                                        goto gm_fdone;
                                    }
                                    goto gm_lb24;
                                }
gm_lb25:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 518, 9);
                            }
gm_lb24:;
                        }
gm_lb23:;
                        uint64_t t208 = gm_l22;
                        uint64_t t209 = (uint64_t)((uint64_t)t208 + (uint64_t)((uint64_t)1ULL));
                        gm_l22 = t209;
                    }
                }
gm_lb21:;
                gm_b16_8 t210 = gm_l18;
                gm_b16_8 t211 = gm_f_trim_ascii_c9j36d1(t210);
                gm_l70 = t211;
                uint64_t t212 = GM_LD(uint64_t, (((uint8_t *)&gm_l70) + 8));
                uint8_t t213 = ((t212 == ((uint64_t)0ULL)));
                if (t213) {
                    uint64_t t214 = gm_l3;
                    gm_b16_8 t215 = gm_l1;
                    gm_tnpifv20irnph t216;
                    GM_ST(gm_b16_8, ((uint8_t *)&t216 + 0), t215);
                    gm_b16_8 t217 = gm_f_format_97etovl((void *)NULL, cx, NULL, t216);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t218 = GM_LD(gm_b16_8, ((uint8_t *)&t217));
                    gm_tf1bjg81u0glv t219;
                    gm_f_mfail_uqq7o7g((void *)&t219, t214, t218);
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t219);
                    goto gm_fdone;
                }
                gm_b16_8 t220 = gm_l18;
                gm_b16_8 t221 = gm_f_trim_ascii_c9j36d1(t220);
                gm_l24 = t221;
                {
                    {
                        {
                            gm_b16_8 t222 = gm_l24;
                            gm_f_url_problem_38kdh3a((void *)&gm_l71, (void *)NULL, cx, NULL, t222);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t223 = (uint8_t)((((uint8_t *)&gm_l71))[16] != 0);
                        if (!t223) {
                            goto gm_lb30;
                        }
                        gm_b16_8 t224 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l71));
                        gm_l25 = t224;
                        {
                            uint64_t t225 = gm_l3;
                            gm_b16_8 t226 = gm_l1;
                            gm_b16_8 t227 = gm_l25;
                            gm_t6j6smj7qoctu t228;
                            GM_ST(gm_b16_8, ((uint8_t *)&t228 + 0), t226);
                            GM_ST(gm_b16_8, ((uint8_t *)&t228 + 16), t227);
                            gm_b16_8 t229 = gm_f_format_qjfu8g6((void *)NULL, cx, NULL, &t228);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t230 = GM_LD(gm_b16_8, ((uint8_t *)&t229));
                            gm_tf1bjg81u0glv t231;
                            gm_f_mfail_uqq7o7g((void *)&t231, t225, t230);
                            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t231);
                            goto gm_fdone;
                        }
                    }
gm_lb30:;
                }
gm_lb29:;
                {
                    memset(&gm_l26, 0, sizeof gm_l26);
                }
                {
                    {
                        {
                            gm_b16_8 t232 = gm_l0;
                            gm_b16_8 t233 = gm_l4;
                            gm_b16_8 t234 = GM_LD(gm_b16_8, ((uint8_t *)&t233));
                            gm_b16_8 t235;
                            GM_ST(void *, (uint8_t *)&t235, (void *)(gm_sd1smnnii4cig));
                            GM_ST(uintptr_t, (uint8_t *)&t235 + 8, (uintptr_t)(6));
                            gm_b16_8 t236 = gm_l1;
                            gm_f_dep_string_mmgrsgi((void *)&gm_l72, (void *)NULL, cx, NULL, t232, t234, t235, t236);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t237 = (uint8_t)!((((uint8_t *)&gm_l72))[0] != 0);
                        if (t237) {
                        } else {
                            gm_tf1bjg81u0glv t238 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l72) + 8));
                            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t238);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l73), (((uint8_t *)&gm_l72) + 8), 24);
                        }
                        uint8_t t239 = (uint8_t)((((uint8_t *)&gm_l73))[16] != 0);
                        if (!t239) {
                            goto gm_lb32;
                        }
                        gm_b16_8 t240 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l73));
                        gm_l27 = t240;
                        gm_b16_8 t241 = gm_l27;
                        gm_b16_8 t242 = gm_f_trim_ascii_c9j36d1(t241);
                        gm_l28 = t242;
                        {
                            gm_b16_8 t243 = gm_l28;
                            gm_b16_8 t244;
                            GM_ST(void *, (uint8_t *)&t244, (void *)(gm_son0j0k0t10ro));
                            GM_ST(uintptr_t, (uint8_t *)&t244 + 8, (uintptr_t)(7));
                            gm_f_strip_prefix_b4949s8((void *)&gm_l75, t243, t244);
                        }
                        uint8_t t245 = (uint8_t)((((uint8_t *)&gm_l75))[16] != 0);
                        if (t245) {
                            gm_b16_8 t246 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l75));
                            gm_l74 = t246;
                        } else {
                            gm_b16_8 t247 = gm_l28;
                            gm_l74 = t247;
                        }
                        gm_b16_8 t248 = gm_l74;
                        gm_l28 = t248;
                        gm_b16_8 t249 = gm_l28;
                        gm_b16_8 t250 = gm_f_lower_ascii_uggh3ca((void *)NULL, cx, NULL, t249);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l29 = t250;
                        uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                        uint8_t t252 = ((t251 == ((uint64_t)64ULL)));
                        gm_l30 = t252;
                        gm_b16_8 t253 = gm_l29;
                        gm_l31 = t253;
                        gm_l32 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t254 = gm_l32;
                                uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                uint8_t t256 = (t254 < t255);
                                if (!t256) {
                                    goto gm_lb33;
                                }
                                {
                                    void * t257 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                    uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                    uint64_t t259 = gm_l32;
                                    {
                                        {
                                            uint8_t t260 = GM_LD(uint8_t, (((uint8_t *)t257) + (uintptr_t)t259 * 1));
                                            gm_l33 = t260;
                                            uint8_t t261 = gm_l33;
                                            uint8_t t262 = gm_f_is_hex_digit_q8s6utq(t261);
                                            uint8_t t263 = (uint8_t)!t262;
                                            if (t263) {
                                                gm_l30 = ((uint8_t)0);
                                            }
                                            goto gm_lb36;
                                        }
gm_lb37:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 532, 13);
                                    }
gm_lb36:;
                                }
gm_lb35:;
                                uint64_t t264 = gm_l32;
                                uint64_t t265 = (uint64_t)((uint64_t)t264 + (uint64_t)((uint64_t)1ULL));
                                gm_l32 = t265;
                            }
                        }
gm_lb33:;
                        uint8_t t266 = gm_l30;
                        uint8_t t267 = (uint8_t)!t266;
                        if (t267) {
                            gm_b16_8 t268 = gm_l0;
                            gm_b16_8 t269 = gm_l4;
                            gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&t269));
                            gm_b16_8 t271;
                            GM_ST(void *, (uint8_t *)&t271, (void *)(gm_sd1smnnii4cig));
                            GM_ST(uintptr_t, (uint8_t *)&t271 + 8, (uintptr_t)(6));
                            gm_f_find_2uh93hs((void *)&gm_l76, t270, t271);
                            uint8_t t272 = (uint8_t)((((uint8_t *)&gm_l76))[64] != 0);
                            if (!t272) gm_trap("unwrap of null", gm_srcg0ns322676oc, 536, 45);
                            uint64_t t273 = gm_f_line_of_c75gu2o(t268, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&gm_l76)));
                            gm_b16_8 t274 = gm_l1;
                            gm_tnpifv20irnph t275;
                            GM_ST(gm_b16_8, ((uint8_t *)&t275 + 0), t274);
                            gm_b16_8 t276 = gm_f_format_nll5o74((void *)NULL, cx, NULL, t275);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t277 = GM_LD(gm_b16_8, ((uint8_t *)&t276));
                            gm_tf1bjg81u0glv t278;
                            gm_f_mfail_uqq7o7g((void *)&t278, t273, t277);
                            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t278);
                            goto gm_fdone;
                        }
                        {
                            gm_b16_8 t279 = gm_l29;
                            GM_ST(uint8_t, (uint8_t *)&gm_l26 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l26 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l26 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l26), t279);
                            ((uint8_t *)&gm_l26)[16] = 1;
                        }
                        goto gm_lb31;
                    }
gm_lb32:;
                }
gm_lb31:;
                {
                    gm_b16_8 t280 = gm_l0;
                    gm_b16_8 t281 = gm_l4;
                    gm_b16_8 t282 = GM_LD(gm_b16_8, ((uint8_t *)&t281));
                    gm_b16_8 t283;
                    GM_ST(void *, (uint8_t *)&t283, (void *)(gm_sfvspsnv23gbt));
                    GM_ST(uintptr_t, (uint8_t *)&t283 + 8, (uintptr_t)(6));
                    gm_b16_8 t284 = gm_l1;
                    gm_f_dep_string_mmgrsgi((void *)&gm_l77, (void *)NULL, cx, NULL, t280, t282, t283, t284);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t285 = (uint8_t)!((((uint8_t *)&gm_l77))[0] != 0);
                if (t285) {
                } else {
                    gm_tf1bjg81u0glv t286 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l77) + 8));
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t286);
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l34), (((uint8_t *)&gm_l77) + 8), 24);
                }
                {
                    gm_b16_8 t287 = gm_l1;
                    uint64_t t288 = gm_l3;
                    gm_th2lqbo77pvsc t289 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l34));
                    gm_f_check_subdir_2uljb06((void *)&gm_l78, (void *)NULL, cx, NULL, t287, &t289, t288);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t290 = (uint8_t)!((((uint8_t *)&gm_l78))[0] != 0);
                if (t290) {
                } else {
                    gm_tf1bjg81u0glv t291 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l78) + 8));
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t291);
                    goto gm_fdone;
                }
                {
                    gm_b16_8 t292 = gm_l24;
                    gm_th2lqbo77pvsc t293 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l26));
                    gm_th2lqbo77pvsc t294 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l34));
                    gm_tt008mgut8glb t295;
                    GM_ST(gm_b16_8, ((uint8_t *)&t295 + 0), t292);
                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t295 + 16), t293);
                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t295 + 40), t294);
                    gm_tnlfbo6r4vlhg t296;
                    GM_ST(uint8_t, (uint8_t *)&t296 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t296 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t296 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t296 + 72, 0);
                    GM_ST(uint64_t, (uint8_t *)&t296 + 80, 0);
                    GM_ST(uint64_t, (uint8_t *)&t296 + 88, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t296 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_tt008mgut8glb, ((uint8_t *)&t296 + 8), t295);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 0;
                    GM_ST(gm_tnlfbo6r4vlhg, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t296);
                    goto gm_fdone;
                }
            }
gm_lb20:;
        }
gm_lb19:;
    }
    {
        gm_b16_8 t297 = gm_l4;
        gm_b16_8 t298 = GM_LD(gm_b16_8, ((uint8_t *)&t297));
        gm_b16_8 t299;
        GM_ST(void *, (uint8_t *)&t299, (void *)(gm_sd1smnnii4cig));
        GM_ST(uintptr_t, (uint8_t *)&t299 + 8, (uintptr_t)(6));
        gm_f_find_2uh93hs((void *)&gm_l80, t298, t299);
        {
            {
                uint8_t t300 = (uint8_t)((((uint8_t *)&gm_l80))[64] != 0);
                if (t300) {
                    goto gm_lb39;
                }
                gm_l79 = ((uint8_t)0);
                goto gm_lb38;
            }
gm_lb39:;
            {
                gm_l79 = ((uint8_t)1);
                goto gm_lb38;
            }
gm_lb40:;
            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 544, 8);
        }
gm_lb38:;
        uint8_t t301 = gm_l79;
        if (t301) {
            uint64_t t302 = gm_l3;
            gm_b16_8 t303 = gm_l1;
            gm_tnpifv20irnph t304;
            GM_ST(gm_b16_8, ((uint8_t *)&t304 + 0), t303);
            gm_b16_8 t305 = gm_f_format_p8qi5m3((void *)NULL, cx, NULL, t304);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t306 = GM_LD(gm_b16_8, ((uint8_t *)&t305));
            gm_tf1bjg81u0glv t307;
            gm_f_mfail_uqq7o7g((void *)&t307, t302, t306);
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t307);
            goto gm_fdone;
        }
        gm_b16_8 t308 = gm_l0;
        gm_b16_8 t309 = gm_l4;
        gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&t309));
        gm_b16_8 t311;
        GM_ST(void *, (uint8_t *)&t311, (void *)(gm_smimi08sfrg0n));
        GM_ST(uintptr_t, (uint8_t *)&t311 + 8, (uintptr_t)(4));
        gm_b16_8 t312 = gm_l1;
        gm_f_dep_string_mmgrsgi((void *)&gm_l81, (void *)NULL, cx, NULL, t308, t310, t311, t312);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t313 = (uint8_t)!((((uint8_t *)&gm_l81))[0] != 0);
        if (t313) {
        } else {
            gm_tf1bjg81u0glv t314 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l81) + 8));
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t314);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&gm_l35), (((uint8_t *)&gm_l81) + 8), 24);
        gm_b16_8 t315 = gm_l0;
        gm_b16_8 t316 = gm_l4;
        gm_b16_8 t317 = GM_LD(gm_b16_8, ((uint8_t *)&t316));
        gm_b16_8 t318;
        GM_ST(void *, (uint8_t *)&t318, (void *)(gm_s0k6ioi39f878));
        GM_ST(uintptr_t, (uint8_t *)&t318 + 8, (uintptr_t)(3));
        gm_b16_8 t319 = gm_l1;
        gm_f_dep_string_mmgrsgi((void *)&gm_l82, (void *)NULL, cx, NULL, t315, t317, t318, t319);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t320 = (uint8_t)!((((uint8_t *)&gm_l82))[0] != 0);
        if (t320) {
        } else {
            gm_tf1bjg81u0glv t321 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l82) + 8));
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t321);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&gm_l36), (((uint8_t *)&gm_l82) + 8), 24);
        {
            {
                {
                    {
                        uint8_t t322 = (uint8_t)((((uint8_t *)&gm_l35))[16] != 0);
                        if (t322) {
                            goto gm_lb44;
                        }
                        gm_l83 = ((uint8_t)1);
                        goto gm_lb43;
                    }
gm_lb44:;
                    {
                        gm_l83 = ((uint8_t)0);
                        goto gm_lb43;
                    }
gm_lb45:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 547, 8);
                }
gm_lb43:;
                uint8_t t323 = gm_l83;
                if (!t323) {
                    goto gm_lb42;
                }
                {
                    {
                        uint8_t t324 = (uint8_t)((((uint8_t *)&gm_l36))[16] != 0);
                        if (t324) {
                            goto gm_lb47;
                        }
                        gm_l84 = ((uint8_t)1);
                        goto gm_lb46;
                    }
gm_lb47:;
                    {
                        gm_l84 = ((uint8_t)0);
                        goto gm_lb46;
                    }
gm_lb48:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 547, 25);
                }
gm_lb46:;
                uint8_t t325 = gm_l84;
                if (!t325) {
                    goto gm_lb42;
                }
                {
                    uint64_t t326 = gm_l3;
                    gm_b16_8 t327 = gm_l1;
                    gm_tnpifv20irnph t328;
                    GM_ST(gm_b16_8, ((uint8_t *)&t328 + 0), t327);
                    gm_b16_8 t329 = gm_f_format_5bo63p7((void *)NULL, cx, NULL, t328);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&t329));
                    gm_tf1bjg81u0glv t331;
                    gm_f_mfail_uqq7o7g((void *)&t331, t326, t330);
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t331);
                    goto gm_fdone;
                }
            }
gm_lb42:;
        }
gm_lb41:;
    }
    {
        {
            {
                uint8_t t332 = (uint8_t)((((uint8_t *)&gm_l35))[16] != 0);
                if (!t332) {
                    goto gm_lb50;
                }
                gm_b16_8 t333 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l35));
                gm_l37 = t333;
                {
                    gm_b16_8 t334;
                    GM_ST(void *, (uint8_t *)&t334, (void *)(gm_s420tm9ua7ggg));
                    GM_ST(uintptr_t, (uint8_t *)&t334 + 8, (uintptr_t)(3));
                    gm_b16_8 t335;
                    GM_ST(void *, (uint8_t *)&t335, (void *)(gm_s0jho24omhfui));
                    GM_ST(uintptr_t, (uint8_t *)&t335 + 8, (uintptr_t)(6));
                    gm_b16_8 t336;
                    GM_ST(void *, (uint8_t *)&t336, (void *)(gm_sf9ilivr4c86m));
                    GM_ST(uintptr_t, (uint8_t *)&t336 + 8, (uintptr_t)(3));
                    gm_b16_8 t337;
                    GM_ST(void *, (uint8_t *)&t337, (void *)(gm_sfvspsnv23gbt));
                    GM_ST(uintptr_t, (uint8_t *)&t337 + 8, (uintptr_t)(6));
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l38 + 0), t334);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l38 + 16), t335);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l38 + 32), t336);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l38 + 48), t337);
                }
                {
                    gm_b16_8 t338 = GM_LD(gm_b16_8, ((uint8_t *)&F.l38));
                    gm_b16_8 t339 = GM_LD(gm_b16_8, (((uint8_t *)&F.l38) + 16));
                    gm_b16_8 t340 = GM_LD(gm_b16_8, (((uint8_t *)&F.l38) + 32));
                    gm_b16_8 t341 = GM_LD(gm_b16_8, (((uint8_t *)&F.l38) + 48));
                    gm_tdmi4fk9nhqa7 t342;
                    GM_ST(gm_b16_8, ((uint8_t *)&t342 + 0), t338);
                    GM_ST(gm_b16_8, ((uint8_t *)&t342 + 16), t339);
                    GM_ST(gm_b16_8, ((uint8_t *)&t342 + 32), t340);
                    GM_ST(gm_b16_8, ((uint8_t *)&t342 + 48), t341);
                    F.l39 = t342;
                }
                void * t343 = (void *)((uint8_t *)&F.l39);
                uint64_t t344 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t345;
                GM_ST(void *, (uint8_t *)&t345, (void *)(((uint8_t *)t343 + (uintptr_t)((uint64_t)0ULL) * 16)));
                GM_ST(uintptr_t, (uint8_t *)&t345 + 8, (uintptr_t)(t344));
                gm_l40 = t345;
                gm_l41 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t346 = gm_l41;
                        uint64_t t347 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                        uint8_t t348 = (t346 < t347);
                        if (!t348) {
                            goto gm_lb51;
                        }
                        {
                            void * t349 = GM_LD(void *, ((uint8_t *)&gm_l40));
                            uint64_t t350 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                            uint64_t t351 = gm_l41;
                            {
                                {
                                    gm_b16_8 t352 = GM_LD(gm_b16_8, (((uint8_t *)t349) + (uintptr_t)t351 * 16));
                                    gm_l42 = t352;
                                    gm_b16_8 t353 = gm_l4;
                                    gm_b16_8 t354 = GM_LD(gm_b16_8, ((uint8_t *)&t353));
                                    gm_b16_8 t355 = gm_l42;
                                    gm_f_find_2uh93hs((void *)&gm_l86, t354, t355);
                                    {
                                        {
                                            uint8_t t356 = (uint8_t)((((uint8_t *)&gm_l86))[64] != 0);
                                            if (t356) {
                                                goto gm_lb57;
                                            }
                                            gm_l85 = ((uint8_t)0);
                                            goto gm_lb56;
                                        }
gm_lb57:;
                                        {
                                            gm_l85 = ((uint8_t)1);
                                            goto gm_lb56;
                                        }
gm_lb58:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 552, 16);
                                    }
gm_lb56:;
                                    uint8_t t357 = gm_l85;
                                    if (t357) {
                                        uint64_t t358 = gm_l3;
                                        gm_b16_8 t359 = gm_l42;
                                        gm_b16_8 t360 = gm_l1;
                                        gm_t6j6smj7qoctu t361;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t361 + 0), t359);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t361 + 16), t360);
                                        gm_b16_8 t362 = gm_f_format_64tgs30((void *)NULL, cx, NULL, &t361);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t363 = GM_LD(gm_b16_8, ((uint8_t *)&t362));
                                        gm_tf1bjg81u0glv t364;
                                        gm_f_mfail_uqq7o7g((void *)&t364, t358, t363);
                                        memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                                        ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t364);
                                        goto gm_fdone;
                                    }
                                    goto gm_lb54;
                                }
gm_lb55:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 551, 9);
                            }
gm_lb54:;
                        }
gm_lb53:;
                        uint64_t t365 = gm_l41;
                        uint64_t t366 = (uint64_t)((uint64_t)t365 + (uint64_t)((uint64_t)1ULL));
                        gm_l41 = t366;
                    }
                }
gm_lb51:;
                {
                    gm_b16_8 t367 = gm_l0;
                    gm_b16_8 t368 = gm_l4;
                    gm_b16_8 t369 = GM_LD(gm_b16_8, ((uint8_t *)&t368));
                    gm_b16_8 t370;
                    GM_ST(void *, (uint8_t *)&t370, (void *)(gm_sla3alt5340mf));
                    GM_ST(uintptr_t, (uint8_t *)&t370 + 8, (uintptr_t)(7));
                    gm_b16_8 t371 = gm_l1;
                    gm_f_dep_string_mmgrsgi((void *)&gm_l87, (void *)NULL, cx, NULL, t367, t369, t370, t371);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t372 = (uint8_t)!((((uint8_t *)&gm_l87))[0] != 0);
                if (t372) {
                } else {
                    gm_tf1bjg81u0glv t373 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l87) + 8));
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t373);
                    goto gm_fdone;
                }
                {
                }
                uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                uint8_t t375 = ((t374 == ((uint64_t)0ULL)));
                if (t375) {
                    uint64_t t376 = gm_l3;
                    gm_b16_8 t377 = gm_l1;
                    gm_tnpifv20irnph t378;
                    GM_ST(gm_b16_8, ((uint8_t *)&t378 + 0), t377);
                    gm_b16_8 t379 = gm_f_format_dd3t0vb((void *)NULL, cx, NULL, t378);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t380 = GM_LD(gm_b16_8, ((uint8_t *)&t379));
                    gm_tf1bjg81u0glv t381;
                    gm_f_mfail_uqq7o7g((void *)&t381, t376, t380);
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t381);
                    goto gm_fdone;
                }
                {
                    gm_b16_8 t382 = gm_l37;
                    gm_tnlfbo6r4vlhg t383;
                    memset(&t383, 0, sizeof t383);
                    GM_ST(uint8_t, ((uint8_t *)&t383 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&t383 + 8), t382);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 0;
                    GM_ST(gm_tnlfbo6r4vlhg, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t383);
                    goto gm_fdone;
                }
            }
gm_lb50:;
        }
gm_lb49:;
    }
    {
        uint8_t t384 = (uint8_t)((((uint8_t *)&gm_l36))[16] != 0);
        if (!t384) gm_trap("unwrap of null", gm_srcg0ns322676oc, 559, 12);
        gm_b16_8 t385 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l36));
        gm_l43 = t385;
        gm_b16_8 t386 = gm_l43;
        gm_b16_8 t387 = gm_f_normalize_url_faghdja(t386);
        gm_l88 = t387;
        uint64_t t388 = GM_LD(uint64_t, (((uint8_t *)&gm_l88) + 8));
        uint8_t t389 = ((t388 == ((uint64_t)0ULL)));
        if (t389) {
            uint64_t t390 = gm_l3;
            gm_b16_8 t391 = gm_l1;
            gm_tnpifv20irnph t392;
            GM_ST(gm_b16_8, ((uint8_t *)&t392 + 0), t391);
            gm_b16_8 t393 = gm_f_format_fn68qf0((void *)NULL, cx, NULL, t392);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t394 = GM_LD(gm_b16_8, ((uint8_t *)&t393));
            gm_tf1bjg81u0glv t395;
            gm_f_mfail_uqq7o7g((void *)&t395, t390, t394);
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t395);
            goto gm_fdone;
        }
        {
            {
                {
                    gm_b16_8 t396 = gm_l43;
                    gm_b16_8 t397 = gm_f_trim_ascii_c9j36d1(t396);
                    gm_f_url_problem_38kdh3a((void *)&gm_l89, (void *)NULL, cx, NULL, t397);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t398 = (uint8_t)((((uint8_t *)&gm_l89))[16] != 0);
                if (!t398) {
                    goto gm_lb60;
                }
                gm_b16_8 t399 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l89));
                gm_l44 = t399;
                {
                    uint64_t t400 = gm_l3;
                    gm_b16_8 t401 = gm_l1;
                    gm_b16_8 t402 = gm_l44;
                    gm_t6j6smj7qoctu t403;
                    GM_ST(gm_b16_8, ((uint8_t *)&t403 + 0), t401);
                    GM_ST(gm_b16_8, ((uint8_t *)&t403 + 16), t402);
                    gm_b16_8 t404 = gm_f_format_7sbr40s((void *)NULL, cx, NULL, &t403);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t405 = GM_LD(gm_b16_8, ((uint8_t *)&t404));
                    gm_tf1bjg81u0glv t406;
                    gm_f_mfail_uqq7o7g((void *)&t406, t400, t405);
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t406);
                    goto gm_fdone;
                }
            }
gm_lb60:;
        }
gm_lb59:;
        gm_trqfvmjtt4sij t407;
        gm_f_list_epvducg((void *)&t407, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l45 = t407;
        gm_b16_8 t408;
        GM_ST(void *, (uint8_t *)&t408, (void *)(gm_sla3alt5340mf));
        GM_ST(uintptr_t, (uint8_t *)&t408 + 8, (uintptr_t)(7));
        gm_b16_8 t409;
        GM_ST(void *, (uint8_t *)&t409, (void *)(gm_s420tm9ua7ggg));
        GM_ST(uintptr_t, (uint8_t *)&t409 + 8, (uintptr_t)(3));
        gm_b16_8 t410;
        GM_ST(void *, (uint8_t *)&t410, (void *)(gm_s0jho24omhfui));
        GM_ST(uintptr_t, (uint8_t *)&t410 + 8, (uintptr_t)(6));
        gm_b16_8 t411;
        GM_ST(void *, (uint8_t *)&t411, (void *)(gm_sf9ilivr4c86m));
        GM_ST(uintptr_t, (uint8_t *)&t411 + 8, (uintptr_t)(3));
        GM_ST(gm_b16_8, ((uint8_t *)&F.l46 + 0), t408);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l46 + 16), t409);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l46 + 32), t410);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l46 + 48), t411);
        gm_b16_8 t412 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
        gm_b16_8 t413 = GM_LD(gm_b16_8, (((uint8_t *)&F.l46) + 16));
        gm_b16_8 t414 = GM_LD(gm_b16_8, (((uint8_t *)&F.l46) + 32));
        gm_b16_8 t415 = GM_LD(gm_b16_8, (((uint8_t *)&F.l46) + 48));
        gm_tdmi4fk9nhqa7 t416;
        GM_ST(gm_b16_8, ((uint8_t *)&t416 + 0), t412);
        GM_ST(gm_b16_8, ((uint8_t *)&t416 + 16), t413);
        GM_ST(gm_b16_8, ((uint8_t *)&t416 + 32), t414);
        GM_ST(gm_b16_8, ((uint8_t *)&t416 + 48), t415);
        F.l47 = t416;
        void * t417 = (void *)((uint8_t *)&F.l47);
        uint64_t t418 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t419;
        GM_ST(void *, (uint8_t *)&t419, (void *)(((uint8_t *)t417 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t419 + 8, (uintptr_t)(t418));
        gm_l48 = t419;
        gm_l49 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t420 = gm_l49;
                uint64_t t421 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                uint8_t t422 = (t420 < t421);
                if (!t422) {
                    goto gm_lb61;
                }
                {
                    void * t423 = GM_LD(void *, ((uint8_t *)&gm_l48));
                    uint64_t t424 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                    uint64_t t425 = gm_l49;
                    {
                        {
                            gm_b16_8 t426 = GM_LD(gm_b16_8, (((uint8_t *)t423) + (uintptr_t)t425 * 16));
                            gm_l50 = t426;
                            gm_b16_8 t427 = gm_l4;
                            gm_b16_8 t428 = GM_LD(gm_b16_8, ((uint8_t *)&t427));
                            gm_b16_8 t429 = gm_l50;
                            gm_f_find_2uh93hs((void *)&gm_l91, t428, t429);
                            {
                                {
                                    uint8_t t430 = (uint8_t)((((uint8_t *)&gm_l91))[64] != 0);
                                    if (t430) {
                                        goto gm_lb67;
                                    }
                                    gm_l90 = ((uint8_t)0);
                                    goto gm_lb66;
                                }
gm_lb67:;
                                {
                                    gm_l90 = ((uint8_t)1);
                                    goto gm_lb66;
                                }
gm_lb68:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 566, 12);
                            }
gm_lb66:;
                            uint8_t t431 = gm_l90;
                            if (t431) {
                                void * t432 = (void *)((uint8_t *)&F.l45);
                                gm_b16_8 t433 = gm_l50;
                                gm_b0_1 t434 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t432, t433);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb64;
                        }
gm_lb65:;
                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 565, 5);
                    }
gm_lb64:;
                }
gm_lb63:;
                uint64_t t435 = gm_l49;
                uint64_t t436 = (uint64_t)((uint64_t)t435 + (uint64_t)((uint64_t)1ULL));
                gm_l49 = t436;
            }
        }
gm_lb61:;
    }
    {
        uint64_t t437 = GM_LD(uint64_t, (((uint8_t *)&F.l45) + 8));
        uint8_t t438 = (t437 > ((uint64_t)1ULL));
        if (t438) {
            uint64_t t439 = gm_l3;
            gm_b16_8 t440 = gm_l1;
            void * t441 = GM_LD(void *, ((uint8_t *)&F.l45));
            uint64_t t442 = GM_LD(uint64_t, (((uint8_t *)&F.l45) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t442)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t442, gm_srcg0ns322676oc, 572, 13);
            gm_b16_8 t443 = GM_LD(gm_b16_8, (((uint8_t *)t441) + (uintptr_t)((uint64_t)0ULL) * 16));
            void * t444 = GM_LD(void *, ((uint8_t *)&F.l45));
            uint64_t t445 = GM_LD(uint64_t, (((uint8_t *)&F.l45) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t445)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t445, gm_srcg0ns322676oc, 573, 13);
            gm_b16_8 t446 = GM_LD(gm_b16_8, (((uint8_t *)t444) + (uintptr_t)((uint64_t)1ULL) * 16));
            gm_tfeab279c16rr t447;
            GM_ST(gm_b16_8, ((uint8_t *)&t447 + 0), t440);
            GM_ST(gm_b16_8, ((uint8_t *)&t447 + 16), t443);
            GM_ST(gm_b16_8, ((uint8_t *)&t447 + 32), t446);
            gm_b16_8 t448 = gm_f_format_4af676s((void *)NULL, cx, NULL, &t447);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t449 = GM_LD(gm_b16_8, ((uint8_t *)&t448));
            gm_tf1bjg81u0glv t450;
            gm_f_mfail_uqq7o7g((void *)&t450, t439, t449);
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t450);
            goto gm_fdone;
        }
        memset(&F.l51, 0, sizeof F.l51);
        GM_ST(uint8_t, ((uint8_t *)&F.l51 + 0), ((uint8_t)0ULL));
        {
            {
                {
                    gm_b16_8 t451 = gm_l0;
                    gm_b16_8 t452 = gm_l4;
                    gm_b16_8 t453 = GM_LD(gm_b16_8, ((uint8_t *)&t452));
                    gm_b16_8 t454;
                    GM_ST(void *, (uint8_t *)&t454, (void *)(gm_sla3alt5340mf));
                    GM_ST(uintptr_t, (uint8_t *)&t454 + 8, (uintptr_t)(7));
                    gm_b16_8 t455 = gm_l1;
                    gm_f_dep_string_mmgrsgi((void *)&gm_l92, (void *)NULL, cx, NULL, t451, t453, t454, t455);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t456 = (uint8_t)!((((uint8_t *)&gm_l92))[0] != 0);
                if (t456) {
                } else {
                    gm_tf1bjg81u0glv t457 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l92) + 8));
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t457);
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l93), (((uint8_t *)&gm_l92) + 8), 24);
                }
                uint8_t t458 = (uint8_t)((((uint8_t *)&gm_l93))[16] != 0);
                if (!t458) {
                    goto gm_lb70;
                }
                gm_b16_8 t459 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l93));
                gm_l52 = t459;
                {
                    gm_b16_8 t460 = gm_l52;
                    gm_b16_8 t461 = gm_f_trim_ascii_c9j36d1(t460);
                    gm_f_parse_version_req_alipvfi((void *)&gm_l94, (void *)NULL, cx, NULL, t461);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t462 = (uint8_t)!((((uint8_t *)&gm_l94))[0] != 0);
                if (t462) {
                    memmove(((uint8_t *)&F.l54), (((uint8_t *)&gm_l94) + 8), 40);
                } else {
                    gm_b16_8 t463 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l94) + 8));
                    gm_l53 = t463;
                    {
                        gm_b16_8 t464 = gm_l0;
                        gm_b16_8 t465 = gm_l4;
                        gm_b16_8 t466 = GM_LD(gm_b16_8, ((uint8_t *)&t465));
                        gm_b16_8 t467;
                        GM_ST(void *, (uint8_t *)&t467, (void *)(gm_sla3alt5340mf));
                        GM_ST(uintptr_t, (uint8_t *)&t467 + 8, (uintptr_t)(7));
                        gm_f_find_2uh93hs((void *)&gm_l95, t466, t467);
                        uint8_t t468 = (uint8_t)((((uint8_t *)&gm_l95))[64] != 0);
                        if (!t468) gm_trap("unwrap of null", gm_srcg0ns322676oc, 579, 41);
                        uint64_t t469 = gm_f_line_of_c75gu2o(t464, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&gm_l95)));
                        gm_b16_8 t470 = gm_l52;
                        gm_b16_8 t471 = gm_l53;
                        gm_t6j6smj7qoctu t472;
                        GM_ST(gm_b16_8, ((uint8_t *)&t472 + 0), t470);
                        GM_ST(gm_b16_8, ((uint8_t *)&t472 + 16), t471);
                        gm_b16_8 t473 = gm_f_format_pah1p62((void *)NULL, cx, NULL, &t472);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t474 = GM_LD(gm_b16_8, ((uint8_t *)&t473));
                        gm_tf1bjg81u0glv t475;
                        gm_f_mfail_uqq7o7g((void *)&t475, t469, t474);
                        memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                        ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t475);
                        goto gm_fdone;
                    }
                }
                {
                    gm_tin97tt4ud0s1 t476 = GM_LD(gm_tin97tt4ud0s1, ((uint8_t *)&F.l54));
                    GM_ST(uint8_t, (uint8_t *)&F.l51 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l51 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l51 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&F.l51 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&F.l51 + 8), t476);
                }
                goto gm_lb69;
            }
gm_lb70:;
            {
                {
                    {
                        gm_b16_8 t477 = gm_l0;
                        gm_b16_8 t478 = gm_l4;
                        gm_b16_8 t479 = GM_LD(gm_b16_8, ((uint8_t *)&t478));
                        gm_b16_8 t480;
                        GM_ST(void *, (uint8_t *)&t480, (void *)(gm_s420tm9ua7ggg));
                        GM_ST(uintptr_t, (uint8_t *)&t480 + 8, (uintptr_t)(3));
                        gm_b16_8 t481 = gm_l1;
                        gm_f_dep_string_mmgrsgi((void *)&gm_l96, (void *)NULL, cx, NULL, t477, t479, t480, t481);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t482 = (uint8_t)!((((uint8_t *)&gm_l96))[0] != 0);
                    if (t482) {
                    } else {
                        gm_tf1bjg81u0glv t483 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l96) + 8));
                        memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                        ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t483);
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&gm_l97), (((uint8_t *)&gm_l96) + 8), 24);
                    }
                    uint8_t t484 = (uint8_t)((((uint8_t *)&gm_l97))[16] != 0);
                    if (!t484) {
                        goto gm_lb72;
                    }
                    gm_b16_8 t485 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l97));
                    gm_l55 = t485;
                    {
                        gm_b16_8 t486 = gm_l55;
                        GM_ST(uint8_t, (uint8_t *)&F.l51 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l51 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l51 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l51 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l51 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l51 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&F.l51 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&F.l51 + 8), t486);
                    }
                    goto gm_lb71;
                }
gm_lb72:;
                {
                    {
                        {
                            gm_b16_8 t487 = gm_l0;
                            gm_b16_8 t488 = gm_l4;
                            gm_b16_8 t489 = GM_LD(gm_b16_8, ((uint8_t *)&t488));
                            gm_b16_8 t490;
                            GM_ST(void *, (uint8_t *)&t490, (void *)(gm_s0jho24omhfui));
                            GM_ST(uintptr_t, (uint8_t *)&t490 + 8, (uintptr_t)(6));
                            gm_b16_8 t491 = gm_l1;
                            gm_f_dep_string_mmgrsgi((void *)&gm_l98, (void *)NULL, cx, NULL, t487, t489, t490, t491);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t492 = (uint8_t)!((((uint8_t *)&gm_l98))[0] != 0);
                        if (t492) {
                        } else {
                            gm_tf1bjg81u0glv t493 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l98) + 8));
                            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t493);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l99), (((uint8_t *)&gm_l98) + 8), 24);
                        }
                        uint8_t t494 = (uint8_t)((((uint8_t *)&gm_l99))[16] != 0);
                        if (!t494) {
                            goto gm_lb74;
                        }
                        gm_b16_8 t495 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l99));
                        gm_l56 = t495;
                        {
                            gm_b16_8 t496 = gm_l56;
                            GM_ST(uint8_t, (uint8_t *)&F.l51 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l51 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l51 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l51 + 24, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l51 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l51 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&F.l51 + 0), ((uint8_t)3ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&F.l51 + 8), t496);
                        }
                        goto gm_lb73;
                    }
gm_lb74:;
                    {
                        {
                            {
                                gm_b16_8 t497 = gm_l0;
                                gm_b16_8 t498 = gm_l4;
                                gm_b16_8 t499 = GM_LD(gm_b16_8, ((uint8_t *)&t498));
                                gm_b16_8 t500;
                                GM_ST(void *, (uint8_t *)&t500, (void *)(gm_sf9ilivr4c86m));
                                GM_ST(uintptr_t, (uint8_t *)&t500 + 8, (uintptr_t)(3));
                                gm_b16_8 t501 = gm_l1;
                                gm_f_dep_string_mmgrsgi((void *)&gm_l100, (void *)NULL, cx, NULL, t497, t499, t500, t501);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t502 = (uint8_t)!((((uint8_t *)&gm_l100))[0] != 0);
                            if (t502) {
                            } else {
                                gm_tf1bjg81u0glv t503 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l100) + 8));
                                memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                                ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t503);
                                goto gm_fdone;
                            }
                            {
                                memmove(((uint8_t *)&gm_l101), (((uint8_t *)&gm_l100) + 8), 24);
                            }
                            uint8_t t504 = (uint8_t)((((uint8_t *)&gm_l101))[16] != 0);
                            if (!t504) {
                                goto gm_lb76;
                            }
                            gm_b16_8 t505 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l101));
                            gm_l57 = t505;
                            uint64_t t506 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                            uint8_t t507 = (t506 > ((uint64_t)0ULL));
                            gm_l58 = t507;
                            gm_b16_8 t508 = gm_l57;
                            gm_l59 = t508;
                            gm_l60 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t509 = gm_l60;
                                    uint64_t t510 = GM_LD(uint64_t, (((uint8_t *)&gm_l59) + 8));
                                    uint8_t t511 = (t509 < t510);
                                    if (!t511) {
                                        goto gm_lb77;
                                    }
                                    {
                                        void * t512 = GM_LD(void *, ((uint8_t *)&gm_l59));
                                        uint64_t t513 = GM_LD(uint64_t, (((uint8_t *)&gm_l59) + 8));
                                        uint64_t t514 = gm_l60;
                                        {
                                            {
                                                uint8_t t515 = GM_LD(uint8_t, (((uint8_t *)t512) + (uintptr_t)t514 * 1));
                                                gm_l61 = t515;
                                                uint8_t t516 = gm_l61;
                                                uint8_t t517 = gm_f_is_hex_digit_q8s6utq(t516);
                                                uint8_t t518 = (uint8_t)!t517;
                                                if (t518) {
                                                    gm_l58 = ((uint8_t)0);
                                                }
                                                goto gm_lb80;
                                            }
gm_lb81:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 588, 9);
                                        }
gm_lb80:;
                                    }
gm_lb79:;
                                    uint64_t t519 = gm_l60;
                                    uint64_t t520 = (uint64_t)((uint64_t)t519 + (uint64_t)((uint64_t)1ULL));
                                    gm_l60 = t520;
                                }
                            }
gm_lb77:;
                            uint8_t t521 = gm_l58;
                            uint8_t t522 = (uint8_t)!t521;
                            if (t522) {
                                uint64_t t523 = gm_l3;
                                gm_b16_8 t524 = gm_l1;
                                gm_tnpifv20irnph t525;
                                GM_ST(gm_b16_8, ((uint8_t *)&t525 + 0), t524);
                                gm_b16_8 t526 = gm_f_format_ll295o3((void *)NULL, cx, NULL, t525);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t527 = GM_LD(gm_b16_8, ((uint8_t *)&t526));
                                gm_tf1bjg81u0glv t528;
                                gm_f_mfail_uqq7o7g((void *)&t528, t523, t527);
                                memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                                ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t528);
                                goto gm_fdone;
                            }
                            {
                                gm_b16_8 t529 = gm_l57;
                                gm_b16_8 t530 = gm_f_lower_ascii_uggh3ca((void *)NULL, cx, NULL, t529);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l51 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l51 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l51 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l51 + 24, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l51 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l51 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l51 + 0), ((uint8_t)4ULL));
                                GM_ST(gm_b16_8, ((uint8_t *)&F.l51 + 8), t530);
                            }
                            goto gm_lb75;
                        }
gm_lb76:;
                    }
gm_lb75:;
                }
gm_lb73:;
            }
gm_lb71:;
        }
gm_lb69:;
    }
    {
        gm_b16_8 t531 = gm_l0;
        gm_b16_8 t532 = gm_l4;
        gm_b16_8 t533 = GM_LD(gm_b16_8, ((uint8_t *)&t532));
        gm_b16_8 t534;
        GM_ST(void *, (uint8_t *)&t534, (void *)(gm_sfvspsnv23gbt));
        GM_ST(uintptr_t, (uint8_t *)&t534 + 8, (uintptr_t)(6));
        gm_b16_8 t535 = gm_l1;
        gm_f_dep_string_mmgrsgi((void *)&gm_l102, (void *)NULL, cx, NULL, t531, t533, t534, t535);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t536 = (uint8_t)!((((uint8_t *)&gm_l102))[0] != 0);
        if (t536) {
        } else {
            gm_tf1bjg81u0glv t537 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l102) + 8));
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t537);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&gm_l62), (((uint8_t *)&gm_l102) + 8), 24);
        gm_b16_8 t538 = gm_l1;
        uint64_t t539 = gm_l3;
        gm_th2lqbo77pvsc t540 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l62));
        gm_f_check_subdir_2uljb06((void *)&gm_l103, (void *)NULL, cx, NULL, t538, &t540, t539);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t541 = (uint8_t)!((((uint8_t *)&gm_l103))[0] != 0);
        if (t541) {
        } else {
            gm_tf1bjg81u0glv t542 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l103) + 8));
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t542);
            goto gm_fdone;
        }
        gm_b16_8 t543 = gm_l43;
        gm_toq2f2q4opoa3 t544 = GM_LD(gm_toq2f2q4opoa3, ((uint8_t *)&F.l51));
        gm_th2lqbo77pvsc t545 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l62));
        gm_te5jk64pjl28k t546;
        GM_ST(gm_b16_8, ((uint8_t *)&t546 + 0), t543);
        GM_ST(gm_toq2f2q4opoa3, ((uint8_t *)&t546 + 16), t544);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t546 + 64), t545);
        gm_tnlfbo6r4vlhg t547;
        GM_ST(uint8_t, (uint8_t *)&t547 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t547 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t547 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t547 + 0), ((uint8_t)1ULL));
        GM_ST(gm_te5jk64pjl28k, ((uint8_t *)&t547 + 8), t546);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 0;
        GM_ST(gm_tnlfbo6r4vlhg, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t547);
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
__attribute__((aligned(4))) void gm_f_parse_dependency_8qmcjrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, const void * a2, uint64_t a3) {
    struct gm_fr_parse_dependency_8qmcjrm F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l1; /* name */
    uint64_t gm_l3; /* line */
    gm_b16_8 gm_l4; /* t */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l8; /* known */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l11; /* k */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_b16_8 gm_l17; /* k */
    gm_b16_8 gm_l18; /* url0 */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    gm_b16_8 gm_l23; /* k */
    gm_b16_8 gm_l24; /* url */
    gm_b16_8 gm_l25; /* p */
    gm_th2lqbo77pvsc gm_l26; /* sha */
    gm_b16_8 gm_l27; /* h0 */
    gm_b16_8 gm_l28; /* h1 */
    gm_b16_8 gm_l29; /* h */
    uint8_t gm_l30; /* ok */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint8_t gm_l33; /* c */
    gm_th2lqbo77pvsc gm_l34; /* subdir */
    gm_th2lqbo77pvsc gm_l35; /* path */
    gm_th2lqbo77pvsc gm_l36; /* git_url */
    gm_b16_8 gm_l37; /* p */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    gm_b16_8 gm_l42; /* k */
    gm_b16_8 gm_l43; /* url */
    gm_b16_8 gm_l44; /* p */
    gm_b16_8 gm_l48; /* <tmp> */
    uint64_t gm_l49; /* <tmp> */
    gm_b16_8 gm_l50; /* k */
    gm_b16_8 gm_l52; /* v */
    gm_b16_8 gm_l53; /* e */
    gm_b16_8 gm_l55; /* v */
    gm_b16_8 gm_l56; /* v */
    gm_b16_8 gm_l57; /* v */
    uint8_t gm_l58; /* ok */
    gm_b16_8 gm_l59; /* <tmp> */
    uint64_t gm_l60; /* <tmp> */
    uint8_t gm_l61; /* c */
    gm_th2lqbo77pvsc gm_l62; /* subdir */
    GM_STACK_CHECK(&F, 8556u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_th2lqbo77pvsc gm_l63;
    uint8_t gm_l64;
    gm_tc5kq8ijf8v7q gm_l65;
    gm_tccklsmdasd9s gm_l66;
    gm_th2lqbo77pvsc gm_l67;
    uint8_t gm_l68;
    gm_tc5kq8ijf8v7q gm_l69;
    gm_b16_8 gm_l70;
    gm_th2lqbo77pvsc gm_l71;
    gm_tccklsmdasd9s gm_l72;
    gm_th2lqbo77pvsc gm_l73;
    gm_b16_8 gm_l74;
    gm_th2lqbo77pvsc gm_l75;
    gm_tc5kq8ijf8v7q gm_l76;
    gm_tccklsmdasd9s gm_l77;
    gm_t6h2b31csotun gm_l78;
    uint8_t gm_l79;
    gm_tc5kq8ijf8v7q gm_l80;
    gm_tccklsmdasd9s gm_l81;
    gm_tccklsmdasd9s gm_l82;
    uint8_t gm_l83;
    uint8_t gm_l84;
    uint8_t gm_l85;
    gm_tc5kq8ijf8v7q gm_l86;
    gm_tccklsmdasd9s gm_l87;
    gm_b16_8 gm_l88;
    gm_th2lqbo77pvsc gm_l89;
    uint8_t gm_l90;
    gm_tc5kq8ijf8v7q gm_l91;
    gm_tccklsmdasd9s gm_l92;
    gm_th2lqbo77pvsc gm_l93;
    gm_t62efos6ssciq gm_l94;
    gm_tc5kq8ijf8v7q gm_l95;
    gm_tccklsmdasd9s gm_l96;
    gm_th2lqbo77pvsc gm_l97;
    gm_tccklsmdasd9s gm_l98;
    gm_th2lqbo77pvsc gm_l99;
    gm_tccklsmdasd9s gm_l100;
    gm_th2lqbo77pvsc gm_l101;
    gm_tccklsmdasd9s gm_l102;
    gm_t6h2b31csotun gm_l103;
    {
        gm_ts70rdvc2i1hf t83 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)a2));
        gm_f_as_table_njgivq6((void *)&gm_l63, &t83);
        uint8_t t84 = (uint8_t)((((uint8_t *)&gm_l63))[16] != 0);
        if (t84) {
            gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l63));
            gm_l4 = t85;
        } else {
            uint64_t t86 = gm_l3;
            gm_b16_8 t87 = gm_l1;
            gm_tnpifv20irnph t88;
            GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t87);
            gm_b16_8 t89 = gm_f_format_9d8u2dd_sso7d0d((void *)NULL, cx, NULL, t88);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
            gm_tf1bjg81u0glv t91;
            gm_f_mfail_uqq7o7g((void *)&t91, t86, t90);
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t91);
            goto gm_fdone;
        }
        gm_b16_8 t92 = gm_l4;
        gm_l5 = t92;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t93 = gm_l6;
                uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t95 = (t93 < t94);
                if (!t95) {
                    goto gm_lb1;
                }
                {
                    void * t96 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t98 = gm_l6;
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t96) + (uintptr_t)t98 * 64), 64);
                            gm_l8 = ((uint8_t)0);
                            void * t99 = (void *)((uint8_t *)gm_c8ntip3shof);
                            uint64_t t100 = ((uintptr_t)((uint64_t)10ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t101;
                            GM_ST(void *, (uint8_t *)&t101, (void *)(((uint8_t *)t99 + (uintptr_t)((uint64_t)0ULL) * 16)));
                            GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(t100));
                            gm_l9 = t101;
                            gm_l10 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t102 = gm_l10;
                                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                    uint8_t t104 = (t102 < t103);
                                    if (!t104) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t105 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                        uint64_t t107 = gm_l10;
                                        {
                                            {
                                                gm_b16_8 t108 = GM_LD(gm_b16_8, (((uint8_t *)t105) + (uintptr_t)t107 * 16));
                                                gm_l11 = t108;
                                                gm_b16_8 t109 = gm_l11;
                                                gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                                uint8_t t111 = (gm_eq0iqiubfm7e(((uint8_t *)&t109), ((uint8_t *)&t110)));
                                                if (t111) {
                                                    gm_l8 = ((uint8_t)1);
                                                }
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 505, 9);
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    uint64_t t112 = gm_l10;
                                    uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
                                    gm_l10 = t113;
                                }
                            }
gm_lb6:;
                            uint8_t t114 = gm_l8;
                            uint8_t t115 = (uint8_t)!t114;
                            if (t115) {
                                gm_b16_8 t116 = gm_l0;
                                uint64_t t117 = gm_f_line_of_c75gu2o(t116, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l7)));
                                gm_b16_8 t118 = gm_l1;
                                gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                gm_t6j6smj7qoctu t120;
                                GM_ST(gm_b16_8, ((uint8_t *)&t120 + 0), t118);
                                GM_ST(gm_b16_8, ((uint8_t *)&t120 + 16), t119);
                                gm_b16_8 t121 = gm_f_format_je4jsfp_sso7d0d((void *)NULL, cx, NULL, &t120);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t122 = GM_LD(gm_b16_8, ((uint8_t *)&t121));
                                gm_tf1bjg81u0glv t123;
                                gm_f_mfail_uqq7o7g((void *)&t123, t117, t122);
                                memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                                ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t123);
                                goto gm_fdone;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 503, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t124 = gm_l6;
                uint64_t t125 = (uint64_t)((uint64_t)t124 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t125;
            }
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t126;
        gm_f_list_epvducg_sso7d0d((void *)&t126, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t126;
        gm_b16_8 t127;
        GM_ST(void *, (uint8_t *)&t127, (void *)(gm_smimi08sfrg0n));
        GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(4));
        gm_b16_8 t128;
        GM_ST(void *, (uint8_t *)&t128, (void *)(gm_s0k6ioi39f878));
        GM_ST(uintptr_t, (uint8_t *)&t128 + 8, (uintptr_t)(3));
        gm_b16_8 t129;
        GM_ST(void *, (uint8_t *)&t129, (void *)(gm_sa2h9vonan0ma));
        GM_ST(uintptr_t, (uint8_t *)&t129 + 8, (uintptr_t)(3));
        GM_ST(gm_b16_8, ((uint8_t *)&F.l13 + 0), t127);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l13 + 16), t128);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l13 + 32), t129);
        gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
        gm_b16_8 t131 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 16));
        gm_b16_8 t132 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 32));
        gm_t9bmh80edou9c t133;
        GM_ST(gm_b16_8, ((uint8_t *)&t133 + 0), t130);
        GM_ST(gm_b16_8, ((uint8_t *)&t133 + 16), t131);
        GM_ST(gm_b16_8, ((uint8_t *)&t133 + 32), t132);
        F.l14 = t133;
        void * t134 = (void *)((uint8_t *)&F.l14);
        uint64_t t135 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t136;
        GM_ST(void *, (uint8_t *)&t136, (void *)(((uint8_t *)t134 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t136 + 8, (uintptr_t)(t135));
        gm_l15 = t136;
        gm_l16 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t137 = gm_l16;
                uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint8_t t139 = (t137 < t138);
                if (!t139) {
                    goto gm_lb11;
                }
                {
                    void * t140 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint64_t t142 = gm_l16;
                    {
                        {
                            gm_b16_8 t143 = GM_LD(gm_b16_8, (((uint8_t *)t140) + (uintptr_t)t142 * 16));
                            gm_l17 = t143;
                            gm_b16_8 t144 = gm_l4;
                            gm_b16_8 t145 = GM_LD(gm_b16_8, ((uint8_t *)&t144));
                            gm_b16_8 t146 = gm_l17;
                            gm_f_find_2uh93hs((void *)&gm_l65, t145, t146);
                            {
                                {
                                    uint8_t t147 = (uint8_t)((((uint8_t *)&gm_l65))[64] != 0);
                                    if (t147) {
                                        goto gm_lb17;
                                    }
                                    gm_l64 = ((uint8_t)0);
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    gm_l64 = ((uint8_t)1);
                                    goto gm_lb16;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 512, 12);
                            }
gm_lb16:;
                            uint8_t t148 = gm_l64;
                            if (t148) {
                                void * t149 = (void *)((uint8_t *)&F.l12);
                                gm_b16_8 t150 = gm_l17;
                                gm_b0_1 t151 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t149, t150);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 511, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t152 = gm_l16;
                uint64_t t153 = (uint64_t)((uint64_t)t152 + (uint64_t)((uint64_t)1ULL));
                gm_l16 = t153;
            }
        }
gm_lb11:;
        uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
        uint8_t t155 = (t154 > ((uint64_t)1ULL));
        if (t155) {
            uint64_t t156 = gm_l3;
            gm_b16_8 t157 = gm_l1;
            void * t158 = GM_LD(void *, ((uint8_t *)&F.l12));
            uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t159, gm_srcg0ns322676oc, 515, 105);
            gm_b16_8 t160 = GM_LD(gm_b16_8, (((uint8_t *)t158) + (uintptr_t)((uint64_t)0ULL) * 16));
            void * t161 = GM_LD(void *, ((uint8_t *)&F.l12));
            uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t162)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t162, gm_srcg0ns322676oc, 515, 117);
            gm_b16_8 t163 = GM_LD(gm_b16_8, (((uint8_t *)t161) + (uintptr_t)((uint64_t)1ULL) * 16));
            gm_tfeab279c16rr t164;
            GM_ST(gm_b16_8, ((uint8_t *)&t164 + 0), t157);
            GM_ST(gm_b16_8, ((uint8_t *)&t164 + 16), t160);
            GM_ST(gm_b16_8, ((uint8_t *)&t164 + 32), t163);
            gm_b16_8 t165 = gm_f_format_aome4un_sso7d0d((void *)NULL, cx, NULL, &t164);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)&t165));
            gm_tf1bjg81u0glv t167;
            gm_f_mfail_uqq7o7g((void *)&t167, t156, t166);
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t167);
            goto gm_fdone;
        }
    }
    {
        {
            {
                {
                    gm_b16_8 t168 = gm_l0;
                    gm_b16_8 t169 = gm_l4;
                    gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&t169));
                    gm_b16_8 t171;
                    GM_ST(void *, (uint8_t *)&t171, (void *)(gm_sa2h9vonan0ma));
                    GM_ST(uintptr_t, (uint8_t *)&t171 + 8, (uintptr_t)(3));
                    gm_b16_8 t172 = gm_l1;
                    gm_f_dep_string_mmgrsgi_sso7d0d((void *)&gm_l66, (void *)NULL, cx, NULL, t168, t170, t171, t172);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t173 = (uint8_t)!((((uint8_t *)&gm_l66))[0] != 0);
                if (t173) {
                } else {
                    gm_tf1bjg81u0glv t174 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l66) + 8));
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t174);
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l67), (((uint8_t *)&gm_l66) + 8), 24);
                }
                uint8_t t175 = (uint8_t)((((uint8_t *)&gm_l67))[16] != 0);
                if (!t175) {
                    goto gm_lb20;
                }
                gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l67));
                gm_l18 = t176;
                {
                    gm_b16_8 t177;
                    GM_ST(void *, (uint8_t *)&t177, (void *)(gm_sla3alt5340mf));
                    GM_ST(uintptr_t, (uint8_t *)&t177 + 8, (uintptr_t)(7));
                    gm_b16_8 t178;
                    GM_ST(void *, (uint8_t *)&t178, (void *)(gm_s420tm9ua7ggg));
                    GM_ST(uintptr_t, (uint8_t *)&t178 + 8, (uintptr_t)(3));
                    gm_b16_8 t179;
                    GM_ST(void *, (uint8_t *)&t179, (void *)(gm_s0jho24omhfui));
                    GM_ST(uintptr_t, (uint8_t *)&t179 + 8, (uintptr_t)(6));
                    gm_b16_8 t180;
                    GM_ST(void *, (uint8_t *)&t180, (void *)(gm_sf9ilivr4c86m));
                    GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(3));
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l19 + 0), t177);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l19 + 16), t178);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l19 + 32), t179);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l19 + 48), t180);
                }
                {
                    gm_b16_8 t181 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                    gm_b16_8 t182 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 16));
                    gm_b16_8 t183 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 32));
                    gm_b16_8 t184 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 48));
                    gm_tdmi4fk9nhqa7 t185;
                    GM_ST(gm_b16_8, ((uint8_t *)&t185 + 0), t181);
                    GM_ST(gm_b16_8, ((uint8_t *)&t185 + 16), t182);
                    GM_ST(gm_b16_8, ((uint8_t *)&t185 + 32), t183);
                    GM_ST(gm_b16_8, ((uint8_t *)&t185 + 48), t184);
                    F.l20 = t185;
                }
                void * t186 = (void *)((uint8_t *)&F.l20);
                uint64_t t187 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t188;
                GM_ST(void *, (uint8_t *)&t188, (void *)(((uint8_t *)t186 + (uintptr_t)((uint64_t)0ULL) * 16)));
                GM_ST(uintptr_t, (uint8_t *)&t188 + 8, (uintptr_t)(t187));
                gm_l21 = t188;
                gm_l22 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t189 = gm_l22;
                        uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                        uint8_t t191 = (t189 < t190);
                        if (!t191) {
                            goto gm_lb21;
                        }
                        {
                            void * t192 = GM_LD(void *, ((uint8_t *)&gm_l21));
                            uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                            uint64_t t194 = gm_l22;
                            {
                                {
                                    gm_b16_8 t195 = GM_LD(gm_b16_8, (((uint8_t *)t192) + (uintptr_t)t194 * 16));
                                    gm_l23 = t195;
                                    gm_b16_8 t196 = gm_l4;
                                    gm_b16_8 t197 = GM_LD(gm_b16_8, ((uint8_t *)&t196));
                                    gm_b16_8 t198 = gm_l23;
                                    gm_f_find_2uh93hs((void *)&gm_l69, t197, t198);
                                    {
                                        {
                                            uint8_t t199 = (uint8_t)((((uint8_t *)&gm_l69))[64] != 0);
                                            if (t199) {
                                                goto gm_lb27;
                                            }
                                            gm_l68 = ((uint8_t)0);
                                            goto gm_lb26;
                                        }
gm_lb27:;
                                        {
                                            gm_l68 = ((uint8_t)1);
                                            goto gm_lb26;
                                        }
gm_lb28:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 519, 16);
                                    }
gm_lb26:;
                                    uint8_t t200 = gm_l68;
                                    if (t200) {
                                        uint64_t t201 = gm_l3;
                                        gm_b16_8 t202 = gm_l23;
                                        gm_b16_8 t203 = gm_l1;
                                        gm_t6j6smj7qoctu t204;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t204 + 0), t202);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t204 + 16), t203);
                                        gm_b16_8 t205 = gm_f_format_64tgs30_sso7d0d((void *)NULL, cx, NULL, &t204);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t206 = GM_LD(gm_b16_8, ((uint8_t *)&t205));
                                        gm_tf1bjg81u0glv t207;
                                        gm_f_mfail_uqq7o7g((void *)&t207, t201, t206);
                                        memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                                        ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t207);
                                        goto gm_fdone;
                                    }
                                    goto gm_lb24;
                                }
gm_lb25:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 518, 9);
                            }
gm_lb24:;
                        }
gm_lb23:;
                        uint64_t t208 = gm_l22;
                        uint64_t t209 = (uint64_t)((uint64_t)t208 + (uint64_t)((uint64_t)1ULL));
                        gm_l22 = t209;
                    }
                }
gm_lb21:;
                gm_b16_8 t210 = gm_l18;
                gm_b16_8 t211 = gm_f_trim_ascii_c9j36d1(t210);
                gm_l70 = t211;
                uint64_t t212 = GM_LD(uint64_t, (((uint8_t *)&gm_l70) + 8));
                uint8_t t213 = ((t212 == ((uint64_t)0ULL)));
                if (t213) {
                    uint64_t t214 = gm_l3;
                    gm_b16_8 t215 = gm_l1;
                    gm_tnpifv20irnph t216;
                    GM_ST(gm_b16_8, ((uint8_t *)&t216 + 0), t215);
                    gm_b16_8 t217 = gm_f_format_97etovl_sso7d0d((void *)NULL, cx, NULL, t216);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t218 = GM_LD(gm_b16_8, ((uint8_t *)&t217));
                    gm_tf1bjg81u0glv t219;
                    gm_f_mfail_uqq7o7g((void *)&t219, t214, t218);
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t219);
                    goto gm_fdone;
                }
                gm_b16_8 t220 = gm_l18;
                gm_b16_8 t221 = gm_f_trim_ascii_c9j36d1(t220);
                gm_l24 = t221;
                {
                    {
                        {
                            gm_b16_8 t222 = gm_l24;
                            gm_f_url_problem_38kdh3a_sso7d0d((void *)&gm_l71, (void *)NULL, cx, NULL, t222);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t223 = (uint8_t)((((uint8_t *)&gm_l71))[16] != 0);
                        if (!t223) {
                            goto gm_lb30;
                        }
                        gm_b16_8 t224 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l71));
                        gm_l25 = t224;
                        {
                            uint64_t t225 = gm_l3;
                            gm_b16_8 t226 = gm_l1;
                            gm_b16_8 t227 = gm_l25;
                            gm_t6j6smj7qoctu t228;
                            GM_ST(gm_b16_8, ((uint8_t *)&t228 + 0), t226);
                            GM_ST(gm_b16_8, ((uint8_t *)&t228 + 16), t227);
                            gm_b16_8 t229 = gm_f_format_qjfu8g6_sso7d0d((void *)NULL, cx, NULL, &t228);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t230 = GM_LD(gm_b16_8, ((uint8_t *)&t229));
                            gm_tf1bjg81u0glv t231;
                            gm_f_mfail_uqq7o7g((void *)&t231, t225, t230);
                            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t231);
                            goto gm_fdone;
                        }
                    }
gm_lb30:;
                }
gm_lb29:;
                {
                    memset(&gm_l26, 0, sizeof gm_l26);
                }
                {
                    {
                        {
                            gm_b16_8 t232 = gm_l0;
                            gm_b16_8 t233 = gm_l4;
                            gm_b16_8 t234 = GM_LD(gm_b16_8, ((uint8_t *)&t233));
                            gm_b16_8 t235;
                            GM_ST(void *, (uint8_t *)&t235, (void *)(gm_sd1smnnii4cig));
                            GM_ST(uintptr_t, (uint8_t *)&t235 + 8, (uintptr_t)(6));
                            gm_b16_8 t236 = gm_l1;
                            gm_f_dep_string_mmgrsgi_sso7d0d((void *)&gm_l72, (void *)NULL, cx, NULL, t232, t234, t235, t236);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t237 = (uint8_t)!((((uint8_t *)&gm_l72))[0] != 0);
                        if (t237) {
                        } else {
                            gm_tf1bjg81u0glv t238 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l72) + 8));
                            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t238);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l73), (((uint8_t *)&gm_l72) + 8), 24);
                        }
                        uint8_t t239 = (uint8_t)((((uint8_t *)&gm_l73))[16] != 0);
                        if (!t239) {
                            goto gm_lb32;
                        }
                        gm_b16_8 t240 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l73));
                        gm_l27 = t240;
                        gm_b16_8 t241 = gm_l27;
                        gm_b16_8 t242 = gm_f_trim_ascii_c9j36d1(t241);
                        gm_l28 = t242;
                        {
                            gm_b16_8 t243 = gm_l28;
                            gm_b16_8 t244;
                            GM_ST(void *, (uint8_t *)&t244, (void *)(gm_son0j0k0t10ro));
                            GM_ST(uintptr_t, (uint8_t *)&t244 + 8, (uintptr_t)(7));
                            gm_f_strip_prefix_b4949s8((void *)&gm_l75, t243, t244);
                        }
                        uint8_t t245 = (uint8_t)((((uint8_t *)&gm_l75))[16] != 0);
                        if (t245) {
                            gm_b16_8 t246 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l75));
                            gm_l74 = t246;
                        } else {
                            gm_b16_8 t247 = gm_l28;
                            gm_l74 = t247;
                        }
                        gm_b16_8 t248 = gm_l74;
                        gm_l28 = t248;
                        gm_b16_8 t249 = gm_l28;
                        gm_b16_8 t250 = gm_f_lower_ascii_uggh3ca_sso7d0d((void *)NULL, cx, NULL, t249);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l29 = t250;
                        uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                        uint8_t t252 = ((t251 == ((uint64_t)64ULL)));
                        gm_l30 = t252;
                        gm_b16_8 t253 = gm_l29;
                        gm_l31 = t253;
                        gm_l32 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t254 = gm_l32;
                                uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                uint8_t t256 = (t254 < t255);
                                if (!t256) {
                                    goto gm_lb33;
                                }
                                {
                                    void * t257 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                    uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                    uint64_t t259 = gm_l32;
                                    {
                                        {
                                            uint8_t t260 = GM_LD(uint8_t, (((uint8_t *)t257) + (uintptr_t)t259 * 1));
                                            gm_l33 = t260;
                                            uint8_t t261 = gm_l33;
                                            uint8_t t262 = gm_f_is_hex_digit_q8s6utq(t261);
                                            uint8_t t263 = (uint8_t)!t262;
                                            if (t263) {
                                                gm_l30 = ((uint8_t)0);
                                            }
                                            goto gm_lb36;
                                        }
gm_lb37:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 532, 13);
                                    }
gm_lb36:;
                                }
gm_lb35:;
                                uint64_t t264 = gm_l32;
                                uint64_t t265 = (uint64_t)((uint64_t)t264 + (uint64_t)((uint64_t)1ULL));
                                gm_l32 = t265;
                            }
                        }
gm_lb33:;
                        uint8_t t266 = gm_l30;
                        uint8_t t267 = (uint8_t)!t266;
                        if (t267) {
                            gm_b16_8 t268 = gm_l0;
                            gm_b16_8 t269 = gm_l4;
                            gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&t269));
                            gm_b16_8 t271;
                            GM_ST(void *, (uint8_t *)&t271, (void *)(gm_sd1smnnii4cig));
                            GM_ST(uintptr_t, (uint8_t *)&t271 + 8, (uintptr_t)(6));
                            gm_f_find_2uh93hs((void *)&gm_l76, t270, t271);
                            uint8_t t272 = (uint8_t)((((uint8_t *)&gm_l76))[64] != 0);
                            if (!t272) gm_trap("unwrap of null", gm_srcg0ns322676oc, 536, 45);
                            uint64_t t273 = gm_f_line_of_c75gu2o(t268, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&gm_l76)));
                            gm_b16_8 t274 = gm_l1;
                            gm_tnpifv20irnph t275;
                            GM_ST(gm_b16_8, ((uint8_t *)&t275 + 0), t274);
                            gm_b16_8 t276 = gm_f_format_nll5o74_sso7d0d((void *)NULL, cx, NULL, t275);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t277 = GM_LD(gm_b16_8, ((uint8_t *)&t276));
                            gm_tf1bjg81u0glv t278;
                            gm_f_mfail_uqq7o7g((void *)&t278, t273, t277);
                            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t278);
                            goto gm_fdone;
                        }
                        {
                            gm_b16_8 t279 = gm_l29;
                            GM_ST(uint8_t, (uint8_t *)&gm_l26 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l26 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l26 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l26), t279);
                            ((uint8_t *)&gm_l26)[16] = 1;
                        }
                        goto gm_lb31;
                    }
gm_lb32:;
                }
gm_lb31:;
                {
                    gm_b16_8 t280 = gm_l0;
                    gm_b16_8 t281 = gm_l4;
                    gm_b16_8 t282 = GM_LD(gm_b16_8, ((uint8_t *)&t281));
                    gm_b16_8 t283;
                    GM_ST(void *, (uint8_t *)&t283, (void *)(gm_sfvspsnv23gbt));
                    GM_ST(uintptr_t, (uint8_t *)&t283 + 8, (uintptr_t)(6));
                    gm_b16_8 t284 = gm_l1;
                    gm_f_dep_string_mmgrsgi_sso7d0d((void *)&gm_l77, (void *)NULL, cx, NULL, t280, t282, t283, t284);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t285 = (uint8_t)!((((uint8_t *)&gm_l77))[0] != 0);
                if (t285) {
                } else {
                    gm_tf1bjg81u0glv t286 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l77) + 8));
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t286);
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l34), (((uint8_t *)&gm_l77) + 8), 24);
                }
                {
                    gm_b16_8 t287 = gm_l1;
                    uint64_t t288 = gm_l3;
                    gm_th2lqbo77pvsc t289 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l34));
                    gm_f_check_subdir_2uljb06_sso7d0d((void *)&gm_l78, (void *)NULL, cx, NULL, t287, &t289, t288);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t290 = (uint8_t)!((((uint8_t *)&gm_l78))[0] != 0);
                if (t290) {
                } else {
                    gm_tf1bjg81u0glv t291 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l78) + 8));
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t291);
                    goto gm_fdone;
                }
                {
                    gm_b16_8 t292 = gm_l24;
                    gm_th2lqbo77pvsc t293 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l26));
                    gm_th2lqbo77pvsc t294 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l34));
                    gm_tt008mgut8glb t295;
                    GM_ST(gm_b16_8, ((uint8_t *)&t295 + 0), t292);
                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t295 + 16), t293);
                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t295 + 40), t294);
                    gm_tnlfbo6r4vlhg t296;
                    GM_ST(uint8_t, (uint8_t *)&t296 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t296 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t296 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t296 + 72, 0);
                    GM_ST(uint64_t, (uint8_t *)&t296 + 80, 0);
                    GM_ST(uint64_t, (uint8_t *)&t296 + 88, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t296 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_tt008mgut8glb, ((uint8_t *)&t296 + 8), t295);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 0;
                    GM_ST(gm_tnlfbo6r4vlhg, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t296);
                    goto gm_fdone;
                }
            }
gm_lb20:;
        }
gm_lb19:;
    }
    {
        gm_b16_8 t297 = gm_l4;
        gm_b16_8 t298 = GM_LD(gm_b16_8, ((uint8_t *)&t297));
        gm_b16_8 t299;
        GM_ST(void *, (uint8_t *)&t299, (void *)(gm_sd1smnnii4cig));
        GM_ST(uintptr_t, (uint8_t *)&t299 + 8, (uintptr_t)(6));
        gm_f_find_2uh93hs((void *)&gm_l80, t298, t299);
        {
            {
                uint8_t t300 = (uint8_t)((((uint8_t *)&gm_l80))[64] != 0);
                if (t300) {
                    goto gm_lb39;
                }
                gm_l79 = ((uint8_t)0);
                goto gm_lb38;
            }
gm_lb39:;
            {
                gm_l79 = ((uint8_t)1);
                goto gm_lb38;
            }
gm_lb40:;
            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 544, 8);
        }
gm_lb38:;
        uint8_t t301 = gm_l79;
        if (t301) {
            uint64_t t302 = gm_l3;
            gm_b16_8 t303 = gm_l1;
            gm_tnpifv20irnph t304;
            GM_ST(gm_b16_8, ((uint8_t *)&t304 + 0), t303);
            gm_b16_8 t305 = gm_f_format_p8qi5m3_sso7d0d((void *)NULL, cx, NULL, t304);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t306 = GM_LD(gm_b16_8, ((uint8_t *)&t305));
            gm_tf1bjg81u0glv t307;
            gm_f_mfail_uqq7o7g((void *)&t307, t302, t306);
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t307);
            goto gm_fdone;
        }
        gm_b16_8 t308 = gm_l0;
        gm_b16_8 t309 = gm_l4;
        gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&t309));
        gm_b16_8 t311;
        GM_ST(void *, (uint8_t *)&t311, (void *)(gm_smimi08sfrg0n));
        GM_ST(uintptr_t, (uint8_t *)&t311 + 8, (uintptr_t)(4));
        gm_b16_8 t312 = gm_l1;
        gm_f_dep_string_mmgrsgi_sso7d0d((void *)&gm_l81, (void *)NULL, cx, NULL, t308, t310, t311, t312);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t313 = (uint8_t)!((((uint8_t *)&gm_l81))[0] != 0);
        if (t313) {
        } else {
            gm_tf1bjg81u0glv t314 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l81) + 8));
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t314);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&gm_l35), (((uint8_t *)&gm_l81) + 8), 24);
        gm_b16_8 t315 = gm_l0;
        gm_b16_8 t316 = gm_l4;
        gm_b16_8 t317 = GM_LD(gm_b16_8, ((uint8_t *)&t316));
        gm_b16_8 t318;
        GM_ST(void *, (uint8_t *)&t318, (void *)(gm_s0k6ioi39f878));
        GM_ST(uintptr_t, (uint8_t *)&t318 + 8, (uintptr_t)(3));
        gm_b16_8 t319 = gm_l1;
        gm_f_dep_string_mmgrsgi_sso7d0d((void *)&gm_l82, (void *)NULL, cx, NULL, t315, t317, t318, t319);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t320 = (uint8_t)!((((uint8_t *)&gm_l82))[0] != 0);
        if (t320) {
        } else {
            gm_tf1bjg81u0glv t321 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l82) + 8));
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t321);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&gm_l36), (((uint8_t *)&gm_l82) + 8), 24);
        {
            {
                {
                    {
                        uint8_t t322 = (uint8_t)((((uint8_t *)&gm_l35))[16] != 0);
                        if (t322) {
                            goto gm_lb44;
                        }
                        gm_l83 = ((uint8_t)1);
                        goto gm_lb43;
                    }
gm_lb44:;
                    {
                        gm_l83 = ((uint8_t)0);
                        goto gm_lb43;
                    }
gm_lb45:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 547, 8);
                }
gm_lb43:;
                uint8_t t323 = gm_l83;
                if (!t323) {
                    goto gm_lb42;
                }
                {
                    {
                        uint8_t t324 = (uint8_t)((((uint8_t *)&gm_l36))[16] != 0);
                        if (t324) {
                            goto gm_lb47;
                        }
                        gm_l84 = ((uint8_t)1);
                        goto gm_lb46;
                    }
gm_lb47:;
                    {
                        gm_l84 = ((uint8_t)0);
                        goto gm_lb46;
                    }
gm_lb48:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 547, 25);
                }
gm_lb46:;
                uint8_t t325 = gm_l84;
                if (!t325) {
                    goto gm_lb42;
                }
                {
                    uint64_t t326 = gm_l3;
                    gm_b16_8 t327 = gm_l1;
                    gm_tnpifv20irnph t328;
                    GM_ST(gm_b16_8, ((uint8_t *)&t328 + 0), t327);
                    gm_b16_8 t329 = gm_f_format_5bo63p7_sso7d0d((void *)NULL, cx, NULL, t328);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&t329));
                    gm_tf1bjg81u0glv t331;
                    gm_f_mfail_uqq7o7g((void *)&t331, t326, t330);
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t331);
                    goto gm_fdone;
                }
            }
gm_lb42:;
        }
gm_lb41:;
    }
    {
        {
            {
                uint8_t t332 = (uint8_t)((((uint8_t *)&gm_l35))[16] != 0);
                if (!t332) {
                    goto gm_lb50;
                }
                gm_b16_8 t333 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l35));
                gm_l37 = t333;
                {
                    gm_b16_8 t334;
                    GM_ST(void *, (uint8_t *)&t334, (void *)(gm_s420tm9ua7ggg));
                    GM_ST(uintptr_t, (uint8_t *)&t334 + 8, (uintptr_t)(3));
                    gm_b16_8 t335;
                    GM_ST(void *, (uint8_t *)&t335, (void *)(gm_s0jho24omhfui));
                    GM_ST(uintptr_t, (uint8_t *)&t335 + 8, (uintptr_t)(6));
                    gm_b16_8 t336;
                    GM_ST(void *, (uint8_t *)&t336, (void *)(gm_sf9ilivr4c86m));
                    GM_ST(uintptr_t, (uint8_t *)&t336 + 8, (uintptr_t)(3));
                    gm_b16_8 t337;
                    GM_ST(void *, (uint8_t *)&t337, (void *)(gm_sfvspsnv23gbt));
                    GM_ST(uintptr_t, (uint8_t *)&t337 + 8, (uintptr_t)(6));
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l38 + 0), t334);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l38 + 16), t335);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l38 + 32), t336);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l38 + 48), t337);
                }
                {
                    gm_b16_8 t338 = GM_LD(gm_b16_8, ((uint8_t *)&F.l38));
                    gm_b16_8 t339 = GM_LD(gm_b16_8, (((uint8_t *)&F.l38) + 16));
                    gm_b16_8 t340 = GM_LD(gm_b16_8, (((uint8_t *)&F.l38) + 32));
                    gm_b16_8 t341 = GM_LD(gm_b16_8, (((uint8_t *)&F.l38) + 48));
                    gm_tdmi4fk9nhqa7 t342;
                    GM_ST(gm_b16_8, ((uint8_t *)&t342 + 0), t338);
                    GM_ST(gm_b16_8, ((uint8_t *)&t342 + 16), t339);
                    GM_ST(gm_b16_8, ((uint8_t *)&t342 + 32), t340);
                    GM_ST(gm_b16_8, ((uint8_t *)&t342 + 48), t341);
                    F.l39 = t342;
                }
                void * t343 = (void *)((uint8_t *)&F.l39);
                uint64_t t344 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t345;
                GM_ST(void *, (uint8_t *)&t345, (void *)(((uint8_t *)t343 + (uintptr_t)((uint64_t)0ULL) * 16)));
                GM_ST(uintptr_t, (uint8_t *)&t345 + 8, (uintptr_t)(t344));
                gm_l40 = t345;
                gm_l41 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t346 = gm_l41;
                        uint64_t t347 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                        uint8_t t348 = (t346 < t347);
                        if (!t348) {
                            goto gm_lb51;
                        }
                        {
                            void * t349 = GM_LD(void *, ((uint8_t *)&gm_l40));
                            uint64_t t350 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                            uint64_t t351 = gm_l41;
                            {
                                {
                                    gm_b16_8 t352 = GM_LD(gm_b16_8, (((uint8_t *)t349) + (uintptr_t)t351 * 16));
                                    gm_l42 = t352;
                                    gm_b16_8 t353 = gm_l4;
                                    gm_b16_8 t354 = GM_LD(gm_b16_8, ((uint8_t *)&t353));
                                    gm_b16_8 t355 = gm_l42;
                                    gm_f_find_2uh93hs((void *)&gm_l86, t354, t355);
                                    {
                                        {
                                            uint8_t t356 = (uint8_t)((((uint8_t *)&gm_l86))[64] != 0);
                                            if (t356) {
                                                goto gm_lb57;
                                            }
                                            gm_l85 = ((uint8_t)0);
                                            goto gm_lb56;
                                        }
gm_lb57:;
                                        {
                                            gm_l85 = ((uint8_t)1);
                                            goto gm_lb56;
                                        }
gm_lb58:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 552, 16);
                                    }
gm_lb56:;
                                    uint8_t t357 = gm_l85;
                                    if (t357) {
                                        uint64_t t358 = gm_l3;
                                        gm_b16_8 t359 = gm_l42;
                                        gm_b16_8 t360 = gm_l1;
                                        gm_t6j6smj7qoctu t361;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t361 + 0), t359);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t361 + 16), t360);
                                        gm_b16_8 t362 = gm_f_format_64tgs30_sso7d0d((void *)NULL, cx, NULL, &t361);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t363 = GM_LD(gm_b16_8, ((uint8_t *)&t362));
                                        gm_tf1bjg81u0glv t364;
                                        gm_f_mfail_uqq7o7g((void *)&t364, t358, t363);
                                        memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                                        ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t364);
                                        goto gm_fdone;
                                    }
                                    goto gm_lb54;
                                }
gm_lb55:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 551, 9);
                            }
gm_lb54:;
                        }
gm_lb53:;
                        uint64_t t365 = gm_l41;
                        uint64_t t366 = (uint64_t)((uint64_t)t365 + (uint64_t)((uint64_t)1ULL));
                        gm_l41 = t366;
                    }
                }
gm_lb51:;
                {
                    gm_b16_8 t367 = gm_l0;
                    gm_b16_8 t368 = gm_l4;
                    gm_b16_8 t369 = GM_LD(gm_b16_8, ((uint8_t *)&t368));
                    gm_b16_8 t370;
                    GM_ST(void *, (uint8_t *)&t370, (void *)(gm_sla3alt5340mf));
                    GM_ST(uintptr_t, (uint8_t *)&t370 + 8, (uintptr_t)(7));
                    gm_b16_8 t371 = gm_l1;
                    gm_f_dep_string_mmgrsgi_sso7d0d((void *)&gm_l87, (void *)NULL, cx, NULL, t367, t369, t370, t371);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t372 = (uint8_t)!((((uint8_t *)&gm_l87))[0] != 0);
                if (t372) {
                } else {
                    gm_tf1bjg81u0glv t373 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l87) + 8));
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t373);
                    goto gm_fdone;
                }
                {
                }
                uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                uint8_t t375 = ((t374 == ((uint64_t)0ULL)));
                if (t375) {
                    uint64_t t376 = gm_l3;
                    gm_b16_8 t377 = gm_l1;
                    gm_tnpifv20irnph t378;
                    GM_ST(gm_b16_8, ((uint8_t *)&t378 + 0), t377);
                    gm_b16_8 t379 = gm_f_format_dd3t0vb_sso7d0d((void *)NULL, cx, NULL, t378);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t380 = GM_LD(gm_b16_8, ((uint8_t *)&t379));
                    gm_tf1bjg81u0glv t381;
                    gm_f_mfail_uqq7o7g((void *)&t381, t376, t380);
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t381);
                    goto gm_fdone;
                }
                {
                    gm_b16_8 t382 = gm_l37;
                    gm_tnlfbo6r4vlhg t383;
                    memset(&t383, 0, sizeof t383);
                    GM_ST(uint8_t, ((uint8_t *)&t383 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&t383 + 8), t382);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 0;
                    GM_ST(gm_tnlfbo6r4vlhg, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t383);
                    goto gm_fdone;
                }
            }
gm_lb50:;
        }
gm_lb49:;
    }
    {
        uint8_t t384 = (uint8_t)((((uint8_t *)&gm_l36))[16] != 0);
        if (!t384) gm_trap("unwrap of null", gm_srcg0ns322676oc, 559, 12);
        gm_b16_8 t385 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l36));
        gm_l43 = t385;
        gm_b16_8 t386 = gm_l43;
        gm_b16_8 t387 = gm_f_normalize_url_faghdja(t386);
        gm_l88 = t387;
        uint64_t t388 = GM_LD(uint64_t, (((uint8_t *)&gm_l88) + 8));
        uint8_t t389 = ((t388 == ((uint64_t)0ULL)));
        if (t389) {
            uint64_t t390 = gm_l3;
            gm_b16_8 t391 = gm_l1;
            gm_tnpifv20irnph t392;
            GM_ST(gm_b16_8, ((uint8_t *)&t392 + 0), t391);
            gm_b16_8 t393 = gm_f_format_fn68qf0_sso7d0d((void *)NULL, cx, NULL, t392);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t394 = GM_LD(gm_b16_8, ((uint8_t *)&t393));
            gm_tf1bjg81u0glv t395;
            gm_f_mfail_uqq7o7g((void *)&t395, t390, t394);
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t395);
            goto gm_fdone;
        }
        {
            {
                {
                    gm_b16_8 t396 = gm_l43;
                    gm_b16_8 t397 = gm_f_trim_ascii_c9j36d1(t396);
                    gm_f_url_problem_38kdh3a_sso7d0d((void *)&gm_l89, (void *)NULL, cx, NULL, t397);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t398 = (uint8_t)((((uint8_t *)&gm_l89))[16] != 0);
                if (!t398) {
                    goto gm_lb60;
                }
                gm_b16_8 t399 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l89));
                gm_l44 = t399;
                {
                    uint64_t t400 = gm_l3;
                    gm_b16_8 t401 = gm_l1;
                    gm_b16_8 t402 = gm_l44;
                    gm_t6j6smj7qoctu t403;
                    GM_ST(gm_b16_8, ((uint8_t *)&t403 + 0), t401);
                    GM_ST(gm_b16_8, ((uint8_t *)&t403 + 16), t402);
                    gm_b16_8 t404 = gm_f_format_7sbr40s_sso7d0d((void *)NULL, cx, NULL, &t403);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t405 = GM_LD(gm_b16_8, ((uint8_t *)&t404));
                    gm_tf1bjg81u0glv t406;
                    gm_f_mfail_uqq7o7g((void *)&t406, t400, t405);
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t406);
                    goto gm_fdone;
                }
            }
gm_lb60:;
        }
gm_lb59:;
        gm_trqfvmjtt4sij t407;
        gm_f_list_epvducg_sso7d0d((void *)&t407, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l45 = t407;
        gm_b16_8 t408;
        GM_ST(void *, (uint8_t *)&t408, (void *)(gm_sla3alt5340mf));
        GM_ST(uintptr_t, (uint8_t *)&t408 + 8, (uintptr_t)(7));
        gm_b16_8 t409;
        GM_ST(void *, (uint8_t *)&t409, (void *)(gm_s420tm9ua7ggg));
        GM_ST(uintptr_t, (uint8_t *)&t409 + 8, (uintptr_t)(3));
        gm_b16_8 t410;
        GM_ST(void *, (uint8_t *)&t410, (void *)(gm_s0jho24omhfui));
        GM_ST(uintptr_t, (uint8_t *)&t410 + 8, (uintptr_t)(6));
        gm_b16_8 t411;
        GM_ST(void *, (uint8_t *)&t411, (void *)(gm_sf9ilivr4c86m));
        GM_ST(uintptr_t, (uint8_t *)&t411 + 8, (uintptr_t)(3));
        GM_ST(gm_b16_8, ((uint8_t *)&F.l46 + 0), t408);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l46 + 16), t409);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l46 + 32), t410);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l46 + 48), t411);
        gm_b16_8 t412 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
        gm_b16_8 t413 = GM_LD(gm_b16_8, (((uint8_t *)&F.l46) + 16));
        gm_b16_8 t414 = GM_LD(gm_b16_8, (((uint8_t *)&F.l46) + 32));
        gm_b16_8 t415 = GM_LD(gm_b16_8, (((uint8_t *)&F.l46) + 48));
        gm_tdmi4fk9nhqa7 t416;
        GM_ST(gm_b16_8, ((uint8_t *)&t416 + 0), t412);
        GM_ST(gm_b16_8, ((uint8_t *)&t416 + 16), t413);
        GM_ST(gm_b16_8, ((uint8_t *)&t416 + 32), t414);
        GM_ST(gm_b16_8, ((uint8_t *)&t416 + 48), t415);
        F.l47 = t416;
        void * t417 = (void *)((uint8_t *)&F.l47);
        uint64_t t418 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t419;
        GM_ST(void *, (uint8_t *)&t419, (void *)(((uint8_t *)t417 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t419 + 8, (uintptr_t)(t418));
        gm_l48 = t419;
        gm_l49 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t420 = gm_l49;
                uint64_t t421 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                uint8_t t422 = (t420 < t421);
                if (!t422) {
                    goto gm_lb61;
                }
                {
                    void * t423 = GM_LD(void *, ((uint8_t *)&gm_l48));
                    uint64_t t424 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                    uint64_t t425 = gm_l49;
                    {
                        {
                            gm_b16_8 t426 = GM_LD(gm_b16_8, (((uint8_t *)t423) + (uintptr_t)t425 * 16));
                            gm_l50 = t426;
                            gm_b16_8 t427 = gm_l4;
                            gm_b16_8 t428 = GM_LD(gm_b16_8, ((uint8_t *)&t427));
                            gm_b16_8 t429 = gm_l50;
                            gm_f_find_2uh93hs((void *)&gm_l91, t428, t429);
                            {
                                {
                                    uint8_t t430 = (uint8_t)((((uint8_t *)&gm_l91))[64] != 0);
                                    if (t430) {
                                        goto gm_lb67;
                                    }
                                    gm_l90 = ((uint8_t)0);
                                    goto gm_lb66;
                                }
gm_lb67:;
                                {
                                    gm_l90 = ((uint8_t)1);
                                    goto gm_lb66;
                                }
gm_lb68:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 566, 12);
                            }
gm_lb66:;
                            uint8_t t431 = gm_l90;
                            if (t431) {
                                void * t432 = (void *)((uint8_t *)&F.l45);
                                gm_b16_8 t433 = gm_l50;
                                gm_b0_1 t434 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t432, t433);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb64;
                        }
gm_lb65:;
                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 565, 5);
                    }
gm_lb64:;
                }
gm_lb63:;
                uint64_t t435 = gm_l49;
                uint64_t t436 = (uint64_t)((uint64_t)t435 + (uint64_t)((uint64_t)1ULL));
                gm_l49 = t436;
            }
        }
gm_lb61:;
    }
    {
        uint64_t t437 = GM_LD(uint64_t, (((uint8_t *)&F.l45) + 8));
        uint8_t t438 = (t437 > ((uint64_t)1ULL));
        if (t438) {
            uint64_t t439 = gm_l3;
            gm_b16_8 t440 = gm_l1;
            void * t441 = GM_LD(void *, ((uint8_t *)&F.l45));
            uint64_t t442 = GM_LD(uint64_t, (((uint8_t *)&F.l45) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t442)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t442, gm_srcg0ns322676oc, 572, 13);
            gm_b16_8 t443 = GM_LD(gm_b16_8, (((uint8_t *)t441) + (uintptr_t)((uint64_t)0ULL) * 16));
            void * t444 = GM_LD(void *, ((uint8_t *)&F.l45));
            uint64_t t445 = GM_LD(uint64_t, (((uint8_t *)&F.l45) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t445)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t445, gm_srcg0ns322676oc, 573, 13);
            gm_b16_8 t446 = GM_LD(gm_b16_8, (((uint8_t *)t444) + (uintptr_t)((uint64_t)1ULL) * 16));
            gm_tfeab279c16rr t447;
            GM_ST(gm_b16_8, ((uint8_t *)&t447 + 0), t440);
            GM_ST(gm_b16_8, ((uint8_t *)&t447 + 16), t443);
            GM_ST(gm_b16_8, ((uint8_t *)&t447 + 32), t446);
            gm_b16_8 t448 = gm_f_format_4af676s_sso7d0d((void *)NULL, cx, NULL, &t447);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t449 = GM_LD(gm_b16_8, ((uint8_t *)&t448));
            gm_tf1bjg81u0glv t450;
            gm_f_mfail_uqq7o7g((void *)&t450, t439, t449);
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t450);
            goto gm_fdone;
        }
        memset(&F.l51, 0, sizeof F.l51);
        GM_ST(uint8_t, ((uint8_t *)&F.l51 + 0), ((uint8_t)0ULL));
        {
            {
                {
                    gm_b16_8 t451 = gm_l0;
                    gm_b16_8 t452 = gm_l4;
                    gm_b16_8 t453 = GM_LD(gm_b16_8, ((uint8_t *)&t452));
                    gm_b16_8 t454;
                    GM_ST(void *, (uint8_t *)&t454, (void *)(gm_sla3alt5340mf));
                    GM_ST(uintptr_t, (uint8_t *)&t454 + 8, (uintptr_t)(7));
                    gm_b16_8 t455 = gm_l1;
                    gm_f_dep_string_mmgrsgi_sso7d0d((void *)&gm_l92, (void *)NULL, cx, NULL, t451, t453, t454, t455);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t456 = (uint8_t)!((((uint8_t *)&gm_l92))[0] != 0);
                if (t456) {
                } else {
                    gm_tf1bjg81u0glv t457 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l92) + 8));
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t457);
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l93), (((uint8_t *)&gm_l92) + 8), 24);
                }
                uint8_t t458 = (uint8_t)((((uint8_t *)&gm_l93))[16] != 0);
                if (!t458) {
                    goto gm_lb70;
                }
                gm_b16_8 t459 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l93));
                gm_l52 = t459;
                {
                    gm_b16_8 t460 = gm_l52;
                    gm_b16_8 t461 = gm_f_trim_ascii_c9j36d1(t460);
                    gm_f_parse_version_req_alipvfi_sso7d0d((void *)&gm_l94, (void *)NULL, cx, NULL, t461);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t462 = (uint8_t)!((((uint8_t *)&gm_l94))[0] != 0);
                if (t462) {
                    memmove(((uint8_t *)&F.l54), (((uint8_t *)&gm_l94) + 8), 40);
                } else {
                    gm_b16_8 t463 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l94) + 8));
                    gm_l53 = t463;
                    {
                        gm_b16_8 t464 = gm_l0;
                        gm_b16_8 t465 = gm_l4;
                        gm_b16_8 t466 = GM_LD(gm_b16_8, ((uint8_t *)&t465));
                        gm_b16_8 t467;
                        GM_ST(void *, (uint8_t *)&t467, (void *)(gm_sla3alt5340mf));
                        GM_ST(uintptr_t, (uint8_t *)&t467 + 8, (uintptr_t)(7));
                        gm_f_find_2uh93hs((void *)&gm_l95, t466, t467);
                        uint8_t t468 = (uint8_t)((((uint8_t *)&gm_l95))[64] != 0);
                        if (!t468) gm_trap("unwrap of null", gm_srcg0ns322676oc, 579, 41);
                        uint64_t t469 = gm_f_line_of_c75gu2o(t464, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&gm_l95)));
                        gm_b16_8 t470 = gm_l52;
                        gm_b16_8 t471 = gm_l53;
                        gm_t6j6smj7qoctu t472;
                        GM_ST(gm_b16_8, ((uint8_t *)&t472 + 0), t470);
                        GM_ST(gm_b16_8, ((uint8_t *)&t472 + 16), t471);
                        gm_b16_8 t473 = gm_f_format_pah1p62_sso7d0d((void *)NULL, cx, NULL, &t472);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t474 = GM_LD(gm_b16_8, ((uint8_t *)&t473));
                        gm_tf1bjg81u0glv t475;
                        gm_f_mfail_uqq7o7g((void *)&t475, t469, t474);
                        memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                        ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t475);
                        goto gm_fdone;
                    }
                }
                {
                    gm_tin97tt4ud0s1 t476 = GM_LD(gm_tin97tt4ud0s1, ((uint8_t *)&F.l54));
                    GM_ST(uint8_t, (uint8_t *)&F.l51 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l51 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l51 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&F.l51 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&F.l51 + 8), t476);
                }
                goto gm_lb69;
            }
gm_lb70:;
            {
                {
                    {
                        gm_b16_8 t477 = gm_l0;
                        gm_b16_8 t478 = gm_l4;
                        gm_b16_8 t479 = GM_LD(gm_b16_8, ((uint8_t *)&t478));
                        gm_b16_8 t480;
                        GM_ST(void *, (uint8_t *)&t480, (void *)(gm_s420tm9ua7ggg));
                        GM_ST(uintptr_t, (uint8_t *)&t480 + 8, (uintptr_t)(3));
                        gm_b16_8 t481 = gm_l1;
                        gm_f_dep_string_mmgrsgi_sso7d0d((void *)&gm_l96, (void *)NULL, cx, NULL, t477, t479, t480, t481);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t482 = (uint8_t)!((((uint8_t *)&gm_l96))[0] != 0);
                    if (t482) {
                    } else {
                        gm_tf1bjg81u0glv t483 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l96) + 8));
                        memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                        ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t483);
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&gm_l97), (((uint8_t *)&gm_l96) + 8), 24);
                    }
                    uint8_t t484 = (uint8_t)((((uint8_t *)&gm_l97))[16] != 0);
                    if (!t484) {
                        goto gm_lb72;
                    }
                    gm_b16_8 t485 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l97));
                    gm_l55 = t485;
                    {
                        gm_b16_8 t486 = gm_l55;
                        GM_ST(uint8_t, (uint8_t *)&F.l51 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l51 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l51 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l51 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l51 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l51 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&F.l51 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&F.l51 + 8), t486);
                    }
                    goto gm_lb71;
                }
gm_lb72:;
                {
                    {
                        {
                            gm_b16_8 t487 = gm_l0;
                            gm_b16_8 t488 = gm_l4;
                            gm_b16_8 t489 = GM_LD(gm_b16_8, ((uint8_t *)&t488));
                            gm_b16_8 t490;
                            GM_ST(void *, (uint8_t *)&t490, (void *)(gm_s0jho24omhfui));
                            GM_ST(uintptr_t, (uint8_t *)&t490 + 8, (uintptr_t)(6));
                            gm_b16_8 t491 = gm_l1;
                            gm_f_dep_string_mmgrsgi_sso7d0d((void *)&gm_l98, (void *)NULL, cx, NULL, t487, t489, t490, t491);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t492 = (uint8_t)!((((uint8_t *)&gm_l98))[0] != 0);
                        if (t492) {
                        } else {
                            gm_tf1bjg81u0glv t493 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l98) + 8));
                            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t493);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l99), (((uint8_t *)&gm_l98) + 8), 24);
                        }
                        uint8_t t494 = (uint8_t)((((uint8_t *)&gm_l99))[16] != 0);
                        if (!t494) {
                            goto gm_lb74;
                        }
                        gm_b16_8 t495 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l99));
                        gm_l56 = t495;
                        {
                            gm_b16_8 t496 = gm_l56;
                            GM_ST(uint8_t, (uint8_t *)&F.l51 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l51 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l51 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l51 + 24, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l51 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l51 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&F.l51 + 0), ((uint8_t)3ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&F.l51 + 8), t496);
                        }
                        goto gm_lb73;
                    }
gm_lb74:;
                    {
                        {
                            {
                                gm_b16_8 t497 = gm_l0;
                                gm_b16_8 t498 = gm_l4;
                                gm_b16_8 t499 = GM_LD(gm_b16_8, ((uint8_t *)&t498));
                                gm_b16_8 t500;
                                GM_ST(void *, (uint8_t *)&t500, (void *)(gm_sf9ilivr4c86m));
                                GM_ST(uintptr_t, (uint8_t *)&t500 + 8, (uintptr_t)(3));
                                gm_b16_8 t501 = gm_l1;
                                gm_f_dep_string_mmgrsgi_sso7d0d((void *)&gm_l100, (void *)NULL, cx, NULL, t497, t499, t500, t501);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t502 = (uint8_t)!((((uint8_t *)&gm_l100))[0] != 0);
                            if (t502) {
                            } else {
                                gm_tf1bjg81u0glv t503 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l100) + 8));
                                memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                                ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t503);
                                goto gm_fdone;
                            }
                            {
                                memmove(((uint8_t *)&gm_l101), (((uint8_t *)&gm_l100) + 8), 24);
                            }
                            uint8_t t504 = (uint8_t)((((uint8_t *)&gm_l101))[16] != 0);
                            if (!t504) {
                                goto gm_lb76;
                            }
                            gm_b16_8 t505 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l101));
                            gm_l57 = t505;
                            uint64_t t506 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                            uint8_t t507 = (t506 > ((uint64_t)0ULL));
                            gm_l58 = t507;
                            gm_b16_8 t508 = gm_l57;
                            gm_l59 = t508;
                            gm_l60 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t509 = gm_l60;
                                    uint64_t t510 = GM_LD(uint64_t, (((uint8_t *)&gm_l59) + 8));
                                    uint8_t t511 = (t509 < t510);
                                    if (!t511) {
                                        goto gm_lb77;
                                    }
                                    {
                                        void * t512 = GM_LD(void *, ((uint8_t *)&gm_l59));
                                        uint64_t t513 = GM_LD(uint64_t, (((uint8_t *)&gm_l59) + 8));
                                        uint64_t t514 = gm_l60;
                                        {
                                            {
                                                uint8_t t515 = GM_LD(uint8_t, (((uint8_t *)t512) + (uintptr_t)t514 * 1));
                                                gm_l61 = t515;
                                                uint8_t t516 = gm_l61;
                                                uint8_t t517 = gm_f_is_hex_digit_q8s6utq(t516);
                                                uint8_t t518 = (uint8_t)!t517;
                                                if (t518) {
                                                    gm_l58 = ((uint8_t)0);
                                                }
                                                goto gm_lb80;
                                            }
gm_lb81:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 588, 9);
                                        }
gm_lb80:;
                                    }
gm_lb79:;
                                    uint64_t t519 = gm_l60;
                                    uint64_t t520 = (uint64_t)((uint64_t)t519 + (uint64_t)((uint64_t)1ULL));
                                    gm_l60 = t520;
                                }
                            }
gm_lb77:;
                            uint8_t t521 = gm_l58;
                            uint8_t t522 = (uint8_t)!t521;
                            if (t522) {
                                uint64_t t523 = gm_l3;
                                gm_b16_8 t524 = gm_l1;
                                gm_tnpifv20irnph t525;
                                GM_ST(gm_b16_8, ((uint8_t *)&t525 + 0), t524);
                                gm_b16_8 t526 = gm_f_format_ll295o3_sso7d0d((void *)NULL, cx, NULL, t525);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t527 = GM_LD(gm_b16_8, ((uint8_t *)&t526));
                                gm_tf1bjg81u0glv t528;
                                gm_f_mfail_uqq7o7g((void *)&t528, t523, t527);
                                memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                                ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t528);
                                goto gm_fdone;
                            }
                            {
                                gm_b16_8 t529 = gm_l57;
                                gm_b16_8 t530 = gm_f_lower_ascii_uggh3ca_sso7d0d((void *)NULL, cx, NULL, t529);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l51 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l51 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l51 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l51 + 24, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l51 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l51 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l51 + 0), ((uint8_t)4ULL));
                                GM_ST(gm_b16_8, ((uint8_t *)&F.l51 + 8), t530);
                            }
                            goto gm_lb75;
                        }
gm_lb76:;
                    }
gm_lb75:;
                }
gm_lb73:;
            }
gm_lb71:;
        }
gm_lb69:;
    }
    {
        gm_b16_8 t531 = gm_l0;
        gm_b16_8 t532 = gm_l4;
        gm_b16_8 t533 = GM_LD(gm_b16_8, ((uint8_t *)&t532));
        gm_b16_8 t534;
        GM_ST(void *, (uint8_t *)&t534, (void *)(gm_sfvspsnv23gbt));
        GM_ST(uintptr_t, (uint8_t *)&t534 + 8, (uintptr_t)(6));
        gm_b16_8 t535 = gm_l1;
        gm_f_dep_string_mmgrsgi_sso7d0d((void *)&gm_l102, (void *)NULL, cx, NULL, t531, t533, t534, t535);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t536 = (uint8_t)!((((uint8_t *)&gm_l102))[0] != 0);
        if (t536) {
        } else {
            gm_tf1bjg81u0glv t537 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l102) + 8));
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t537);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&gm_l62), (((uint8_t *)&gm_l102) + 8), 24);
        gm_b16_8 t538 = gm_l1;
        uint64_t t539 = gm_l3;
        gm_th2lqbo77pvsc t540 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l62));
        gm_f_check_subdir_2uljb06_sso7d0d((void *)&gm_l103, (void *)NULL, cx, NULL, t538, &t540, t539);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t541 = (uint8_t)!((((uint8_t *)&gm_l103))[0] != 0);
        if (t541) {
        } else {
            gm_tf1bjg81u0glv t542 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l103) + 8));
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t542);
            goto gm_fdone;
        }
        gm_b16_8 t543 = gm_l43;
        gm_toq2f2q4opoa3 t544 = GM_LD(gm_toq2f2q4opoa3, ((uint8_t *)&F.l51));
        gm_th2lqbo77pvsc t545 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l62));
        gm_te5jk64pjl28k t546;
        GM_ST(gm_b16_8, ((uint8_t *)&t546 + 0), t543);
        GM_ST(gm_toq2f2q4opoa3, ((uint8_t *)&t546 + 16), t544);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t546 + 64), t545);
        gm_tnlfbo6r4vlhg t547;
        GM_ST(uint8_t, (uint8_t *)&t547 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t547 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t547 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t547 + 0), ((uint8_t)1ULL));
        GM_ST(gm_te5jk64pjl28k, ((uint8_t *)&t547 + 8), t546);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 0;
        GM_ST(gm_tnlfbo6r4vlhg, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t547);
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
__attribute__((aligned(4))) void gm_f_parse_manifest_b61s3ln(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_manifest_b61s3ln F;
    gm_b16_8 gm_l0; /* text */
    gm_tbccvikg6b96e gm_l1; /* e */
    gm_b16_8 gm_l2; /* doc */
    gm_b16_8 gm_l5; /* t */
    gm_b16_8 gm_l7; /* n */
    gm_b16_8 gm_l8; /* problem */
    gm_b16_8 gm_l10; /* v */
    gm_b16_8 gm_l11; /* e */
    gm_b16_8 gm_l13; /* t */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l17; /* line */
    gm_b16_8 gm_l18; /* problem */
    gm_b16_8 gm_l21; /* t */
    gm_b16_8 gm_l23; /* t */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    gm_b16_8 gm_l27; /* level */
    gm_b16_8 gm_l29; /* t */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint8_t gm_l33; /* ok */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint8_t gm_l36; /* c */
    uint8_t gm_l37; /* <tmp> */
    uint8_t gm_l38; /* <tmp> */
    uint8_t gm_l39; /* <tmp> */
    gm_b16_8 gm_l40; /* pt */
    GM_STACK_CHECK(&F, 6749u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t26btp89ipqmq gm_l42;
    gm_tc5kq8ijf8v7q gm_l43;
    gm_th2lqbo77pvsc gm_l44;
    gm_tc5kq8ijf8v7q gm_l45;
    gm_th2lqbo77pvsc gm_l46;
    gm_th2lqbo77pvsc gm_l47;
    gm_tc5kq8ijf8v7q gm_l48;
    gm_th2lqbo77pvsc gm_l49;
    gm_tu1089hhijadf gm_l50;
    gm_tvtl3n8qta358 gm_l51;
    gm_tc5kq8ijf8v7q gm_l52;
    gm_th2lqbo77pvsc gm_l53;
    gm_th2lqbo77pvsc gm_l54;
    gm_tmn9qm2bp7f46 gm_l55;
    gm_takt4d7gemfrp gm_l56;
    gm_tc5kq8ijf8v7q gm_l57;
    gm_th2lqbo77pvsc gm_l58;
    gm_tacj1cskem694 gm_l59;
    gm_tc5kq8ijf8v7q gm_l60;
    gm_th2lqbo77pvsc gm_l61;
    uint8_t gm_l62;
    gm_tf5srh4mp4b3i gm_l63;
    gm_th2lqbo77pvsc gm_l64;
    gm_tc5kq8ijf8v7q gm_l65;
    gm_th2lqbo77pvsc gm_l66;
    uint8_t gm_l67;
    uint8_t gm_l68;
    uint8_t gm_l69;
    uint8_t gm_l70;
    uint8_t gm_l71;
    uint8_t gm_l72;
    gm_th2lqbo77pvsc gm_l73;
    gm_tacj1cskem694 gm_l74;
    {
        gm_b16_8 t45 = gm_l0;
        gm_f_parse_toml_gjtmf79((void *)&gm_l42, (void *)NULL, cx, NULL, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t46 = (uint8_t)!((((uint8_t *)&gm_l42))[0] != 0);
        if (t46) {
            gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l42) + 8));
            gm_l2 = t47;
        } else {
            {
                memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l42) + 8), 32);
            }
            {
                uint64_t t48 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
                gm_b16_8 t49 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l1) + 16));
                gm_tf1bjg81u0glv t50;
                gm_f_mfail_uqq7o7g((void *)&t50, t48, t49);
                memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t50);
                goto gm_fdone;
            }
        }
        gm_th2lqbo77pvsc t51;
        memset(&t51, 0, sizeof t51);
        gm_th2lqbo77pvsc t52;
        memset(&t52, 0, sizeof t52);
        gm_trqfvmjtt4sij t53;
        gm_f_list_7393u00((void *)&t53, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti0g3bmheuq9o t54 = GM_LD(gm_ti0g3bmheuq9o, ((uint8_t *)gm_cb60tlkkq8o));
        gm_trqfvmjtt4sij t55;
        gm_f_list_hs66gbq((void *)&t55, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t56;
        gm_f_list_7mv9vi7((void *)&t56, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tm43kqe3e8b4a t57;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t57 + 0), t51);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t57 + 24), t52);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t57 + 48), t53);
        GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&t57 + 88), t54);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t57 + 240), t55);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t57 + 280), t56);
        F.l3 = t57;
        {
            {
                {
                    gm_b16_8 t58 = gm_l2;
                    gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
                    gm_b16_8 t60;
                    GM_ST(void *, (uint8_t *)&t60, (void *)(gm_snqvo5bgc2fch));
                    GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(7));
                    gm_f_find_2uh93hs((void *)&gm_l43, t59, t60);
                }
                uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l43))[64] != 0);
                if (!t61) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l43), 64);
                }
                {
                    gm_ts70rdvc2i1hf t62 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l4) + 16));
                    gm_f_as_table_njgivq6((void *)&gm_l44, &t62);
                }
                uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l44))[16] != 0);
                if (t63) {
                    gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l44));
                    gm_l5 = t64;
                } else {
                    gm_b16_8 t65 = gm_l0;
                    uint64_t t66 = gm_f_line_of_c75gu2o(t65, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l4)));
                    gm_b16_8 t67;
                    GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sq3r7vbcbs4ll));
                    GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(25));
                    gm_tf1bjg81u0glv t68;
                    gm_f_mfail_uqq7o7g((void *)&t68, t66, t67);
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t68);
                    goto gm_fdone;
                }
                {
                    {
                        {
                            gm_b16_8 t69 = gm_l5;
                            gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&t69));
                            gm_b16_8 t71;
                            GM_ST(void *, (uint8_t *)&t71, (void *)(gm_sius9pki5u4e3));
                            GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(4));
                            gm_f_find_2uh93hs((void *)&gm_l45, t70, t71);
                        }
                        uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l45))[64] != 0);
                        if (!t72) {
                            goto gm_lb4;
                        }
                        {
                            memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l45), 64);
                        }
                        {
                            gm_ts70rdvc2i1hf t73 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l6) + 16));
                            gm_f_as_string_ueek2kh((void *)&gm_l46, &t73);
                        }
                        uint8_t t74 = (uint8_t)((((uint8_t *)&gm_l46))[16] != 0);
                        if (t74) {
                            gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l46));
                            gm_l7 = t75;
                        } else {
                            gm_b16_8 t76 = gm_l0;
                            uint64_t t77 = gm_f_line_of_c75gu2o(t76, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l6)));
                            gm_b16_8 t78;
                            GM_ST(void *, (uint8_t *)&t78, (void *)(gm_sob5t135sl7q9));
                            GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(33));
                            gm_tf1bjg81u0glv t79;
                            gm_f_mfail_uqq7o7g((void *)&t79, t77, t78);
                            memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                            ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t79);
                            goto gm_fdone;
                        }
                        {
                            {
                                {
                                    gm_b16_8 t80 = gm_l7;
                                    gm_b16_8 t81;
                                    GM_ST(void *, (uint8_t *)&t81, (void *)(gm_snqvo5bgc2fch));
                                    GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(7));
                                    gm_f_name_problem_6r4mp11((void *)&gm_l47, (void *)NULL, cx, NULL, t80, t81);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t82 = (uint8_t)((((uint8_t *)&gm_l47))[16] != 0);
                                if (!t82) {
                                    goto gm_lb6;
                                }
                                gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l47));
                                gm_l8 = t83;
                                {
                                    gm_b16_8 t84 = gm_l0;
                                    uint64_t t85 = gm_f_line_of_c75gu2o(t84, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l6)));
                                    gm_b16_8 t86 = gm_l8;
                                    gm_tf1bjg81u0glv t87;
                                    gm_f_mfail_uqq7o7g((void *)&t87, t85, t86);
                                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t87);
                                    goto gm_fdone;
                                }
                            }
gm_lb6:;
                        }
gm_lb5:;
                        {
                            gm_b16_8 t88 = gm_l7;
                            gm_th2lqbo77pvsc t89;
                            GM_ST(uint8_t, (uint8_t *)&t89 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t89 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t89 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t89), t88);
                            ((uint8_t *)&t89)[16] = 1;
                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3), t89);
                        }
                        goto gm_lb3;
                    }
gm_lb4:;
                }
gm_lb3:;
                {
                    {
                        {
                            gm_b16_8 t90 = gm_l5;
                            gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
                            gm_b16_8 t92;
                            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_sla3alt5340mf));
                            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(7));
                            gm_f_find_2uh93hs((void *)&gm_l48, t91, t92);
                        }
                        uint8_t t93 = (uint8_t)((((uint8_t *)&gm_l48))[64] != 0);
                        if (!t93) {
                            goto gm_lb8;
                        }
                        {
                            memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l48), 64);
                        }
                        {
                            gm_ts70rdvc2i1hf t94 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l9) + 16));
                            gm_f_as_string_ueek2kh((void *)&gm_l49, &t94);
                        }
                        uint8_t t95 = (uint8_t)((((uint8_t *)&gm_l49))[16] != 0);
                        if (t95) {
                            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l49));
                            gm_l10 = t96;
                        } else {
                            gm_b16_8 t97 = gm_l0;
                            uint64_t t98 = gm_f_line_of_c75gu2o(t97, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l9)));
                            gm_b16_8 t99;
                            GM_ST(void *, (uint8_t *)&t99, (void *)(gm_su0gvqh5vvvlj));
                            GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(36));
                            gm_tf1bjg81u0glv t100;
                            gm_f_mfail_uqq7o7g((void *)&t100, t98, t99);
                            memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                            ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t100);
                            goto gm_fdone;
                        }
                        {
                            gm_b16_8 t101 = gm_l10;
                            gm_f_parse_version_9a6ns50((void *)&gm_l51, (void *)NULL, cx, NULL, t101);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t102 = (uint8_t)!((((uint8_t *)&gm_l51))[0] != 0);
                        if (t102) {
                            memmove(((uint8_t *)&gm_l50), (((uint8_t *)&gm_l51) + 8), 56);
                        } else {
                            gm_b16_8 t103 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 8));
                            gm_l11 = t103;
                            {
                                gm_b16_8 t104 = gm_l0;
                                uint64_t t105 = gm_f_line_of_c75gu2o(t104, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l9)));
                                gm_b16_8 t106 = gm_l10;
                                gm_b16_8 t107 = gm_l11;
                                gm_t6j6smj7qoctu t108;
                                GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t106);
                                GM_ST(gm_b16_8, ((uint8_t *)&t108 + 16), t107);
                                gm_b16_8 t109 = gm_f_format_7duae7m((void *)NULL, cx, NULL, &t108);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
                                gm_tf1bjg81u0glv t111;
                                gm_f_mfail_uqq7o7g((void *)&t111, t105, t110);
                                memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t111);
                                goto gm_fdone;
                            }
                        }
                        {
                        }
                        {
                            gm_b16_8 t112 = gm_l10;
                            gm_th2lqbo77pvsc t113;
                            GM_ST(uint8_t, (uint8_t *)&t113 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t113 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t113 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t113), t112);
                            ((uint8_t *)&t113)[16] = 1;
                            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 24), t113);
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                {
                    gm_b16_8 t114 = gm_l2;
                    gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
                    gm_b16_8 t116;
                    GM_ST(void *, (uint8_t *)&t116, (void *)(gm_skof48dte1s1o));
                    GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(12));
                    gm_f_find_2uh93hs((void *)&gm_l52, t115, t116);
                }
                uint8_t t117 = (uint8_t)((((uint8_t *)&gm_l52))[64] != 0);
                if (!t117) {
                    goto gm_lb10;
                }
                {
                    memmove(((uint8_t *)&F.l12), ((uint8_t *)&gm_l52), 64);
                }
                {
                    gm_ts70rdvc2i1hf t118 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l12) + 16));
                    gm_f_as_table_njgivq6((void *)&gm_l53, &t118);
                }
                uint8_t t119 = (uint8_t)((((uint8_t *)&gm_l53))[16] != 0);
                if (t119) {
                    gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l53));
                    gm_l13 = t120;
                } else {
                    gm_b16_8 t121 = gm_l0;
                    uint64_t t122 = gm_f_line_of_c75gu2o(t121, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l12)));
                    gm_b16_8 t123;
                    GM_ST(void *, (uint8_t *)&t123, (void *)(gm_sfag3nu74qn7r));
                    GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(30));
                    gm_tf1bjg81u0glv t124;
                    gm_f_mfail_uqq7o7g((void *)&t124, t122, t123);
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t124);
                    goto gm_fdone;
                }
                gm_b16_8 t125 = gm_l13;
                gm_l14 = t125;
                gm_l15 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t126 = gm_l15;
                        uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint8_t t128 = (t126 < t127);
                        if (!t128) {
                            goto gm_lb11;
                        }
                        {
                            void * t129 = GM_LD(void *, ((uint8_t *)&gm_l14));
                            uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                            uint64_t t131 = gm_l15;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l16), (((uint8_t *)t129) + (uintptr_t)t131 * 64), 64);
                                    }
                                    {
                                        gm_b16_8 t132 = gm_l0;
                                        uint64_t t133 = gm_f_line_of_c75gu2o(t132, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l16)));
                                        gm_l17 = t133;
                                    }
                                    {
                                        {
                                            {
                                                gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                                gm_b16_8 t135;
                                                GM_ST(void *, (uint8_t *)&t135, (void *)(gm_s8f9rv6hrr024));
                                                GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(10));
                                                gm_f_name_problem_6r4mp11((void *)&gm_l54, (void *)NULL, cx, NULL, t134, t135);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            uint8_t t136 = (uint8_t)((((uint8_t *)&gm_l54))[16] != 0);
                                            if (!t136) {
                                                goto gm_lb17;
                                            }
                                            gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l54));
                                            gm_l18 = t137;
                                            {
                                                uint64_t t138 = gm_l17;
                                                gm_b16_8 t139 = gm_l18;
                                                gm_tf1bjg81u0glv t140;
                                                gm_f_mfail_uqq7o7g((void *)&t140, t138, t139);
                                                memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                                ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t140);
                                                goto gm_fdone;
                                            }
                                        }
gm_lb17:;
                                    }
gm_lb16:;
                                    {
                                        gm_b16_8 t141 = gm_l0;
                                        gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                        uint64_t t143 = gm_l17;
                                        gm_ts70rdvc2i1hf t144 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l16) + 16));
                                        gm_f_parse_dependency_8qmcjrm((void *)&gm_l55, (void *)NULL, cx, NULL, t141, t142, &t144, t143);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t145 = (uint8_t)!((((uint8_t *)&gm_l55))[0] != 0);
                                    if (t145) {
                                    } else {
                                        gm_tf1bjg81u0glv t146 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l55) + 8));
                                        memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                        ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t146);
                                        goto gm_fdone;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l19), (((uint8_t *)&gm_l55) + 8), 96);
                                    }
                                    {
                                        void * t147 = (void *)(((uint8_t *)&F.l3) + 48);
                                        gm_b16_8 t148 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                        uint64_t t149 = gm_l17;
                                        gm_b16_8 t150 = gm_l0;
                                        gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                        gm_tnlfbo6r4vlhg t152 = GM_LD(gm_tnlfbo6r4vlhg, ((uint8_t *)&F.l19));
                                        gm_ts70rdvc2i1hf t153 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l16) + 16));
                                        gm_f_dep_foreign_5bjnfm3((void *)&gm_l56, (void *)NULL, cx, NULL, t150, t151, &t153);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t154 = (uint8_t)!((((uint8_t *)&gm_l56))[0] != 0);
                                        if (t154) {
                                        } else {
                                            gm_tf1bjg81u0glv t155 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l56) + 8));
                                            memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                            ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t155);
                                            goto gm_fdone;
                                        }
                                        uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l56) + 8));
                                        gm_t26avjnecktqo t157;
                                        GM_ST(uint8_t, (uint8_t *)&t157 + 121, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t157 + 122, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t157 + 124, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 0), t148);
                                        GM_ST(uint64_t, ((uint8_t *)&t157 + 16), t149);
                                        GM_ST(gm_tnlfbo6r4vlhg, ((uint8_t *)&t157 + 24), t152);
                                        GM_ST(uint8_t, ((uint8_t *)&t157 + 120), t156);
                                        gm_b0_1 t158 = gm_f_push_pdknc9g((void *)NULL, cx, NULL, t147, &t157);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb14;
                                }
gm_lb15:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 296, 9);
                            }
gm_lb14:;
                        }
gm_lb13:;
                        uint64_t t159 = gm_l15;
                        uint64_t t160 = (uint64_t)((uint64_t)t159 + (uint64_t)((uint64_t)1ULL));
                        gm_l15 = t160;
                    }
                }
gm_lb11:;
                goto gm_lb9;
            }
gm_lb10:;
        }
gm_lb9:;
    }
    {
        {
            {
                {
                    gm_b16_8 t161 = gm_l2;
                    gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&t161));
                    gm_b16_8 t163;
                    GM_ST(void *, (uint8_t *)&t163, (void *)(gm_slllafvm0pbeb));
                    GM_ST(uintptr_t, (uint8_t *)&t163 + 8, (uintptr_t)(5));
                    gm_f_find_2uh93hs((void *)&gm_l57, t162, t163);
                }
                uint8_t t164 = (uint8_t)((((uint8_t *)&gm_l57))[64] != 0);
                if (!t164) {
                    goto gm_lb19;
                }
                {
                    memmove(((uint8_t *)&F.l20), ((uint8_t *)&gm_l57), 64);
                }
                {
                    gm_ts70rdvc2i1hf t165 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l20) + 16));
                    gm_f_as_table_njgivq6((void *)&gm_l58, &t165);
                }
                uint8_t t166 = (uint8_t)((((uint8_t *)&gm_l58))[16] != 0);
                if (t166) {
                    gm_b16_8 t167 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l58));
                    gm_l21 = t167;
                } else {
                    gm_b16_8 t168 = gm_l0;
                    uint64_t t169 = gm_f_line_of_c75gu2o(t168, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l20)));
                    gm_b16_8 t170;
                    GM_ST(void *, (uint8_t *)&t170, (void *)(gm_s5tee1epg2e5a));
                    GM_ST(uintptr_t, (uint8_t *)&t170 + 8, (uintptr_t)(23));
                    gm_tf1bjg81u0glv t171;
                    gm_f_mfail_uqq7o7g((void *)&t171, t169, t170);
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t171);
                    goto gm_fdone;
                }
                {
                    gm_b16_8 t172 = gm_l0;
                    gm_b16_8 t173 = gm_l21;
                    gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&t173));
                    gm_b16_8 t175;
                    GM_ST(void *, (uint8_t *)&t175, (void *)(gm_s5ojatldfpfs2));
                    GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(7));
                    gm_f_parse_build_c2teosa((void *)&gm_l59, (void *)NULL, cx, NULL, t172, t174, t175);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t176 = (uint8_t)!((((uint8_t *)&gm_l59))[0] != 0);
                if (t176) {
                } else {
                    gm_tf1bjg81u0glv t177 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l59) + 8));
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t177);
                    goto gm_fdone;
                }
                {
                    memmove((((uint8_t *)&F.l3) + 88), (((uint8_t *)&gm_l59) + 8), 152);
                }
                goto gm_lb18;
            }
gm_lb19:;
        }
gm_lb18:;
        {
            {
                {
                    gm_b16_8 t178 = gm_l2;
                    gm_b16_8 t179 = GM_LD(gm_b16_8, ((uint8_t *)&t178));
                    gm_b16_8 t180;
                    GM_ST(void *, (uint8_t *)&t180, (void *)(gm_sv1gci5lo7scg));
                    GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(4));
                    gm_f_find_2uh93hs((void *)&gm_l60, t179, t180);
                }
                uint8_t t181 = (uint8_t)((((uint8_t *)&gm_l60))[64] != 0);
                if (!t181) {
                    goto gm_lb21;
                }
                {
                    memmove(((uint8_t *)&F.l22), ((uint8_t *)&gm_l60), 64);
                }
                {
                    gm_ts70rdvc2i1hf t182 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l22) + 16));
                    gm_f_as_table_njgivq6((void *)&gm_l61, &t182);
                }
                uint8_t t183 = (uint8_t)((((uint8_t *)&gm_l61))[16] != 0);
                if (t183) {
                    gm_b16_8 t184 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l61));
                    gm_l23 = t184;
                } else {
                    gm_b16_8 t185 = gm_l0;
                    uint64_t t186 = gm_f_line_of_c75gu2o(t185, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l22)));
                    gm_b16_8 t187;
                    GM_ST(void *, (uint8_t *)&t187, (void *)(gm_sna94ju8c8em3));
                    GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(47));
                    gm_tf1bjg81u0glv t188;
                    gm_f_mfail_uqq7o7g((void *)&t188, t186, t187);
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t188);
                    goto gm_fdone;
                }
                gm_b16_8 t189 = gm_l23;
                gm_l24 = t189;
                gm_l25 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t190 = gm_l25;
                        uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                        uint8_t t192 = (t190 < t191);
                        if (!t192) {
                            goto gm_lb22;
                        }
                        {
                            void * t193 = GM_LD(void *, ((uint8_t *)&gm_l24));
                            uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                            uint64_t t195 = gm_l25;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l26), (((uint8_t *)t193) + (uintptr_t)t195 * 64), 64);
                                    }
                                    {
                                        {
                                            gm_b16_8 t196 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                            gm_b16_8 t197;
                                            GM_ST(void *, (uint8_t *)&t197, (void *)(gm_s0nf1rg04f3m5));
                                            GM_ST(uintptr_t, (uint8_t *)&t197 + 8, (uintptr_t)(3));
                                            uint8_t t198 = (!gm_eq0iqiubfm7e(((uint8_t *)&t196), ((uint8_t *)&t197)));
                                            if (!t198) {
                                                goto gm_lb28;
                                            }
                                            gm_b16_8 t199 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                            gm_tf5srh4mp4b3i t200 = gm_f_lint_rule_o3ccae1(t199);
                                            gm_l63 = t200;
                                            {
                                                {
                                                    uint8_t t201 = (uint8_t)((((uint8_t *)&gm_l63))[8] != 0);
                                                    if (t201) {
                                                        goto gm_lb30;
                                                    }
                                                    gm_l62 = ((uint8_t)1);
                                                    goto gm_lb29;
                                                }
gm_lb30:;
                                                {
                                                    gm_l62 = ((uint8_t)0);
                                                    goto gm_lb29;
                                                }
gm_lb31:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 310, 39);
                                            }
gm_lb29:;
                                            uint8_t t202 = gm_l62;
                                            if (!t202) {
                                                goto gm_lb28;
                                            }
                                            {
                                                gm_b16_8 t203 = gm_l0;
                                                uint64_t t204 = gm_f_line_of_c75gu2o(t203, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l26)));
                                                gm_b16_8 t205 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                                gm_tnpifv20irnph t206;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t206 + 0), t205);
                                                gm_b16_8 t207 = gm_f_format_55igra0((void *)NULL, cx, NULL, t206);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t208 = GM_LD(gm_b16_8, ((uint8_t *)&t207));
                                                gm_tf1bjg81u0glv t209;
                                                gm_f_mfail_uqq7o7g((void *)&t209, t204, t208);
                                                memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                                ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t209);
                                                goto gm_fdone;
                                            }
                                        }
gm_lb28:;
                                    }
gm_lb27:;
                                    {
                                        gm_ts70rdvc2i1hf t210 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l26) + 16));
                                        gm_f_as_string_ueek2kh((void *)&gm_l64, &t210);
                                    }
                                    uint8_t t211 = (uint8_t)((((uint8_t *)&gm_l64))[16] != 0);
                                    if (t211) {
                                        gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l64));
                                        gm_l27 = t212;
                                    } else {
                                        gm_b16_8 t213;
                                        GM_ST(void *, (uint8_t *)&t213, (void *)(gm_sr4qbrk6tlgaa));
                                        GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(0));
                                        gm_l27 = t213;
                                    }
                                    {
                                        gm_b16_8 t214 = gm_l27;
                                        gm_b16_8 t215;
                                        GM_ST(void *, (uint8_t *)&t215, (void *)(gm_slb6cj7ndgvdm));
                                        GM_ST(uintptr_t, (uint8_t *)&t215 + 8, (uintptr_t)(5));
                                        gm_b16_8 t216;
                                        GM_ST(void *, (uint8_t *)&t216, (void *)(gm_soofuqhnovv5o));
                                        GM_ST(uintptr_t, (uint8_t *)&t216 + 8, (uintptr_t)(4));
                                        gm_b16_8 t217;
                                        GM_ST(void *, (uint8_t *)&t217, (void *)(gm_s920j0georape));
                                        GM_ST(uintptr_t, (uint8_t *)&t217 + 8, (uintptr_t)(4));
                                        gm_tfeab279c16rr t218;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 0), t215);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 16), t216);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 32), t217);
                                        uint8_t t219 = 0;
                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t218) + 0, ((uint8_t *)&t214))) t219 = 1;
                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t218) + 16, ((uint8_t *)&t214))) t219 = 1;
                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t218) + 32, ((uint8_t *)&t214))) t219 = 1;
                                        uint8_t t220 = (uint8_t)(!t219);
                                        if (t220) {
                                            gm_b16_8 t221 = gm_l0;
                                            uint64_t t222 = gm_f_line_of_c75gu2o(t221, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l26)));
                                            gm_b16_8 t223 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                            gm_tnpifv20irnph t224;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 0), t223);
                                            gm_b16_8 t225 = gm_f_format_hvnghft((void *)NULL, cx, NULL, t224);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t226 = GM_LD(gm_b16_8, ((uint8_t *)&t225));
                                            gm_tf1bjg81u0glv t227;
                                            gm_f_mfail_uqq7o7g((void *)&t227, t222, t226);
                                            memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                            ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t227);
                                            goto gm_fdone;
                                        }
                                    }
                                    {
                                        void * t228 = (void *)(((uint8_t *)&F.l3) + 280);
                                        gm_b16_8 t229 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                        gm_b16_8 t230 = gm_l27;
                                        gm_b16_8 t231 = gm_l0;
                                        uint64_t t232 = gm_f_line_of_c75gu2o(t231, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l26)));
                                        gm_tftksr4op114e t233;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t233 + 0), t229);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t233 + 16), t230);
                                        GM_ST(uint64_t, ((uint8_t *)&t233 + 32), t232);
                                        gm_b0_1 t234 = gm_f_push_dob2kfb((void *)NULL, cx, NULL, t228, &t233);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb25;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 309, 9);
                            }
gm_lb25:;
                        }
gm_lb24:;
                        uint64_t t235 = gm_l25;
                        uint64_t t236 = (uint64_t)((uint64_t)t235 + (uint64_t)((uint64_t)1ULL));
                        gm_l25 = t236;
                    }
                }
gm_lb22:;
                goto gm_lb20;
            }
gm_lb21:;
        }
gm_lb20:;
    }
    {
        {
            {
                {
                    gm_b16_8 t237 = gm_l2;
                    gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&t237));
                    gm_b16_8 t239;
                    GM_ST(void *, (uint8_t *)&t239, (void *)(gm_s6v08aos37nfe));
                    GM_ST(uintptr_t, (uint8_t *)&t239 + 8, (uintptr_t)(7));
                    gm_f_find_2uh93hs((void *)&gm_l65, t238, t239);
                }
                uint8_t t240 = (uint8_t)((((uint8_t *)&gm_l65))[64] != 0);
                if (!t240) {
                    goto gm_lb33;
                }
                {
                    memmove(((uint8_t *)&F.l28), ((uint8_t *)&gm_l65), 64);
                }
                {
                    gm_ts70rdvc2i1hf t241 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l28) + 16));
                    gm_f_as_table_njgivq6((void *)&gm_l66, &t241);
                }
                uint8_t t242 = (uint8_t)((((uint8_t *)&gm_l66))[16] != 0);
                if (t242) {
                    gm_b16_8 t243 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l66));
                    gm_l29 = t243;
                } else {
                    gm_b16_8 t244 = gm_l0;
                    uint64_t t245 = gm_f_line_of_c75gu2o(t244, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l28)));
                    gm_b16_8 t246;
                    GM_ST(void *, (uint8_t *)&t246, (void *)(gm_slc3n2ku5uff5));
                    GM_ST(uintptr_t, (uint8_t *)&t246 + 8, (uintptr_t)(54));
                    gm_tf1bjg81u0glv t247;
                    gm_f_mfail_uqq7o7g((void *)&t247, t245, t246);
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t247);
                    goto gm_fdone;
                }
                gm_b16_8 t248 = gm_l29;
                gm_l30 = t248;
                gm_l31 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t249 = gm_l31;
                        uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                        uint8_t t251 = (t249 < t250);
                        if (!t251) {
                            goto gm_lb34;
                        }
                        {
                            void * t252 = GM_LD(void *, ((uint8_t *)&gm_l30));
                            uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint64_t t254 = gm_l31;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l32), (((uint8_t *)t252) + (uintptr_t)t254 * 64), 64);
                                    }
                                    uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&F.l32) + 8));
                                    uint8_t t256 = (t255 > ((uint64_t)0ULL));
                                    gm_l33 = t256;
                                    gm_b16_8 t257 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                    gm_l34 = t257;
                                    gm_l35 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t258 = gm_l35;
                                            uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                            uint8_t t260 = (t258 < t259);
                                            if (!t260) {
                                                goto gm_lb39;
                                            }
                                            {
                                                void * t261 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                                uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                uint64_t t263 = gm_l35;
                                                {
                                                    {
                                                        uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)t261) + (uintptr_t)t263 * 1));
                                                        gm_l36 = t264;
                                                        uint8_t t265 = gm_l36;
                                                        gm_l37 = t265;
                                                        uint8_t t266 = gm_l37;
                                                        uint8_t t267 = (((uint8_t)97ULL) <= t266);
                                                        if (t267) {
                                                            uint8_t t268 = gm_l37;
                                                            uint8_t t269 = (t268 <= ((uint8_t)122ULL));
                                                            gm_l70 = t269;
                                                        } else {
                                                            gm_l70 = ((uint8_t)0);
                                                        }
                                                        uint8_t t270 = gm_l70;
                                                        if (t270) {
                                                            gm_l69 = ((uint8_t)1);
                                                        } else {
                                                            uint8_t t271 = gm_l36;
                                                            gm_l38 = t271;
                                                            uint8_t t272 = gm_l38;
                                                            uint8_t t273 = (((uint8_t)65ULL) <= t272);
                                                            if (t273) {
                                                                uint8_t t274 = gm_l38;
                                                                uint8_t t275 = (t274 <= ((uint8_t)90ULL));
                                                                gm_l71 = t275;
                                                            } else {
                                                                gm_l71 = ((uint8_t)0);
                                                            }
                                                            uint8_t t276 = gm_l71;
                                                            gm_l69 = t276;
                                                        }
                                                        uint8_t t277 = gm_l69;
                                                        if (t277) {
                                                            gm_l68 = ((uint8_t)1);
                                                        } else {
                                                            uint8_t t278 = gm_l36;
                                                            gm_l39 = t278;
                                                            uint8_t t279 = gm_l39;
                                                            uint8_t t280 = (((uint8_t)48ULL) <= t279);
                                                            if (t280) {
                                                                uint8_t t281 = gm_l39;
                                                                uint8_t t282 = (t281 <= ((uint8_t)57ULL));
                                                                gm_l72 = t282;
                                                            } else {
                                                                gm_l72 = ((uint8_t)0);
                                                            }
                                                            uint8_t t283 = gm_l72;
                                                            gm_l68 = t283;
                                                        }
                                                        uint8_t t284 = gm_l68;
                                                        if (t284) {
                                                            gm_l67 = ((uint8_t)1);
                                                        } else {
                                                            uint8_t t285 = gm_l36;
                                                            gm_tqs5p4n2tq19v t286;
                                                            GM_ST(uint8_t, ((uint8_t *)&t286 + 0), ((uint8_t)95ULL));
                                                            GM_ST(uint8_t, ((uint8_t *)&t286 + 1), ((uint8_t)45ULL));
                                                            uint8_t t287 = 0;
                                                            if (gm_eqjmccqdb90f(((uint8_t *)&t286) + 0, ((uint8_t *)&t285))) t287 = 1;
                                                            if (gm_eqjmccqdb90f(((uint8_t *)&t286) + 1, ((uint8_t *)&t285))) t287 = 1;
                                                            uint8_t t288 = (uint8_t)(t287);
                                                            gm_l67 = t288;
                                                        }
                                                        uint8_t t289 = gm_l67;
                                                        uint8_t t290 = (uint8_t)!t289;
                                                        if (t290) {
                                                            gm_l33 = ((uint8_t)0);
                                                        }
                                                        goto gm_lb42;
                                                    }
gm_lb43:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 324, 13);
                                                }
gm_lb42:;
                                            }
gm_lb41:;
                                            uint64_t t291 = gm_l35;
                                            uint64_t t292 = (uint64_t)((uint64_t)t291 + (uint64_t)((uint64_t)1ULL));
                                            gm_l35 = t292;
                                        }
                                    }
gm_lb39:;
                                    uint8_t t293 = gm_l33;
                                    uint8_t t294 = (uint8_t)!t293;
                                    if (t294) {
                                        gm_b16_8 t295 = gm_l0;
                                        uint64_t t296 = gm_f_line_of_c75gu2o(t295, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l32)));
                                        gm_b16_8 t297 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                        gm_tnpifv20irnph t298;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t298 + 0), t297);
                                        gm_b16_8 t299 = gm_f_format_850ujed((void *)NULL, cx, NULL, t298);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t300 = GM_LD(gm_b16_8, ((uint8_t *)&t299));
                                        gm_tf1bjg81u0glv t301;
                                        gm_f_mfail_uqq7o7g((void *)&t301, t296, t300);
                                        memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                        ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t301);
                                        goto gm_fdone;
                                    }
                                    {
                                        gm_ts70rdvc2i1hf t302 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l32) + 16));
                                        gm_f_as_table_njgivq6((void *)&gm_l73, &t302);
                                    }
                                    uint8_t t303 = (uint8_t)((((uint8_t *)&gm_l73))[16] != 0);
                                    if (t303) {
                                        gm_b16_8 t304 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l73));
                                        gm_l40 = t304;
                                    } else {
                                        gm_b16_8 t305 = gm_l0;
                                        uint64_t t306 = gm_f_line_of_c75gu2o(t305, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l32)));
                                        gm_b16_8 t307 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                        gm_tnpifv20irnph t308;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t308 + 0), t307);
                                        gm_b16_8 t309 = gm_f_format_jh4rfvo((void *)NULL, cx, NULL, t308);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&t309));
                                        gm_tf1bjg81u0glv t311;
                                        gm_f_mfail_uqq7o7g((void *)&t311, t306, t310);
                                        memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                        ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t311);
                                        goto gm_fdone;
                                    }
                                    {
                                        gm_b16_8 t312 = gm_l0;
                                        gm_b16_8 t313 = gm_l40;
                                        gm_b16_8 t314 = GM_LD(gm_b16_8, ((uint8_t *)&t313));
                                        gm_b16_8 t315 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                        gm_tnpifv20irnph t316;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t316 + 0), t315);
                                        gm_b16_8 t317 = gm_f_format_1ncs69t((void *)NULL, cx, NULL, t316);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t318 = GM_LD(gm_b16_8, ((uint8_t *)&t317));
                                        gm_f_parse_build_c2teosa((void *)&gm_l74, (void *)NULL, cx, NULL, t312, t314, t318);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t319 = (uint8_t)!((((uint8_t *)&gm_l74))[0] != 0);
                                    if (t319) {
                                    } else {
                                        gm_tf1bjg81u0glv t320 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l74) + 8));
                                        memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                        ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t320);
                                        goto gm_fdone;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l41), (((uint8_t *)&gm_l74) + 8), 152);
                                    }
                                    {
                                        void * t321 = (void *)(((uint8_t *)&F.l3) + 240);
                                        gm_b16_8 t322 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                        gm_b16_8 t323 = gm_l0;
                                        uint64_t t324 = gm_f_line_of_c75gu2o(t323, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l32)));
                                        gm_ti0g3bmheuq9o t325 = GM_LD(gm_ti0g3bmheuq9o, ((uint8_t *)&F.l41));
                                        gm_t6b36gvdk984b t326;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t326 + 0), t322);
                                        GM_ST(uint64_t, ((uint8_t *)&t326 + 16), t324);
                                        GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&t326 + 24), t325);
                                        gm_b0_1 t327 = gm_f_push_7hnmra3((void *)NULL, cx, NULL, t321, &t326);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb37;
                                }
gm_lb38:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 322, 9);
                            }
gm_lb37:;
                        }
gm_lb36:;
                        uint64_t t328 = gm_l31;
                        uint64_t t329 = (uint64_t)((uint64_t)t328 + (uint64_t)((uint64_t)1ULL));
                        gm_l31 = t329;
                    }
                }
gm_lb34:;
                goto gm_lb32;
            }
gm_lb33:;
        }
gm_lb32:;
    }
    {
        gm_tm43kqe3e8b4a t330 = GM_LD(gm_tm43kqe3e8b4a, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 0;
        GM_ST(gm_tm43kqe3e8b4a, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t330);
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
__attribute__((aligned(4))) void gm_f_parse_manifest_b61s3ln_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_manifest_b61s3ln F;
    gm_b16_8 gm_l0; /* text */
    gm_tbccvikg6b96e gm_l1; /* e */
    gm_b16_8 gm_l2; /* doc */
    gm_b16_8 gm_l5; /* t */
    gm_b16_8 gm_l7; /* n */
    gm_b16_8 gm_l8; /* problem */
    gm_b16_8 gm_l10; /* v */
    gm_b16_8 gm_l11; /* e */
    gm_b16_8 gm_l13; /* t */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l17; /* line */
    gm_b16_8 gm_l18; /* problem */
    gm_b16_8 gm_l21; /* t */
    gm_b16_8 gm_l23; /* t */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    gm_b16_8 gm_l27; /* level */
    gm_b16_8 gm_l29; /* t */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint8_t gm_l33; /* ok */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint8_t gm_l36; /* c */
    uint8_t gm_l37; /* <tmp> */
    uint8_t gm_l38; /* <tmp> */
    uint8_t gm_l39; /* <tmp> */
    gm_b16_8 gm_l40; /* pt */
    GM_STACK_CHECK(&F, 6749u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t26btp89ipqmq gm_l42;
    gm_tc5kq8ijf8v7q gm_l43;
    gm_th2lqbo77pvsc gm_l44;
    gm_tc5kq8ijf8v7q gm_l45;
    gm_th2lqbo77pvsc gm_l46;
    gm_th2lqbo77pvsc gm_l47;
    gm_tc5kq8ijf8v7q gm_l48;
    gm_th2lqbo77pvsc gm_l49;
    gm_tu1089hhijadf gm_l50;
    gm_tvtl3n8qta358 gm_l51;
    gm_tc5kq8ijf8v7q gm_l52;
    gm_th2lqbo77pvsc gm_l53;
    gm_th2lqbo77pvsc gm_l54;
    gm_tmn9qm2bp7f46 gm_l55;
    gm_takt4d7gemfrp gm_l56;
    gm_tc5kq8ijf8v7q gm_l57;
    gm_th2lqbo77pvsc gm_l58;
    gm_tacj1cskem694 gm_l59;
    gm_tc5kq8ijf8v7q gm_l60;
    gm_th2lqbo77pvsc gm_l61;
    uint8_t gm_l62;
    gm_tf5srh4mp4b3i gm_l63;
    gm_th2lqbo77pvsc gm_l64;
    gm_tc5kq8ijf8v7q gm_l65;
    gm_th2lqbo77pvsc gm_l66;
    uint8_t gm_l67;
    uint8_t gm_l68;
    uint8_t gm_l69;
    uint8_t gm_l70;
    uint8_t gm_l71;
    uint8_t gm_l72;
    gm_th2lqbo77pvsc gm_l73;
    gm_tacj1cskem694 gm_l74;
    {
        gm_b16_8 t45 = gm_l0;
        gm_f_parse_toml_gjtmf79_sso7d0d((void *)&gm_l42, (void *)NULL, cx, NULL, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t46 = (uint8_t)!((((uint8_t *)&gm_l42))[0] != 0);
        if (t46) {
            gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l42) + 8));
            gm_l2 = t47;
        } else {
            {
                memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l42) + 8), 32);
            }
            {
                uint64_t t48 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
                gm_b16_8 t49 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l1) + 16));
                gm_tf1bjg81u0glv t50;
                gm_f_mfail_uqq7o7g((void *)&t50, t48, t49);
                memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t50);
                goto gm_fdone;
            }
        }
        gm_th2lqbo77pvsc t51;
        memset(&t51, 0, sizeof t51);
        gm_th2lqbo77pvsc t52;
        memset(&t52, 0, sizeof t52);
        gm_trqfvmjtt4sij t53;
        gm_f_list_7393u00_sso7d0d((void *)&t53, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti0g3bmheuq9o t54 = GM_LD(gm_ti0g3bmheuq9o, ((uint8_t *)gm_cb60tlkkq8o));
        gm_trqfvmjtt4sij t55;
        gm_f_list_hs66gbq_sso7d0d((void *)&t55, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t56;
        gm_f_list_7mv9vi7_sso7d0d((void *)&t56, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tm43kqe3e8b4a t57;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t57 + 0), t51);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t57 + 24), t52);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t57 + 48), t53);
        GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&t57 + 88), t54);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t57 + 240), t55);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t57 + 280), t56);
        F.l3 = t57;
        {
            {
                {
                    gm_b16_8 t58 = gm_l2;
                    gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
                    gm_b16_8 t60;
                    GM_ST(void *, (uint8_t *)&t60, (void *)(gm_snqvo5bgc2fch));
                    GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(7));
                    gm_f_find_2uh93hs((void *)&gm_l43, t59, t60);
                }
                uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l43))[64] != 0);
                if (!t61) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l43), 64);
                }
                {
                    gm_ts70rdvc2i1hf t62 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l4) + 16));
                    gm_f_as_table_njgivq6((void *)&gm_l44, &t62);
                }
                uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l44))[16] != 0);
                if (t63) {
                    gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l44));
                    gm_l5 = t64;
                } else {
                    gm_b16_8 t65 = gm_l0;
                    uint64_t t66 = gm_f_line_of_c75gu2o(t65, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l4)));
                    gm_b16_8 t67;
                    GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sq3r7vbcbs4ll));
                    GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(25));
                    gm_tf1bjg81u0glv t68;
                    gm_f_mfail_uqq7o7g((void *)&t68, t66, t67);
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t68);
                    goto gm_fdone;
                }
                {
                    {
                        {
                            gm_b16_8 t69 = gm_l5;
                            gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&t69));
                            gm_b16_8 t71;
                            GM_ST(void *, (uint8_t *)&t71, (void *)(gm_sius9pki5u4e3));
                            GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(4));
                            gm_f_find_2uh93hs((void *)&gm_l45, t70, t71);
                        }
                        uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l45))[64] != 0);
                        if (!t72) {
                            goto gm_lb4;
                        }
                        {
                            memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l45), 64);
                        }
                        {
                            gm_ts70rdvc2i1hf t73 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l6) + 16));
                            gm_f_as_string_ueek2kh((void *)&gm_l46, &t73);
                        }
                        uint8_t t74 = (uint8_t)((((uint8_t *)&gm_l46))[16] != 0);
                        if (t74) {
                            gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l46));
                            gm_l7 = t75;
                        } else {
                            gm_b16_8 t76 = gm_l0;
                            uint64_t t77 = gm_f_line_of_c75gu2o(t76, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l6)));
                            gm_b16_8 t78;
                            GM_ST(void *, (uint8_t *)&t78, (void *)(gm_sob5t135sl7q9));
                            GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(33));
                            gm_tf1bjg81u0glv t79;
                            gm_f_mfail_uqq7o7g((void *)&t79, t77, t78);
                            memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                            ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t79);
                            goto gm_fdone;
                        }
                        {
                            {
                                {
                                    gm_b16_8 t80 = gm_l7;
                                    gm_b16_8 t81;
                                    GM_ST(void *, (uint8_t *)&t81, (void *)(gm_snqvo5bgc2fch));
                                    GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(7));
                                    gm_f_name_problem_6r4mp11_sso7d0d((void *)&gm_l47, (void *)NULL, cx, NULL, t80, t81);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t82 = (uint8_t)((((uint8_t *)&gm_l47))[16] != 0);
                                if (!t82) {
                                    goto gm_lb6;
                                }
                                gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l47));
                                gm_l8 = t83;
                                {
                                    gm_b16_8 t84 = gm_l0;
                                    uint64_t t85 = gm_f_line_of_c75gu2o(t84, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l6)));
                                    gm_b16_8 t86 = gm_l8;
                                    gm_tf1bjg81u0glv t87;
                                    gm_f_mfail_uqq7o7g((void *)&t87, t85, t86);
                                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t87);
                                    goto gm_fdone;
                                }
                            }
gm_lb6:;
                        }
gm_lb5:;
                        {
                            gm_b16_8 t88 = gm_l7;
                            gm_th2lqbo77pvsc t89;
                            GM_ST(uint8_t, (uint8_t *)&t89 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t89 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t89 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t89), t88);
                            ((uint8_t *)&t89)[16] = 1;
                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3), t89);
                        }
                        goto gm_lb3;
                    }
gm_lb4:;
                }
gm_lb3:;
                {
                    {
                        {
                            gm_b16_8 t90 = gm_l5;
                            gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
                            gm_b16_8 t92;
                            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_sla3alt5340mf));
                            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(7));
                            gm_f_find_2uh93hs((void *)&gm_l48, t91, t92);
                        }
                        uint8_t t93 = (uint8_t)((((uint8_t *)&gm_l48))[64] != 0);
                        if (!t93) {
                            goto gm_lb8;
                        }
                        {
                            memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l48), 64);
                        }
                        {
                            gm_ts70rdvc2i1hf t94 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l9) + 16));
                            gm_f_as_string_ueek2kh((void *)&gm_l49, &t94);
                        }
                        uint8_t t95 = (uint8_t)((((uint8_t *)&gm_l49))[16] != 0);
                        if (t95) {
                            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l49));
                            gm_l10 = t96;
                        } else {
                            gm_b16_8 t97 = gm_l0;
                            uint64_t t98 = gm_f_line_of_c75gu2o(t97, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l9)));
                            gm_b16_8 t99;
                            GM_ST(void *, (uint8_t *)&t99, (void *)(gm_su0gvqh5vvvlj));
                            GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(36));
                            gm_tf1bjg81u0glv t100;
                            gm_f_mfail_uqq7o7g((void *)&t100, t98, t99);
                            memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                            ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t100);
                            goto gm_fdone;
                        }
                        {
                            gm_b16_8 t101 = gm_l10;
                            gm_f_parse_version_9a6ns50_sso7d0d((void *)&gm_l51, (void *)NULL, cx, NULL, t101);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t102 = (uint8_t)!((((uint8_t *)&gm_l51))[0] != 0);
                        if (t102) {
                            memmove(((uint8_t *)&gm_l50), (((uint8_t *)&gm_l51) + 8), 56);
                        } else {
                            gm_b16_8 t103 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 8));
                            gm_l11 = t103;
                            {
                                gm_b16_8 t104 = gm_l0;
                                uint64_t t105 = gm_f_line_of_c75gu2o(t104, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l9)));
                                gm_b16_8 t106 = gm_l10;
                                gm_b16_8 t107 = gm_l11;
                                gm_t6j6smj7qoctu t108;
                                GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t106);
                                GM_ST(gm_b16_8, ((uint8_t *)&t108 + 16), t107);
                                gm_b16_8 t109 = gm_f_format_7duae7m_sso7d0d((void *)NULL, cx, NULL, &t108);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
                                gm_tf1bjg81u0glv t111;
                                gm_f_mfail_uqq7o7g((void *)&t111, t105, t110);
                                memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t111);
                                goto gm_fdone;
                            }
                        }
                        {
                        }
                        {
                            gm_b16_8 t112 = gm_l10;
                            gm_th2lqbo77pvsc t113;
                            GM_ST(uint8_t, (uint8_t *)&t113 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t113 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t113 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t113), t112);
                            ((uint8_t *)&t113)[16] = 1;
                            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 24), t113);
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                {
                    gm_b16_8 t114 = gm_l2;
                    gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
                    gm_b16_8 t116;
                    GM_ST(void *, (uint8_t *)&t116, (void *)(gm_skof48dte1s1o));
                    GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(12));
                    gm_f_find_2uh93hs((void *)&gm_l52, t115, t116);
                }
                uint8_t t117 = (uint8_t)((((uint8_t *)&gm_l52))[64] != 0);
                if (!t117) {
                    goto gm_lb10;
                }
                {
                    memmove(((uint8_t *)&F.l12), ((uint8_t *)&gm_l52), 64);
                }
                {
                    gm_ts70rdvc2i1hf t118 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l12) + 16));
                    gm_f_as_table_njgivq6((void *)&gm_l53, &t118);
                }
                uint8_t t119 = (uint8_t)((((uint8_t *)&gm_l53))[16] != 0);
                if (t119) {
                    gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l53));
                    gm_l13 = t120;
                } else {
                    gm_b16_8 t121 = gm_l0;
                    uint64_t t122 = gm_f_line_of_c75gu2o(t121, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l12)));
                    gm_b16_8 t123;
                    GM_ST(void *, (uint8_t *)&t123, (void *)(gm_sfag3nu74qn7r));
                    GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(30));
                    gm_tf1bjg81u0glv t124;
                    gm_f_mfail_uqq7o7g((void *)&t124, t122, t123);
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t124);
                    goto gm_fdone;
                }
                gm_b16_8 t125 = gm_l13;
                gm_l14 = t125;
                gm_l15 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t126 = gm_l15;
                        uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint8_t t128 = (t126 < t127);
                        if (!t128) {
                            goto gm_lb11;
                        }
                        {
                            void * t129 = GM_LD(void *, ((uint8_t *)&gm_l14));
                            uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                            uint64_t t131 = gm_l15;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l16), (((uint8_t *)t129) + (uintptr_t)t131 * 64), 64);
                                    }
                                    {
                                        gm_b16_8 t132 = gm_l0;
                                        uint64_t t133 = gm_f_line_of_c75gu2o(t132, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l16)));
                                        gm_l17 = t133;
                                    }
                                    {
                                        {
                                            {
                                                gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                                gm_b16_8 t135;
                                                GM_ST(void *, (uint8_t *)&t135, (void *)(gm_s8f9rv6hrr024));
                                                GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(10));
                                                gm_f_name_problem_6r4mp11_sso7d0d((void *)&gm_l54, (void *)NULL, cx, NULL, t134, t135);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            uint8_t t136 = (uint8_t)((((uint8_t *)&gm_l54))[16] != 0);
                                            if (!t136) {
                                                goto gm_lb17;
                                            }
                                            gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l54));
                                            gm_l18 = t137;
                                            {
                                                uint64_t t138 = gm_l17;
                                                gm_b16_8 t139 = gm_l18;
                                                gm_tf1bjg81u0glv t140;
                                                gm_f_mfail_uqq7o7g((void *)&t140, t138, t139);
                                                memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                                ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t140);
                                                goto gm_fdone;
                                            }
                                        }
gm_lb17:;
                                    }
gm_lb16:;
                                    {
                                        gm_b16_8 t141 = gm_l0;
                                        gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                        uint64_t t143 = gm_l17;
                                        gm_ts70rdvc2i1hf t144 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l16) + 16));
                                        gm_f_parse_dependency_8qmcjrm_sso7d0d((void *)&gm_l55, (void *)NULL, cx, NULL, t141, t142, &t144, t143);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t145 = (uint8_t)!((((uint8_t *)&gm_l55))[0] != 0);
                                    if (t145) {
                                    } else {
                                        gm_tf1bjg81u0glv t146 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l55) + 8));
                                        memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                        ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t146);
                                        goto gm_fdone;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l19), (((uint8_t *)&gm_l55) + 8), 96);
                                    }
                                    {
                                        void * t147 = (void *)(((uint8_t *)&F.l3) + 48);
                                        gm_b16_8 t148 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                        uint64_t t149 = gm_l17;
                                        gm_b16_8 t150 = gm_l0;
                                        gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                        gm_tnlfbo6r4vlhg t152 = GM_LD(gm_tnlfbo6r4vlhg, ((uint8_t *)&F.l19));
                                        gm_ts70rdvc2i1hf t153 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l16) + 16));
                                        gm_f_dep_foreign_5bjnfm3_sso7d0d((void *)&gm_l56, (void *)NULL, cx, NULL, t150, t151, &t153);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t154 = (uint8_t)!((((uint8_t *)&gm_l56))[0] != 0);
                                        if (t154) {
                                        } else {
                                            gm_tf1bjg81u0glv t155 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l56) + 8));
                                            memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                            ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t155);
                                            goto gm_fdone;
                                        }
                                        uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l56) + 8));
                                        gm_t26avjnecktqo t157;
                                        GM_ST(uint8_t, (uint8_t *)&t157 + 121, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t157 + 122, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t157 + 124, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 0), t148);
                                        GM_ST(uint64_t, ((uint8_t *)&t157 + 16), t149);
                                        GM_ST(gm_tnlfbo6r4vlhg, ((uint8_t *)&t157 + 24), t152);
                                        GM_ST(uint8_t, ((uint8_t *)&t157 + 120), t156);
                                        gm_b0_1 t158 = gm_f_push_pdknc9g_sso7d0d((void *)NULL, cx, NULL, t147, &t157);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb14;
                                }
gm_lb15:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 296, 9);
                            }
gm_lb14:;
                        }
gm_lb13:;
                        uint64_t t159 = gm_l15;
                        uint64_t t160 = (uint64_t)((uint64_t)t159 + (uint64_t)((uint64_t)1ULL));
                        gm_l15 = t160;
                    }
                }
gm_lb11:;
                goto gm_lb9;
            }
gm_lb10:;
        }
gm_lb9:;
    }
    {
        {
            {
                {
                    gm_b16_8 t161 = gm_l2;
                    gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&t161));
                    gm_b16_8 t163;
                    GM_ST(void *, (uint8_t *)&t163, (void *)(gm_slllafvm0pbeb));
                    GM_ST(uintptr_t, (uint8_t *)&t163 + 8, (uintptr_t)(5));
                    gm_f_find_2uh93hs((void *)&gm_l57, t162, t163);
                }
                uint8_t t164 = (uint8_t)((((uint8_t *)&gm_l57))[64] != 0);
                if (!t164) {
                    goto gm_lb19;
                }
                {
                    memmove(((uint8_t *)&F.l20), ((uint8_t *)&gm_l57), 64);
                }
                {
                    gm_ts70rdvc2i1hf t165 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l20) + 16));
                    gm_f_as_table_njgivq6((void *)&gm_l58, &t165);
                }
                uint8_t t166 = (uint8_t)((((uint8_t *)&gm_l58))[16] != 0);
                if (t166) {
                    gm_b16_8 t167 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l58));
                    gm_l21 = t167;
                } else {
                    gm_b16_8 t168 = gm_l0;
                    uint64_t t169 = gm_f_line_of_c75gu2o(t168, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l20)));
                    gm_b16_8 t170;
                    GM_ST(void *, (uint8_t *)&t170, (void *)(gm_s5tee1epg2e5a));
                    GM_ST(uintptr_t, (uint8_t *)&t170 + 8, (uintptr_t)(23));
                    gm_tf1bjg81u0glv t171;
                    gm_f_mfail_uqq7o7g((void *)&t171, t169, t170);
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t171);
                    goto gm_fdone;
                }
                {
                    gm_b16_8 t172 = gm_l0;
                    gm_b16_8 t173 = gm_l21;
                    gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&t173));
                    gm_b16_8 t175;
                    GM_ST(void *, (uint8_t *)&t175, (void *)(gm_s5ojatldfpfs2));
                    GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(7));
                    gm_f_parse_build_c2teosa_sso7d0d((void *)&gm_l59, (void *)NULL, cx, NULL, t172, t174, t175);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t176 = (uint8_t)!((((uint8_t *)&gm_l59))[0] != 0);
                if (t176) {
                } else {
                    gm_tf1bjg81u0glv t177 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l59) + 8));
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t177);
                    goto gm_fdone;
                }
                {
                    memmove((((uint8_t *)&F.l3) + 88), (((uint8_t *)&gm_l59) + 8), 152);
                }
                goto gm_lb18;
            }
gm_lb19:;
        }
gm_lb18:;
        {
            {
                {
                    gm_b16_8 t178 = gm_l2;
                    gm_b16_8 t179 = GM_LD(gm_b16_8, ((uint8_t *)&t178));
                    gm_b16_8 t180;
                    GM_ST(void *, (uint8_t *)&t180, (void *)(gm_sv1gci5lo7scg));
                    GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(4));
                    gm_f_find_2uh93hs((void *)&gm_l60, t179, t180);
                }
                uint8_t t181 = (uint8_t)((((uint8_t *)&gm_l60))[64] != 0);
                if (!t181) {
                    goto gm_lb21;
                }
                {
                    memmove(((uint8_t *)&F.l22), ((uint8_t *)&gm_l60), 64);
                }
                {
                    gm_ts70rdvc2i1hf t182 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l22) + 16));
                    gm_f_as_table_njgivq6((void *)&gm_l61, &t182);
                }
                uint8_t t183 = (uint8_t)((((uint8_t *)&gm_l61))[16] != 0);
                if (t183) {
                    gm_b16_8 t184 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l61));
                    gm_l23 = t184;
                } else {
                    gm_b16_8 t185 = gm_l0;
                    uint64_t t186 = gm_f_line_of_c75gu2o(t185, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l22)));
                    gm_b16_8 t187;
                    GM_ST(void *, (uint8_t *)&t187, (void *)(gm_sna94ju8c8em3));
                    GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(47));
                    gm_tf1bjg81u0glv t188;
                    gm_f_mfail_uqq7o7g((void *)&t188, t186, t187);
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t188);
                    goto gm_fdone;
                }
                gm_b16_8 t189 = gm_l23;
                gm_l24 = t189;
                gm_l25 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t190 = gm_l25;
                        uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                        uint8_t t192 = (t190 < t191);
                        if (!t192) {
                            goto gm_lb22;
                        }
                        {
                            void * t193 = GM_LD(void *, ((uint8_t *)&gm_l24));
                            uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                            uint64_t t195 = gm_l25;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l26), (((uint8_t *)t193) + (uintptr_t)t195 * 64), 64);
                                    }
                                    {
                                        {
                                            gm_b16_8 t196 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                            gm_b16_8 t197;
                                            GM_ST(void *, (uint8_t *)&t197, (void *)(gm_s0nf1rg04f3m5));
                                            GM_ST(uintptr_t, (uint8_t *)&t197 + 8, (uintptr_t)(3));
                                            uint8_t t198 = (!gm_eq0iqiubfm7e(((uint8_t *)&t196), ((uint8_t *)&t197)));
                                            if (!t198) {
                                                goto gm_lb28;
                                            }
                                            gm_b16_8 t199 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                            gm_tf5srh4mp4b3i t200 = gm_f_lint_rule_o3ccae1(t199);
                                            gm_l63 = t200;
                                            {
                                                {
                                                    uint8_t t201 = (uint8_t)((((uint8_t *)&gm_l63))[8] != 0);
                                                    if (t201) {
                                                        goto gm_lb30;
                                                    }
                                                    gm_l62 = ((uint8_t)1);
                                                    goto gm_lb29;
                                                }
gm_lb30:;
                                                {
                                                    gm_l62 = ((uint8_t)0);
                                                    goto gm_lb29;
                                                }
gm_lb31:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 310, 39);
                                            }
gm_lb29:;
                                            uint8_t t202 = gm_l62;
                                            if (!t202) {
                                                goto gm_lb28;
                                            }
                                            {
                                                gm_b16_8 t203 = gm_l0;
                                                uint64_t t204 = gm_f_line_of_c75gu2o(t203, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l26)));
                                                gm_b16_8 t205 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                                gm_tnpifv20irnph t206;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t206 + 0), t205);
                                                gm_b16_8 t207 = gm_f_format_55igra0_sso7d0d((void *)NULL, cx, NULL, t206);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t208 = GM_LD(gm_b16_8, ((uint8_t *)&t207));
                                                gm_tf1bjg81u0glv t209;
                                                gm_f_mfail_uqq7o7g((void *)&t209, t204, t208);
                                                memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                                ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t209);
                                                goto gm_fdone;
                                            }
                                        }
gm_lb28:;
                                    }
gm_lb27:;
                                    {
                                        gm_ts70rdvc2i1hf t210 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l26) + 16));
                                        gm_f_as_string_ueek2kh((void *)&gm_l64, &t210);
                                    }
                                    uint8_t t211 = (uint8_t)((((uint8_t *)&gm_l64))[16] != 0);
                                    if (t211) {
                                        gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l64));
                                        gm_l27 = t212;
                                    } else {
                                        gm_b16_8 t213;
                                        GM_ST(void *, (uint8_t *)&t213, (void *)(gm_sr4qbrk6tlgaa));
                                        GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(0));
                                        gm_l27 = t213;
                                    }
                                    {
                                        gm_b16_8 t214 = gm_l27;
                                        gm_b16_8 t215;
                                        GM_ST(void *, (uint8_t *)&t215, (void *)(gm_slb6cj7ndgvdm));
                                        GM_ST(uintptr_t, (uint8_t *)&t215 + 8, (uintptr_t)(5));
                                        gm_b16_8 t216;
                                        GM_ST(void *, (uint8_t *)&t216, (void *)(gm_soofuqhnovv5o));
                                        GM_ST(uintptr_t, (uint8_t *)&t216 + 8, (uintptr_t)(4));
                                        gm_b16_8 t217;
                                        GM_ST(void *, (uint8_t *)&t217, (void *)(gm_s920j0georape));
                                        GM_ST(uintptr_t, (uint8_t *)&t217 + 8, (uintptr_t)(4));
                                        gm_tfeab279c16rr t218;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 0), t215);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 16), t216);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 32), t217);
                                        uint8_t t219 = 0;
                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t218) + 0, ((uint8_t *)&t214))) t219 = 1;
                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t218) + 16, ((uint8_t *)&t214))) t219 = 1;
                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t218) + 32, ((uint8_t *)&t214))) t219 = 1;
                                        uint8_t t220 = (uint8_t)(!t219);
                                        if (t220) {
                                            gm_b16_8 t221 = gm_l0;
                                            uint64_t t222 = gm_f_line_of_c75gu2o(t221, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l26)));
                                            gm_b16_8 t223 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                            gm_tnpifv20irnph t224;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 0), t223);
                                            gm_b16_8 t225 = gm_f_format_hvnghft_sso7d0d((void *)NULL, cx, NULL, t224);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t226 = GM_LD(gm_b16_8, ((uint8_t *)&t225));
                                            gm_tf1bjg81u0glv t227;
                                            gm_f_mfail_uqq7o7g((void *)&t227, t222, t226);
                                            memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                            ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t227);
                                            goto gm_fdone;
                                        }
                                    }
                                    {
                                        void * t228 = (void *)(((uint8_t *)&F.l3) + 280);
                                        gm_b16_8 t229 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                        gm_b16_8 t230 = gm_l27;
                                        gm_b16_8 t231 = gm_l0;
                                        uint64_t t232 = gm_f_line_of_c75gu2o(t231, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l26)));
                                        gm_tftksr4op114e t233;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t233 + 0), t229);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t233 + 16), t230);
                                        GM_ST(uint64_t, ((uint8_t *)&t233 + 32), t232);
                                        gm_b0_1 t234 = gm_f_push_dob2kfb_sso7d0d((void *)NULL, cx, NULL, t228, &t233);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb25;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 309, 9);
                            }
gm_lb25:;
                        }
gm_lb24:;
                        uint64_t t235 = gm_l25;
                        uint64_t t236 = (uint64_t)((uint64_t)t235 + (uint64_t)((uint64_t)1ULL));
                        gm_l25 = t236;
                    }
                }
gm_lb22:;
                goto gm_lb20;
            }
gm_lb21:;
        }
gm_lb20:;
    }
    {
        {
            {
                {
                    gm_b16_8 t237 = gm_l2;
                    gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&t237));
                    gm_b16_8 t239;
                    GM_ST(void *, (uint8_t *)&t239, (void *)(gm_s6v08aos37nfe));
                    GM_ST(uintptr_t, (uint8_t *)&t239 + 8, (uintptr_t)(7));
                    gm_f_find_2uh93hs((void *)&gm_l65, t238, t239);
                }
                uint8_t t240 = (uint8_t)((((uint8_t *)&gm_l65))[64] != 0);
                if (!t240) {
                    goto gm_lb33;
                }
                {
                    memmove(((uint8_t *)&F.l28), ((uint8_t *)&gm_l65), 64);
                }
                {
                    gm_ts70rdvc2i1hf t241 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l28) + 16));
                    gm_f_as_table_njgivq6((void *)&gm_l66, &t241);
                }
                uint8_t t242 = (uint8_t)((((uint8_t *)&gm_l66))[16] != 0);
                if (t242) {
                    gm_b16_8 t243 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l66));
                    gm_l29 = t243;
                } else {
                    gm_b16_8 t244 = gm_l0;
                    uint64_t t245 = gm_f_line_of_c75gu2o(t244, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l28)));
                    gm_b16_8 t246;
                    GM_ST(void *, (uint8_t *)&t246, (void *)(gm_slc3n2ku5uff5));
                    GM_ST(uintptr_t, (uint8_t *)&t246 + 8, (uintptr_t)(54));
                    gm_tf1bjg81u0glv t247;
                    gm_f_mfail_uqq7o7g((void *)&t247, t245, t246);
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t247);
                    goto gm_fdone;
                }
                gm_b16_8 t248 = gm_l29;
                gm_l30 = t248;
                gm_l31 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t249 = gm_l31;
                        uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                        uint8_t t251 = (t249 < t250);
                        if (!t251) {
                            goto gm_lb34;
                        }
                        {
                            void * t252 = GM_LD(void *, ((uint8_t *)&gm_l30));
                            uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint64_t t254 = gm_l31;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l32), (((uint8_t *)t252) + (uintptr_t)t254 * 64), 64);
                                    }
                                    uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&F.l32) + 8));
                                    uint8_t t256 = (t255 > ((uint64_t)0ULL));
                                    gm_l33 = t256;
                                    gm_b16_8 t257 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                    gm_l34 = t257;
                                    gm_l35 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t258 = gm_l35;
                                            uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                            uint8_t t260 = (t258 < t259);
                                            if (!t260) {
                                                goto gm_lb39;
                                            }
                                            {
                                                void * t261 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                                uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                uint64_t t263 = gm_l35;
                                                {
                                                    {
                                                        uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)t261) + (uintptr_t)t263 * 1));
                                                        gm_l36 = t264;
                                                        uint8_t t265 = gm_l36;
                                                        gm_l37 = t265;
                                                        uint8_t t266 = gm_l37;
                                                        uint8_t t267 = (((uint8_t)97ULL) <= t266);
                                                        if (t267) {
                                                            uint8_t t268 = gm_l37;
                                                            uint8_t t269 = (t268 <= ((uint8_t)122ULL));
                                                            gm_l70 = t269;
                                                        } else {
                                                            gm_l70 = ((uint8_t)0);
                                                        }
                                                        uint8_t t270 = gm_l70;
                                                        if (t270) {
                                                            gm_l69 = ((uint8_t)1);
                                                        } else {
                                                            uint8_t t271 = gm_l36;
                                                            gm_l38 = t271;
                                                            uint8_t t272 = gm_l38;
                                                            uint8_t t273 = (((uint8_t)65ULL) <= t272);
                                                            if (t273) {
                                                                uint8_t t274 = gm_l38;
                                                                uint8_t t275 = (t274 <= ((uint8_t)90ULL));
                                                                gm_l71 = t275;
                                                            } else {
                                                                gm_l71 = ((uint8_t)0);
                                                            }
                                                            uint8_t t276 = gm_l71;
                                                            gm_l69 = t276;
                                                        }
                                                        uint8_t t277 = gm_l69;
                                                        if (t277) {
                                                            gm_l68 = ((uint8_t)1);
                                                        } else {
                                                            uint8_t t278 = gm_l36;
                                                            gm_l39 = t278;
                                                            uint8_t t279 = gm_l39;
                                                            uint8_t t280 = (((uint8_t)48ULL) <= t279);
                                                            if (t280) {
                                                                uint8_t t281 = gm_l39;
                                                                uint8_t t282 = (t281 <= ((uint8_t)57ULL));
                                                                gm_l72 = t282;
                                                            } else {
                                                                gm_l72 = ((uint8_t)0);
                                                            }
                                                            uint8_t t283 = gm_l72;
                                                            gm_l68 = t283;
                                                        }
                                                        uint8_t t284 = gm_l68;
                                                        if (t284) {
                                                            gm_l67 = ((uint8_t)1);
                                                        } else {
                                                            uint8_t t285 = gm_l36;
                                                            gm_tqs5p4n2tq19v t286;
                                                            GM_ST(uint8_t, ((uint8_t *)&t286 + 0), ((uint8_t)95ULL));
                                                            GM_ST(uint8_t, ((uint8_t *)&t286 + 1), ((uint8_t)45ULL));
                                                            uint8_t t287 = 0;
                                                            if (gm_eqjmccqdb90f(((uint8_t *)&t286) + 0, ((uint8_t *)&t285))) t287 = 1;
                                                            if (gm_eqjmccqdb90f(((uint8_t *)&t286) + 1, ((uint8_t *)&t285))) t287 = 1;
                                                            uint8_t t288 = (uint8_t)(t287);
                                                            gm_l67 = t288;
                                                        }
                                                        uint8_t t289 = gm_l67;
                                                        uint8_t t290 = (uint8_t)!t289;
                                                        if (t290) {
                                                            gm_l33 = ((uint8_t)0);
                                                        }
                                                        goto gm_lb42;
                                                    }
gm_lb43:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 324, 13);
                                                }
gm_lb42:;
                                            }
gm_lb41:;
                                            uint64_t t291 = gm_l35;
                                            uint64_t t292 = (uint64_t)((uint64_t)t291 + (uint64_t)((uint64_t)1ULL));
                                            gm_l35 = t292;
                                        }
                                    }
gm_lb39:;
                                    uint8_t t293 = gm_l33;
                                    uint8_t t294 = (uint8_t)!t293;
                                    if (t294) {
                                        gm_b16_8 t295 = gm_l0;
                                        uint64_t t296 = gm_f_line_of_c75gu2o(t295, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l32)));
                                        gm_b16_8 t297 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                        gm_tnpifv20irnph t298;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t298 + 0), t297);
                                        gm_b16_8 t299 = gm_f_format_850ujed_sso7d0d((void *)NULL, cx, NULL, t298);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t300 = GM_LD(gm_b16_8, ((uint8_t *)&t299));
                                        gm_tf1bjg81u0glv t301;
                                        gm_f_mfail_uqq7o7g((void *)&t301, t296, t300);
                                        memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                        ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t301);
                                        goto gm_fdone;
                                    }
                                    {
                                        gm_ts70rdvc2i1hf t302 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l32) + 16));
                                        gm_f_as_table_njgivq6((void *)&gm_l73, &t302);
                                    }
                                    uint8_t t303 = (uint8_t)((((uint8_t *)&gm_l73))[16] != 0);
                                    if (t303) {
                                        gm_b16_8 t304 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l73));
                                        gm_l40 = t304;
                                    } else {
                                        gm_b16_8 t305 = gm_l0;
                                        uint64_t t306 = gm_f_line_of_c75gu2o(t305, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l32)));
                                        gm_b16_8 t307 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                        gm_tnpifv20irnph t308;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t308 + 0), t307);
                                        gm_b16_8 t309 = gm_f_format_jh4rfvo_sso7d0d((void *)NULL, cx, NULL, t308);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&t309));
                                        gm_tf1bjg81u0glv t311;
                                        gm_f_mfail_uqq7o7g((void *)&t311, t306, t310);
                                        memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                        ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t311);
                                        goto gm_fdone;
                                    }
                                    {
                                        gm_b16_8 t312 = gm_l0;
                                        gm_b16_8 t313 = gm_l40;
                                        gm_b16_8 t314 = GM_LD(gm_b16_8, ((uint8_t *)&t313));
                                        gm_b16_8 t315 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                        gm_tnpifv20irnph t316;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t316 + 0), t315);
                                        gm_b16_8 t317 = gm_f_format_1ncs69t_sso7d0d((void *)NULL, cx, NULL, t316);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t318 = GM_LD(gm_b16_8, ((uint8_t *)&t317));
                                        gm_f_parse_build_c2teosa_sso7d0d((void *)&gm_l74, (void *)NULL, cx, NULL, t312, t314, t318);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t319 = (uint8_t)!((((uint8_t *)&gm_l74))[0] != 0);
                                    if (t319) {
                                    } else {
                                        gm_tf1bjg81u0glv t320 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l74) + 8));
                                        memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                        ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t320);
                                        goto gm_fdone;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l41), (((uint8_t *)&gm_l74) + 8), 152);
                                    }
                                    {
                                        void * t321 = (void *)(((uint8_t *)&F.l3) + 240);
                                        gm_b16_8 t322 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                        gm_b16_8 t323 = gm_l0;
                                        uint64_t t324 = gm_f_line_of_c75gu2o(t323, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l32)));
                                        gm_ti0g3bmheuq9o t325 = GM_LD(gm_ti0g3bmheuq9o, ((uint8_t *)&F.l41));
                                        gm_t6b36gvdk984b t326;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t326 + 0), t322);
                                        GM_ST(uint64_t, ((uint8_t *)&t326 + 16), t324);
                                        GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&t326 + 24), t325);
                                        gm_b0_1 t327 = gm_f_push_7hnmra3_sso7d0d((void *)NULL, cx, NULL, t321, &t326);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb37;
                                }
gm_lb38:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 322, 9);
                            }
gm_lb37:;
                        }
gm_lb36:;
                        uint64_t t328 = gm_l31;
                        uint64_t t329 = (uint64_t)((uint64_t)t328 + (uint64_t)((uint64_t)1ULL));
                        gm_l31 = t329;
                    }
                }
gm_lb34:;
                goto gm_lb32;
            }
gm_lb33:;
        }
gm_lb32:;
    }
    {
        gm_tm43kqe3e8b4a t330 = GM_LD(gm_tm43kqe3e8b4a, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 0;
        GM_ST(gm_tm43kqe3e8b4a, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t330);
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
inline __attribute__((aligned(4))) uint8_t gm_f_spec_equal_foa1umn(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_spec_equal_foa1umn F;
    gm_b16_8 gm_l4; /* x */
    gm_b16_8 gm_l5; /* y */
    gm_b16_8 gm_l6; /* x */
    gm_b16_8 gm_l7; /* y */
    gm_b16_8 gm_l8; /* x */
    gm_b16_8 gm_l9; /* y */
    GM_STACK_CHECK_SHALLOW(&F, 436u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    {
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
            if (!t21) {
                goto gm_lb2;
            }
            {
                gm_toq2f2q4opoa3 t22 = GM_LD(gm_toq2f2q4opoa3, ((uint8_t *)a1));
                uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&t22) + 0));
                uint8_t t24 = (uint8_t)((t23 == ((uint8_t)0ULL)));
                gm_toq2f2q4opoa3 t25;
                memset(&t25, 0, sizeof t25);
                GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)0ULL));
                gm_l10 = t24;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)1ULL));
            if (!t27) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&F.l2), (((uint8_t *)a0) + 8), 40);
            {
                {
                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
                    if (!t29) {
                        goto gm_lb5;
                    }
                    memmove(((uint8_t *)&F.l3), (((uint8_t *)a1) + 8), 40);
                    void * t30 = (void *)((uint8_t *)&F.l2);
                    void * t31 = (void *)((uint8_t *)&F.l3);
                    uint8_t t32 = gm_f_req_equal_7ia8ip6(t30, t31);
                    gm_l11 = t32;
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l11 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 44, 20);
            }
gm_lb4:;
            uint8_t t33 = gm_l11;
            gm_l10 = t33;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)2ULL));
            if (!t35) {
                goto gm_lb7;
            }
            gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l4 = t36;
            {
                {
                    uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t38 = (uint8_t)(t37 == ((uint8_t)2ULL));
                    if (!t38) {
                        goto gm_lb9;
                    }
                    gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
                    gm_l5 = t39;
                    gm_b16_8 t40 = gm_l4;
                    gm_b16_8 t41 = gm_l5;
                    uint8_t t42 = (gm_eq0iqiubfm7e(((uint8_t *)&t40), ((uint8_t *)&t41)));
                    gm_l12 = t42;
                    goto gm_lb8;
                }
gm_lb9:;
                {
                    gm_l12 = ((uint8_t)0);
                    goto gm_lb8;
                }
gm_lb10:;
                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 48, 16);
            }
gm_lb8:;
            uint8_t t43 = gm_l12;
            gm_l10 = t43;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)3ULL));
            if (!t45) {
                goto gm_lb11;
            }
            gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l6 = t46;
            {
                {
                    uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t48 = (uint8_t)(t47 == ((uint8_t)3ULL));
                    if (!t48) {
                        goto gm_lb13;
                    }
                    gm_b16_8 t49 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
                    gm_l7 = t49;
                    gm_b16_8 t50 = gm_l6;
                    gm_b16_8 t51 = gm_l7;
                    uint8_t t52 = (gm_eq0iqiubfm7e(((uint8_t *)&t50), ((uint8_t *)&t51)));
                    gm_l13 = t52;
                    goto gm_lb12;
                }
gm_lb13:;
                {
                    gm_l13 = ((uint8_t)0);
                    goto gm_lb12;
                }
gm_lb14:;
                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 52, 19);
            }
gm_lb12:;
            uint8_t t53 = gm_l13;
            gm_l10 = t53;
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)4ULL));
            if (!t55) {
                goto gm_lb15;
            }
            gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l8 = t56;
            {
                {
                    uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t58 = (uint8_t)(t57 == ((uint8_t)4ULL));
                    if (!t58) {
                        goto gm_lb17;
                    }
                    gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
                    gm_l9 = t59;
                    gm_b16_8 t60 = gm_l8;
                    gm_b16_8 t61 = gm_l9;
                    uint8_t t62 = (gm_eq0iqiubfm7e(((uint8_t *)&t60), ((uint8_t *)&t61)));
                    gm_l14 = t62;
                    goto gm_lb16;
                }
gm_lb17:;
                {
                    gm_l14 = ((uint8_t)0);
                    goto gm_lb16;
                }
gm_lb18:;
                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 56, 16);
            }
gm_lb16:;
            uint8_t t63 = gm_l14;
            gm_l10 = t63;
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 42, 48);
    }
gm_lb1:;
    uint8_t t64 = gm_l10;
    F.ret = t64;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_spec_equal_foa1umn_c(gm_toq2f2q4opoa3 a0, gm_toq2f2q4opoa3 a1) { return gm_f_spec_equal_foa1umn(&a0, &a1); }
inline __attribute__((aligned(4))) gm_b16_8 gm_f_spec_text_9k2gjft(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_spec_text_9k2gjft F;
    gm_b16_8 gm_l2; /* t */
    gm_b16_8 gm_l3; /* b */
    gm_b16_8 gm_l4; /* r */
    GM_STACK_CHECK(&F, 450u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 gm_l5;
    {
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)0ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10;
            GM_ST(void *, (uint8_t *)&t10, (void *)(gm_s7j1ioljmsuka));
            GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(18));
            gm_l5 = t10;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)1ULL));
            if (!t12) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&F.l1), (((uint8_t *)a0) + 8), 40);
            void * t13 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t14 = gm_f_req_string_fk059jr((void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t15;
            GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t14);
            gm_b16_8 t16 = gm_f_format_rlu0tid((void *)NULL, cx, NULL, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_l5 = t17;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)2ULL));
            if (!t19) {
                goto gm_lb4;
            }
            gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l2 = t20;
            gm_b16_8 t21 = gm_l2;
            gm_tnpifv20irnph t22;
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t21);
            gm_b16_8 t23 = gm_f_format_79gt991((void *)NULL, cx, NULL, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
            gm_l5 = t24;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)3ULL));
            if (!t26) {
                goto gm_lb5;
            }
            gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l3 = t27;
            gm_b16_8 t28 = gm_l3;
            gm_tnpifv20irnph t29;
            GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t28);
            gm_b16_8 t30 = gm_f_format_4pbmdvl((void *)NULL, cx, NULL, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
            gm_l5 = t31;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)4ULL));
            if (!t33) {
                goto gm_lb6;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l4 = t34;
            gm_b16_8 t35 = gm_l4;
            gm_tnpifv20irnph t36;
            GM_ST(gm_b16_8, ((uint8_t *)&t36 + 0), t35);
            gm_b16_8 t37 = gm_f_format_h0dnf9n((void *)NULL, cx, NULL, t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
            gm_l5 = t38;
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 33, 58);
    }
gm_lb1:;
    gm_b16_8 t39 = gm_l5;
    F.ret = t39;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_spec_text_9k2gjft_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_spec_text_9k2gjft F;
    gm_b16_8 gm_l2; /* t */
    gm_b16_8 gm_l3; /* b */
    gm_b16_8 gm_l4; /* r */
    GM_STACK_CHECK(&F, 450u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 gm_l5;
    {
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)0ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10;
            GM_ST(void *, (uint8_t *)&t10, (void *)(gm_s7j1ioljmsuka));
            GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(18));
            gm_l5 = t10;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)1ULL));
            if (!t12) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&F.l1), (((uint8_t *)a0) + 8), 40);
            void * t13 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t14 = gm_f_req_string_fk059jr_sso7d0d((void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t15;
            GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t14);
            gm_b16_8 t16 = gm_f_format_rlu0tid_sso7d0d((void *)NULL, cx, NULL, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_l5 = t17;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)2ULL));
            if (!t19) {
                goto gm_lb4;
            }
            gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l2 = t20;
            gm_b16_8 t21 = gm_l2;
            gm_tnpifv20irnph t22;
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t21);
            gm_b16_8 t23 = gm_f_format_79gt991_sso7d0d((void *)NULL, cx, NULL, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
            gm_l5 = t24;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)3ULL));
            if (!t26) {
                goto gm_lb5;
            }
            gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l3 = t27;
            gm_b16_8 t28 = gm_l3;
            gm_tnpifv20irnph t29;
            GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t28);
            gm_b16_8 t30 = gm_f_format_4pbmdvl_sso7d0d((void *)NULL, cx, NULL, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
            gm_l5 = t31;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)4ULL));
            if (!t33) {
                goto gm_lb6;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l4 = t34;
            gm_b16_8 t35 = gm_l4;
            gm_tnpifv20irnph t36;
            GM_ST(gm_b16_8, ((uint8_t *)&t36 + 0), t35);
            gm_b16_8 t37 = gm_f_format_h0dnf9n_sso7d0d((void *)NULL, cx, NULL, t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
            gm_l5 = t38;
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 33, 58);
    }
gm_lb1:;
    gm_b16_8 t39 = gm_l5;
    F.ret = t39;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_string_array_bn13c0i(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_string_array_bn13c0i F;
    gm_b16_8 gm_l1; /* items */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* s */
    GM_STACK_CHECK(&F, 348u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_th2lqbo77pvsc gm_l7;
    gm_th2lqbo77pvsc gm_l8;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)5ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l1 = t11;
            {
                gm_trqfvmjtt4sij t12;
                gm_f_list_epvducg((void *)&t12, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t12;
            }
            gm_b16_8 t13 = gm_l1;
            gm_l3 = t13;
            gm_l4 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t14 = gm_l4;
                    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t16 = (t14 < t15);
                    if (!t16) {
                        goto gm_lb3;
                    }
                    {
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t19 = gm_l4;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l5), (((uint8_t *)t17) + (uintptr_t)t19 * 40), 40);
                                }
                                {
                                    gm_ts70rdvc2i1hf t20 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)&F.l5));
                                    gm_f_as_string_ueek2kh((void *)&gm_l8, &t20);
                                }
                                uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
                                if (t21) {
                                    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                                    gm_l6 = t22;
                                } else {
                                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                    goto gm_fdone;
                                }
                                void * t23 = (void *)((uint8_t *)&F.l2);
                                gm_b16_8 t24 = gm_l6;
                                gm_b0_1 t25 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t23, t24);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 415, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t26 = gm_l4;
                    uint64_t t27 = (uint64_t)((uint64_t)t26 + (uint64_t)((uint64_t)1ULL));
                    gm_l4 = t27;
                }
            }
gm_lb3:;
            {
                gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
                gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t29);
                ((uint8_t *)&gm_l7)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
        gm_l7 = GM_ZERO(gm_th2lqbo77pvsc);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l7), 24);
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
inline __attribute__((aligned(4))) void gm_f_string_array_bn13c0i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_string_array_bn13c0i F;
    gm_b16_8 gm_l1; /* items */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* s */
    GM_STACK_CHECK(&F, 348u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_th2lqbo77pvsc gm_l7;
    gm_th2lqbo77pvsc gm_l8;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)5ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l1 = t11;
            {
                gm_trqfvmjtt4sij t12;
                gm_f_list_epvducg_sso7d0d((void *)&t12, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t12;
            }
            gm_b16_8 t13 = gm_l1;
            gm_l3 = t13;
            gm_l4 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t14 = gm_l4;
                    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t16 = (t14 < t15);
                    if (!t16) {
                        goto gm_lb3;
                    }
                    {
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t19 = gm_l4;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l5), (((uint8_t *)t17) + (uintptr_t)t19 * 40), 40);
                                }
                                {
                                    gm_ts70rdvc2i1hf t20 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)&F.l5));
                                    gm_f_as_string_ueek2kh((void *)&gm_l8, &t20);
                                }
                                uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
                                if (t21) {
                                    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                                    gm_l6 = t22;
                                } else {
                                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                    goto gm_fdone;
                                }
                                void * t23 = (void *)((uint8_t *)&F.l2);
                                gm_b16_8 t24 = gm_l6;
                                gm_b0_1 t25 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t23, t24);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 415, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t26 = gm_l4;
                    uint64_t t27 = (uint64_t)((uint64_t)t26 + (uint64_t)((uint64_t)1ULL));
                    gm_l4 = t27;
                }
            }
gm_lb3:;
            {
                gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
                gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t29);
                ((uint8_t *)&gm_l7)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
        gm_l7 = GM_ZERO(gm_th2lqbo77pvsc);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l7), 24);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_ascii_c9j36d1(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_ascii_c9j36d1 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* hi */
    GM_STACK_CHECK_SHALLOW(&F, 270u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l2 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l1;
            uint64_t t10 = gm_l2;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            void * t12 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t14 = gm_l1;
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t12) + (uintptr_t)t14 * 1));
            uint8_t t16 = gm_f_is_space_uen38t5(t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                uint64_t t17 = gm_l1;
                uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)1ULL), &r18);
                if (o19) gm_trap("integer overflow in `+`", gm_srcg0ns322676oc, 250, 47);
                uint64_t t20 = r18;
                gm_l1 = t20;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        for (;;) {
            uint64_t t21 = gm_l2;
            uint64_t t22 = gm_l1;
            uint8_t t23 = (t21 > t22);
            if (!t23) {
                goto gm_lb4;
            }
            void * t24 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t26 = gm_l2;
            uint64_t x29 = t26;
            uint64_t r27 = (uint64_t)(x29 - ((uint64_t)1ULL)); bool o28 = r27 > x29;
            if (o28) gm_trap("integer overflow in `-`", gm_srcg0ns322676oc, 251, 40);
            uint64_t t30 = r27;
            if ((uintptr_t)t30 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t30, t25, gm_srcg0ns322676oc, 251, 38);
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)t24) + (uintptr_t)t30 * 1));
            uint8_t t32 = gm_f_is_space_uen38t5(t31);
            if (!t32) {
                goto gm_lb4;
            }
            {
                uint64_t t33 = gm_l2;
                uint64_t x36 = t33;
                uint64_t r34 = (uint64_t)(x36 - ((uint64_t)1ULL)); bool o35 = r34 > x36;
                if (o35) gm_trap("integer overflow in `-`", gm_srcg0ns322676oc, 251, 51);
                uint64_t t37 = r34;
                gm_l2 = t37;
            }
gm_lb6:;
        }
    }
gm_lb4:;
    void * t38 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t40 = gm_l1;
    uint64_t t41 = gm_l2;
    uint64_t t42 = (uintptr_t)t40;
    uint64_t t43 = (uintptr_t)t41;
    if (t42 > t43 || t43 > (uintptr_t)t39) gm_trap_slice(t42, t43, t39, gm_srcg0ns322676oc, 252, 5);
    uint64_t t44 = ((uintptr_t)t41) - (uintptr_t)t40;
    gm_b16_8 t45;
    GM_ST(void *, (uint8_t *)&t45, (void *)(((uint8_t *)t38 + (uintptr_t)t40 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(t44));
    F.ret = t45;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_url_problem_38kdh3a(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_url_problem_38kdh3a F;
    gm_b16_8 gm_l0; /* url */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint8_t gm_l3; /* c */
    GM_STACK_CHECK(&F, 327u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t7 = gm_l0;
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_skolmnfc0ccbd));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(1));
    uint8_t t9 = gm_f_starts_with_6vvt01e(t7, t8);
    if (t9) {
        gm_b16_8 t10 = gm_l0;
        gm_tnpifv20irnph t11;
        GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t10);
        gm_b16_8 t12 = gm_f_format_ivhanlp((void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t13);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    gm_b16_8 t14 = gm_l0;
    gm_l1 = t14;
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
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t20 = gm_l2;
                {
                    {
                        uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t20 * 1));
                        gm_l3 = t21;
                        uint8_t t22 = gm_l3;
                        uint8_t t23 = gm_f_is_space_or_control_3uo6i3o(t22);
                        if (t23) {
                            gm_b16_8 t24 = gm_l0;
                            gm_b16_8 t25 = gm_f_debug_escape_t8t1h0j((void *)NULL, cx, NULL, t24);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t26 = gm_l3;
                            gm_b16_8 t27 = gm_f_debug_char_p6i205h((void *)NULL, cx, NULL, t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6j6smj7qoctu t28;
                            GM_ST(gm_b16_8, ((uint8_t *)&t28 + 0), t25);
                            GM_ST(gm_b16_8, ((uint8_t *)&t28 + 16), t27);
                            gm_b16_8 t29 = gm_f_format_uqgrksh((void *)NULL, cx, NULL, &t28);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t30);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 227, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t31 = gm_l2;
            uint64_t t32 = (uint64_t)((uint64_t)t31 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t32;
        }
    }
gm_lb1:;
    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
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
inline __attribute__((aligned(4))) void gm_f_url_problem_38kdh3a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_url_problem_38kdh3a F;
    gm_b16_8 gm_l0; /* url */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint8_t gm_l3; /* c */
    GM_STACK_CHECK(&F, 327u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t7 = gm_l0;
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_skolmnfc0ccbd));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(1));
    uint8_t t9 = gm_f_starts_with_6vvt01e(t7, t8);
    if (t9) {
        gm_b16_8 t10 = gm_l0;
        gm_tnpifv20irnph t11;
        GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t10);
        gm_b16_8 t12 = gm_f_format_ivhanlp_sso7d0d((void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t13);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    gm_b16_8 t14 = gm_l0;
    gm_l1 = t14;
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
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t20 = gm_l2;
                {
                    {
                        uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t20 * 1));
                        gm_l3 = t21;
                        uint8_t t22 = gm_l3;
                        uint8_t t23 = gm_f_is_space_or_control_3uo6i3o(t22);
                        if (t23) {
                            gm_b16_8 t24 = gm_l0;
                            gm_b16_8 t25 = gm_f_debug_escape_t8t1h0j_sso7d0d((void *)NULL, cx, NULL, t24);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t26 = gm_l3;
                            gm_b16_8 t27 = gm_f_debug_char_p6i205h_sso7d0d((void *)NULL, cx, NULL, t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6j6smj7qoctu t28;
                            GM_ST(gm_b16_8, ((uint8_t *)&t28 + 0), t25);
                            GM_ST(gm_b16_8, ((uint8_t *)&t28 + 16), t27);
                            gm_b16_8 t29 = gm_f_format_uqgrksh_sso7d0d((void *)NULL, cx, NULL, &t28);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t30);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 227, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t31 = gm_l2;
            uint64_t t32 = (uint64_t)((uint64_t)t31 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t32;
        }
    }
gm_lb1:;
    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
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
