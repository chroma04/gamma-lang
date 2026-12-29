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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c3ie6k8k763_2_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c3ie6k8k763_3_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[24]; const void *f4; uint8_t f5[32]; } gm_c9r2ecm79o0_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_caaestmq2sn_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cfj1ctfn4pv_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_12_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_13_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[24]; const void *f4; uint8_t f5[32]; } gm_cvbr727ua8q_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k06977915di_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k2n0cj5ifch_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4oa5tli7ug_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k57t2irdkrj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k60kttiupg4_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k6pllmcjbks_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k6vkm54km50_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k71qnu6prbf_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k7aumdknmqm_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ka6u7hpu5ji_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kaevl4qtmpo_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kaq1upjb59s_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kc9i2iibg0t_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kcdjms9bs32_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kesain3eeec_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kf6h6jcfo44_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kh2k139ai52_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_khbu9dcboq1_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_khk26estnmu_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_khnm18m951f_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kmt7dqg1l88_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_knejk1n4p5s_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kosnoascdlb_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kp5lqoktmce_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kq7lhmpit04_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ksapcmqujqi_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kslsh94l2c8_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ku7df815omm_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kuohpul0pc6_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_tcc1rq4n1avb2 f0; uint8_t f1; uint8_t pe[3]; } gm_t736djc66po0l;
typedef struct { gm_b16_8 a[3]; } gm_t9bmh80edou9c;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_b16_8 a[7]; } gm_tdv3dkjvo1l7t;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; uint64_t v1; } f1; } gm_thf5kr0is9u9i;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; gm_b16_8 f2; gm_b16_8 f3; } gm_tipro5npl6rd8;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_t736djc66po0l) == 12 && _Alignof(gm_t736djc66po0l) == 4 && offsetof(gm_t736djc66po0l, f0) == 0 && offsetof(gm_t736djc66po0l, f1) == 8, "layout of `?TermSize`");
_Static_assert(sizeof(gm_t9bmh80edou9c) == 48 && _Alignof(gm_t9bmh80edou9c) == 8 && offsetof(gm_t9bmh80edou9c, a) == 0, "layout of `[3]string`");
_Static_assert(sizeof(gm_tdv3dkjvo1l7t) == 112 && _Alignof(gm_tdv3dkjvo1l7t) == 8 && offsetof(gm_tdv3dkjvo1l7t, a) == 0, "layout of `[7]string`");
_Static_assert(sizeof(gm_thf5kr0is9u9i) == 16 && _Alignof(gm_thf5kr0is9u9i) == 8 && offsetof(gm_thf5kr0is9u9i, f0) == 0 && offsetof(gm_thf5kr0is9u9i, f1) == 8, "layout of `IoError!usize`");
_Static_assert(sizeof(gm_tipro5npl6rd8) == 40 && _Alignof(gm_tipro5npl6rd8) == 8 && offsetof(gm_tipro5npl6rd8, f0) == 0 && offsetof(gm_tipro5npl6rd8, f1) == 4 && offsetof(gm_tipro5npl6rd8, f2) == 8 && offsetof(gm_tipro5npl6rd8, f3) == 24, "layout of `Ran`");
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
struct gm_fr_chars_232hkk6 {
    gm_frame h;
    uint64_t l1; /* n */
    uint64_t ret;
    gm_b0_1 w0;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_for_body_5cm46k3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_vnrhqrs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unpack_into_kqij1d2 {
    gm_frame h;
    gm_t9bmh80edou9c l6; /* names_args */
    gm_tipro5npl6rd8 l7; /* names_run */
    gm_t9bmh80edou9c l8; /* types_args */
    gm_tipro5npl6rd8 l9; /* types_run */
    gm_trqfvmjtt4sij l10; /* names */
    gm_trqfvmjtt4sij l12; /* types */
    gm_tdv3dkjvo1l7t l21; /* args */
    gm_tipro5npl6rd8 l22; /* r */
    gm_tl572d7579hns ret;
    gm_b0_1 w0;
    gm_b0_1 w1;
};
gm_thf5kr0is9u9i gm_dtgeou7r8me4_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
gm_t736djc66po0l gm_dtgeou7r8me4_1(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_5cm46k3(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_7ac47cr(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_dibr4n0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_mmilfv4(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_q76qj5u(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_qto78er(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_sc4ajse_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_terksaa(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_uc3ct2k_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vnrhqrs(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
extern const uint8_t gm_c0cgpgdcro7[1] __attribute__((aligned(1)));
extern const uint8_t gm_c0fhj0gi05s[2] __attribute__((aligned(1)));
extern const uint8_t gm_c0g9i7mhq15[4] __attribute__((aligned(1)));
extern const uint8_t gm_c0j44rfmkni[15] __attribute__((aligned(1)));
extern const uint8_t gm_c0u09tvsmdv[1] __attribute__((aligned(1)));
extern const uint8_t gm_c0ug5g365mp[12] __attribute__((aligned(1)));
extern const uint8_t gm_c159audur3k[18] __attribute__((aligned(1)));
extern const uint8_t gm_c23k1krmdun[8] __attribute__((aligned(1)));
extern const uint8_t gm_c29qcg1lg2c[14] __attribute__((aligned(1)));
extern const uint8_t gm_c2keo1qaake[2] __attribute__((aligned(1)));
extern const uint8_t gm_c2t4q8gsqsl[3] __attribute__((aligned(1)));
extern const uint8_t gm_c308fdblksr[1] __attribute__((aligned(1)));
extern const uint8_t gm_c378qsc78ck[15] __attribute__((aligned(1)));
extern const uint8_t gm_c3i8biff6gm[11] __attribute__((aligned(1)));
extern const gm_c3ie6k8k763_2_t gm_c3ie6k8k763_2[1] __attribute__((aligned(8)));
extern const gm_c3ie6k8k763_3_t gm_c3ie6k8k763_3[1] __attribute__((aligned(8)));
extern const uint8_t gm_c4f2cgckmo6[7] __attribute__((aligned(1)));
extern const uint8_t gm_c52um7bf20r[23] __attribute__((aligned(1)));
extern const uint8_t gm_c59qnp0q4ms[63] __attribute__((aligned(1)));
extern const uint8_t gm_c5c1k4hoivo[20] __attribute__((aligned(1)));
extern const uint8_t gm_c5meimlb088[15] __attribute__((aligned(1)));
extern const uint8_t gm_c6bnchvcedv[17] __attribute__((aligned(1)));
extern const uint8_t gm_c6fqpnlmjmc[1] __attribute__((aligned(8)));
extern const uint8_t gm_c6iptqebh84[6] __attribute__((aligned(1)));
extern const uint8_t gm_c7gukvo7rv6[19] __attribute__((aligned(1)));
extern const uint8_t gm_c82vphsr7gl[39] __attribute__((aligned(1)));
extern const uint8_t gm_c8gbqs1el1o[5] __attribute__((aligned(1)));
extern const uint8_t gm_c8pjqouuqsv[13] __attribute__((aligned(1)));
extern const uint8_t gm_c91cd7lu02a[10] __attribute__((aligned(1)));
extern const uint8_t gm_c97e91sa19p[18] __attribute__((aligned(1)));
extern const uint8_t gm_c9agl51horb[10] __attribute__((aligned(1)));
extern const uint8_t gm_c9bm5i9gvn3[1] __attribute__((aligned(1)));
extern const uint8_t gm_c9cch2tm6i7[13] __attribute__((aligned(1)));
extern const uint8_t gm_c9m64jr0d3h[21] __attribute__((aligned(1)));
extern const uint8_t gm_c9oe5gg82p1[2] __attribute__((aligned(1)));
extern const gm_c9r2ecm79o0_t gm_c9r2ecm79o0[1] __attribute__((aligned(8)));
extern const uint8_t gm_c9s1bhtkua2[18] __attribute__((aligned(1)));
extern const uint8_t gm_c9ulu8vmran[15] __attribute__((aligned(1)));
extern const uint8_t gm_ca17ie33vf7[13] __attribute__((aligned(1)));
extern const gm_caaestmq2sn_t gm_caaestmq2sn[1] __attribute__((aligned(8)));
extern const uint8_t gm_caip1m9o9dh[14] __attribute__((aligned(1)));
extern const uint8_t gm_cajeglacjl3[18] __attribute__((aligned(1)));
extern const uint8_t gm_cas4sbdf6ub[12] __attribute__((aligned(1)));
extern const uint8_t gm_cbnmddokmnh[17] __attribute__((aligned(1)));
extern const uint8_t gm_cbt7geuvcis[3] __attribute__((aligned(1)));
extern const uint8_t gm_cc482krsenj[23] __attribute__((aligned(1)));
extern const uint8_t gm_cck3vc149v3[15] __attribute__((aligned(1)));
extern const uint8_t gm_ccq1ic72nb2[14] __attribute__((aligned(1)));
extern const uint8_t gm_cd2o7e5h220[15] __attribute__((aligned(1)));
extern const uint8_t gm_cd486pgpfc0[14] __attribute__((aligned(1)));
extern const uint8_t gm_cdeitfka372_2[1] __attribute__((aligned(1)));
extern const uint8_t gm_cdvl4a09e32[18] __attribute__((aligned(1)));
extern const uint8_t gm_ce18s89m2u2[35] __attribute__((aligned(1)));
extern const uint8_t gm_ce25dls3u3j[15] __attribute__((aligned(1)));
extern const uint8_t gm_ce521kfovcl[6] __attribute__((aligned(1)));
extern const uint8_t gm_ce543dic6fe[6] __attribute__((aligned(1)));
extern const uint8_t gm_cenbs8unhg6[4] __attribute__((aligned(1)));
extern const uint8_t gm_cerr265i7p8[1] __attribute__((aligned(1)));
extern const gm_cfj1ctfn4pv_t gm_cfj1ctfn4pv[1] __attribute__((aligned(8)));
extern const uint8_t gm_cgl3c0oijit[15] __attribute__((aligned(1)));
extern const uint8_t gm_cgmt38nbmrp[17] __attribute__((aligned(1)));
extern const gm_cgsmfcq937e_12_t gm_cgsmfcq937e_12[1] __attribute__((aligned(8)));
extern const gm_cgsmfcq937e_13_t gm_cgsmfcq937e_13[1] __attribute__((aligned(8)));
extern const uint8_t gm_cgubaa9i3ph[9] __attribute__((aligned(1)));
extern const uint8_t gm_cgulv3d2peg[13] __attribute__((aligned(1)));
extern const uint8_t gm_ch70o9r96kg[16] __attribute__((aligned(1)));
extern const uint8_t gm_ch8vssm8l18[20] __attribute__((aligned(1)));
extern const uint8_t gm_chdt6dfri26[2] __attribute__((aligned(1)));
extern const uint8_t gm_ci55cfu45il[1] __attribute__((aligned(8)));
extern const uint8_t gm_ci7lmabjiao[1] __attribute__((aligned(1)));
extern const uint8_t gm_cidin35pum3[13] __attribute__((aligned(1)));
extern const uint8_t gm_cif30m7e0qt[15] __attribute__((aligned(1)));
extern const uint8_t gm_cifoj5336qd[18] __attribute__((aligned(1)));
extern const uint8_t gm_cii46np4h0j[14] __attribute__((aligned(1)));
extern const uint8_t gm_ciuibkufnof[18] __attribute__((aligned(1)));
extern const uint8_t gm_ckflt900gv6[19] __attribute__((aligned(1)));
extern const uint8_t gm_cl1679u3lhc[21] __attribute__((aligned(1)));
extern const uint8_t gm_cl9v6pug2jq[5] __attribute__((aligned(1)));
extern const uint8_t gm_clj49qvgrpn[3] __attribute__((aligned(1)));
extern const uint8_t gm_clk7tk9kjif[7] __attribute__((aligned(1)));
extern const uint8_t gm_clkgmp93f31[6] __attribute__((aligned(1)));
extern const uint8_t gm_cm9aodfhip7[5] __attribute__((aligned(1)));
extern const uint8_t gm_cmdkb3g3vsh[79] __attribute__((aligned(1)));
extern const uint8_t gm_cmur17igjml[14] __attribute__((aligned(1)));
extern const uint8_t gm_cna7sih2sb1[12] __attribute__((aligned(1)));
extern const uint8_t gm_cnogs6l8tt8[12] __attribute__((aligned(1)));
extern const uint8_t gm_cntbbgg0ksv[5] __attribute__((aligned(1)));
extern const uint8_t gm_co3n6h3m6ee[10] __attribute__((aligned(1)));
extern const uint8_t gm_cq1tjr228o4[5] __attribute__((aligned(1)));
extern const uint8_t gm_cq65b0igde0[8] __attribute__((aligned(1)));
extern const uint8_t gm_cq9lk6ce28a[4] __attribute__((aligned(1)));
extern const uint8_t gm_cqm5n0ldo0h[13] __attribute__((aligned(1)));
extern const uint8_t gm_cqnl7knnepi[14] __attribute__((aligned(1)));
extern const uint8_t gm_cqth171db5e[5] __attribute__((aligned(1)));
extern const uint8_t gm_cr6uj7150ti[18] __attribute__((aligned(1)));
extern const uint8_t gm_cr9tkd1skqs[4] __attribute__((aligned(1)));
extern const uint8_t gm_crthrtmpk9i[2] __attribute__((aligned(1)));
extern const uint8_t gm_crvo8fse4ep[18] __attribute__((aligned(1)));
extern const uint8_t gm_cs4v5do8evl[30] __attribute__((aligned(1)));
extern const uint8_t gm_cs9chjaevv8[11] __attribute__((aligned(1)));
extern const uint8_t gm_csbl7a9gd62[15] __attribute__((aligned(1)));
extern const uint8_t gm_cscdkaq27uu[10] __attribute__((aligned(1)));
extern const uint8_t gm_csd5760s0js[1] __attribute__((aligned(1)));
extern const uint8_t gm_ctd4c52p0f8[60] __attribute__((aligned(1)));
extern const uint8_t gm_ctdcapglo96[18] __attribute__((aligned(1)));
extern const uint8_t gm_cterc4l1j7m[22] __attribute__((aligned(1)));
extern const uint8_t gm_ctqik1e65jr[15] __attribute__((aligned(1)));
extern const uint8_t gm_cu1be7458gk[18] __attribute__((aligned(1)));
extern const uint8_t gm_cu3s96qu8oe[26] __attribute__((aligned(1)));
extern const uint8_t gm_cu5dsn94a9p[3] __attribute__((aligned(1)));
extern const uint8_t gm_cu7o6qqamdf[77] __attribute__((aligned(1)));
extern const uint8_t gm_cubo88ud89t[3] __attribute__((aligned(1)));
extern const uint8_t gm_cunmn6cn3je[11] __attribute__((aligned(1)));
extern const uint8_t gm_currjt956ml[15] __attribute__((aligned(1)));
extern const uint8_t gm_cv71b3tqo13[13] __attribute__((aligned(1)));
extern const uint8_t gm_cvb6p4k5uev[16] __attribute__((aligned(1)));
extern const gm_cvbr727ua8q_t gm_cvbr727ua8q[1] __attribute__((aligned(8)));
extern const uint8_t gm_cvsek5bei2k[1] __attribute__((aligned(1)));
extern void *const gm_hdgeou7r8me4[];
extern void *const gm_hl25ftv88h4s[];
extern void *const gm_hl6s5gct9vkh[];
extern void *const gm_hl8ku8seu99d[];
extern void *const gm_hl9mmiqnlj0i[];
extern void *const gm_hlarg5d6lq9s[];
extern void *const gm_hlfqmdb8o0vf[];
extern void *const gm_hlj15r2dab4r[];
extern void *const gm_hlmerj10poo3[];
extern void *const gm_hlnpsk6nk0it_sso7d0d[];
extern void *const gm_hlploe5j6mbv_sso7d0d[];
extern const gm_k06977915di_t gm_k06977915di[1] __attribute__((aligned(8)));
extern const gm_k2n0cj5ifch_t gm_k2n0cj5ifch[1] __attribute__((aligned(8)));
extern const gm_k4oa5tli7ug_t gm_k4oa5tli7ug[1] __attribute__((aligned(8)));
extern const gm_k57t2irdkrj_t gm_k57t2irdkrj[1] __attribute__((aligned(8)));
extern const gm_k60kttiupg4_t gm_k60kttiupg4[1] __attribute__((aligned(8)));
extern const gm_k6pllmcjbks_t gm_k6pllmcjbks[1] __attribute__((aligned(8)));
extern const gm_k6vkm54km50_t gm_k6vkm54km50[1] __attribute__((aligned(8)));
extern const gm_k71qnu6prbf_t gm_k71qnu6prbf[1] __attribute__((aligned(8)));
extern const gm_k7aumdknmqm_t gm_k7aumdknmqm[1] __attribute__((aligned(8)));
extern const gm_ka6u7hpu5ji_t gm_ka6u7hpu5ji[1] __attribute__((aligned(8)));
extern const gm_kaevl4qtmpo_t gm_kaevl4qtmpo[1] __attribute__((aligned(8)));
extern const gm_kaq1upjb59s_t gm_kaq1upjb59s[1] __attribute__((aligned(8)));
extern const gm_kc9i2iibg0t_t gm_kc9i2iibg0t[1] __attribute__((aligned(8)));
extern const gm_kcdjms9bs32_t gm_kcdjms9bs32[1] __attribute__((aligned(8)));
extern const gm_kesain3eeec_t gm_kesain3eeec[1] __attribute__((aligned(8)));
extern const gm_kf6h6jcfo44_t gm_kf6h6jcfo44[1] __attribute__((aligned(8)));
extern const gm_kh2k139ai52_t gm_kh2k139ai52[1] __attribute__((aligned(8)));
extern const gm_khbu9dcboq1_t gm_khbu9dcboq1[1] __attribute__((aligned(8)));
extern const gm_khk26estnmu_t gm_khk26estnmu[1] __attribute__((aligned(8)));
extern const gm_khnm18m951f_t gm_khnm18m951f[1] __attribute__((aligned(8)));
extern const gm_kmt7dqg1l88_t gm_kmt7dqg1l88[1] __attribute__((aligned(8)));
extern const gm_knejk1n4p5s_t gm_knejk1n4p5s[1] __attribute__((aligned(8)));
extern const gm_kosnoascdlb_t gm_kosnoascdlb[1] __attribute__((aligned(8)));
extern const gm_kp5lqoktmce_t gm_kp5lqoktmce[1] __attribute__((aligned(8)));
extern const gm_kq7lhmpit04_t gm_kq7lhmpit04[1] __attribute__((aligned(8)));
extern const gm_ksapcmqujqi_t gm_ksapcmqujqi[1] __attribute__((aligned(8)));
extern const gm_kslsh94l2c8_t gm_kslsh94l2c8[1] __attribute__((aligned(8)));
extern const gm_ku7df815omm_t gm_ku7df815omm[1] __attribute__((aligned(8)));
extern const gm_kuohpul0pc6_t gm_kuohpul0pc6[1] __attribute__((aligned(8)));
extern const uint8_t gm_s00odc15r3q8f[16];
extern const uint8_t gm_s00pihipe0jga[6];
extern const uint8_t gm_s0147vgtvilnq[19];
extern const uint8_t gm_s03ba7ttd9lk4[52];
extern const uint8_t gm_s03c24qg7i06q[13];
extern const uint8_t gm_s043ej0uvku19[66];
extern const uint8_t gm_s057lt2ftppgt[21];
extern const uint8_t gm_s07uh61s060o9[25];
extern const uint8_t gm_s09jc0n36v9gm[97];
extern const uint8_t gm_s09tkid4cqjmm[62];
extern const uint8_t gm_s0c0b0t3frgo8[11];
extern const uint8_t gm_s0doambt0iqhe[4];
extern const uint8_t gm_s0ek1hibl01t2[47];
extern const uint8_t gm_s0f7epcithn0r[18];
extern const uint8_t gm_s0h9r2boh81d2[65];
extern const uint8_t gm_s0jm0vg43i745[11];
extern const uint8_t gm_s0johk446liuj[28];
extern const uint8_t gm_s0kajv5j53ub7[38];
extern const uint8_t gm_s0l40gug6qpuq[17];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0m44b6hv2j67[10];
extern const uint8_t gm_s0nad8bs1qlvl[76];
extern const uint8_t gm_s0oocf03eil44[6];
extern const uint8_t gm_s0rme3mhdbdsd[13];
extern const uint8_t gm_s12khqa42i680[29];
extern const uint8_t gm_s13b5om17s13f[8];
extern const uint8_t gm_s16mf4cvajh59[13];
extern const uint8_t gm_s187rb18i1kgk[4];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1crsce68cmnd[20];
extern const uint8_t gm_s1g69u68g0ra5[3];
extern const uint8_t gm_s1h3hvq26g2dl[47];
extern const uint8_t gm_s1idibqkta392[7];
extern const uint8_t gm_s1ishc3mvan41[31];
extern const uint8_t gm_s1lfsmjv8evdo[9];
extern const uint8_t gm_s1livc5021kui[9];
extern const uint8_t gm_s1n4l05blor5r[40];
extern const uint8_t gm_s1r58jmps9mcc[7];
extern const uint8_t gm_s1rpc945q7l9o[15];
extern const uint8_t gm_s1spbnihet3ou[25];
extern const uint8_t gm_s1tdqlhdsnu5l[14];
extern const uint8_t gm_s1tkkenmpa3aa[13];
extern const uint8_t gm_s1ul47vja8nnc[16];
extern const uint8_t gm_s1vmtsmtbio1j[15];
extern const uint8_t gm_s2053hhvf16fm[2];
extern const uint8_t gm_s20t5qopq8n9u[5];
extern const uint8_t gm_s211k6darac91[10];
extern const uint8_t gm_s221m8qkvkf71[23];
extern const uint8_t gm_s234c3ipgrtdk[23];
extern const uint8_t gm_s23nh5dll9e7l[14];
extern const uint8_t gm_s23t712hkqlmp[5];
extern const uint8_t gm_s24s9g8r9gc0v[7];
extern const uint8_t gm_s25vte7651epu[81];
extern const uint8_t gm_s2buj1uhvd9a3[12];
extern const uint8_t gm_s2cggkdrv9tbs[21];
extern const uint8_t gm_s2cuflhqkkuaq[2];
extern const uint8_t gm_s2d9sjnr88ud8[16];
extern const uint8_t gm_s2fj4snnh0bu4[9];
extern const uint8_t gm_s2k1sgfic8339[28];
extern const uint8_t gm_s2ma5cp41jk1a[7];
extern const uint8_t gm_s2q81sartj882[42];
extern const uint8_t gm_s2qbs3tkjm8mp[25];
extern const uint8_t gm_s2svafu2na27p[17];
extern const uint8_t gm_s2u0i5o1ej1mg[10];
extern const uint8_t gm_s2umangg4hn1g[15];
extern const uint8_t gm_s2urait735ofq[5];
extern const uint8_t gm_s2v0mmbl3fojp[55];
extern const uint8_t gm_s2vmmrs8i9iqs[4];
extern const uint8_t gm_s31g9ftlb6lgj[11];
extern const uint8_t gm_s31vj4bjbj0gj[36];
extern const uint8_t gm_s33c56frga5ej[9];
extern const uint8_t gm_s34flpapqdf4s[14];
extern const uint8_t gm_s34hhp1ucrags[12];
extern const uint8_t gm_s34sbia23trj3[3];
extern const uint8_t gm_s361hl447ggcv[20];
extern const uint8_t gm_s36bsep98mdo7[26];
extern const uint8_t gm_s38tls6kgrac3[19];
extern const uint8_t gm_s3dhhc4laniae[22];
extern const uint8_t gm_s3e9133b3pasn[3];
extern const uint8_t gm_s3h504f8epu8t[34];
extern const uint8_t gm_s3hali1afgel3[28];
extern const uint8_t gm_s3hrsavigl7la[19];
extern const uint8_t gm_s3k4homl43m7q[74];
extern const uint8_t gm_s3kb1s8gjgsi2[9];
extern const uint8_t gm_s3kfdt7s6c0hi[15];
extern const uint8_t gm_s3ngn7me40qa4[5];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3s6risln4i16[37];
extern const uint8_t gm_s3sb6rrf98gpi[20];
extern const uint8_t gm_s3svhagp75tqj[38];
extern const uint8_t gm_s3t74pgkmdntv[35];
extern const uint8_t gm_s3tq0it1q02n5[56];
extern const uint8_t gm_s41sp7ht9l505[67];
extern const uint8_t gm_s42b9o00en8pl[34];
extern const uint8_t gm_s437q2hupict9[17];
extern const uint8_t gm_s449uaav7f0l0[11];
extern const uint8_t gm_s460n81rl2c9c[5];
extern const uint8_t gm_s467d5cm1d5us[4];
extern const uint8_t gm_s480gcu6od53p[61];
extern const uint8_t gm_s48o8olsbqnph[12];
extern const uint8_t gm_s495moo6tjeh0[20];
extern const uint8_t gm_s49muee7g8vco[14];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4ccl84nrk27k[55];
extern const uint8_t gm_s4cdme6b7eogn[56];
extern const uint8_t gm_s4e3q3n6msi6m[6];
extern const uint8_t gm_s4hj0beu8p6ao[27];
extern const uint8_t gm_s4hv5fsmnuq3r[15];
extern const uint8_t gm_s4ifh5kc7nc0d[62];
extern const uint8_t gm_s4inmcuim4088[46];
extern const uint8_t gm_s4jglh3q4fib8[12];
extern const uint8_t gm_s4lj2bemc87jp[3];
extern const uint8_t gm_s4m36jv5rcfat[13];
extern const uint8_t gm_s4p1d30cfdofq[44];
extern const uint8_t gm_s4puodol85qqo[55];
extern const uint8_t gm_s4qg6lddtahb8[4];
extern const uint8_t gm_s4qqlf0cno16q[45];
extern const uint8_t gm_s4t89div5i959[80];
extern const uint8_t gm_s4to5figdcmmn[8];
extern const uint8_t gm_s50fbjkgs3ote[11];
extern const uint8_t gm_s54emlnl8lmoe[38];
extern const uint8_t gm_s54jmbv61vfjv[12];
extern const uint8_t gm_s557bv2sfqcom[6];
extern const uint8_t gm_s579fb7l5l6df[3];
extern const uint8_t gm_s589bsqckia3s[8];
extern const uint8_t gm_s5958kaiuh54g[84];
extern const uint8_t gm_s5a8tr3bqnvlb[9];
extern const uint8_t gm_s5cmg64f6av8k[70];
extern const uint8_t gm_s5cpmumv7vkcr[7];
extern const uint8_t gm_s5dhdddu73608[25];
extern const uint8_t gm_s5ea2jdgum6o9[33];
extern const uint8_t gm_s5eb9k2jqm2rq[71];
extern const uint8_t gm_s5epronuu4280[7];
extern const uint8_t gm_s5fp4pem84feo[14];
extern const uint8_t gm_s5glpb7fbtk4c[27];
extern const uint8_t gm_s5h56l0rhp6cl[6];
extern const uint8_t gm_s5hr2c7nkokp9[70];
extern const uint8_t gm_s5k6emuk51u47[27];
extern const uint8_t gm_s5kue8bfcvqfr[27];
extern const uint8_t gm_s5kvaetfehsvi[13];
extern const uint8_t gm_s5lqhiu2bn6of[8];
extern const uint8_t gm_s5m9qimbv7e8k[3];
extern const uint8_t gm_s5n7j87m9k09e[36];
extern const uint8_t gm_s5ndb61nne1fg[58];
extern const uint8_t gm_s5ppm345dr9s1[15];
extern const uint8_t gm_s5pra70i8o734[14];
extern const uint8_t gm_s5qukklsuqpi4[17];
extern const uint8_t gm_s5rv6umk4akl0[6];
extern const uint8_t gm_s5s1m7053mh3n[8];
extern const uint8_t gm_s5s758m9u7gle[26];
extern const uint8_t gm_s5t8djk5cpdau[21];
extern const uint8_t gm_s5uu882g5sn42[11];
extern const uint8_t gm_s5v7o1bkddp5s[7];
extern const uint8_t gm_s62k5o20indcj[12];
extern const uint8_t gm_s64s5a4ht3148[69];
extern const uint8_t gm_s64vef3if6vik[23];
extern const uint8_t gm_s65qt8qo64cje[3];
extern const uint8_t gm_s66b184memqnd[4];
extern const uint8_t gm_s66fbu3uhl900[20];
extern const uint8_t gm_s69k18vq2gid8[12];
extern const uint8_t gm_s6ab2s9s2fif9[9];
extern const uint8_t gm_s6aiq6b6gsv1o[18];
extern const uint8_t gm_s6akg46qmuksa[48];
extern const uint8_t gm_s6cchf3tcs9e4[21];
extern const uint8_t gm_s6ecg17hs903q[9];
extern const uint8_t gm_s6f83og3gefc1[8];
extern const uint8_t gm_s6fmmm148r6o3[12];
extern const uint8_t gm_s6hq50r4rk7e6[26];
extern const uint8_t gm_s6iln1emufss5[20];
extern const uint8_t gm_s6irgfsq8fqgh[6];
extern const uint8_t gm_s6jlko9gsl7im[26];
extern const uint8_t gm_s6jmmtcldo3oo[6];
extern const uint8_t gm_s6k5k2kcfu4ll[10];
extern const uint8_t gm_s6mbgmftd5pen[18];
extern const uint8_t gm_s6qvm08vrap69[4];
extern const uint8_t gm_s6r46262afe2h[7];
extern const uint8_t gm_s6sv4vhunlp6l[9];
extern const uint8_t gm_s6t4r831mukdr[3];
extern const uint8_t gm_s6ths5rchgo8g[6];
extern const uint8_t gm_s6u49d04cqlg1[17];
extern const uint8_t gm_s6uj264q9k1a4[14];
extern const uint8_t gm_s6unagr666v56[22];
extern const uint8_t gm_s6uo8vuok1rk4[10];
extern const uint8_t gm_s70ks96e05b2g[39];
extern const uint8_t gm_s727uqd76kmdk[31];
extern const uint8_t gm_s73vt0nuu7890[28];
extern const uint8_t gm_s74ohph6l9htf[21];
extern const uint8_t gm_s77fggjckb5ln[41];
extern const uint8_t gm_s77n5hibks91d[30];
extern const uint8_t gm_s782upvbe60fj[42];
extern const uint8_t gm_s79fsf3j19oj8[39];
extern const uint8_t gm_s7c48l6el9tbd[12];
extern const uint8_t gm_s7c8ep4trp7bk[7];
extern const uint8_t gm_s7c9tkfjfc169[26];
extern const uint8_t gm_s7cks7bv4b1j4[28];
extern const uint8_t gm_s7cu0m5qc7arr[43];
extern const uint8_t gm_s7f8crhgefl4u[28];
extern const uint8_t gm_s7fl8t4aje2e7[24];
extern const uint8_t gm_s7fto4aj9q7su[5];
extern const uint8_t gm_s7gn2sla7drif[3];
extern const uint8_t gm_s7hc5dru68qbt[15];
extern const uint8_t gm_s7i80akiq0d95[5];
extern const uint8_t gm_s7j165k7b6shl[32];
extern const uint8_t gm_s7nnecs6i9eki[41];
extern const uint8_t gm_s7qhcf46f682d[21];
extern const uint8_t gm_s7s5thcg1q6e2[26];
extern const uint8_t gm_s7t1ot7rgnuch[11];
extern const uint8_t gm_s7umjdfqes00m[52];
extern const uint8_t gm_s80ocbi8o2m9t[37];
extern const uint8_t gm_s816k7tjkmf5c[6];
extern const uint8_t gm_s81trlqpvp2do[11];
extern const uint8_t gm_s84hftqv0533g[5];
extern const uint8_t gm_s84p47580vnhr[12];
extern const uint8_t gm_s86hrpo8kpcjh[24];
extern const uint8_t gm_s87cn2r2lvr9o[11];
extern const uint8_t gm_s87e746eia9j4[6];
extern const uint8_t gm_s87ihcal2vicq[10];
extern const uint8_t gm_s883rjv2qnofc[9];
extern const uint8_t gm_s88lqrfvhc8i3[46];
extern const uint8_t gm_s89ntm9oqg9m0[12];
extern const uint8_t gm_s89somet4imo6[40];
extern const uint8_t gm_s8ctm0r9etgnl[48];
extern const uint8_t gm_s8dbdqj1sqibj[3];
extern const uint8_t gm_s8eg138piktj1[12];
extern const uint8_t gm_s8gkio2134kd6[70];
extern const uint8_t gm_s8hhhdlan8pqr[8];
extern const uint8_t gm_s8krlr0c92m1s[15];
extern const uint8_t gm_s8o3vqolbfl8t[11];
extern const uint8_t gm_s8ok287s0vtoq[38];
extern const uint8_t gm_s8om6eh91209b[19];
extern const uint8_t gm_s8pk5tcnrk6p2[8];
extern const uint8_t gm_s8q575q0mjt4k[6];
extern const uint8_t gm_s8r83g99aqvfj[52];
extern const uint8_t gm_s8r9ck2pas87p[27];
extern const uint8_t gm_s8sv6qdepk5ba[4];
extern const uint8_t gm_s8sv99c8q8gbc[71];
extern const uint8_t gm_s8vc2vnteckpm[21];
extern const uint8_t gm_s91mn5q6gq6th[66];
extern const uint8_t gm_s91vt5u8rghg3[3];
extern const uint8_t gm_s959ni36b80a4[4];
extern const uint8_t gm_s967vts9f19o3[11];
extern const uint8_t gm_s97q11qpdjac4[16];
extern const uint8_t gm_s985n04e0mov8[16];
extern const uint8_t gm_s9hdvuc1np1st[10];
extern const uint8_t gm_s9ho62fptngvi[90];
extern const uint8_t gm_s9n4tbq7h0urc[12];
extern const uint8_t gm_s9qjpsba9cv0i[10];
extern const uint8_t gm_s9qu470anjl4i[8];
extern const uint8_t gm_s9r2a03bnhj06[58];
extern const uint8_t gm_s9r64t1166q1f[5];
extern const uint8_t gm_s9rujqsrrjcho[110];
extern const uint8_t gm_s9sakn2pk9s4e[19];
extern const uint8_t gm_s9tjtf1373ti5[5];
extern const uint8_t gm_s9tr38mqso4n7[93];
extern const uint8_t gm_s9ttitaupbi7k[12];
extern const uint8_t gm_s9tvao57trv3v[11];
extern const uint8_t gm_s9uc7or8diipg[35];
extern const uint8_t gm_sa02hnnbcobh9[36];
extern const uint8_t gm_sa0i49p2cqkrg[5];
extern const uint8_t gm_sa0l93d5jbk7k[69];
extern const uint8_t gm_sa16a135q4am6[13];
extern const uint8_t gm_sa1fi6rhoit0d[20];
extern const uint8_t gm_sa349un8b060v[19];
extern const uint8_t gm_sa525m041ir3n[17];
extern const uint8_t gm_sa5kad76tohle[3];
extern const uint8_t gm_sa66bmdtvuttp[34];
extern const uint8_t gm_sa70lf0p32gn5[28];
extern const uint8_t gm_sa7ftmqbpnt8o[28];
extern const uint8_t gm_sa8neoommnpov[24];
extern const uint8_t gm_sadro4rtbl6pp[16];
extern const uint8_t gm_saempncqkf91r[3];
extern const uint8_t gm_saernrvgg12g8[38];
extern const uint8_t gm_sahd19pngn4vn[14];
extern const uint8_t gm_sahl5dv94ffdp[64];
extern const uint8_t gm_saja8vc684oud[41];
extern const uint8_t gm_salin070nim24[30];
extern const uint8_t gm_san7he7q20qtj[7];
extern const uint8_t gm_sand7bpicpp6t[26];
extern const uint8_t gm_sank4l9pbf03j[19];
extern const uint8_t gm_sao63co4ca3js[34];
extern const uint8_t gm_sao9h06bhkdja[26];
extern const uint8_t gm_saoprtd6rfhf7[4];
extern const uint8_t gm_saq0ier99o235[35];
extern const uint8_t gm_sar4n0d7fnemh[16];
extern const uint8_t gm_sas87vff32eaf[43];
extern const uint8_t gm_sasgv00j2p5nu[18];
extern const uint8_t gm_sat5jmu7f8npq[30];
extern const uint8_t gm_sauf6ibu7mnba[5];
extern const uint8_t gm_sb11lrfd85gub[14];
extern const uint8_t gm_sb2nfo787ropg[6];
extern const uint8_t gm_sb35te3dpkhv1[13];
extern const uint8_t gm_sb398tg9q30m5[6];
extern const uint8_t gm_sb3sdaa9odag6[13];
extern const uint8_t gm_sb4m5qm2daehm[22];
extern const uint8_t gm_sb6c4qgs6rpfi[8];
extern const uint8_t gm_sb9k4ip91d7oa[6];
extern const uint8_t gm_sbbd5pf6q1pg0[36];
extern const uint8_t gm_sbbucsktpih4c[44];
extern const uint8_t gm_sbe3dkgg2eh0v[29];
extern const uint8_t gm_sbe9uv194cpmc[16];
extern const uint8_t gm_sbf1f7fu8bvpt[5];
extern const uint8_t gm_sbfc2b8kquvq8[9];
extern const uint8_t gm_sbg28ee7l5gjs[6];
extern const uint8_t gm_sbg7brok07hu6[26];
extern const uint8_t gm_sbgcsq0m3astj[43];
extern const uint8_t gm_sbhui4f7fb5q5[9];
extern const uint8_t gm_sbjj41cb5lph3[60];
extern const uint8_t gm_sblsu018nl4o3[3];
extern const uint8_t gm_sboedjgihdapp[81];
extern const uint8_t gm_sbpf3hgo18oq5[52];
extern const uint8_t gm_sbq9k9kvdokbf[20];
extern const uint8_t gm_sbsb3nmbfgbv2[4];
extern const uint8_t gm_sbsu8rcurukea[25];
extern const uint8_t gm_sbueu6r1s1h3m[21];
extern const uint8_t gm_sbui4p06qp6ck[29];
extern const uint8_t gm_sbupitjaj376b[34];
extern const uint8_t gm_sc0gdocdik6sv[7];
extern const uint8_t gm_sc1u2cdj0a900[19];
extern const uint8_t gm_sc45n9q2m9lve[24];
extern const uint8_t gm_sc61gdfjf1pvd[38];
extern const uint8_t gm_sc6a0bb061ml0[4];
extern const uint8_t gm_sc7bkbe71it8c[10];
extern const uint8_t gm_sc9p2e0c29ni7[29];
extern const uint8_t gm_sccadmt684uri[23];
extern const uint8_t gm_scd599tsljaee[5];
extern const uint8_t gm_scdj734mhh9f0[17];
extern const uint8_t gm_scfaafge0117j[7];
extern const uint8_t gm_scfppf8naer38[21];
extern const uint8_t gm_scj1kuqp0242l[6];
extern const uint8_t gm_scl6o9c83k1ou[23];
extern const uint8_t gm_sclhssivsh27a[37];
extern const uint8_t gm_scnj362636897[25];
extern const uint8_t gm_scold1pf1iq8n[11];
extern const uint8_t gm_scq06n33arhgv[5];
extern const uint8_t gm_scq7qb5df34b0[14];
extern const uint8_t gm_scsl23nf1o7fu[13];
extern const uint8_t gm_sct07pl02n02h[27];
extern const uint8_t gm_scueeuhqhtotc[30];
extern const uint8_t gm_scv8i3jrgh2rk[65];
extern const uint8_t gm_sd1d50j1ea4vf[46];
extern const uint8_t gm_sd2a8ckkfb013[26];
extern const uint8_t gm_sd3a17sd7gp5u[9];
extern const uint8_t gm_sd4ibvv64si9n[45];
extern const uint8_t gm_sd4qrpv3lpilp[4];
extern const uint8_t gm_sd5fg79k33phf[37];
extern const uint8_t gm_sd5hivdei6v3s[22];
extern const uint8_t gm_sdeq555foclko[3];
extern const uint8_t gm_sdfa87va44k3m[24];
extern const uint8_t gm_sdg7bdfivjinb[3];
extern const uint8_t gm_sdi44r3kug6n6[14];
extern const uint8_t gm_sdjbnp04akbbb[50];
extern const uint8_t gm_sdjk9c005ec9t[13];
extern const uint8_t gm_sdkah956ljhi9[19];
extern const uint8_t gm_sdlumbvroiufa[3];
extern const uint8_t gm_sdnjmvrkc1r7r[12];
extern const uint8_t gm_sds1asc07m30k[16];
extern const uint8_t gm_sdslahffv7339[17];
extern const uint8_t gm_se0plntg0il3g[14];
extern const uint8_t gm_se0psjrtkn8ee[11];
extern const uint8_t gm_se10vcm09an0u[7];
extern const uint8_t gm_se19nf1421e37[4];
extern const uint8_t gm_se1le44aphtas[15];
extern const uint8_t gm_se241kmu3fnpj[12];
extern const uint8_t gm_se2825l04cfqv[10];
extern const uint8_t gm_se64as7gfqfsc[36];
extern const uint8_t gm_se7gs48u9l3d7[10];
extern const uint8_t gm_se8cpd8s09lkc[13];
extern const uint8_t gm_se8v3b7tfvt0e[23];
extern const uint8_t gm_seak3hcpfjfp2[70];
extern const uint8_t gm_sef45itn5vp0c[39];
extern const uint8_t gm_sefm4vafv1a3l[3];
extern const uint8_t gm_sefrps06g7jfu[11];
extern const uint8_t gm_seg9l1usqbs3j[4];
extern const uint8_t gm_segcvuj6bu7e4[17];
extern const uint8_t gm_sem2htac3j4np[66];
extern const uint8_t gm_seor1k5gntiuc[52];
extern const uint8_t gm_sepo1h9bofnod[30];
extern const uint8_t gm_seqct31gk1mcv[7];
extern const uint8_t gm_setv7ejg35cg9[43];
extern const uint8_t gm_seuvbccnpe8q7[9];
extern const uint8_t gm_sf0f3lvsd76jf[17];
extern const uint8_t gm_sf0p9o7g7fr6l[7];
extern const uint8_t gm_sf4qi8ut6u3p1[5];
extern const uint8_t gm_sf5brl3u7mr5h[7];
extern const uint8_t gm_sf7l7ca9coehi[85];
extern const uint8_t gm_sf93gl3ml6fhc[4];
extern const uint8_t gm_sf9jhv1caf29e[73];
extern const uint8_t gm_sf9regh1oaao3[14];
extern const uint8_t gm_sfbj6mbrj7v0j[33];
extern const uint8_t gm_sfd9hctnph9ef[12];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfdq8ss0dnpe2[8];
extern const uint8_t gm_sfiakv2ufbmik[189];
extern const uint8_t gm_sfj8otp2pq7qq[55];
extern const uint8_t gm_sfku76mf5fn5d[9];
extern const uint8_t gm_sfm6vc4bhnr4s[44];
extern const uint8_t gm_sfm739ta4hkl2[6];
extern const uint8_t gm_sfm8ps2e26dh1[3];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfmofjj2ftrjd[23];
extern const uint8_t gm_sfmon6121k3h6[13];
extern const uint8_t gm_sfn9k9vgl9ged[28];
extern const uint8_t gm_sfnl1bvuudg64[9];
extern const uint8_t gm_sfpopfqbubj89[35];
extern const uint8_t gm_sfqshg80r8j6g[32];
extern const uint8_t gm_sfrrtib86oiig[23];
extern const uint8_t gm_sfs5rrntfu3mi[25];
extern const uint8_t gm_sftsgqmuh85ap[54];
extern const uint8_t gm_sfv61btcutqd4[21];
extern const uint8_t gm_sg0997vvtiund[65];
extern const uint8_t gm_sg0ns322676oc[26];
extern const uint8_t gm_sg327tjijokbm[67];
extern const uint8_t gm_sg4ma9dac967c[10];
extern const uint8_t gm_sg4nlara1m052[14];
extern const uint8_t gm_sg4u1qvcufkum[5];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg5h7btla5ksa[29];
extern const uint8_t gm_sg5o5gf2u71g7[9];
extern const uint8_t gm_sg5uvbf14q54s[21];
extern const uint8_t gm_sg71mqv9mtu78[33];
extern const uint8_t gm_sg7920c5gghpv[13];
extern const uint8_t gm_sg9102k54psou[16];
extern const uint8_t gm_sg9g5p2e4brnh[62];
extern const uint8_t gm_sgb7sja94ppju[26];
extern const uint8_t gm_sgbumttiou4de[8];
extern const uint8_t gm_sgc342kkehoor[18];
extern const uint8_t gm_sgcporqt2gqqg[16];
extern const uint8_t gm_sgdrhdkbtd5gr[19];
extern const uint8_t gm_sgdvb6gobbii2[8];
extern const uint8_t gm_sgh0dvu15b9ta[10];
extern const uint8_t gm_sghk06svnbp7m[40];
extern const uint8_t gm_sgls2f653rbea[17];
extern const uint8_t gm_sglu5epjv38rl[92];
extern const uint8_t gm_sgnue6os4vmvd[29];
extern const uint8_t gm_sgqcrkl2nh339[4];
extern const uint8_t gm_sgr5hvs6tocci[12];
extern const uint8_t gm_sgs4qi36v3o5v[8];
extern const uint8_t gm_sgs96ai7rj93j[17];
extern const uint8_t gm_sgukm1evmrjal[4];
extern const uint8_t gm_sgvvkov5kvprt[10];
extern const uint8_t gm_sh08eitqbtbvu[15];
extern const uint8_t gm_sh08f8dq9lenu[41];
extern const uint8_t gm_sh40na9qbga3l[2];
extern const uint8_t gm_sh5k7nstldaeg[7];
extern const uint8_t gm_sh72b32nje74f[15];
extern const uint8_t gm_sh9c5r5cfvvh4[32];
extern const uint8_t gm_sh9ju7u678u0l[28];
extern const uint8_t gm_shcu73rsj445k[13];
extern const uint8_t gm_shes0dtqt9sqq[28];
extern const uint8_t gm_shfo02nl7ipbi[22];
extern const uint8_t gm_shh35vtq9t5v9[17];
extern const uint8_t gm_shi7nidbc64qf[4];
extern const uint8_t gm_shl0ucmfrvk77[54];
extern const uint8_t gm_shmp5rgk5k98e[5];
extern const uint8_t gm_shntnl6m6g3am[27];
extern const uint8_t gm_shofa8pdml9fb[13];
extern const uint8_t gm_shrelr880pj0m[7];
extern const uint8_t gm_shrtuk3jka1au[16];
extern const uint8_t gm_shsflvr412bo6[18];
extern const uint8_t gm_shsqur3mdh4ln[41];
extern const uint8_t gm_shtf7adqk4241[37];
extern const uint8_t gm_shtiokhdiebr1[3];
extern const uint8_t gm_shtvnkmjp804q[23];
extern const uint8_t gm_shvsrhoqiq5c3[32];
extern const uint8_t gm_si2gdqtjhhpk6[16];
extern const uint8_t gm_si2s3gai2c29i[16];
extern const uint8_t gm_si33msf4t0sbn[8];
extern const uint8_t gm_si36esftccfoa[32];
extern const uint8_t gm_si3f75dnj7pb9[26];
extern const uint8_t gm_si3gl13ja6i29[7];
extern const uint8_t gm_si430gujtnl9u[11];
extern const uint8_t gm_si4grd8l1q18d[21];
extern const uint8_t gm_si82ti7ep94be[11];
extern const uint8_t gm_si9mfda4b719e[63];
extern const uint8_t gm_sia905jpmeo5f[4];
extern const uint8_t gm_siamquc19uikr[2];
extern const uint8_t gm_sibf0f5c3eevi[44];
extern const uint8_t gm_sibhnokbm1m1v[27];
extern const uint8_t gm_sicbi0f2lpkk2[4];
extern const uint8_t gm_sicq1bvp13t5d[23];
extern const uint8_t gm_sif0dkn6qfr02[23];
extern const uint8_t gm_sifq8gd3d748j[36];
extern const uint8_t gm_sifqqc9n3eem2[6];
extern const uint8_t gm_sigoiei37ooh3[24];
extern const uint8_t gm_sigr245qbgr4o[14];
extern const uint8_t gm_sihsae37m31pr[15];
extern const uint8_t gm_siiqktevj2s2h[25];
extern const uint8_t gm_sij5o3c83dah7[11];
extern const uint8_t gm_sijd693t5ccnb[4];
extern const uint8_t gm_sim03rp8pjg4e[44];
extern const uint8_t gm_sinmpfqtbo9in[5];
extern const uint8_t gm_sinogveu00g7m[36];
extern const uint8_t gm_siq7gcq2npt93[138];
extern const uint8_t gm_siqa65grpcsk9[99];
extern const uint8_t gm_siscc5ella8ma[4];
extern const uint8_t gm_sitbu884cbr46[96];
extern const uint8_t gm_sj0uei3j5t44n[24];
extern const uint8_t gm_sj1gcl0qo4i9p[7];
extern const uint8_t gm_sj2ngf6ro6oja[65];
extern const uint8_t gm_sj4nhb5mobdan[37];
extern const uint8_t gm_sj62oio2kg58e[20];
extern const uint8_t gm_sj6enltl2qi3c[21];
extern const uint8_t gm_sj7gfkb5eknah[76];
extern const uint8_t gm_sj7kfef17i9q2[9];
extern const uint8_t gm_sj85nechopaet[54];
extern const uint8_t gm_sj8b32e846r90[11];
extern const uint8_t gm_sj9t4d2ku5m56[47];
extern const uint8_t gm_sjbtfuea8qauf[23];
extern const uint8_t gm_sjchflvcl3bfj[9];
extern const uint8_t gm_sjcm18p35o9rq[4];
extern const uint8_t gm_sjdbk1ada1ddm[8];
extern const uint8_t gm_sjdv8icqpfhc5[6];
extern const uint8_t gm_sjef42qppvao3[5];
extern const uint8_t gm_sjeh66tmmrhop[3];
extern const uint8_t gm_sjehit11lds9h[34];
extern const uint8_t gm_sjfg2291kjugh[4];
extern const uint8_t gm_sjfqm9gvu1om9[8];
extern const uint8_t gm_sjfrmur8rvp24[34];
extern const uint8_t gm_sjh9bnndapfc7[13];
extern const uint8_t gm_sjiaitbr3bp01[10];
extern const uint8_t gm_sjirdmoe0hp1g[80];
extern const uint8_t gm_sjkqdj35ksd9p[3];
extern const uint8_t gm_sjltai3b82h79[4];
extern const uint8_t gm_sjm163621vume[50];
extern const uint8_t gm_sjmhgc2b6rnks[10];
extern const uint8_t gm_sjngmi12bbcu5[30];
extern const uint8_t gm_sjnkguo0atpm5[3];
extern const uint8_t gm_sjnv3p8t49clu[9];
extern const uint8_t gm_sjpvc4ek9dber[39];
extern const uint8_t gm_sjq0dshsov83m[20];
extern const uint8_t gm_sjqp7nokhg4lk[5];
extern const uint8_t gm_sk04qg20jmac0[4];
extern const uint8_t gm_sk0bnuggr6sri[14];
extern const uint8_t gm_sk175hsmu7b99[22];
extern const uint8_t gm_sk2jb5rv3689k[34];
extern const uint8_t gm_sk2jetusccfle[14];
extern const uint8_t gm_sk754mj3p1el6[2];
extern const uint8_t gm_sk8fkllqjst4j[13];
extern const uint8_t gm_sk9je4q2e9rn0[85];
extern const uint8_t gm_ska23dbjvthl3[15];
extern const uint8_t gm_skdgk7g9hikg0[25];
extern const uint8_t gm_ske6jjg1tns3b[9];
extern const uint8_t gm_ske882p1cpf5s[10];
extern const uint8_t gm_skg1c046vhqs5[45];
extern const uint8_t gm_skj1a463v050q[79];
extern const uint8_t gm_skj8jeeu8oos3[34];
extern const uint8_t gm_skkn17ehnj0b2[24];
extern const uint8_t gm_skkpbu0t25nrh[28];
extern const uint8_t gm_sko4cgkdijve3[57];
extern const uint8_t gm_sko6jp7sp8n3u[31];
extern const uint8_t gm_skq72cdqu9i8q[20];
extern const uint8_t gm_sks4g7rc6a1af[16];
extern const uint8_t gm_skvak5nkmd757[5];
extern const uint8_t gm_sl1kcdemlk6n0[10];
extern const uint8_t gm_sl34pggfk1a23[38];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl4ns6hobicht[6];
extern const uint8_t gm_sl55obh2ok05j[4];
extern const uint8_t gm_sl7doakbaoimv[7];
extern const uint8_t gm_sl7pe4skltkbu[9];
extern const uint8_t gm_slasd9g26mfnt[12];
extern const uint8_t gm_slbmfdf2lr7u3[15];
extern const uint8_t gm_slekeb8da8in6[5];
extern const uint8_t gm_slf2kl43ogurh[17];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_slh6d6uosdbkg[35];
extern const uint8_t gm_slh8704bfprt7[7];
extern const uint8_t gm_slhtvs1n3f2vk[26];
extern const uint8_t gm_slid0t765a4ff[9];
extern const uint8_t gm_slikoo8r5oupm[18];
extern const uint8_t gm_sllgtfi45c44a[8];
extern const uint8_t gm_sllrmadmbrcvv[54];
extern const uint8_t gm_slmas8vbhthkn[20];
extern const uint8_t gm_slmeqnp27emg7[9];
extern const uint8_t gm_slmqf5nrs9f6b[13];
extern const uint8_t gm_sln8fsf91t26l[12];
extern const uint8_t gm_slnp0q486l2rc[20];
extern const uint8_t gm_slnqcu8l15gll[12];
extern const uint8_t gm_slpekm89q5lb3[29];
extern const uint8_t gm_slphk0n858mv9[13];
extern const uint8_t gm_slqtt99r493q9[102];
extern const uint8_t gm_slrd70lo3b6iq[15];
extern const uint8_t gm_slskjtl6alfrd[6];
extern const uint8_t gm_sm06nsg0msdgd[9];
extern const uint8_t gm_sm1o7qid8a0r2[79];
extern const uint8_t gm_sm1shkb8cv9r4[26];
extern const uint8_t gm_sm3fgo8acha61[13];
extern const uint8_t gm_sm3sqa0e3amks[9];
extern const uint8_t gm_sm45hr1ii6g4s[28];
extern const uint8_t gm_sm4ujt9jgj9au[8];
extern const uint8_t gm_sm55k23067j17[16];
extern const uint8_t gm_sm82ddjpduj8m[56];
extern const uint8_t gm_sm8ces9ugavp2[169];
extern const uint8_t gm_sm9hf3bpi6vju[8];
extern const uint8_t gm_sm9iv4f7cjs9t[62];
extern const uint8_t gm_sma4mtg5oj0hu[6];
extern const uint8_t gm_smbgfcmcr0r8n[11];
extern const uint8_t gm_smd1gf1lpun7c[61];
extern const uint8_t gm_smenhaait5aek[51];
extern const uint8_t gm_smeu8adf6pdko[38];
extern const uint8_t gm_smfprcpea3ibe[10];
extern const uint8_t gm_smglbbtmdmip2[6];
extern const uint8_t gm_smhli04hme60d[30];
extern const uint8_t gm_smhs805pum0dn[26];
extern const uint8_t gm_smi7k9v6u7cmo[11];
extern const uint8_t gm_smk33hl0qg9hs[4];
extern const uint8_t gm_sml8k4s0jrt7p[62];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smovt8m5cpa13[7];
extern const uint8_t gm_smq842qg8d7u6[119];
extern const uint8_t gm_smqa4hslv346f[70];
extern const uint8_t gm_smqvj9ql7514n[14];
extern const uint8_t gm_smr2fm6cfetj8[5];
extern const uint8_t gm_smraeij5q6ubc[11];
extern const uint8_t gm_smrahl8ppkcu9[34];
extern const uint8_t gm_smrba58613c3b[17];
extern const uint8_t gm_smrjh1cav0e2v[37];
extern const uint8_t gm_smsrao7h22muv[61];
extern const uint8_t gm_smvgcg1j21t6v[27];
extern const uint8_t gm_sn449k8j7bj3v[51];
extern const uint8_t gm_sn87kk18o0rc0[53];
extern const uint8_t gm_sn88c2jg5b9gv[4];
extern const uint8_t gm_snb8htg7a7p5u[16];
extern const uint8_t gm_snbihmvq8hfip[29];
extern const uint8_t gm_snbn61h56c5fj[52];
extern const uint8_t gm_snc8fbp1a7m98[31];
extern const uint8_t gm_snf4l98ljss2u[89];
extern const uint8_t gm_sng1etfak4lkp[5];
extern const uint8_t gm_sngdu4l8vh3l8[5];
extern const uint8_t gm_snh86nvrv0us3[19];
extern const uint8_t gm_snhmu20ccir10[16];
extern const uint8_t gm_sni9iu6vnvsjk[44];
extern const uint8_t gm_snkicgjk51hem[13];
extern const uint8_t gm_snkoid4rci4vn[15];
extern const uint8_t gm_snlpcspgan3ri[16];
extern const uint8_t gm_sno2v4rqn9iav[61];
extern const uint8_t gm_snokcvhtidt97[6];
extern const uint8_t gm_snr5o5tak6405[4];
extern const uint8_t gm_sns1hl83hdlcn[5];
extern const uint8_t gm_snsbucnh3690u[19];
extern const uint8_t gm_snset5tb694as[15];
extern const uint8_t gm_snsu3jrv1dbtj[32];
extern const uint8_t gm_so2kq3p0d6524[32];
extern const uint8_t gm_so3bl4q7kp6gl[21];
extern const uint8_t gm_so3dt4eeu93dv[11];
extern const uint8_t gm_so3t10be8g68d[10];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so6lu2e8ofi9v[69];
extern const uint8_t gm_so77ks9ivg559[9];
extern const uint8_t gm_so78814tnt5g5[2];
extern const uint8_t gm_so7em1q8clnib[8];
extern const uint8_t gm_so9fi6r28770a[3];
extern const uint8_t gm_soa5tg48qb85s[22];
extern const uint8_t gm_soagla4mogslf[8];
extern const uint8_t gm_sod98slk3vnra[20];
extern const uint8_t gm_sod9r7r024h9q[6];
extern const uint8_t gm_sodg3e7aummvt[8];
extern const uint8_t gm_sodi7jjra685n[6];
extern const uint8_t gm_soefp7bosmvt1[12];
extern const uint8_t gm_soh4f7ata61fb[42];
extern const uint8_t gm_sohov54q15uqf[24];
extern const uint8_t gm_soktigc8rku2m[8];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_son8q7pl3pv8g[72];
extern const uint8_t gm_sonj11h81op8f[70];
extern const uint8_t gm_soo0b43e4t7sn[12];
extern const uint8_t gm_sopacnadlsnva[99];
extern const uint8_t gm_sosa5l0k6d34c[15];
extern const uint8_t gm_sou5f0qr4vdgr[8];
extern const uint8_t gm_sovn1qud9dmh0[70];
extern const uint8_t gm_sovqp4emsh0q8[5];
extern const uint8_t gm_sp02qqgucmpt7[3];
extern const uint8_t gm_sp0hmouoaumsl[10];
extern const uint8_t gm_sp0kv61jd1btm[5];
extern const uint8_t gm_sp0l171g2m7ho[25];
extern const uint8_t gm_sp33bek143l58[23];
extern const uint8_t gm_sp4ehfccpg5pf[4];
extern const uint8_t gm_sp4m2sm1j5k9e[23];
extern const uint8_t gm_sp55ov14fpupk[28];
extern const uint8_t gm_sp598n426d61b[40];
extern const uint8_t gm_sp6l5tr58ip76[23];
extern const uint8_t gm_sp9i9tubgmd3s[21];
extern const uint8_t gm_spahjd22mjgtd[27];
extern const uint8_t gm_spajg3q27hr58[15];
extern const uint8_t gm_spchsf3taendr[3];
extern const uint8_t gm_spdkbvjffkg4b[11];
extern const uint8_t gm_spfe58u39phsl[21];
extern const uint8_t gm_spg6s3e4lci26[10];
extern const uint8_t gm_spjb8m06hhs0j[15];
extern const uint8_t gm_spkmab860bh4d[9];
extern const uint8_t gm_spm33surstj1l[8];
extern const uint8_t gm_spnr4ftjbm9m9[61];
extern const uint8_t gm_spnr89edksdqp[4];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_sppb0jqh4s254[25];
extern const uint8_t gm_sppi971hm2k0k[15];
extern const uint8_t gm_spr959sr1jhja[5];
extern const uint8_t gm_sps1dthki4jpu[50];
extern const uint8_t gm_spsjkc9sqdvl6[61];
extern const uint8_t gm_spts1f8sg22km[18];
extern const uint8_t gm_spu32ed945op3[49];
extern const uint8_t gm_sq02q1bjdgrej[123];
extern const uint8_t gm_sq04b9k48f4uo[65];
extern const uint8_t gm_sq0573h7j28rq[23];
extern const uint8_t gm_sq05ai6ts8qlk[17];
extern const uint8_t gm_sq0bes3qstkub[15];
extern const uint8_t gm_sq12h87ngj5nl[9];
extern const uint8_t gm_sq1tjja67rcah[17];
extern const uint8_t gm_sq2e6tj3vu7de[10];
extern const uint8_t gm_sq2lnuj9fmtak[18];
extern const uint8_t gm_sq2nq633vln39[18];
extern const uint8_t gm_sq3gttsb9r06s[11];
extern const uint8_t gm_sq7hosdc1dcud[25];
extern const uint8_t gm_sq7ohh8h77bn7[26];
extern const uint8_t gm_sq9f8k00ocil6[35];
extern const uint8_t gm_sq9pusqm0kq2f[7];
extern const uint8_t gm_sqa5rf17c57e4[5];
extern const uint8_t gm_sqahda31evi4f[9];
extern const uint8_t gm_sqaji2d91cvct[19];
extern const uint8_t gm_sqc0827akcmi8[40];
extern const uint8_t gm_sqcjuf1r2epl2[7];
extern const uint8_t gm_sqfe8a5cd6b60[7];
extern const uint8_t gm_sqhghq789nvm0[8];
extern const uint8_t gm_sqhtkmjf7oi52[24];
extern const uint8_t gm_sqhumdq977996[19];
extern const uint8_t gm_sqj9769nr8pm0[48];
extern const uint8_t gm_sqjh8kseu4lti[6];
extern const uint8_t gm_sqjlosotosjfp[18];
extern const uint8_t gm_sqjomq37io03j[151];
extern const uint8_t gm_sql0in48r61nd[5];
extern const uint8_t gm_sqlorrkumh3an[23];
extern const uint8_t gm_sqp133sovb148[25];
extern const uint8_t gm_sqpitork4qoam[21];
extern const uint8_t gm_sqqaphhmqv39s[5];
extern const uint8_t gm_sqqrk03ftms50[118];
extern const uint8_t gm_sqslcbfraugjg[8];
extern const uint8_t gm_sqt8gk1nsci25[5];
extern const uint8_t gm_squv1ktk9abst[41];
extern const uint8_t gm_sqvepl1893o5g[3];
extern const uint8_t gm_sqvgecd0v5l54[208];
extern const uint8_t gm_sr04t1tcf6jsd[6];
extern const uint8_t gm_sr1bm2v312fv6[15];
extern const uint8_t gm_sr43s52rmecnf[33];
extern const uint8_t gm_sr462lclo52fq[8];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr4utq83odb88[8];
extern const uint8_t gm_sr5dv5eplgm5r[13];
extern const uint8_t gm_sr87tgv3ltq65[13];
extern const uint8_t gm_sr8plc781smp0[8];
extern const uint8_t gm_sr8vd284lv1me[6];
extern const uint8_t gm_srav7444q331a[37];
extern const uint8_t gm_srb1158jlk9u7[75];
extern const uint8_t gm_srb6jo7bihtpb[14];
extern const char gm_src3s76fqo1a9jk[];
extern const char gm_src7nelggmsos42[];
extern const char gm_src8kcterbt0p7b[];
extern const char gm_src9gqs06mvt4n2[];
extern const char gm_srcct1tbdnc998u[];
extern const char gm_srce9tqfqu9u3el[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcfmofjj2ftrjd[];
extern const char gm_srcg0ns322676oc[];
extern const char gm_srcgr7vbgb5cqmg[];
extern const char gm_srcgs96ai7rj93j[];
extern const char gm_srclv0dcbbfhves[];
extern const char gm_srcn91qpgtku7mc[];
extern const char gm_srcoj9bno4fi1q4[];
extern const char gm_srcp55ov14fpupk[];
extern const char gm_srcq7hosdc1dcud[];
extern const char gm_srcr1771cdvnoir[];
extern const uint8_t gm_sreop6h89ulb0[18];
extern const uint8_t gm_srfagufvviad7[6];
extern const uint8_t gm_sri1evmj58dr5[5];
extern const uint8_t gm_sric20bq77i34[31];
extern const uint8_t gm_srjdrn9cldsu5[57];
extern const uint8_t gm_srna48cropv35[65];
extern const uint8_t gm_srnn7edb2gm48[42];
extern const uint8_t gm_sruepcqtlt6q4[15];
extern const uint8_t gm_srv05plrkjhf8[7];
extern const uint8_t gm_srv0b9jht81lt[18];
extern const uint8_t gm_srv4dcfccuset[3];
extern const uint8_t gm_ss15qcn1mmejl[14];
extern const uint8_t gm_ss1ntuh8relgg[19];
extern const uint8_t gm_ss3kah49g222u[33];
extern const uint8_t gm_ss3op0i298nem[69];
extern const uint8_t gm_ss5c184rv03vi[18];
extern const uint8_t gm_ss68frkanf9nm[56];
extern const uint8_t gm_ss7moisvq3l8h[6];
extern const uint8_t gm_ss8c96h4bt3ai[8];
extern const uint8_t gm_ss9fj8tanu5jn[51];
extern const uint8_t gm_ssd7h3tuipgq5[55];
extern const uint8_t gm_ssdi9g220if8h[2];
extern const uint8_t gm_sse5id8rmv069[8];
extern const uint8_t gm_ssffver18si54[25];
extern const uint8_t gm_ssi8bk0pvfr56[22];
extern const uint8_t gm_ssj49pp1637ia[7];
extern const uint8_t gm_ssmeaumlrdi7h[7];
extern const uint8_t gm_ssnb4or831s5l[78];
extern const uint8_t gm_ssnbkpbck3vbo[22];
extern const uint8_t gm_ssodrg3kfal6u[4];
extern const uint8_t gm_ssokhg2rivkde[18];
extern const uint8_t gm_ssoql90i47eij[46];
extern const uint8_t gm_ssqijaiieh11m[97];
extern const uint8_t gm_ssqnq2c6rlomr[60];
extern const uint8_t gm_sst2khrvr4nus[10];
extern const uint8_t gm_sstll9dvi9l8e[40];
extern const uint8_t gm_ssuuud2f0uns5[9];
extern const uint8_t gm_st0nvqvhcht82[29];
extern const uint8_t gm_st35tcurhvabs[31];
extern const uint8_t gm_st41kcig385p4[25];
extern const uint8_t gm_st518h9bgt9n7[22];
extern const uint8_t gm_st8vis9r8b4d9[31];
extern const uint8_t gm_statg339o37k1[42];
extern const uint8_t gm_stbjrsoqc456r[12];
extern const uint8_t gm_stc3e0j0moc2h[5];
extern const uint8_t gm_stco696vp9tto[14];
extern const uint8_t gm_std59a9b6lpnn[10];
extern const uint8_t gm_stdefoi5sk91c[12];
extern const uint8_t gm_stdqpb75mohj1[53];
extern const uint8_t gm_stdvq0tcga0vp[8];
extern const uint8_t gm_stfhv28imtfkb[6];
extern const uint8_t gm_stjcnmhlho5kn[41];
extern const uint8_t gm_stjlu12rqiie7[13];
extern const uint8_t gm_stk678hojgu6q[24];
extern const uint8_t gm_stk8d37tct5rs[5];
extern const uint8_t gm_stkc6efbvodm1[14];
extern const uint8_t gm_stkh9r1ip5q2v[35];
extern const uint8_t gm_stkqau5o4elnq[15];
extern const uint8_t gm_stlsa04akhsc6[521];
extern const uint8_t gm_stmdki8kna56a[24];
extern const uint8_t gm_stmsadvf54k73[3];
extern const uint8_t gm_storp3otq7orh[59];
extern const uint8_t gm_stpdu6olnph3l[33];
extern const uint8_t gm_stpnhgp46l3tu[9];
extern const uint8_t gm_strsld72u30ds[9];
extern const uint8_t gm_stuutd7nfq21h[3];
extern const uint8_t gm_su01gdacg3ppp[9];
extern const uint8_t gm_su1mil1q3eqgp[16];
extern const uint8_t gm_su3b25gcjbmg1[22];
extern const uint8_t gm_su635cbqj0rpd[3];
extern const uint8_t gm_su6s568b7b4kr[5];
extern const uint8_t gm_su8nnhdqkf7vp[15];
extern const uint8_t gm_sua4hqf3te7mn[15];
extern const uint8_t gm_subcm6amchfvv[5];
extern const uint8_t gm_suc8j26sg964k[5];
extern const uint8_t gm_suce2btqt0b6r[2];
extern const uint8_t gm_sucs0qmdapqe8[41];
extern const uint8_t gm_sud4o49sgtb17[28];
extern const uint8_t gm_sudmia4gv30k3[8];
extern const uint8_t gm_suevj69t71tjc[35];
extern const uint8_t gm_sufbh0g4mbom0[11];
extern const uint8_t gm_suhnii5dt7q7u[36];
extern const uint8_t gm_suidg89j7tg2d[5];
extern const uint8_t gm_sujpen8u5kmon[10];
extern const uint8_t gm_suk7nc9hc39vu[13];
extern const uint8_t gm_sumvvvaqn43sl[10];
extern const uint8_t gm_sup2jn5hml593[6];
extern const uint8_t gm_suucd16gc847a[10];
extern const uint8_t gm_suuphrufuvh4m[12];
extern const uint8_t gm_sv0fp97skuiju[3];
extern const uint8_t gm_sv0o0mfb8qq08[83];
extern const uint8_t gm_sv0pi8lprf2k8[55];
extern const uint8_t gm_sv1b83kbht4av[29];
extern const uint8_t gm_sv5vs7371a92i[18];
extern const uint8_t gm_sv9pqgtbq4f3r[21];
extern const uint8_t gm_svaibtfuu0gf2[48];
extern const uint8_t gm_svbtrqhafet22[17];
extern const uint8_t gm_svgn73l5s66lk[7];
extern const uint8_t gm_svgqk0opgf2oj[60];
extern const uint8_t gm_svhavo13qha5k[4];
extern const uint8_t gm_sviqj1rvjikp9[37];
extern const uint8_t gm_svkk03nujpn4k[8];
extern const uint8_t gm_svkkls864r4t4[30];
extern const uint8_t gm_svklio0qebpog[9];
extern const uint8_t gm_svkrg5dctlh9m[7];
extern const uint8_t gm_svl4l2v56ma30[8];
extern const uint8_t gm_svln5ui59rjil[6];
extern const uint8_t gm_svm40kab1ldov[13];
extern const uint8_t gm_svmo2cukmep6f[9];
extern const uint8_t gm_svsf0pu3t8u6m[7];
extern const uint8_t gm_svsiu4jgdp97c[12];
extern const uint8_t gm_svt8aldhoetro[3];
extern const uint8_t gm_svtut88rj5dr8[15];
extern const uint8_t gm_svu1o794sairm[19];
extern const uint8_t gm_svu2guaq187mi[9];
extern const uint32_t gm_tpl00cra9g0k45s_i[];
extern const gm_tmpl_piece gm_tpl00nmcu166crh_p[];
extern const gm_tmpl gm_tpl051t251mssfu;
extern const uint32_t gm_tpl051t251mssfu_i[];
extern const gm_tmpl_piece gm_tpl051t251mssfu_p[];
extern const gm_spec *const gm_tpl051t251mssfu_s[];
extern const gm_spec *const gm_tpl05osb04qe3ad_s[];
extern const gm_tmpl gm_tpl083ga8282tol;
extern const uint32_t gm_tpl083ga8282tol_i[];
extern const gm_tmpl_piece gm_tpl083ga8282tol_p[];
extern const gm_spec *const gm_tpl083ga8282tol_s[];
extern const gm_tmpl_piece gm_tpl09r2acmjpthi_p[];
extern const gm_spec *const gm_tpl0aluqdlmv333_s[];
extern const gm_spec *const gm_tpl0cgce8migcnp_s[];
extern const gm_tmpl gm_tpl0e4rd6ag9tqa;
extern const uint32_t gm_tpl0e4rd6ag9tqa_i[];
extern const gm_tmpl_piece gm_tpl0e4rd6ag9tqa_p[];
extern const gm_spec *const gm_tpl0e4rd6ag9tqa_s[];
extern const uint32_t gm_tpl0e782j7cr191_i[];
extern const gm_tmpl gm_tpl0ej2jrvho6u0;
extern const uint32_t gm_tpl0ej2jrvho6u0_i[];
extern const gm_tmpl_piece gm_tpl0ej2jrvho6u0_p[];
extern const gm_spec *const gm_tpl0ej2jrvho6u0_s[];
extern const gm_tmpl gm_tpl0epjr4745p10;
extern const uint32_t gm_tpl0epjr4745p10_i[];
extern const gm_tmpl_piece gm_tpl0epjr4745p10_p[];
extern const gm_spec *const gm_tpl0epjr4745p10_s[];
extern const gm_spec *const gm_tpl0gp8c85b2lf5_s[];
extern const gm_spec *const gm_tpl0i3m534oiqrt_s[];
extern const gm_spec *const gm_tpl0j5i33et5u62_s[];
extern const gm_tmpl gm_tpl0jqr8rur2t1a;
extern const uint32_t gm_tpl0jqr8rur2t1a_i[];
extern const gm_tmpl_piece gm_tpl0jqr8rur2t1a_p[];
extern const gm_spec *const gm_tpl0jqr8rur2t1a_s[];
extern const gm_tmpl_piece gm_tpl0lbbjeb2vhti_p[];
extern const uint32_t gm_tpl0lggla435q5r_i[];
extern const gm_tmpl_piece gm_tpl0o9c14r51hfo_p[];
extern const gm_tmpl_piece gm_tpl0qht8d5me9ih_p[];
extern const uint32_t gm_tpl0qlvf3bfgtip_i[];
extern const gm_spec *const gm_tpl0rhldcdavmcg_s[];
extern const uint32_t gm_tpl0sb47rg6hcij_i[];
extern const gm_tmpl_piece gm_tpl0stjtt2gdn50_p[];
extern const gm_tmpl gm_tpl0uott3s3afvp;
extern const uint32_t gm_tpl0uott3s3afvp_i[];
extern const gm_tmpl_piece gm_tpl0uott3s3afvp_p[];
extern const gm_spec *const gm_tpl0uott3s3afvp_s[];
extern const gm_tmpl_piece gm_tpl12e8u6hvkejb_p[];
extern const gm_tmpl_piece gm_tpl13c887f2o944_p[];
extern const uint32_t gm_tpl149k5asebpko_i[];
extern const gm_tmpl gm_tpl1a3usdkusvtq;
extern const uint32_t gm_tpl1a3usdkusvtq_i[];
extern const gm_tmpl_piece gm_tpl1a3usdkusvtq_p[];
extern const gm_spec *const gm_tpl1a3usdkusvtq_s[];
extern const gm_tmpl_piece gm_tpl1b6i0i4ofgst_p[];
extern const gm_tmpl gm_tpl1c0b1s109fa4;
extern const uint32_t gm_tpl1c0b1s109fa4_i[];
extern const gm_tmpl_piece gm_tpl1c0b1s109fa4_p[];
extern const gm_spec *const gm_tpl1c0b1s109fa4_s[];
extern const uint32_t gm_tpl1dleoebfmvhp_i[];
extern const uint32_t gm_tpl1f5t4gadpj5n_i[];
extern const uint32_t gm_tpl1g1lh0kp24oa_i[];
extern const gm_tmpl_piece gm_tpl1hek9uhvdtmo_p[];
extern const uint32_t gm_tpl1lj3ah7qeq42_i[];
extern const gm_tmpl gm_tpl1q6o13b940dg;
extern const uint32_t gm_tpl1q6o13b940dg_i[];
extern const gm_tmpl_piece gm_tpl1q6o13b940dg_p[];
extern const gm_spec *const gm_tpl1q6o13b940dg_s[];
extern const gm_spec *const gm_tpl1trglbf33oss_s[];
extern const uint32_t gm_tpl1ut7q7afn48u_i[];
extern const gm_tmpl gm_tpl20t94jlvdndv;
extern const uint32_t gm_tpl20t94jlvdndv_i[];
extern const gm_tmpl_piece gm_tpl20t94jlvdndv_p[];
extern const gm_spec *const gm_tpl20t94jlvdndv_s[];
extern const gm_tmpl gm_tpl21i1s6vvb3m4;
extern const uint32_t gm_tpl21i1s6vvb3m4_i[];
extern const gm_tmpl_piece gm_tpl21i1s6vvb3m4_p[];
extern const gm_spec *const gm_tpl21i1s6vvb3m4_s[];
extern const gm_spec *const gm_tpl23tf2r4e24qa_s[];
extern const uint32_t gm_tpl24fci6dm83eo_i[];
extern const gm_spec *const gm_tpl2aca96qot4p8_s[];
extern const uint32_t gm_tpl2aofg9dsfuds_i[];
extern const gm_tmpl_piece gm_tpl2b904kc90480_p[];
extern const gm_tmpl_piece gm_tpl2cg0ghfdkfbm_p[];
extern const gm_tmpl_piece gm_tpl2egb012obd94_p[];
extern const gm_spec *const gm_tpl2elhnsa5eket_s[];
extern const gm_spec *const gm_tpl2fb8qlpeqlet_s[];
extern const gm_spec *const gm_tpl2fcbm03ka11j_s[];
extern const gm_tmpl gm_tpl2fh423sp4pd0;
extern const uint32_t gm_tpl2fh423sp4pd0_i[];
extern const gm_tmpl_piece gm_tpl2fh423sp4pd0_p[];
extern const gm_spec *const gm_tpl2fh423sp4pd0_s[];
extern const gm_tmpl gm_tpl2kgmgv2ueqo4;
extern const uint32_t gm_tpl2kgmgv2ueqo4_i[];
extern const gm_tmpl_piece gm_tpl2kgmgv2ueqo4_p[];
extern const gm_spec *const gm_tpl2kgmgv2ueqo4_s[];
extern const gm_tmpl gm_tpl2mc2g7rvq97h;
extern const uint32_t gm_tpl2mc2g7rvq97h_i[];
extern const gm_tmpl_piece gm_tpl2mc2g7rvq97h_p[];
extern const gm_spec *const gm_tpl2mc2g7rvq97h_s[];
extern const uint32_t gm_tpl2re1r0fre48m_i[];
extern const gm_spec *const gm_tpl2s7fpgand9gc_s[];
extern const gm_tmpl_piece gm_tpl2u97uspakqd9_p[];
extern const gm_tmpl gm_tpl3052vn0bjbcl;
extern const uint32_t gm_tpl3052vn0bjbcl_i[];
extern const gm_tmpl_piece gm_tpl3052vn0bjbcl_p[];
extern const gm_spec *const gm_tpl3052vn0bjbcl_s[];
extern const gm_spec *const gm_tpl328oas8hh4jg_s[];
extern const uint32_t gm_tpl32a3esdpchum_i[];
extern const uint32_t gm_tpl335dut97l9dl_i[];
extern const uint32_t gm_tpl352s0p85j412_i[];
extern const gm_tmpl_piece gm_tpl36bd3ievounm_p[];
extern const gm_spec *const gm_tpl36bd3ievounm_s[];
extern const gm_tmpl gm_tpl3c9lssf4k186;
extern const uint32_t gm_tpl3c9lssf4k186_i[];
extern const gm_tmpl_piece gm_tpl3c9lssf4k186_p[];
extern const gm_spec *const gm_tpl3c9lssf4k186_s[];
extern const gm_tmpl_piece gm_tpl3crcnfsq9afg_p[];
extern const gm_tmpl gm_tpl3dghmndqn708;
extern const uint32_t gm_tpl3dghmndqn708_i[];
extern const gm_tmpl_piece gm_tpl3dghmndqn708_p[];
extern const gm_spec *const gm_tpl3dghmndqn708_s[];
extern const gm_spec *const gm_tpl3kt8q9c3ih5v_s[];
extern const gm_tmpl gm_tpl3l3u367o9nte;
extern const uint32_t gm_tpl3l3u367o9nte_i[];
extern const gm_tmpl_piece gm_tpl3l3u367o9nte_p[];
extern const gm_spec *const gm_tpl3l3u367o9nte_s[];
extern const gm_spec *const gm_tpl3pvc6fn0aqps_s[];
extern const gm_tmpl_piece gm_tpl3skngiao4gkl_p[];
extern const gm_spec *const gm_tpl3skngiao4gkl_s[];
extern const gm_tmpl gm_tpl3sv6aqbksrr5;
extern const uint32_t gm_tpl3sv6aqbksrr5_i[];
extern const gm_tmpl_piece gm_tpl3sv6aqbksrr5_p[];
extern const gm_spec *const gm_tpl3sv6aqbksrr5_s[];
extern const gm_tmpl_piece gm_tpl3svm07kenben_p[];
extern const gm_spec *const gm_tpl409di1gnsfit_s[];
extern const gm_spec *const gm_tpl40ginmgcje1r_s[];
extern const uint32_t gm_tpl43224j8old0s_i[];
extern const uint32_t gm_tpl43ga74tkr85q_i[];
extern const gm_spec *const gm_tpl44b660pgg1c8_s[];
extern const gm_spec *const gm_tpl46u099ch4aa2_s[];
extern const gm_tmpl_piece gm_tpl48fg75b976dc_p[];
extern const uint32_t gm_tpl4aenjc55fjmk_i[];
extern const gm_spec *const gm_tpl4bj6lgqq92ev_s[];
extern const uint32_t gm_tpl4clb07vpsm45_i[];
extern const gm_tmpl gm_tpl4g1h0tr3apfi;
extern const uint32_t gm_tpl4g1h0tr3apfi_i[];
extern const gm_tmpl_piece gm_tpl4g1h0tr3apfi_p[];
extern const gm_spec *const gm_tpl4g1h0tr3apfi_s[];
extern const uint32_t gm_tpl4ibp8q7a1cpp_i[];
extern const gm_tmpl gm_tpl4lt7abhi3ej4;
extern const uint32_t gm_tpl4lt7abhi3ej4_i[];
extern const gm_tmpl_piece gm_tpl4lt7abhi3ej4_p[];
extern const gm_spec *const gm_tpl4lt7abhi3ej4_s[];
extern const gm_tmpl gm_tpl4mruu7fp92bn;
extern const uint32_t gm_tpl4mruu7fp92bn_i[];
extern const gm_tmpl_piece gm_tpl4mruu7fp92bn_p[];
extern const gm_spec *const gm_tpl4mruu7fp92bn_s[];
extern const gm_tmpl gm_tpl4n3cnfr6vo96;
extern const uint32_t gm_tpl4n3cnfr6vo96_i[];
extern const gm_tmpl_piece gm_tpl4n3cnfr6vo96_p[];
extern const gm_spec *const gm_tpl4n3cnfr6vo96_s[];
extern const uint32_t gm_tpl4phv0vr9as7f_i[];
extern const gm_spec *const gm_tpl4t11fkqh738f_s[];
extern const gm_tmpl_piece gm_tpl570sljg0ivt5_p[];
extern const gm_tmpl gm_tpl578lpoev0s9s;
extern const uint32_t gm_tpl578lpoev0s9s_i[];
extern const gm_tmpl_piece gm_tpl578lpoev0s9s_p[];
extern const gm_spec *const gm_tpl578lpoev0s9s_s[];
extern const gm_tmpl gm_tpl586jbfqm7ens;
extern const uint32_t gm_tpl586jbfqm7ens_i[];
extern const gm_tmpl_piece gm_tpl586jbfqm7ens_p[];
extern const gm_spec *const gm_tpl586jbfqm7ens_s[];
extern const uint32_t gm_tpl59lqltdr0h0r_i[];
extern const gm_tmpl_piece gm_tpl5a82k57h7h7l_p[];
extern const gm_tmpl_piece gm_tpl5c6n9e2iidjc_p[];
extern const gm_tmpl gm_tpl5fsj55qp5br4;
extern const uint32_t gm_tpl5fsj55qp5br4_i[];
extern const gm_tmpl_piece gm_tpl5fsj55qp5br4_p[];
extern const gm_spec *const gm_tpl5fsj55qp5br4_s[];
extern const gm_tmpl gm_tpl5i8vi7ph4hfi;
extern const uint32_t gm_tpl5i8vi7ph4hfi_i[];
extern const gm_tmpl_piece gm_tpl5i8vi7ph4hfi_p[];
extern const gm_spec *const gm_tpl5i8vi7ph4hfi_s[];
extern const uint32_t gm_tpl5igv3ckbutrp_i[];
extern const gm_tmpl_piece gm_tpl5igv3ckbutrp_p[];
extern const gm_spec *const gm_tpl5j4ccpkfjf0e_s[];
extern const gm_tmpl_piece gm_tpl5lj49m6u83tb_p[];
extern const gm_tmpl_piece gm_tpl5m0ku1mi16i0_p[];
extern const gm_tmpl gm_tpl5m2t8us2v800;
extern const uint32_t gm_tpl5m2t8us2v800_i[];
extern const gm_tmpl_piece gm_tpl5m2t8us2v800_p[];
extern const gm_spec *const gm_tpl5m2t8us2v800_s[];
extern const gm_tmpl gm_tpl5n5ddjmjlhjb;
extern const uint32_t gm_tpl5n5ddjmjlhjb_i[];
extern const gm_tmpl_piece gm_tpl5n5ddjmjlhjb_p[];
extern const gm_spec *const gm_tpl5n5ddjmjlhjb_s[];
extern const gm_tmpl_piece gm_tpl5opkscth21e3_p[];
extern const gm_tmpl gm_tpl5pcqlvivvo1s;
extern const uint32_t gm_tpl5pcqlvivvo1s_i[];
extern const gm_tmpl_piece gm_tpl5pcqlvivvo1s_p[];
extern const gm_spec *const gm_tpl5pcqlvivvo1s_s[];
extern const gm_tmpl_piece gm_tpl5q4rr3nd9637_p[];
extern const uint32_t gm_tpl5rd4283boomi_i[];
extern const gm_tmpl_piece gm_tpl5s6q12qjusi2_p[];
extern const gm_tmpl_piece gm_tpl5st0uuf0quab_p[];
extern const uint32_t gm_tpl60bi48lvp2qn_i[];
extern const gm_spec *const gm_tpl61lhai9t1j0r_s[];
extern const gm_tmpl_piece gm_tpl65nnuqtjd24o_p[];
extern const gm_tmpl_piece gm_tpl6gc9e2atg845_p[];
extern const gm_tmpl_piece gm_tpl6ih523lg42o0_p[];
extern const gm_spec *const gm_tpl6lpvgmmqlalm_s[];
extern const gm_tmpl gm_tpl6m8ee83kb2vt;
extern const uint32_t gm_tpl6m8ee83kb2vt_i[];
extern const gm_tmpl_piece gm_tpl6m8ee83kb2vt_p[];
extern const gm_spec *const gm_tpl6m8ee83kb2vt_s[];
extern const gm_spec *const gm_tpl6m9kug8eghlg_s[];
extern const gm_tmpl_piece gm_tpl6md5hu7rmp82_p[];
extern const gm_tmpl gm_tpl6pt2e51nqbtc;
extern const uint32_t gm_tpl6pt2e51nqbtc_i[];
extern const gm_tmpl_piece gm_tpl6pt2e51nqbtc_p[];
extern const gm_spec *const gm_tpl6pt2e51nqbtc_s[];
extern const gm_tmpl_piece gm_tpl6ptbf3l6su1b_p[];
extern const gm_tmpl gm_tpl6q4b2p6tude6;
extern const uint32_t gm_tpl6q4b2p6tude6_i[];
extern const gm_tmpl_piece gm_tpl6q4b2p6tude6_p[];
extern const gm_spec *const gm_tpl6q4b2p6tude6_s[];
extern const gm_tmpl gm_tpl6salfcvi63n2;
extern const uint32_t gm_tpl6salfcvi63n2_i[];
extern const gm_tmpl_piece gm_tpl6salfcvi63n2_p[];
extern const gm_spec *const gm_tpl6salfcvi63n2_s[];
extern const gm_tmpl gm_tpl6skdtj6qlkmd;
extern const uint32_t gm_tpl6skdtj6qlkmd_i[];
extern const gm_tmpl_piece gm_tpl6skdtj6qlkmd_p[];
extern const gm_spec *const gm_tpl6skdtj6qlkmd_s[];
extern const gm_tmpl gm_tpl6tnfk0d9dl8e;
extern const uint32_t gm_tpl6tnfk0d9dl8e_i[];
extern const gm_tmpl_piece gm_tpl6tnfk0d9dl8e_p[];
extern const gm_spec *const gm_tpl6tnfk0d9dl8e_s[];
extern const gm_tmpl gm_tpl6uesap599qjt;
extern const uint32_t gm_tpl6uesap599qjt_i[];
extern const gm_tmpl_piece gm_tpl6uesap599qjt_p[];
extern const gm_spec *const gm_tpl6uesap599qjt_s[];
extern const gm_tmpl_piece gm_tpl6vpun0o009om_p[];
extern const gm_spec *const gm_tpl70tkged35ahl_s[];
extern const gm_tmpl_piece gm_tpl74mr52kbqst5_p[];
extern const gm_spec *const gm_tpl74rusad95v1v_s[];
extern const gm_spec *const gm_tpl77gpruiccsl2_s[];
extern const gm_tmpl gm_tpl77hog51tnj6o;
extern const uint32_t gm_tpl77hog51tnj6o_i[];
extern const gm_tmpl_piece gm_tpl77hog51tnj6o_p[];
extern const gm_spec *const gm_tpl77hog51tnj6o_s[];
extern const uint32_t gm_tpl7apsnqatih57_i[];
extern const gm_spec *const gm_tpl7ccc6t8gfo85_s[];
extern const gm_spec *const gm_tpl7e5tr64a0u6e_s[];
extern const gm_spec *const gm_tpl7gc0eivell79_s[];
extern const uint32_t gm_tpl7jcipkfrf2s5_i[];
extern const gm_tmpl_piece gm_tpl7kdhh1egc9gc_p[];
extern const gm_spec *const gm_tpl7kmb2inm0gau_s[];
extern const uint32_t gm_tpl7kp6007qjdtb_i[];
extern const gm_tmpl_piece gm_tpl7ll3166bkl17_p[];
extern const gm_tmpl gm_tpl7m3t7r6fqpf7;
extern const uint32_t gm_tpl7m3t7r6fqpf7_i[];
extern const gm_tmpl_piece gm_tpl7m3t7r6fqpf7_p[];
extern const gm_spec *const gm_tpl7m3t7r6fqpf7_s[];
extern const gm_tmpl gm_tpl7meurf74nbc1;
extern const uint32_t gm_tpl7meurf74nbc1_i[];
extern const gm_tmpl_piece gm_tpl7meurf74nbc1_p[];
extern const gm_spec *const gm_tpl7meurf74nbc1_s[];
extern const gm_spec *const gm_tpl7oj2vfshts60_s[];
extern const gm_tmpl_piece gm_tpl7q3877j711qc_p[];
extern const gm_tmpl gm_tpl81uel28fst2a;
extern const uint32_t gm_tpl81uel28fst2a_i[];
extern const gm_tmpl_piece gm_tpl81uel28fst2a_p[];
extern const gm_spec *const gm_tpl81uel28fst2a_s[];
extern const gm_spec *const gm_tpl83rrg6kuoi28_s[];
extern const gm_tmpl gm_tpl84r77qupuujj;
extern const uint32_t gm_tpl84r77qupuujj_i[];
extern const gm_tmpl_piece gm_tpl84r77qupuujj_p[];
extern const gm_spec *const gm_tpl84r77qupuujj_s[];
extern const gm_spec *const gm_tpl86cip41cbf58_s[];
extern const gm_tmpl_piece gm_tpl896mu4np77il_p[];
extern const uint32_t gm_tpl8bar0du85qu4_i[];
extern const gm_tmpl_piece gm_tpl8f6cfe0d46ku_p[];
extern const gm_tmpl_piece gm_tpl8geisveh2vug_p[];
extern const gm_tmpl gm_tpl8gj5o7rmo2fl;
extern const uint32_t gm_tpl8gj5o7rmo2fl_i[];
extern const gm_tmpl_piece gm_tpl8gj5o7rmo2fl_p[];
extern const gm_spec *const gm_tpl8gj5o7rmo2fl_s[];
extern const uint32_t gm_tpl8ibqu193m6kd_i[];
extern const uint32_t gm_tpl8in37qe3omcj_i[];
extern const gm_tmpl gm_tpl8lt5kipnmd64;
extern const uint32_t gm_tpl8lt5kipnmd64_i[];
extern const gm_tmpl_piece gm_tpl8lt5kipnmd64_p[];
extern const gm_spec *const gm_tpl8lt5kipnmd64_s[];
extern const gm_spec *const gm_tpl8mdj3nc4lpjv_s[];
extern const gm_tmpl_piece gm_tpl8oih2eq1r49d_p[];
extern const gm_tmpl gm_tpl8ptl55ago227;
extern const uint32_t gm_tpl8ptl55ago227_i[];
extern const gm_tmpl_piece gm_tpl8ptl55ago227_p[];
extern const gm_spec *const gm_tpl8ptl55ago227_s[];
extern const gm_tmpl gm_tpl8pvdc7qbgge6;
extern const uint32_t gm_tpl8pvdc7qbgge6_i[];
extern const gm_tmpl_piece gm_tpl8pvdc7qbgge6_p[];
extern const gm_spec *const gm_tpl8pvdc7qbgge6_s[];
extern const gm_spec *const gm_tpl91a2oiuc6ot7_s[];
extern const gm_tmpl_piece gm_tpl953juq2iaklp_p[];
extern const gm_spec *const gm_tpl953juq2iaklp_s[];
extern const gm_spec *const gm_tpl955dep3t38r6_s[];
extern const gm_spec *const gm_tpl96b8aktnf8jh_s[];
extern const gm_tmpl_piece gm_tpl98as72l6ukas_p[];
extern const gm_spec *const gm_tpl9aakii48cq8t_s[];
extern const gm_tmpl gm_tpl9crsc58mdf1n;
extern const uint32_t gm_tpl9crsc58mdf1n_i[];
extern const gm_tmpl_piece gm_tpl9crsc58mdf1n_p[];
extern const gm_spec *const gm_tpl9crsc58mdf1n_s[];
extern const gm_tmpl_piece gm_tpl9d5e93nnc8t1_p[];
extern const gm_tmpl_piece gm_tpl9dqq7pjdmqnl_p[];
extern const uint32_t gm_tpl9ft3vu1e30uh_i[];
extern const gm_tmpl_piece gm_tpl9gmvk2gm4l5h_p[];
extern const gm_spec *const gm_tpl9h9af6kus46t_s[];
extern const uint32_t gm_tpl9ibjmfjq0iar_i[];
extern const gm_tmpl gm_tpl9j9ok1j4nn18;
extern const uint32_t gm_tpl9j9ok1j4nn18_i[];
extern const gm_tmpl_piece gm_tpl9j9ok1j4nn18_p[];
extern const gm_spec *const gm_tpl9j9ok1j4nn18_s[];
extern const uint32_t gm_tpl9l4fqsojrjsa_i[];
extern const gm_tmpl gm_tpl9ladvghiqr2c;
extern const uint32_t gm_tpl9ladvghiqr2c_i[];
extern const gm_tmpl_piece gm_tpl9ladvghiqr2c_p[];
extern const gm_spec *const gm_tpl9ladvghiqr2c_s[];
extern const gm_tmpl_piece gm_tpl9ljuo8s7738q_p[];
extern const uint32_t gm_tpl9p5406jtlms7_i[];
extern const gm_tmpl gm_tpl9qchhbq9qlbm;
extern const uint32_t gm_tpl9qchhbq9qlbm_i[];
extern const gm_tmpl_piece gm_tpl9qchhbq9qlbm_p[];
extern const gm_spec *const gm_tpl9qchhbq9qlbm_s[];
extern const gm_tmpl gm_tpl9qg0hlqqke7e;
extern const uint32_t gm_tpl9qg0hlqqke7e_i[];
extern const gm_tmpl_piece gm_tpl9qg0hlqqke7e_p[];
extern const gm_spec *const gm_tpl9qg0hlqqke7e_s[];
extern const gm_tmpl gm_tpl9sh9d989om94;
extern const uint32_t gm_tpl9sh9d989om94_i[];
extern const gm_tmpl_piece gm_tpl9sh9d989om94_p[];
extern const gm_spec *const gm_tpl9sh9d989om94_s[];
extern const gm_spec *const gm_tpl9sifsarv7t06_s[];
extern const uint32_t gm_tpl9v8qcr7jilen_i[];
extern const uint32_t gm_tpl9vu8tqcv1d9s_i[];
extern const gm_tmpl gm_tpla1i8rr6vfju7;
extern const uint32_t gm_tpla1i8rr6vfju7_i[];
extern const gm_tmpl_piece gm_tpla1i8rr6vfju7_p[];
extern const gm_spec *const gm_tpla1i8rr6vfju7_s[];
extern const gm_spec *const gm_tpla4cngvjmhtfi_s[];
extern const uint32_t gm_tpla6b7o385jo3o_i[];
extern const gm_tmpl_piece gm_tpla6sajpp07b9l_p[];
extern const gm_tmpl_piece gm_tpla74als5inv2i_p[];
extern const gm_tmpl gm_tpla93ou7df923g;
extern const uint32_t gm_tpla93ou7df923g_i[];
extern const gm_tmpl_piece gm_tpla93ou7df923g_p[];
extern const gm_spec *const gm_tpla93ou7df923g_s[];
extern const gm_spec *const gm_tplabkhlaogn35v_s[];
extern const gm_tmpl gm_tplad88kt6677ij;
extern const uint32_t gm_tplad88kt6677ij_i[];
extern const gm_tmpl_piece gm_tplad88kt6677ij_p[];
extern const gm_spec *const gm_tplad88kt6677ij_s[];
extern const gm_tmpl_piece gm_tplahe50smef36f_p[];
extern const gm_tmpl gm_tplak3m2u7csc51;
extern const uint32_t gm_tplak3m2u7csc51_i[];
extern const gm_tmpl_piece gm_tplak3m2u7csc51_p[];
extern const gm_spec *const gm_tplak3m2u7csc51_s[];
extern const uint32_t gm_tplalgvrfo85soq_i[];
extern const gm_tmpl gm_tplalu8vhij0mma;
extern const uint32_t gm_tplalu8vhij0mma_i[];
extern const gm_tmpl_piece gm_tplalu8vhij0mma_p[];
extern const gm_spec *const gm_tplalu8vhij0mma_s[];
extern const gm_spec *const gm_tplamm5t71udd8k_s[];
extern const uint32_t gm_tplamv2e4uailq7_i[];
extern const gm_tmpl gm_tplaoj5r4tauejk;
extern const uint32_t gm_tplaoj5r4tauejk_i[];
extern const gm_tmpl_piece gm_tplaoj5r4tauejk_p[];
extern const gm_spec *const gm_tplaoj5r4tauejk_s[];
extern const gm_tmpl_piece gm_tplaop1mt2b87qp_p[];
extern const uint32_t gm_tplaos6tmpdtrie_i[];
extern const gm_spec *const gm_tplaqps986okebj_s[];
extern const uint32_t gm_tplastf5j9ge45b_i[];
extern const gm_tmpl gm_tplau4cbc1piuvn;
extern const uint32_t gm_tplau4cbc1piuvn_i[];
extern const gm_tmpl_piece gm_tplau4cbc1piuvn_p[];
extern const gm_spec *const gm_tplau4cbc1piuvn_s[];
extern const gm_tmpl_piece gm_tplav4294nbj9c7_p[];
extern const gm_tmpl gm_tplav8bdvvt8rem;
extern const uint32_t gm_tplav8bdvvt8rem_i[];
extern const gm_tmpl_piece gm_tplav8bdvvt8rem_p[];
extern const gm_spec *const gm_tplav8bdvvt8rem_s[];
extern const uint32_t gm_tplb0pnfmak0d3p_i[];
extern const uint32_t gm_tplb1gestv9ofck_i[];
extern const uint32_t gm_tplb52vln6fobrq_i[];
extern const gm_tmpl gm_tplba0kefu5gu2c;
extern const uint32_t gm_tplba0kefu5gu2c_i[];
extern const gm_tmpl_piece gm_tplba0kefu5gu2c_p[];
extern const gm_spec *const gm_tplba0kefu5gu2c_s[];
extern const gm_tmpl gm_tplbahlus43pmvm;
extern const uint32_t gm_tplbahlus43pmvm_i[];
extern const gm_tmpl_piece gm_tplbahlus43pmvm_p[];
extern const gm_spec *const gm_tplbahlus43pmvm_s[];
extern const gm_tmpl_piece gm_tplbaonrrpbr1uh_p[];
extern const gm_tmpl_piece gm_tplbathm90qd36n_p[];
extern const gm_spec *const gm_tplbbb2359ajcoh_s[];
extern const uint32_t gm_tplbckos3fl05qe_i[];
extern const uint32_t gm_tplbgu1ah9e6d87_i[];
extern const gm_tmpl gm_tplblrluopde8aq;
extern const uint32_t gm_tplblrluopde8aq_i[];
extern const gm_tmpl_piece gm_tplblrluopde8aq_p[];
extern const gm_spec *const gm_tplblrluopde8aq_s[];
extern const gm_spec *const gm_tplblsk2k5t46dn_s[];
extern const gm_spec *const gm_tplbmf4neusqbo5_s[];
extern const gm_tmpl gm_tplbnt4jnaihcvu;
extern const uint32_t gm_tplbnt4jnaihcvu_i[];
extern const gm_tmpl_piece gm_tplbnt4jnaihcvu_p[];
extern const gm_spec *const gm_tplbnt4jnaihcvu_s[];
extern const gm_tmpl gm_tplbntllbe37f81;
extern const uint32_t gm_tplbntllbe37f81_i[];
extern const gm_tmpl_piece gm_tplbntllbe37f81_p[];
extern const gm_spec *const gm_tplbntllbe37f81_s[];
extern const uint32_t gm_tplbo9m7g1k1pso_i[];
extern const gm_tmpl gm_tplbo9rmalpf2vj;
extern const uint32_t gm_tplbo9rmalpf2vj_i[];
extern const gm_tmpl_piece gm_tplbo9rmalpf2vj_p[];
extern const gm_spec *const gm_tplbo9rmalpf2vj_s[];
extern const gm_tmpl gm_tplbog2sc0rf3ot;
extern const uint32_t gm_tplbog2sc0rf3ot_i[];
extern const gm_tmpl_piece gm_tplbog2sc0rf3ot_p[];
extern const gm_spec *const gm_tplbog2sc0rf3ot_s[];
extern const gm_spec *const gm_tplbppmjhpd8ol0_s[];
extern const gm_tmpl_piece gm_tplbr4481icc4dg_p[];
extern const gm_spec *const gm_tplbsca6gthghjf_s[];
extern const uint32_t gm_tplc2ekf83ggtj3_i[];
extern const gm_tmpl gm_tplc6hhdd7vcmvk;
extern const uint32_t gm_tplc6hhdd7vcmvk_i[];
extern const gm_tmpl_piece gm_tplc6hhdd7vcmvk_p[];
extern const gm_spec *const gm_tplc6hhdd7vcmvk_s[];
extern const gm_tmpl_piece gm_tplcd4gbvjrie6h_p[];
extern const gm_tmpl gm_tplcddb08maq348;
extern const uint32_t gm_tplcddb08maq348_i[];
extern const gm_tmpl_piece gm_tplcddb08maq348_p[];
extern const gm_spec *const gm_tplcddb08maq348_s[];
extern const gm_tmpl gm_tplcef5l6cvp5lt;
extern const uint32_t gm_tplcef5l6cvp5lt_i[];
extern const gm_tmpl_piece gm_tplcef5l6cvp5lt_p[];
extern const gm_spec *const gm_tplcef5l6cvp5lt_s[];
extern const gm_tmpl gm_tplcein5d5pq2cs;
extern const uint32_t gm_tplcein5d5pq2cs_i[];
extern const gm_tmpl_piece gm_tplcein5d5pq2cs_p[];
extern const gm_spec *const gm_tplcein5d5pq2cs_s[];
extern const gm_tmpl gm_tplceqrbdtcd9p5;
extern const uint32_t gm_tplceqrbdtcd9p5_i[];
extern const gm_tmpl_piece gm_tplceqrbdtcd9p5_p[];
extern const gm_spec *const gm_tplceqrbdtcd9p5_s[];
extern const gm_spec *const gm_tplck20jih4okbk_s[];
extern const gm_tmpl gm_tplclks93pirumq;
extern const uint32_t gm_tplclks93pirumq_i[];
extern const gm_tmpl_piece gm_tplclks93pirumq_p[];
extern const gm_spec *const gm_tplclks93pirumq_s[];
extern const uint32_t gm_tplcre592qvlrqu_i[];
extern const gm_tmpl gm_tplctspgtksm35f;
extern const uint32_t gm_tplctspgtksm35f_i[];
extern const gm_tmpl_piece gm_tplctspgtksm35f_p[];
extern const gm_spec *const gm_tplctspgtksm35f_s[];
extern const gm_tmpl_piece gm_tplcttkqubjcaqf_p[];
extern const uint32_t gm_tplcudcaj1iluqd_i[];
extern const gm_spec *const gm_tplcum50jbi7oqd_s[];
extern const gm_tmpl gm_tplcvnbkkkji94u;
extern const uint32_t gm_tplcvnbkkkji94u_i[];
extern const gm_tmpl_piece gm_tplcvnbkkkji94u_p[];
extern const gm_spec *const gm_tplcvnbkkkji94u_s[];
extern const gm_tmpl_piece gm_tpld2oe6ri57dvm_p[];
extern const gm_tmpl_piece gm_tpld4u3te7g9c5v_p[];
extern const gm_spec *const gm_tpld5inhq0v5s9r_s[];
extern const uint32_t gm_tpldhlg8liga08k_i[];
extern const gm_tmpl gm_tpldlrsentitfg3;
extern const uint32_t gm_tpldlrsentitfg3_i[];
extern const gm_tmpl_piece gm_tpldlrsentitfg3_p[];
extern const gm_spec *const gm_tpldlrsentitfg3_s[];
extern const gm_tmpl gm_tpldofkl5m8hqug;
extern const uint32_t gm_tpldofkl5m8hqug_i[];
extern const gm_tmpl_piece gm_tpldofkl5m8hqug_p[];
extern const gm_spec *const gm_tpldofkl5m8hqug_s[];
extern const gm_tmpl gm_tpldrlq7uo0cbrm;
extern const uint32_t gm_tpldrlq7uo0cbrm_i[];
extern const gm_tmpl_piece gm_tpldrlq7uo0cbrm_p[];
extern const gm_spec *const gm_tpldrlq7uo0cbrm_s[];
extern const gm_tmpl gm_tpldti7tgsj3l9q;
extern const uint32_t gm_tpldti7tgsj3l9q_i[];
extern const gm_tmpl_piece gm_tpldti7tgsj3l9q_p[];
extern const gm_spec *const gm_tpldti7tgsj3l9q_s[];
extern const uint32_t gm_tpldueenbh2sgd4_i[];
extern const gm_tmpl_piece gm_tpldunbbu9dpisn_p[];
extern const uint32_t gm_tpldvbj2judb6g5_i[];
extern const gm_tmpl_piece gm_tpldvh3e1jcen1u_p[];
extern const gm_spec *const gm_tple031upaoq7p6_s[];
extern const gm_spec *const gm_tple23ed5kepfqi_s[];
extern const uint32_t gm_tple4tgekhme8ch_i[];
extern const gm_tmpl gm_tple4upi9cflnq6;
extern const uint32_t gm_tple4upi9cflnq6_i[];
extern const gm_tmpl_piece gm_tple4upi9cflnq6_p[];
extern const gm_spec *const gm_tple4upi9cflnq6_s[];
extern const gm_tmpl_piece gm_tple63p32c9sech_p[];
extern const gm_tmpl_piece gm_tple7qj0fr2tlub_p[];
extern const gm_spec *const gm_tple7ukme0qchh6_s[];
extern const uint32_t gm_tple9knq1gkrpqp_i[];
extern const gm_tmpl gm_tple9tgceob8qlf;
extern const uint32_t gm_tple9tgceob8qlf_i[];
extern const gm_tmpl_piece gm_tple9tgceob8qlf_p[];
extern const gm_spec *const gm_tple9tgceob8qlf_s[];
extern const gm_tmpl gm_tplec2d6tt24j0q;
extern const uint32_t gm_tplec2d6tt24j0q_i[];
extern const gm_tmpl_piece gm_tplec2d6tt24j0q_p[];
extern const gm_spec *const gm_tplec2d6tt24j0q_s[];
extern const gm_tmpl_piece gm_tpled61een8fpfm_p[];
extern const gm_tmpl gm_tplee1qkrn1cq16;
extern const uint32_t gm_tplee1qkrn1cq16_i[];
extern const gm_tmpl_piece gm_tplee1qkrn1cq16_p[];
extern const gm_spec *const gm_tplee1qkrn1cq16_s[];
extern const uint32_t gm_tpleeuqgcr11ngn_i[];
extern const uint32_t gm_tpleg5u95laqcd0_i[];
extern const gm_tmpl gm_tplegelorakvcn7;
extern const uint32_t gm_tplegelorakvcn7_i[];
extern const gm_tmpl_piece gm_tplegelorakvcn7_p[];
extern const gm_spec *const gm_tplegelorakvcn7_s[];
extern const gm_tmpl_piece gm_tplehc5f52ftol1_p[];
extern const gm_tmpl gm_tplekqf1nlvckrn;
extern const uint32_t gm_tplekqf1nlvckrn_i[];
extern const gm_tmpl_piece gm_tplekqf1nlvckrn_p[];
extern const gm_spec *const gm_tplekqf1nlvckrn_s[];
extern const gm_tmpl_piece gm_tplellk9btkq1f2_p[];
extern const gm_tmpl gm_tplemu1bmibr9ve;
extern const uint32_t gm_tplemu1bmibr9ve_i[];
extern const gm_tmpl_piece gm_tplemu1bmibr9ve_p[];
extern const gm_spec *const gm_tplemu1bmibr9ve_s[];
extern const uint32_t gm_tplenbiibap8tk7_i[];
extern const gm_tmpl gm_tplend28usp6tsd;
extern const uint32_t gm_tplend28usp6tsd_i[];
extern const gm_tmpl_piece gm_tplend28usp6tsd_p[];
extern const gm_spec *const gm_tplend28usp6tsd_s[];
extern const gm_spec *const gm_tplenfl394nrin3_s[];
extern const gm_tmpl_piece gm_tplep4rfqi7to9g_p[];
extern const gm_tmpl_piece gm_tplet6obcbkjbht_p[];
extern const gm_tmpl gm_tplevafblg3gmq9;
extern const uint32_t gm_tplevafblg3gmq9_i[];
extern const gm_tmpl_piece gm_tplevafblg3gmq9_p[];
extern const gm_spec *const gm_tplevafblg3gmq9_s[];
extern const uint32_t gm_tplf13m40qk0qd0_i[];
extern const gm_tmpl gm_tplf1f7h0f1fo1f;
extern const uint32_t gm_tplf1f7h0f1fo1f_i[];
extern const gm_tmpl_piece gm_tplf1f7h0f1fo1f_p[];
extern const gm_spec *const gm_tplf1f7h0f1fo1f_s[];
extern const gm_spec *const gm_tplf27d39e1vcer_s[];
extern const gm_tmpl gm_tplf3e41f3siie3;
extern const uint32_t gm_tplf3e41f3siie3_i[];
extern const gm_tmpl_piece gm_tplf3e41f3siie3_p[];
extern const gm_spec *const gm_tplf3e41f3siie3_s[];
extern const uint32_t gm_tplf579fe8ol0qp_i[];
extern const gm_tmpl_piece gm_tplf8er2klne616_p[];
extern const gm_tmpl gm_tplf9q60in6m019;
extern const uint32_t gm_tplf9q60in6m019_i[];
extern const gm_tmpl_piece gm_tplf9q60in6m019_p[];
extern const gm_spec *const gm_tplf9q60in6m019_s[];
extern const gm_tmpl gm_tplfeqb8rpdovoi;
extern const uint32_t gm_tplfeqb8rpdovoi_i[];
extern const gm_tmpl_piece gm_tplfeqb8rpdovoi_p[];
extern const gm_spec *const gm_tplfeqb8rpdovoi_s[];
extern const gm_tmpl_piece gm_tplff85tslj1ph5_p[];
extern const gm_spec *const gm_tplffkq5ue6h7rm_s[];
extern const uint32_t gm_tplfl8u4bjhlh1k_i[];
extern const gm_tmpl_piece gm_tplfl8u4bjhlh1k_p[];
extern const gm_tmpl_piece gm_tplfoosl93e8k5t_p[];
extern const gm_tmpl gm_tplfsmasr3tgalo;
extern const uint32_t gm_tplfsmasr3tgalo_i[];
extern const gm_tmpl_piece gm_tplfsmasr3tgalo_p[];
extern const gm_spec *const gm_tplfsmasr3tgalo_s[];
extern const gm_tmpl gm_tplft0gl34gb7ed;
extern const uint32_t gm_tplft0gl34gb7ed_i[];
extern const gm_tmpl_piece gm_tplft0gl34gb7ed_p[];
extern const gm_spec *const gm_tplft0gl34gb7ed_s[];
extern const gm_tmpl_piece gm_tplftg0h8omro11_p[];
extern const uint32_t gm_tplfuemip10iqt4_i[];
extern const gm_tmpl_piece gm_tplfvnhs8b2ssfd_p[];
extern const gm_tmpl gm_tplg05c24rh8peq;
extern const uint32_t gm_tplg05c24rh8peq_i[];
extern const gm_tmpl_piece gm_tplg05c24rh8peq_p[];
extern const gm_spec *const gm_tplg05c24rh8peq_s[];
extern const uint32_t gm_tplg0lh6vujmm6o_i[];
extern const uint32_t gm_tplg2qlrjk1sunc_i[];
extern const gm_tmpl_piece gm_tplg3ifbt1a32e1_p[];
extern const uint32_t gm_tplg575kk57c4i8_i[];
extern const gm_tmpl_piece gm_tplg7bh9jeid72i_p[];
extern const gm_spec *const gm_tplg7ocbg8djuig_s[];
extern const gm_tmpl gm_tplg9fiebfrg07k;
extern const uint32_t gm_tplg9fiebfrg07k_i[];
extern const gm_tmpl_piece gm_tplg9fiebfrg07k_p[];
extern const gm_spec *const gm_tplg9fiebfrg07k_s[];
extern const gm_tmpl_piece gm_tplgclcdp539fpt_p[];
extern const gm_tmpl_piece gm_tplge1jgdcvfbq1_p[];
extern const gm_tmpl gm_tplggs57b0p2or4;
extern const uint32_t gm_tplggs57b0p2or4_i[];
extern const gm_tmpl_piece gm_tplggs57b0p2or4_p[];
extern const gm_spec *const gm_tplggs57b0p2or4_s[];
extern const gm_tmpl gm_tplgja2nber62dc;
extern const uint32_t gm_tplgja2nber62dc_i[];
extern const gm_tmpl_piece gm_tplgja2nber62dc_p[];
extern const gm_spec *const gm_tplgja2nber62dc_s[];
extern const gm_tmpl gm_tplgjeridtvkml4;
extern const uint32_t gm_tplgjeridtvkml4_i[];
extern const gm_tmpl_piece gm_tplgjeridtvkml4_p[];
extern const gm_spec *const gm_tplgjeridtvkml4_s[];
extern const uint32_t gm_tplgniq1bprrgpo_i[];
extern const gm_tmpl_piece gm_tplgniq1bprrgpo_p[];
extern const uint32_t gm_tplgnp9u7qeb3h6_i[];
extern const gm_spec *const gm_tplgr8ep9alj0ph_s[];
extern const gm_tmpl gm_tplgs2l60s65hm3;
extern const uint32_t gm_tplgs2l60s65hm3_i[];
extern const gm_tmpl_piece gm_tplgs2l60s65hm3_p[];
extern const gm_spec *const gm_tplgs2l60s65hm3_s[];
extern const gm_spec *const gm_tplgursfbit7uc3_s[];
extern const gm_spec *const gm_tplh089prn6i5b5_s[];
extern const gm_tmpl gm_tplh5ff53j0j0d2;
extern const uint32_t gm_tplh5ff53j0j0d2_i[];
extern const gm_tmpl_piece gm_tplh5ff53j0j0d2_p[];
extern const gm_spec *const gm_tplh5ff53j0j0d2_s[];
extern const uint32_t gm_tplhcdgfv6kmmph_i[];
extern const gm_spec *const gm_tplhdb29uo8rm6j_s[];
extern const gm_spec *const gm_tplhdf2rggj8gn6_s[];
extern const gm_spec *const gm_tplhdl77lh496h8_s[];
extern const gm_spec *const gm_tplhkamq6lfutut_s[];
extern const gm_tmpl gm_tplho1kg74nlm64;
extern const uint32_t gm_tplho1kg74nlm64_i[];
extern const gm_tmpl_piece gm_tplho1kg74nlm64_p[];
extern const gm_spec *const gm_tplho1kg74nlm64_s[];
extern const uint32_t gm_tplhp4k6h527j3k_i[];
extern const uint32_t gm_tplhphg08jcb4qr_i[];
extern const gm_tmpl_piece gm_tplhr6emralh8q6_p[];
extern const gm_tmpl_piece gm_tplhv087vo2q53g_p[];
extern const gm_tmpl gm_tpli08vvf1bckj4;
extern const uint32_t gm_tpli08vvf1bckj4_i[];
extern const gm_tmpl_piece gm_tpli08vvf1bckj4_p[];
extern const gm_spec *const gm_tpli08vvf1bckj4_s[];
extern const gm_spec *const gm_tpli0tmonaamd45_s[];
extern const uint32_t gm_tpli3i5m2srtl1a_i[];
extern const gm_tmpl gm_tpli6589k90khul;
extern const uint32_t gm_tpli6589k90khul_i[];
extern const gm_tmpl_piece gm_tpli6589k90khul_p[];
extern const gm_spec *const gm_tpli6589k90khul_s[];
extern const gm_tmpl gm_tpli7ci7u4snr8b;
extern const uint32_t gm_tpli7ci7u4snr8b_i[];
extern const gm_tmpl_piece gm_tpli7ci7u4snr8b_p[];
extern const gm_spec *const gm_tpli7ci7u4snr8b_s[];
extern const gm_spec *const gm_tpli9foo8ib8qrk_s[];
extern const uint32_t gm_tplibfhnj0illo7_i[];
extern const gm_tmpl gm_tplicg84n3os024;
extern const uint32_t gm_tplicg84n3os024_i[];
extern const gm_tmpl_piece gm_tplicg84n3os024_p[];
extern const gm_spec *const gm_tplicg84n3os024_s[];
extern const uint32_t gm_tplicuqpjvsak60_i[];
extern const gm_tmpl gm_tplilne6f8eq90i;
extern const uint32_t gm_tplilne6f8eq90i_i[];
extern const gm_tmpl_piece gm_tplilne6f8eq90i_p[];
extern const gm_spec *const gm_tplilne6f8eq90i_s[];
extern const uint32_t gm_tplipqn9urt53l3_i[];
extern const gm_spec *const gm_tplipqn9urt53l3_s[];
extern const gm_tmpl_piece gm_tplirssmhh6k0ov_p[];
extern const uint32_t gm_tpliu52igp1lbt6_i[];
extern const gm_tmpl_piece gm_tpliu52igp1lbt6_p[];
extern const gm_tmpl gm_tplivckk5jvcluc;
extern const uint32_t gm_tplivckk5jvcluc_i[];
extern const gm_tmpl_piece gm_tplivckk5jvcluc_p[];
extern const gm_spec *const gm_tplivckk5jvcluc_s[];
extern const gm_tmpl gm_tplj0kco52pjdd3;
extern const uint32_t gm_tplj0kco52pjdd3_i[];
extern const gm_tmpl_piece gm_tplj0kco52pjdd3_p[];
extern const gm_spec *const gm_tplj0kco52pjdd3_s[];
extern const uint32_t gm_tplj59nljfnis09_i[];
extern const gm_tmpl gm_tplj5oj2b2mgc1e;
extern const uint32_t gm_tplj5oj2b2mgc1e_i[];
extern const gm_tmpl_piece gm_tplj5oj2b2mgc1e_p[];
extern const gm_spec *const gm_tplj5oj2b2mgc1e_s[];
extern const gm_tmpl_piece gm_tplj6bgc315nev3_p[];
extern const gm_tmpl gm_tplj6imuu9dopvn;
extern const uint32_t gm_tplj6imuu9dopvn_i[];
extern const gm_tmpl_piece gm_tplj6imuu9dopvn_p[];
extern const gm_spec *const gm_tplj6imuu9dopvn_s[];
extern const gm_tmpl_piece gm_tplj92mk62u70db_p[];
extern const gm_tmpl gm_tpljbco1er3agg5;
extern const uint32_t gm_tpljbco1er3agg5_i[];
extern const gm_tmpl_piece gm_tpljbco1er3agg5_p[];
extern const gm_spec *const gm_tpljbco1er3agg5_s[];
extern const gm_tmpl gm_tpljc7kqi31f4d2;
extern const uint32_t gm_tpljc7kqi31f4d2_i[];
extern const gm_tmpl_piece gm_tpljc7kqi31f4d2_p[];
extern const gm_spec *const gm_tpljc7kqi31f4d2_s[];
extern const gm_spec *const gm_tpljg9idve5dgca_s[];
extern const uint32_t gm_tpljlq7g92vhf83_i[];
extern const gm_spec *const gm_tpljlq7g92vhf83_s[];
extern const gm_spec *const gm_tpljm82793skdqj_s[];
extern const gm_spec *const gm_tpljs50k2mcuqeo_s[];
extern const gm_tmpl gm_tpljtosegjj37da;
extern const uint32_t gm_tpljtosegjj37da_i[];
extern const gm_tmpl_piece gm_tpljtosegjj37da_p[];
extern const gm_spec *const gm_tpljtosegjj37da_s[];
extern const gm_tmpl gm_tpljueetjft1ril;
extern const uint32_t gm_tpljueetjft1ril_i[];
extern const gm_tmpl_piece gm_tpljueetjft1ril_p[];
extern const gm_spec *const gm_tpljueetjft1ril_s[];
extern const uint32_t gm_tplk13976gpibvh_i[];
extern const gm_tmpl_piece gm_tplk1a5101vtct2_p[];
extern const gm_spec *const gm_tplk1bfcgi2onam_s[];
extern const uint32_t gm_tplk2nk1v0q7fq6_i[];
extern const gm_tmpl gm_tplk51k04l6756s;
extern const uint32_t gm_tplk51k04l6756s_i[];
extern const gm_tmpl_piece gm_tplk51k04l6756s_p[];
extern const gm_spec *const gm_tplk51k04l6756s_s[];
extern const gm_tmpl gm_tplk66j4h09rih6;
extern const uint32_t gm_tplk66j4h09rih6_i[];
extern const gm_tmpl_piece gm_tplk66j4h09rih6_p[];
extern const gm_spec *const gm_tplk66j4h09rih6_s[];
extern const uint32_t gm_tplk7hjamhd5jcl_i[];
extern const gm_tmpl gm_tplk9e7d0kkflr5;
extern const uint32_t gm_tplk9e7d0kkflr5_i[];
extern const gm_tmpl_piece gm_tplk9e7d0kkflr5_p[];
extern const gm_spec *const gm_tplk9e7d0kkflr5_s[];
extern const uint32_t gm_tplka8uag807gql_i[];
extern const gm_tmpl gm_tplkd07482m1uv1;
extern const uint32_t gm_tplkd07482m1uv1_i[];
extern const gm_tmpl_piece gm_tplkd07482m1uv1_p[];
extern const gm_spec *const gm_tplkd07482m1uv1_s[];
extern const gm_spec *const gm_tplkhlcq331nni9_s[];
extern const gm_spec *const gm_tplkp06s34ois53_s[];
extern const uint32_t gm_tplkqsnkpnsqknj_i[];
extern const gm_tmpl_piece gm_tplkqsnkpnsqknj_p[];
extern const uint32_t gm_tplkrvsk434n0j1_i[];
extern const gm_tmpl_piece gm_tplkrvsk434n0j1_p[];
extern const gm_tmpl_piece gm_tplksrq9kcn68vt_p[];
extern const gm_spec *const gm_tplkv0rjh54m5gn_s[];
extern const uint32_t gm_tpll1t63hmppo21_i[];
extern const gm_tmpl gm_tpll3bcqsckmobi;
extern const uint32_t gm_tpll3bcqsckmobi_i[];
extern const gm_tmpl_piece gm_tpll3bcqsckmobi_p[];
extern const gm_spec *const gm_tpll3bcqsckmobi_s[];
extern const gm_tmpl_piece gm_tpll4f2ihchoe9c_p[];
extern const uint32_t gm_tpll60ng9eo3ai8_i[];
extern const uint32_t gm_tpll9g0ell7ocpk_i[];
extern const gm_tmpl_piece gm_tpllcp8fo2sqc1r_p[];
extern const gm_tmpl_piece gm_tpllfgb42aufjqd_p[];
extern const gm_tmpl gm_tpllfhth9mee4q8;
extern const uint32_t gm_tpllfhth9mee4q8_i[];
extern const gm_tmpl_piece gm_tpllfhth9mee4q8_p[];
extern const gm_spec *const gm_tpllfhth9mee4q8_s[];
extern const gm_tmpl_piece gm_tpllg65m2i6jvjk_p[];
extern const gm_tmpl gm_tpllihoeldkkkhv;
extern const uint32_t gm_tpllihoeldkkkhv_i[];
extern const gm_tmpl_piece gm_tpllihoeldkkkhv_p[];
extern const gm_spec *const gm_tpllihoeldkkkhv_s[];
extern const gm_tmpl_piece gm_tpllij295ucsdin_p[];
extern const gm_tmpl gm_tplliui9i6kojq8;
extern const uint32_t gm_tplliui9i6kojq8_i[];
extern const gm_tmpl_piece gm_tplliui9i6kojq8_p[];
extern const gm_spec *const gm_tplliui9i6kojq8_s[];
extern const gm_tmpl gm_tpllm484u6fuiq3;
extern const uint32_t gm_tpllm484u6fuiq3_i[];
extern const gm_tmpl_piece gm_tpllm484u6fuiq3_p[];
extern const gm_spec *const gm_tpllm484u6fuiq3_s[];
extern const uint32_t gm_tpllni7ogbav7ln_i[];
extern const gm_tmpl_piece gm_tplloue1uueuiig_p[];
extern const uint32_t gm_tpllovel7a2ips1_i[];
extern const uint32_t gm_tpllqbinchipsao_i[];
extern const gm_tmpl_piece gm_tplm0bsttjtt8b0_p[];
extern const gm_tmpl gm_tplm3dvc32djhr7;
extern const uint32_t gm_tplm3dvc32djhr7_i[];
extern const gm_tmpl_piece gm_tplm3dvc32djhr7_p[];
extern const gm_spec *const gm_tplm3dvc32djhr7_s[];
extern const gm_tmpl_piece gm_tplm3r2aiholmt8_p[];
extern const uint32_t gm_tplm511o9lpn0tb_i[];
extern const gm_tmpl_piece gm_tplm61d8mlvmepm_p[];
extern const gm_tmpl gm_tplme3pul5hs3bf;
extern const uint32_t gm_tplme3pul5hs3bf_i[];
extern const gm_tmpl_piece gm_tplme3pul5hs3bf_p[];
extern const gm_spec *const gm_tplme3pul5hs3bf_s[];
extern const gm_tmpl_piece gm_tplmebto0o1gmln_p[];
extern const uint32_t gm_tplmj3d4h2pi7q3_i[];
extern const gm_spec *const gm_tplmjp2t6uo60tb_s[];
extern const gm_tmpl gm_tplmk3amvcsk2gu;
extern const uint32_t gm_tplmk3amvcsk2gu_i[];
extern const gm_tmpl_piece gm_tplmk3amvcsk2gu_p[];
extern const gm_spec *const gm_tplmk3amvcsk2gu_s[];
extern const uint32_t gm_tplmn77qas0g7s4_i[];
extern const gm_tmpl_piece gm_tplmo458jpb0n1e_p[];
extern const gm_tmpl_piece gm_tplmo7la5fccbum_p[];
extern const gm_tmpl gm_tplmsb1klg4n6ap;
extern const uint32_t gm_tplmsb1klg4n6ap_i[];
extern const gm_tmpl_piece gm_tplmsb1klg4n6ap_p[];
extern const gm_spec *const gm_tplmsb1klg4n6ap_s[];
extern const gm_spec *const gm_tplmsd0sfgf2v66_s[];
extern const gm_tmpl gm_tplmtbqa0nc7h18;
extern const uint32_t gm_tplmtbqa0nc7h18_i[];
extern const gm_tmpl_piece gm_tplmtbqa0nc7h18_p[];
extern const gm_spec *const gm_tplmtbqa0nc7h18_s[];
extern const gm_spec *const gm_tpln1v8trj6qtuv_s[];
extern const gm_tmpl_piece gm_tpln3pn1n1dh0up_p[];
extern const gm_tmpl_piece gm_tpln4k7ltoriuv9_p[];
extern const uint32_t gm_tpln54me92nbia5_i[];
extern const gm_spec *const gm_tpln54me92nbia5_s[];
extern const gm_tmpl gm_tpln8ctpo9hror7;
extern const uint32_t gm_tpln8ctpo9hror7_i[];
extern const gm_tmpl_piece gm_tpln8ctpo9hror7_p[];
extern const gm_spec *const gm_tpln8ctpo9hror7_s[];
extern const uint32_t gm_tpln8ual3f7nvfq_i[];
extern const gm_tmpl_piece gm_tplnc4en2s3t0da_p[];
extern const uint32_t gm_tplne0l0lciidvr_i[];
extern const gm_spec *const gm_tplne0l0lciidvr_s[];
extern const uint32_t gm_tplnevoink17fov_i[];
extern const gm_tmpl gm_tplnh359qrng71h;
extern const uint32_t gm_tplnh359qrng71h_i[];
extern const gm_tmpl_piece gm_tplnh359qrng71h_p[];
extern const gm_spec *const gm_tplnh359qrng71h_s[];
extern const gm_tmpl gm_tplnhago9qukj35;
extern const uint32_t gm_tplnhago9qukj35_i[];
extern const gm_tmpl_piece gm_tplnhago9qukj35_p[];
extern const gm_spec *const gm_tplnhago9qukj35_s[];
extern const uint32_t gm_tplni8hldscvkpt_i[];
extern const uint32_t gm_tplnm0o65j76qg0_i[];
extern const gm_spec *const gm_tplnokap11rv9jr_s[];
extern const gm_tmpl_piece gm_tplnr2qhie4t5ta_p[];
extern const uint32_t gm_tplo38nq02vgfo5_i[];
extern const gm_tmpl_piece gm_tplo4cs7gli8ts2_p[];
extern const uint32_t gm_tplo66949vs5pfo_i[];
extern const uint32_t gm_tplob0n62u6gqqu_i[];
extern const gm_tmpl gm_tploc41q7b5gurn;
extern const uint32_t gm_tploc41q7b5gurn_i[];
extern const gm_tmpl_piece gm_tploc41q7b5gurn_p[];
extern const gm_spec *const gm_tploc41q7b5gurn_s[];
extern const gm_tmpl_piece gm_tplod6iso1fh3co_p[];
extern const gm_tmpl gm_tplofbca76togmi;
extern const uint32_t gm_tplofbca76togmi_i[];
extern const gm_tmpl_piece gm_tplofbca76togmi_p[];
extern const gm_spec *const gm_tplofbca76togmi_s[];
extern const gm_tmpl gm_tplog5nd1gr7f5k;
extern const uint32_t gm_tplog5nd1gr7f5k_i[];
extern const gm_tmpl_piece gm_tplog5nd1gr7f5k_p[];
extern const gm_spec *const gm_tplog5nd1gr7f5k_s[];
extern const gm_tmpl gm_tploj0vopi0n43l;
extern const uint32_t gm_tploj0vopi0n43l_i[];
extern const gm_tmpl_piece gm_tploj0vopi0n43l_p[];
extern const gm_spec *const gm_tploj0vopi0n43l_s[];
extern const gm_spec *const gm_tplolonhuuitsj2_s[];
extern const uint32_t gm_tplolsc5tfmth66_i[];
extern const gm_spec *const gm_tplopnhfma5is23_s[];
extern const gm_tmpl_piece gm_tplotas2madniqp_p[];
extern const gm_tmpl gm_tploui9f30uh460;
extern const uint32_t gm_tploui9f30uh460_i[];
extern const gm_tmpl_piece gm_tploui9f30uh460_p[];
extern const gm_spec *const gm_tploui9f30uh460_s[];
extern const gm_spec *const gm_tplp21batijmilu_s[];
extern const gm_spec *const gm_tplp6jg18c6b0t9_s[];
extern const gm_tmpl gm_tplp7gdl2lerimh;
extern const uint32_t gm_tplp7gdl2lerimh_i[];
extern const gm_tmpl_piece gm_tplp7gdl2lerimh_p[];
extern const gm_spec *const gm_tplp7gdl2lerimh_s[];
extern const gm_spec *const gm_tplp7r8om0fn81o_s[];
extern const gm_spec *const gm_tplp98fsht4k706_s[];
extern const gm_tmpl gm_tplpa4i214gb17v;
extern const uint32_t gm_tplpa4i214gb17v_i[];
extern const gm_tmpl_piece gm_tplpa4i214gb17v_p[];
extern const gm_spec *const gm_tplpa4i214gb17v_s[];
extern const gm_spec *const gm_tplpaq33rl4cnb8_s[];
extern const gm_spec *const gm_tplpdqokb3gljs2_s[];
extern const uint32_t gm_tplpfavv7btb1m5_i[];
extern const gm_spec *const gm_tplpgeniqejbt43_s[];
extern const uint32_t gm_tplpkq4i4j83tmk_i[];
extern const gm_spec *const gm_tplpkq4i4j83tmk_s[];
extern const uint32_t gm_tplpl5slbegbu93_i[];
extern const gm_tmpl_piece gm_tplpl5slbegbu93_p[];
extern const uint32_t gm_tplpnk24geo6qd8_i[];
extern const gm_spec *const gm_tplpnk24geo6qd8_s[];
extern const gm_tmpl gm_tplpntqck8i8f5b;
extern const uint32_t gm_tplpntqck8i8f5b_i[];
extern const gm_tmpl_piece gm_tplpntqck8i8f5b_p[];
extern const gm_spec *const gm_tplpntqck8i8f5b_s[];
extern const gm_tmpl gm_tplpoe8f3eln4m2;
extern const uint32_t gm_tplpoe8f3eln4m2_i[];
extern const gm_tmpl_piece gm_tplpoe8f3eln4m2_p[];
extern const gm_spec *const gm_tplpoe8f3eln4m2_s[];
extern const gm_tmpl_piece gm_tplpqhpj0im1h7j_p[];
extern const gm_spec *const gm_tplptfb9kvaaidf_s[];
extern const gm_tmpl_piece gm_tplpv6nab1nov2l_p[];
extern const gm_spec *const gm_tplpvmvg9ce66cu_s[];
extern const gm_tmpl_piece gm_tplq0mvos8lisnf_p[];
extern const gm_tmpl_piece gm_tplq54tg5m6aueh_p[];
extern const gm_tmpl gm_tplq5m29vuvogu6;
extern const uint32_t gm_tplq5m29vuvogu6_i[];
extern const gm_tmpl_piece gm_tplq5m29vuvogu6_p[];
extern const gm_spec *const gm_tplq5m29vuvogu6_s[];
extern const gm_tmpl gm_tplqbbl1qig0e0s;
extern const uint32_t gm_tplqbbl1qig0e0s_i[];
extern const gm_tmpl_piece gm_tplqbbl1qig0e0s_p[];
extern const gm_spec *const gm_tplqbbl1qig0e0s_s[];
extern const gm_tmpl gm_tplqbm80mnhskta;
extern const uint32_t gm_tplqbm80mnhskta_i[];
extern const gm_tmpl_piece gm_tplqbm80mnhskta_p[];
extern const gm_spec *const gm_tplqbm80mnhskta_s[];
extern const gm_tmpl gm_tplqde06emotdbi;
extern const uint32_t gm_tplqde06emotdbi_i[];
extern const gm_tmpl_piece gm_tplqde06emotdbi_p[];
extern const gm_spec *const gm_tplqde06emotdbi_s[];
extern const gm_tmpl_piece gm_tplqf4sdp4e4jgr_p[];
extern const uint32_t gm_tplqg9a6t74ffg7_i[];
extern const gm_tmpl_piece gm_tplqhs9rq8p7che_p[];
extern const gm_tmpl gm_tplqj931pe0994k;
extern const uint32_t gm_tplqj931pe0994k_i[];
extern const gm_tmpl_piece gm_tplqj931pe0994k_p[];
extern const gm_spec *const gm_tplqj931pe0994k_s[];
extern const uint32_t gm_tplqjo10upi8bs6_i[];
extern const gm_tmpl gm_tplql7vfevun5ae;
extern const uint32_t gm_tplql7vfevun5ae_i[];
extern const gm_tmpl_piece gm_tplql7vfevun5ae_p[];
extern const gm_spec *const gm_tplql7vfevun5ae_s[];
extern const uint32_t gm_tplqn8qbim70q76_i[];
extern const uint32_t gm_tplqrbhvccemc9k_i[];
extern const gm_tmpl_piece gm_tplqstpsk3jkk1c_p[];
extern const gm_tmpl gm_tplqtueduh1r3n9;
extern const uint32_t gm_tplqtueduh1r3n9_i[];
extern const gm_tmpl_piece gm_tplqtueduh1r3n9_p[];
extern const gm_spec *const gm_tplqtueduh1r3n9_s[];
extern const gm_spec *const gm_tplr1l6j6lijfer_s[];
extern const gm_tmpl gm_tplr2tuff1mvdst;
extern const uint32_t gm_tplr2tuff1mvdst_i[];
extern const gm_tmpl_piece gm_tplr2tuff1mvdst_p[];
extern const gm_spec *const gm_tplr2tuff1mvdst_s[];
extern const gm_tmpl gm_tplr35nagqnpmad;
extern const uint32_t gm_tplr35nagqnpmad_i[];
extern const gm_tmpl_piece gm_tplr35nagqnpmad_p[];
extern const gm_spec *const gm_tplr35nagqnpmad_s[];
extern const gm_tmpl gm_tplr3ni3ai315ji;
extern const uint32_t gm_tplr3ni3ai315ji_i[];
extern const gm_tmpl_piece gm_tplr3ni3ai315ji_p[];
extern const gm_spec *const gm_tplr3ni3ai315ji_s[];
extern const uint32_t gm_tplr6gpvg4qprtn_i[];
extern const gm_tmpl_piece gm_tplr976guo57cat_p[];
extern const gm_spec *const gm_tplr976guo57cat_s[];
extern const gm_spec *const gm_tplre5cfbnr7ltv_s[];
extern const gm_tmpl gm_tplrfab517u4o97;
extern const uint32_t gm_tplrfab517u4o97_i[];
extern const gm_tmpl_piece gm_tplrfab517u4o97_p[];
extern const gm_spec *const gm_tplrfab517u4o97_s[];
extern const gm_spec *const gm_tplrggmhh3aoo5s_s[];
extern const gm_tmpl_piece gm_tplrgrenp48d2mr_p[];
extern const gm_spec *const gm_tplrk7ssmsj0nao_s[];
extern const uint32_t gm_tplrmoc4ag4eqrb_i[];
extern const gm_tmpl_piece gm_tplrp27aeu2njq5_p[];
extern const gm_spec *const gm_tplrp7ukmgscavj_s[];
extern const uint32_t gm_tplrpvalpqjvipe_i[];
extern const gm_tmpl_piece gm_tplrsj391bsgr1p_p[];
extern const gm_tmpl gm_tplrspdrqd1dpc8;
extern const uint32_t gm_tplrspdrqd1dpc8_i[];
extern const gm_tmpl_piece gm_tplrspdrqd1dpc8_p[];
extern const gm_spec *const gm_tplrspdrqd1dpc8_s[];
extern const gm_tmpl_piece gm_tplrtgv8em132rl_p[];
extern const gm_spec *const gm_tplruf3ms5lqgst_s[];
extern const gm_spec *const gm_tpls4bcac20qnq6_s[];
extern const uint32_t gm_tpls5bjfpqmr7e0_i[];
extern const gm_tmpl_piece gm_tpls5bjfpqmr7e0_p[];
extern const gm_spec *const gm_tpls5bjfpqmr7e0_s[];
extern const gm_tmpl gm_tpls6f1h1hgtqgb;
extern const uint32_t gm_tpls6f1h1hgtqgb_i[];
extern const gm_tmpl_piece gm_tpls6f1h1hgtqgb_p[];
extern const gm_spec *const gm_tpls6f1h1hgtqgb_s[];
extern const gm_tmpl_piece gm_tpls80s4u4ujepk_p[];
extern const uint32_t gm_tpls85ptecv5rkj_i[];
extern const gm_tmpl gm_tpls8octb03drbp;
extern const uint32_t gm_tpls8octb03drbp_i[];
extern const gm_tmpl_piece gm_tpls8octb03drbp_p[];
extern const gm_spec *const gm_tpls8octb03drbp_s[];
extern const uint32_t gm_tplsf6r3t44km8l_i[];
extern const gm_spec *const gm_tplsfvmvc84j85p_s[];
extern const gm_spec *const gm_tplsil8jb9ng0ao_s[];
extern const gm_tmpl gm_tplsium7cte609m;
extern const uint32_t gm_tplsium7cte609m_i[];
extern const gm_tmpl_piece gm_tplsium7cte609m_p[];
extern const gm_spec *const gm_tplsium7cte609m_s[];
extern const gm_tmpl_piece gm_tplsk9b8o9jgshf_p[];
extern const gm_tmpl gm_tplska2t1f86rr8;
extern const uint32_t gm_tplska2t1f86rr8_i[];
extern const gm_tmpl_piece gm_tplska2t1f86rr8_p[];
extern const gm_spec *const gm_tplska2t1f86rr8_s[];
extern const gm_tmpl_piece gm_tplslqhr3ac3ilc_p[];
extern const gm_tmpl_piece gm_tplsnrba0kus10a_p[];
extern const uint32_t gm_tplspgpn4qu6rd4_i[];
extern const uint32_t gm_tplsr04d24s66dg_i[];
extern const uint32_t gm_tplsrr43aau9tgs_i[];
extern const gm_tmpl gm_tplt0qsjg06adbb;
extern const uint32_t gm_tplt0qsjg06adbb_i[];
extern const gm_tmpl_piece gm_tplt0qsjg06adbb_p[];
extern const gm_spec *const gm_tplt0qsjg06adbb_s[];
extern const gm_tmpl_piece gm_tplt1si3io9mdpe_p[];
extern const gm_tmpl_piece gm_tplt3d4sltsd44m_p[];
extern const gm_tmpl_piece gm_tplt5ks894658kl_p[];
extern const gm_tmpl gm_tplt6nq68u4co32;
extern const uint32_t gm_tplt6nq68u4co32_i[];
extern const gm_tmpl_piece gm_tplt6nq68u4co32_p[];
extern const gm_spec *const gm_tplt6nq68u4co32_s[];
extern const gm_tmpl gm_tplthkeg7jngn6q;
extern const uint32_t gm_tplthkeg7jngn6q_i[];
extern const gm_tmpl_piece gm_tplthkeg7jngn6q_p[];
extern const gm_spec *const gm_tplthkeg7jngn6q_s[];
extern const gm_spec *const gm_tpltnu092iqmfdd_s[];
extern const gm_tmpl gm_tpltt9gd20e1v7c;
extern const uint32_t gm_tpltt9gd20e1v7c_i[];
extern const gm_tmpl_piece gm_tpltt9gd20e1v7c_p[];
extern const gm_spec *const gm_tpltt9gd20e1v7c_s[];
extern const uint32_t gm_tplu0n2ra1s30o8_i[];
extern const uint32_t gm_tplu2g08gg1kb39_i[];
extern const gm_tmpl gm_tplu2tisf3oaee8;
extern const uint32_t gm_tplu2tisf3oaee8_i[];
extern const gm_tmpl_piece gm_tplu2tisf3oaee8_p[];
extern const gm_spec *const gm_tplu2tisf3oaee8_s[];
extern const uint32_t gm_tplu3gnb6pu4f3h_i[];
extern const gm_tmpl_piece gm_tplu445e39mmi7b_p[];
extern const gm_spec *const gm_tplu445e39mmi7b_s[];
extern const gm_spec *const gm_tplu76evoc63de2_s[];
extern const gm_tmpl gm_tplu7gq2cm8aanh;
extern const uint32_t gm_tplu7gq2cm8aanh_i[];
extern const gm_tmpl_piece gm_tplu7gq2cm8aanh_p[];
extern const gm_spec *const gm_tplu7gq2cm8aanh_s[];
extern const uint32_t gm_tplua69gir871ue_i[];
extern const gm_tmpl_piece gm_tplubjng587610o_p[];
extern const gm_tmpl_piece gm_tplud75n1k6o39i_p[];
extern const gm_spec *const gm_tpludgprff7jihr_s[];
extern const gm_tmpl gm_tpluduaa40ad285;
extern const uint32_t gm_tpluduaa40ad285_i[];
extern const gm_tmpl_piece gm_tpluduaa40ad285_p[];
extern const gm_spec *const gm_tpluduaa40ad285_s[];
extern const uint32_t gm_tpluetglub2muf2_i[];
extern const gm_tmpl_piece gm_tpluetglub2muf2_p[];
extern const gm_spec *const gm_tpluetglub2muf2_s[];
extern const gm_tmpl_piece gm_tplugmq0iksatjg_p[];
extern const gm_spec *const gm_tpluh0hed6nj59d_s[];
extern const gm_spec *const gm_tplulq1qidn3nog_s[];
extern const gm_tmpl gm_tplumuahjb5m8m8;
extern const uint32_t gm_tplumuahjb5m8m8_i[];
extern const gm_tmpl_piece gm_tplumuahjb5m8m8_p[];
extern const gm_spec *const gm_tplumuahjb5m8m8_s[];
extern const uint32_t gm_tplupuvr4efpn1v_i[];
extern const gm_spec *const gm_tplutqqv99j7af9_s[];
extern const gm_tmpl gm_tpluue9jh13g9df;
extern const uint32_t gm_tpluue9jh13g9df_i[];
extern const gm_tmpl_piece gm_tpluue9jh13g9df_p[];
extern const gm_spec *const gm_tpluue9jh13g9df_s[];
extern const uint32_t gm_tpluuksm24afvp0_i[];
extern const gm_tmpl_piece gm_tpluuksm24afvp0_p[];
extern const gm_spec *const gm_tpluvp47iqcj4uv_s[];
extern const gm_tmpl gm_tplv28pi7i8vk84;
extern const uint32_t gm_tplv28pi7i8vk84_i[];
extern const gm_tmpl_piece gm_tplv28pi7i8vk84_p[];
extern const gm_spec *const gm_tplv28pi7i8vk84_s[];
extern const gm_spec *const gm_tplv2usruqglqv9_s[];
extern const gm_tmpl gm_tplv5b4msneucvg;
extern const uint32_t gm_tplv5b4msneucvg_i[];
extern const gm_tmpl_piece gm_tplv5b4msneucvg_p[];
extern const gm_spec *const gm_tplv5b4msneucvg_s[];
extern const gm_tmpl gm_tplv8s8fgl2lggu;
extern const uint32_t gm_tplv8s8fgl2lggu_i[];
extern const gm_tmpl_piece gm_tplv8s8fgl2lggu_p[];
extern const gm_spec *const gm_tplv8s8fgl2lggu_s[];
extern const gm_tmpl_piece gm_tplv9sqjp27m76e_p[];
extern const gm_tmpl_piece gm_tplvdf3kbq8rjbi_p[];
extern const gm_spec *const gm_tplvdft4iatcp17_s[];
extern const gm_spec *const gm_tplvdkp4jmav7jr_s[];
extern const gm_tmpl_piece gm_tplvf2bf6hftf4i_p[];
extern const uint32_t gm_tplvh6h6ohtn4gb_i[];
extern const gm_tmpl gm_tplvhp4k8a2f5k6;
extern const uint32_t gm_tplvhp4k8a2f5k6_i[];
extern const gm_tmpl_piece gm_tplvhp4k8a2f5k6_p[];
extern const gm_spec *const gm_tplvhp4k8a2f5k6_s[];
extern const gm_spec *const gm_tplvhqm2e81i4ob_s[];
extern const uint32_t gm_tplvi7pmohm1ihu_i[];
extern const gm_spec *const gm_tplvi7pmohm1ihu_s[];
extern const gm_spec *const gm_tplvk1pmcp9tr4p_s[];
extern const gm_spec *const gm_tplvkpfj3qq0aig_s[];
extern const gm_tmpl gm_tplvle6f1rmlmjh;
extern const uint32_t gm_tplvle6f1rmlmjh_i[];
extern const gm_tmpl_piece gm_tplvle6f1rmlmjh_p[];
extern const gm_spec *const gm_tplvle6f1rmlmjh_s[];
extern const gm_tmpl_piece gm_tplvm3qupt9dved_p[];
extern const gm_tmpl gm_tplvm52cg2hs7v4;
extern const uint32_t gm_tplvm52cg2hs7v4_i[];
extern const gm_tmpl_piece gm_tplvm52cg2hs7v4_p[];
extern const gm_spec *const gm_tplvm52cg2hs7v4_s[];
extern const gm_tmpl_piece gm_tplvm7e7lfhcheu_p[];
extern const gm_spec *const gm_tplvp8cbldhvmbl_s[];
extern const gm_spec *const gm_tplvq03d5skib28_s[];
extern const uint32_t gm_tplvs00lnqri3p8_i[];
extern const gm_tmpl_piece gm_tplvv610d042tt6_p[];
extern const gm_tmpl gm_tplvvtt1jk959m0;
extern const uint32_t gm_tplvvtt1jk959m0_i[];
extern const gm_tmpl_piece gm_tplvvtt1jk959m0_p[];
extern const gm_spec *const gm_tplvvtt1jk959m0_s[];
extern const gm_type gm_tya1ut6jr0fc;
extern const gm_variant gm_tya1ut6jr0fc_v[];
extern const gm_type gm_tyiiln09e647;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_5cm46k3(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_5cm46k3 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_unpack_into_kqij1d2 *)((&F.h)->up))->l10);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_src3s76fqo1a9jk, 102, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vnrhqrs(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_for_body_vnrhqrs F;
    uint32_t gm_l0; /* <item> */
    GM_STACK_CHECK_SHALLOW(&F, 20u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_chars_232hkk6 *)((&F.h)->up))->l1));
            uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
            if (o6) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 179, 25);
            uint64_t t7 = r5;
            GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_chars_232hkk6 *)((&F.h)->up))->l1), t7);
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 179, 5);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
const char gm_src7nelggmsos42[] = "compiler/interp/vm_slow.gm";
const char gm_src8kcterbt0p7b[] = "compiler/fmt/classify.gm";
const char gm_src9gqs06mvt4n2[] = "compiler/pkg/build.gm";
const char gm_srcct1tbdnc998u[] = "compiler/native/carry.gm";
const char gm_srce9tqfqu9u3el[] = "compiler/fmt/fmt.gm";
const char gm_srcfmofjj2ftrjd[] = "compiler/native/elf.gm";
const char gm_srcg0ns322676oc[] = "compiler/load/manifest.gm";
const char gm_srcgs96ai7rj93j[] = "compiler/main.gm";
const char gm_srclv0dcbbfhves[] = "compiler/sema/sema.gm";
const char gm_srcn91qpgtku7mc[] = "lib/std/json/number.gm";
const char gm_srcoj9bno4fi1q4[] = "compiler/pkg/sync.gm";
const char gm_srcp55ov14fpupk[] = "compiler/native/lower_fn.gm";
const char gm_srcq7hosdc1dcud[] = "compiler/lir/versions.gm";
const char gm_srcr1771cdvnoir[] = "compiler/eval/bytes.gm";
const gm_c3ie6k8k763_2_t gm_c3ie6k8k763_2[1] __attribute__((aligned(8))) = {{(const void *)(gm_cerr265i7p8), {0,0,0,0,0,0,0,0}}};
const gm_c3ie6k8k763_3_t gm_c3ie6k8k763_3[1] __attribute__((aligned(8))) = {{(const void *)(gm_c9bm5i9gvn3), {0,0,0,0,0,0,0,0}}};
const gm_c9r2ecm79o0_t gm_c9r2ecm79o0[1] __attribute__((aligned(8))) = {{(const void *)(gm_c29qcg1lg2c), {14,0,0,0,0,0,0,0}, (const void *)(gm_c5meimlb088), {15,0,0,0,0,0,0,0,232,240,0,0,192,255,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c0g9i7mhq15), {4,0,0,0,0,0,0,0,255,0,2,0,37,0,0,0,8,0,0,0,0,0,0,0,1,0,0,0,4,0,0,0}}};
const gm_caaestmq2sn_t gm_caaestmq2sn[1] __attribute__((aligned(8))) = {{(const void *)(gm_c308fdblksr), {0,0,0,0,0,0,0,0}}};
const gm_cfj1ctfn4pv_t gm_cfj1ctfn4pv[1] __attribute__((aligned(8))) = {{(const void *)(gm_c6fqpnlmjmc), {0,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_12_t gm_cgsmfcq937e_12[1] __attribute__((aligned(8))) = {{(const void *)(gm_csd5760s0js), {0,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_13_t gm_cgsmfcq937e_13[1] __attribute__((aligned(8))) = {{(const void *)(gm_cvsek5bei2k), {0,0,0,0,0,0,0,0}}};
const gm_cvbr727ua8q_t gm_cvbr727ua8q[1] __attribute__((aligned(8))) = {{(const void *)(gm_cu3s96qu8oe), {26,0,0,0,0,0,0,0}, (const void *)(gm_cs4v5do8evl), {30,0,0,0,0,0,0,0,0,0,248,31,0,255,0,0,0,0,0,0,0,255,0,0}, (const void *)(gm_cq65b0igde0), {8,0,0,0,0,0,0,0,8,0,1,9,62,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}}};
const gm_k06977915di_t gm_k06977915di[1] __attribute__((aligned(8))) = {{(const void *)(gm_shntnl6m6g3am), {26,0,0,0,0,0,0,0,178,0,0,0,20,0,0,0}, (const void *)(gm_s9qjpsba9cv0i), {9,0,0,0,0,0,0,0}}};
const gm_k2n0cj5ifch_t gm_k2n0cj5ifch[1] __attribute__((aligned(8))) = {{(const void *)(gm_s6unagr666v56), {21,0,0,0,0,0,0,0,38,2,0,0,12,0,0,0}, (const void *)(gm_s4jglh3q4fib8), {11,0,0,0,0,0,0,0}}};
const gm_k4oa5tli7ug_t gm_k4oa5tli7ug[1] __attribute__((aligned(8))) = {{(const void *)(gm_s234c3ipgrtdk), {22,0,0,0,0,0,0,0,46,0,0,0,17,0,0,0}, (const void *)(gm_s2fj4snnh0bu4), {8,0,0,0,0,0,0,0}}};
const gm_k57t2irdkrj_t gm_k57t2irdkrj[1] __attribute__((aligned(8))) = {{(const void *)(gm_sigoiei37ooh3), {23,0,0,0,0,0,0,0,105,0,0,0,13,0,0,0}, (const void *)(gm_sij5o3c83dah7), {10,0,0,0,0,0,0,0}}};
const gm_k60kttiupg4_t gm_k60kttiupg4[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,93,1,0,0,45,0,0,0}, (const void *)(gm_skvak5nkmd757), {4,0,0,0,0,0,0,0}}};
const gm_k6pllmcjbks_t gm_k6pllmcjbks[1] __attribute__((aligned(8))) = {{(const void *)(gm_s6hq50r4rk7e6), {25,0,0,0,0,0,0,0,177,0,0,0,5,0,0,0}, (const void *)(gm_s1rpc945q7l9o), {14,0,0,0,0,0,0,0}}};
const gm_k6vkm54km50_t gm_k6vkm54km50[1] __attribute__((aligned(8))) = {{(const void *)(gm_s86hrpo8kpcjh), {23,0,0,0,0,0,0,0,88,0,0,0,15,0,0,0}, (const void *)(gm_s5h56l0rhp6cl), {5,0,0,0,0,0,0,0}}};
const gm_k71qnu6prbf_t gm_k71qnu6prbf[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,27,1,0,0,21,0,0,0}, (const void *)(gm_sl1kcdemlk6n0), {9,0,0,0,0,0,0,0}}};
const gm_k7aumdknmqm_t gm_k7aumdknmqm[1] __attribute__((aligned(8))) = {{(const void *)(gm_sqp133sovb148), {24,0,0,0,0,0,0,0,81,0,0,0,5,0,0,0}, (const void *)(gm_sodg3e7aummvt), {7,0,0,0,0,0,0,0}}};
const gm_ka6u7hpu5ji_t gm_ka6u7hpu5ji[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,198,1,0,0,13,0,0,0}, (const void *)(gm_sr5dv5eplgm5r), {12,0,0,0,0,0,0,0}}};
const gm_kaevl4qtmpo_t gm_kaevl4qtmpo[1] __attribute__((aligned(8))) = {{(const void *)(gm_s3dhhc4laniae), {21,0,0,0,0,0,0,0,12,2,0,0,52,0,0,0}, (const void *)(gm_s6fmmm148r6o3), {11,0,0,0,0,0,0,0}}};
const gm_kaq1upjb59s_t gm_kaq1upjb59s[1] __attribute__((aligned(8))) = {{(const void *)(gm_sq7ohh8h77bn7), {25,0,0,0,0,0,0,0,65,1,0,0,36,0,0,0}, (const void *)(gm_scsl23nf1o7fu), {12,0,0,0,0,0,0,0}}};
const gm_kc9i2iibg0t_t gm_kc9i2iibg0t[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbg7brok07hu6), {25,0,0,0,0,0,0,0,111,0,0,0,13,0,0,0}, (const void *)(gm_sm9hf3bpi6vju), {7,0,0,0,0,0,0,0}}};
const gm_kcdjms9bs32_t gm_kcdjms9bs32[1] __attribute__((aligned(8))) = {{(const void *)(gm_sq7ohh8h77bn7), {25,0,0,0,0,0,0,0,170,0,0,0,9,0,0,0}, (const void *)(gm_sifqqc9n3eem2), {5,0,0,0,0,0,0,0}}};
const gm_kesain3eeec_t gm_kesain3eeec[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,145,0,0,0,13,0,0,0}, (const void *)(gm_sq2e6tj3vu7de), {9,0,0,0,0,0,0,0}}};
const gm_kf6h6jcfo44_t gm_kf6h6jcfo44[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp55ov14fpupk), {27,0,0,0,0,0,0,0,11,4,0,0,15,0,0,0}, (const void *)(gm_slh8704bfprt7), {6,0,0,0,0,0,0,0}}};
const gm_kh2k139ai52_t gm_kh2k139ai52[1] __attribute__((aligned(8))) = {{(const void *)(gm_skdgk7g9hikg0), {24,0,0,0,0,0,0,0,248,0,0,0,14,0,0,0}, (const void *)(gm_s2buj1uhvd9a3), {11,0,0,0,0,0,0,0}}};
const gm_khbu9dcboq1_t gm_khbu9dcboq1[1] __attribute__((aligned(8))) = {{(const void *)(gm_ssffver18si54), {24,0,0,0,0,0,0,0,168,3,0,0,16,0,0,0}, (const void *)(gm_spg6s3e4lci26), {9,0,0,0,0,0,0,0}}};
const gm_khk26estnmu_t gm_khk26estnmu[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp0l171g2m7ho), {24,0,0,0,0,0,0,0,221,0,0,0,33,0,0,0}, (const void *)(gm_sufbh0g4mbom0), {10,0,0,0,0,0,0,0}}};
const gm_khnm18m951f_t gm_khnm18m951f[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,221,0,0,0,19,0,0,0}, (const void *)(gm_s38tls6kgrac3), {18,0,0,0,0,0,0,0}}};
const gm_kmt7dqg1l88_t gm_kmt7dqg1l88[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,181,1,0,0,11,0,0,0}, (const void *)(gm_sr5dv5eplgm5r), {12,0,0,0,0,0,0,0}}};
const gm_knejk1n4p5s_t gm_knejk1n4p5s[1] __attribute__((aligned(8))) = {{(const void *)(gm_s361hl447ggcv), {19,0,0,0,0,0,0,0,184,0,0,0,53,0,0,0}, (const void *)(gm_ss8c96h4bt3ai), {7,0,0,0,0,0,0,0}}};
const gm_kosnoascdlb_t gm_kosnoascdlb[1] __attribute__((aligned(8))) = {{(const void *)(gm_sod98slk3vnra), {19,0,0,0,0,0,0,0,75,1,0,0,83,0,0,0}, (const void *)(gm_ssj49pp1637ia), {6,0,0,0,0,0,0,0}}};
const gm_kp5lqoktmce_t gm_kp5lqoktmce[1] __attribute__((aligned(8))) = {{(const void *)(gm_soa5tg48qb85s), {21,0,0,0,0,0,0,0,128,0,0,0,13,0,0,0}, (const void *)(gm_s0m44b6hv2j67), {9,0,0,0,0,0,0,0}}};
const gm_kq7lhmpit04_t gm_kq7lhmpit04[1] __attribute__((aligned(8))) = {{(const void *)(gm_sa7ftmqbpnt8o), {27,0,0,0,0,0,0,0,229,0,0,0,13,0,0,0}, (const void *)(gm_soktigc8rku2m), {7,0,0,0,0,0,0,0}}};
const gm_ksapcmqujqi_t gm_ksapcmqujqi[1] __attribute__((aligned(8))) = {{(const void *)(gm_sg0ns322676oc), {25,0,0,0,0,0,0,0,198,0,0,0,10,0,0,0}, (const void *)(gm_s211k6darac91), {9,0,0,0,0,0,0,0}}};
const gm_kslsh94l2c8_t gm_kslsh94l2c8[1] __attribute__((aligned(8))) = {{(const void *)(gm_st8vis9r8b4d9), {30,0,0,0,0,0,0,0,109,0,0,0,18,0,0,0}, (const void *)(gm_se10vcm09an0u), {6,0,0,0,0,0,0,0}}};
const gm_ku7df815omm_t gm_ku7df815omm[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp33bek143l58), {22,0,0,0,0,0,0,0,223,2,0,0,24,0,0,0}, (const void *)(gm_s1livc5021kui), {8,0,0,0,0,0,0,0}}};
const gm_kuohpul0pc6_t gm_kuohpul0pc6[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbq9k9kvdokbf), {19,0,0,0,0,0,0,0,215,0,0,0,12,0,0,0}, (const void *)(gm_s9n4tbq7h0urc), {11,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl05osb04qe3ad_s[] = {NULL};
const gm_spec *const gm_tpl0aluqdlmv333_s[] = {NULL, NULL};
const gm_spec *const gm_tpl0cgce8migcnp_s[] = {NULL};
const gm_spec *const gm_tpl0gp8c85b2lf5_s[] = {NULL};
const gm_spec *const gm_tpl0i3m534oiqrt_s[] = {NULL, NULL};
const gm_spec *const gm_tpl0j5i33et5u62_s[] = {NULL};
const gm_spec *const gm_tpl0rhldcdavmcg_s[] = {NULL, NULL};
const gm_spec *const gm_tpl1trglbf33oss_s[] = {NULL};
const gm_spec *const gm_tpl23tf2r4e24qa_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl2aca96qot4p8_s[] = {NULL};
const gm_spec *const gm_tpl2elhnsa5eket_s[] = {NULL};
const gm_spec *const gm_tpl2fb8qlpeqlet_s[] = {NULL, NULL};
const gm_spec *const gm_tpl2fcbm03ka11j_s[] = {NULL, NULL};
const gm_spec *const gm_tpl2fh423sp4pd0_s[] = {NULL};
const gm_spec *const gm_tpl2s7fpgand9gc_s[] = {NULL};
const gm_spec *const gm_tpl328oas8hh4jg_s[] = {NULL, NULL};
const gm_spec *const gm_tpl36bd3ievounm_s[] = {NULL};
const gm_spec *const gm_tpl3c9lssf4k186_s[] = {NULL};
const gm_spec *const gm_tpl3kt8q9c3ih5v_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl3pvc6fn0aqps_s[] = {NULL};
const gm_spec *const gm_tpl3skngiao4gkl_s[] = {NULL};
const gm_spec *const gm_tpl409di1gnsfit_s[] = {NULL, NULL};
const gm_spec *const gm_tpl40ginmgcje1r_s[] = {NULL, NULL};
const gm_spec *const gm_tpl44b660pgg1c8_s[] = {NULL, NULL};
const gm_spec *const gm_tpl46u099ch4aa2_s[] = {NULL};
const gm_spec *const gm_tpl4bj6lgqq92ev_s[] = {NULL, NULL};
const gm_spec *const gm_tpl4t11fkqh738f_s[] = {NULL, NULL};
const gm_spec *const gm_tpl578lpoev0s9s_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl5j4ccpkfjf0e_s[] = {NULL};
const gm_spec *const gm_tpl61lhai9t1j0r_s[] = {NULL};
const gm_spec *const gm_tpl6lpvgmmqlalm_s[] = {NULL};
const gm_spec *const gm_tpl6m9kug8eghlg_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl6uesap599qjt_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl70tkged35ahl_s[] = {NULL, NULL};
const gm_spec *const gm_tpl74rusad95v1v_s[] = {NULL};
const gm_spec *const gm_tpl77gpruiccsl2_s[] = {NULL};
const gm_spec *const gm_tpl7ccc6t8gfo85_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl7e5tr64a0u6e_s[] = {NULL};
const gm_spec *const gm_tpl7gc0eivell79_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl7kmb2inm0gau_s[] = {NULL};
const gm_spec *const gm_tpl7oj2vfshts60_s[] = {NULL};
const gm_spec *const gm_tpl81uel28fst2a_s[] = {NULL, NULL};
const gm_spec *const gm_tpl83rrg6kuoi28_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl86cip41cbf58_s[] = {NULL};
const gm_spec *const gm_tpl8mdj3nc4lpjv_s[] = {NULL};
const gm_spec *const gm_tpl91a2oiuc6ot7_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl953juq2iaklp_s[] = {NULL, NULL};
const gm_spec *const gm_tpl955dep3t38r6_s[] = {NULL};
const gm_spec *const gm_tpl96b8aktnf8jh_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl9aakii48cq8t_s[] = {NULL, NULL};
const gm_spec *const gm_tpl9h9af6kus46t_s[] = {NULL, NULL};
const gm_spec *const gm_tpl9sifsarv7t06_s[] = {NULL};
const gm_spec *const gm_tpla4cngvjmhtfi_s[] = {NULL};
const gm_spec *const gm_tplabkhlaogn35v_s[] = {NULL};
const gm_spec *const gm_tplamm5t71udd8k_s[] = {NULL, NULL};
const gm_spec *const gm_tplaqps986okebj_s[] = {NULL, NULL};
const gm_spec *const gm_tplau4cbc1piuvn_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplbbb2359ajcoh_s[] = {NULL};
const gm_spec *const gm_tplblsk2k5t46dn_s[] = {NULL};
const gm_spec *const gm_tplbmf4neusqbo5_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplbppmjhpd8ol0_s[] = {NULL};
const gm_spec *const gm_tplbsca6gthghjf_s[] = {NULL};
const gm_spec *const gm_tplck20jih4okbk_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplcum50jbi7oqd_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplcvnbkkkji94u_s[] = {NULL, NULL};
const gm_spec *const gm_tpld5inhq0v5s9r_s[] = {NULL, NULL};
const gm_spec *const gm_tpldofkl5m8hqug_s[] = {NULL};
const gm_spec *const gm_tple031upaoq7p6_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tple23ed5kepfqi_s[] = {NULL};
const gm_spec *const gm_tple7ukme0qchh6_s[] = {&(gm_spec){32, 0, 0, 1, 0, 1, 0u, -1}};
const gm_spec *const gm_tplee1qkrn1cq16_s[] = {NULL, NULL};
const gm_spec *const gm_tplenfl394nrin3_s[] = {NULL, NULL};
const gm_spec *const gm_tplf27d39e1vcer_s[] = {NULL, NULL};
const gm_spec *const gm_tplffkq5ue6h7rm_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplg7ocbg8djuig_s[] = {NULL};
const gm_spec *const gm_tplgr8ep9alj0ph_s[] = {NULL, NULL};
const gm_spec *const gm_tplgursfbit7uc3_s[] = {NULL, NULL};
const gm_spec *const gm_tplh089prn6i5b5_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplhdb29uo8rm6j_s[] = {NULL, NULL};
const gm_spec *const gm_tplhdf2rggj8gn6_s[] = {NULL, NULL};
const gm_spec *const gm_tplhdl77lh496h8_s[] = {NULL};
const gm_spec *const gm_tplhkamq6lfutut_s[] = {NULL};
const gm_spec *const gm_tpli0tmonaamd45_s[] = {NULL};
const gm_spec *const gm_tpli9foo8ib8qrk_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplipqn9urt53l3_s[] = {NULL};
const gm_spec *const gm_tpljg9idve5dgca_s[] = {NULL, NULL};
const gm_spec *const gm_tpljlq7g92vhf83_s[] = {NULL, NULL};
const gm_spec *const gm_tpljm82793skdqj_s[] = {NULL, NULL};
const gm_spec *const gm_tpljs50k2mcuqeo_s[] = {NULL, NULL};
const gm_spec *const gm_tplk1bfcgi2onam_s[] = {NULL};
const gm_spec *const gm_tplk51k04l6756s_s[] = {NULL};
const gm_spec *const gm_tplkhlcq331nni9_s[] = {NULL, NULL};
const gm_spec *const gm_tplkp06s34ois53_s[] = {NULL, NULL};
const gm_spec *const gm_tplkv0rjh54m5gn_s[] = {NULL};
const gm_spec *const gm_tplmjp2t6uo60tb_s[] = {NULL, NULL};
const gm_spec *const gm_tplmsd0sfgf2v66_s[] = {NULL, NULL};
const gm_spec *const gm_tpln1v8trj6qtuv_s[] = {NULL, NULL};
const gm_spec *const gm_tpln54me92nbia5_s[] = {NULL};
const gm_spec *const gm_tplne0l0lciidvr_s[] = {NULL, NULL};
const gm_spec *const gm_tplnokap11rv9jr_s[] = {NULL};
const gm_spec *const gm_tplolonhuuitsj2_s[] = {NULL};
const gm_spec *const gm_tplopnhfma5is23_s[] = {NULL, NULL};
const gm_spec *const gm_tplp21batijmilu_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplp6jg18c6b0t9_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplp7r8om0fn81o_s[] = {NULL};
const gm_spec *const gm_tplp98fsht4k706_s[] = {NULL};
const gm_spec *const gm_tplpaq33rl4cnb8_s[] = {NULL, NULL};
const gm_spec *const gm_tplpdqokb3gljs2_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplpgeniqejbt43_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplpkq4i4j83tmk_s[] = {NULL};
const gm_spec *const gm_tplpnk24geo6qd8_s[] = {NULL, NULL};
const gm_spec *const gm_tplptfb9kvaaidf_s[] = {NULL, NULL};
const gm_spec *const gm_tplpvmvg9ce66cu_s[] = {NULL};
const gm_spec *const gm_tplr1l6j6lijfer_s[] = {NULL, NULL};
const gm_spec *const gm_tplr3ni3ai315ji_s[] = {NULL};
const gm_spec *const gm_tplr976guo57cat_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplre5cfbnr7ltv_s[] = {NULL, NULL};
const gm_spec *const gm_tplrggmhh3aoo5s_s[] = {NULL, NULL};
const gm_spec *const gm_tplrk7ssmsj0nao_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplrp7ukmgscavj_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplruf3ms5lqgst_s[] = {NULL};
const gm_spec *const gm_tpls4bcac20qnq6_s[] = {NULL};
const gm_spec *const gm_tpls5bjfpqmr7e0_s[] = {NULL};
const gm_spec *const gm_tplsfvmvc84j85p_s[] = {NULL, NULL};
const gm_spec *const gm_tplsil8jb9ng0ao_s[] = {NULL};
const gm_spec *const gm_tpltnu092iqmfdd_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplu2tisf3oaee8_s[] = {NULL};
const gm_spec *const gm_tplu445e39mmi7b_s[] = {NULL};
const gm_spec *const gm_tplu76evoc63de2_s[] = {NULL, NULL};
const gm_spec *const gm_tpludgprff7jihr_s[] = {NULL};
const gm_spec *const gm_tpluetglub2muf2_s[] = {NULL};
const gm_spec *const gm_tpluh0hed6nj59d_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplulq1qidn3nog_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplutqqv99j7af9_s[] = {NULL, NULL};
const gm_spec *const gm_tpluvp47iqcj4uv_s[] = {NULL};
const gm_spec *const gm_tplv2usruqglqv9_s[] = {NULL, NULL};
const gm_spec *const gm_tplvdft4iatcp17_s[] = {NULL};
const gm_spec *const gm_tplvdkp4jmav7jr_s[] = {NULL, NULL};
const gm_spec *const gm_tplvhqm2e81i4ob_s[] = {NULL};
const gm_spec *const gm_tplvi7pmohm1ihu_s[] = {NULL};
const gm_spec *const gm_tplvk1pmcp9tr4p_s[] = {NULL};
const gm_spec *const gm_tplvkpfj3qq0aig_s[] = {NULL};
const gm_spec *const gm_tplvp8cbldhvmbl_s[] = {NULL, NULL};
const gm_spec *const gm_tplvq03d5skib28_s[] = {NULL};
const gm_tmpl gm_tpl051t251mssfu = {1u, gm_tpl051t251mssfu_p, gm_tpl051t251mssfu_i, gm_tpl051t251mssfu_s};
const gm_tmpl gm_tpl083ga8282tol = {3u, gm_tpl083ga8282tol_p, gm_tpl083ga8282tol_i, gm_tpl083ga8282tol_s};
const gm_tmpl gm_tpl0e4rd6ag9tqa = {3u, gm_tpl0e4rd6ag9tqa_p, gm_tpl0e4rd6ag9tqa_i, gm_tpl0e4rd6ag9tqa_s};
const gm_tmpl gm_tpl0ej2jrvho6u0 = {1u, gm_tpl0ej2jrvho6u0_p, gm_tpl0ej2jrvho6u0_i, gm_tpl0ej2jrvho6u0_s};
const gm_tmpl gm_tpl0epjr4745p10 = {6u, gm_tpl0epjr4745p10_p, gm_tpl0epjr4745p10_i, gm_tpl0epjr4745p10_s};
const gm_tmpl gm_tpl0jqr8rur2t1a = {1u, gm_tpl0jqr8rur2t1a_p, gm_tpl0jqr8rur2t1a_i, gm_tpl0jqr8rur2t1a_s};
const gm_tmpl gm_tpl0uott3s3afvp = {5u, gm_tpl0uott3s3afvp_p, gm_tpl0uott3s3afvp_i, gm_tpl0uott3s3afvp_s};
const gm_tmpl gm_tpl1a3usdkusvtq = {2u, gm_tpl1a3usdkusvtq_p, gm_tpl1a3usdkusvtq_i, gm_tpl1a3usdkusvtq_s};
const gm_tmpl gm_tpl1c0b1s109fa4 = {2u, gm_tpl1c0b1s109fa4_p, gm_tpl1c0b1s109fa4_i, gm_tpl1c0b1s109fa4_s};
const gm_tmpl gm_tpl1q6o13b940dg = {1u, gm_tpl1q6o13b940dg_p, gm_tpl1q6o13b940dg_i, gm_tpl1q6o13b940dg_s};
const gm_tmpl gm_tpl20t94jlvdndv = {1u, gm_tpl20t94jlvdndv_p, gm_tpl20t94jlvdndv_i, gm_tpl20t94jlvdndv_s};
const gm_tmpl gm_tpl21i1s6vvb3m4 = {1u, gm_tpl21i1s6vvb3m4_p, gm_tpl21i1s6vvb3m4_i, gm_tpl21i1s6vvb3m4_s};
const gm_tmpl gm_tpl2fh423sp4pd0 = {1u, gm_tpl2fh423sp4pd0_p, gm_tpl2fh423sp4pd0_i, gm_tpl2fh423sp4pd0_s};
const gm_tmpl gm_tpl2kgmgv2ueqo4 = {2u, gm_tpl2kgmgv2ueqo4_p, gm_tpl2kgmgv2ueqo4_i, gm_tpl2kgmgv2ueqo4_s};
const gm_tmpl gm_tpl2mc2g7rvq97h = {1u, gm_tpl2mc2g7rvq97h_p, gm_tpl2mc2g7rvq97h_i, gm_tpl2mc2g7rvq97h_s};
const gm_tmpl gm_tpl3052vn0bjbcl = {2u, gm_tpl3052vn0bjbcl_p, gm_tpl3052vn0bjbcl_i, gm_tpl3052vn0bjbcl_s};
const gm_tmpl gm_tpl3c9lssf4k186 = {1u, gm_tpl3c9lssf4k186_p, gm_tpl3c9lssf4k186_i, gm_tpl3c9lssf4k186_s};
const gm_tmpl gm_tpl3dghmndqn708 = {1u, gm_tpl3dghmndqn708_p, gm_tpl3dghmndqn708_i, gm_tpl3dghmndqn708_s};
const gm_tmpl gm_tpl3l3u367o9nte = {1u, gm_tpl3l3u367o9nte_p, gm_tpl3l3u367o9nte_i, gm_tpl3l3u367o9nte_s};
const gm_tmpl gm_tpl3sv6aqbksrr5 = {1u, gm_tpl3sv6aqbksrr5_p, gm_tpl3sv6aqbksrr5_i, gm_tpl3sv6aqbksrr5_s};
const gm_tmpl gm_tpl4g1h0tr3apfi = {1u, gm_tpl4g1h0tr3apfi_p, gm_tpl4g1h0tr3apfi_i, gm_tpl4g1h0tr3apfi_s};
const gm_tmpl gm_tpl4lt7abhi3ej4 = {1u, gm_tpl4lt7abhi3ej4_p, gm_tpl4lt7abhi3ej4_i, gm_tpl4lt7abhi3ej4_s};
const gm_tmpl gm_tpl4mruu7fp92bn = {2u, gm_tpl4mruu7fp92bn_p, gm_tpl4mruu7fp92bn_i, gm_tpl4mruu7fp92bn_s};
const gm_tmpl gm_tpl4n3cnfr6vo96 = {1u, gm_tpl4n3cnfr6vo96_p, gm_tpl4n3cnfr6vo96_i, gm_tpl4n3cnfr6vo96_s};
const gm_tmpl gm_tpl578lpoev0s9s = {7u, gm_tpl578lpoev0s9s_p, gm_tpl578lpoev0s9s_i, gm_tpl578lpoev0s9s_s};
const gm_tmpl gm_tpl586jbfqm7ens = {1u, gm_tpl586jbfqm7ens_p, gm_tpl586jbfqm7ens_i, gm_tpl586jbfqm7ens_s};
const gm_tmpl gm_tpl5fsj55qp5br4 = {9u, gm_tpl5fsj55qp5br4_p, gm_tpl5fsj55qp5br4_i, gm_tpl5fsj55qp5br4_s};
const gm_tmpl gm_tpl5i8vi7ph4hfi = {2u, gm_tpl5i8vi7ph4hfi_p, gm_tpl5i8vi7ph4hfi_i, gm_tpl5i8vi7ph4hfi_s};
const gm_tmpl gm_tpl5m2t8us2v800 = {2u, gm_tpl5m2t8us2v800_p, gm_tpl5m2t8us2v800_i, gm_tpl5m2t8us2v800_s};
const gm_tmpl gm_tpl5n5ddjmjlhjb = {4u, gm_tpl5n5ddjmjlhjb_p, gm_tpl5n5ddjmjlhjb_i, gm_tpl5n5ddjmjlhjb_s};
const gm_tmpl gm_tpl5pcqlvivvo1s = {3u, gm_tpl5pcqlvivvo1s_p, gm_tpl5pcqlvivvo1s_i, gm_tpl5pcqlvivvo1s_s};
const gm_tmpl gm_tpl6m8ee83kb2vt = {2u, gm_tpl6m8ee83kb2vt_p, gm_tpl6m8ee83kb2vt_i, gm_tpl6m8ee83kb2vt_s};
const gm_tmpl gm_tpl6pt2e51nqbtc = {1u, gm_tpl6pt2e51nqbtc_p, gm_tpl6pt2e51nqbtc_i, gm_tpl6pt2e51nqbtc_s};
const gm_tmpl gm_tpl6q4b2p6tude6 = {1u, gm_tpl6q4b2p6tude6_p, gm_tpl6q4b2p6tude6_i, gm_tpl6q4b2p6tude6_s};
const gm_tmpl gm_tpl6salfcvi63n2 = {2u, gm_tpl6salfcvi63n2_p, gm_tpl6salfcvi63n2_i, gm_tpl6salfcvi63n2_s};
const gm_tmpl gm_tpl6skdtj6qlkmd = {1u, gm_tpl6skdtj6qlkmd_p, gm_tpl6skdtj6qlkmd_i, gm_tpl6skdtj6qlkmd_s};
const gm_tmpl gm_tpl6tnfk0d9dl8e = {1u, gm_tpl6tnfk0d9dl8e_p, gm_tpl6tnfk0d9dl8e_i, gm_tpl6tnfk0d9dl8e_s};
const gm_tmpl gm_tpl6uesap599qjt = {3u, gm_tpl6uesap599qjt_p, gm_tpl6uesap599qjt_i, gm_tpl6uesap599qjt_s};
const gm_tmpl gm_tpl77hog51tnj6o = {1u, gm_tpl77hog51tnj6o_p, gm_tpl77hog51tnj6o_i, gm_tpl77hog51tnj6o_s};
const gm_tmpl gm_tpl7m3t7r6fqpf7 = {1u, gm_tpl7m3t7r6fqpf7_p, gm_tpl7m3t7r6fqpf7_i, gm_tpl7m3t7r6fqpf7_s};
const gm_tmpl gm_tpl7meurf74nbc1 = {1u, gm_tpl7meurf74nbc1_p, gm_tpl7meurf74nbc1_i, gm_tpl7meurf74nbc1_s};
const gm_tmpl gm_tpl81uel28fst2a = {2u, gm_tpl81uel28fst2a_p, gm_tpl81uel28fst2a_i, gm_tpl81uel28fst2a_s};
const gm_tmpl gm_tpl84r77qupuujj = {1u, gm_tpl84r77qupuujj_p, gm_tpl84r77qupuujj_i, gm_tpl84r77qupuujj_s};
const gm_tmpl gm_tpl8gj5o7rmo2fl = {4u, gm_tpl8gj5o7rmo2fl_p, gm_tpl8gj5o7rmo2fl_i, gm_tpl8gj5o7rmo2fl_s};
const gm_tmpl gm_tpl8lt5kipnmd64 = {3u, gm_tpl8lt5kipnmd64_p, gm_tpl8lt5kipnmd64_i, gm_tpl8lt5kipnmd64_s};
const gm_tmpl gm_tpl8ptl55ago227 = {1u, gm_tpl8ptl55ago227_p, gm_tpl8ptl55ago227_i, gm_tpl8ptl55ago227_s};
const gm_tmpl gm_tpl8pvdc7qbgge6 = {1u, gm_tpl8pvdc7qbgge6_p, gm_tpl8pvdc7qbgge6_i, gm_tpl8pvdc7qbgge6_s};
const gm_tmpl gm_tpl9crsc58mdf1n = {3u, gm_tpl9crsc58mdf1n_p, gm_tpl9crsc58mdf1n_i, gm_tpl9crsc58mdf1n_s};
const gm_tmpl gm_tpl9j9ok1j4nn18 = {2u, gm_tpl9j9ok1j4nn18_p, gm_tpl9j9ok1j4nn18_i, gm_tpl9j9ok1j4nn18_s};
const gm_tmpl gm_tpl9ladvghiqr2c = {5u, gm_tpl9ladvghiqr2c_p, gm_tpl9ladvghiqr2c_i, gm_tpl9ladvghiqr2c_s};
const gm_tmpl gm_tpl9qchhbq9qlbm = {2u, gm_tpl9qchhbq9qlbm_p, gm_tpl9qchhbq9qlbm_i, gm_tpl9qchhbq9qlbm_s};
const gm_tmpl gm_tpl9qg0hlqqke7e = {1u, gm_tpl9qg0hlqqke7e_p, gm_tpl9qg0hlqqke7e_i, gm_tpl9qg0hlqqke7e_s};
const gm_tmpl gm_tpl9sh9d989om94 = {1u, gm_tpl9sh9d989om94_p, gm_tpl9sh9d989om94_i, gm_tpl9sh9d989om94_s};
const gm_tmpl gm_tpla1i8rr6vfju7 = {1u, gm_tpla1i8rr6vfju7_p, gm_tpla1i8rr6vfju7_i, gm_tpla1i8rr6vfju7_s};
const gm_tmpl gm_tpla93ou7df923g = {3u, gm_tpla93ou7df923g_p, gm_tpla93ou7df923g_i, gm_tpla93ou7df923g_s};
const gm_tmpl gm_tplad88kt6677ij = {1u, gm_tplad88kt6677ij_p, gm_tplad88kt6677ij_i, gm_tplad88kt6677ij_s};
const gm_tmpl gm_tplak3m2u7csc51 = {1u, gm_tplak3m2u7csc51_p, gm_tplak3m2u7csc51_i, gm_tplak3m2u7csc51_s};
const gm_tmpl gm_tplalu8vhij0mma = {1u, gm_tplalu8vhij0mma_p, gm_tplalu8vhij0mma_i, gm_tplalu8vhij0mma_s};
const gm_tmpl gm_tplaoj5r4tauejk = {1u, gm_tplaoj5r4tauejk_p, gm_tplaoj5r4tauejk_i, gm_tplaoj5r4tauejk_s};
const gm_tmpl gm_tplau4cbc1piuvn = {3u, gm_tplau4cbc1piuvn_p, gm_tplau4cbc1piuvn_i, gm_tplau4cbc1piuvn_s};
const gm_tmpl gm_tplav8bdvvt8rem = {1u, gm_tplav8bdvvt8rem_p, gm_tplav8bdvvt8rem_i, gm_tplav8bdvvt8rem_s};
const gm_tmpl gm_tplba0kefu5gu2c = {1u, gm_tplba0kefu5gu2c_p, gm_tplba0kefu5gu2c_i, gm_tplba0kefu5gu2c_s};
const gm_tmpl gm_tplbahlus43pmvm = {2u, gm_tplbahlus43pmvm_p, gm_tplbahlus43pmvm_i, gm_tplbahlus43pmvm_s};
const gm_tmpl gm_tplblrluopde8aq = {3u, gm_tplblrluopde8aq_p, gm_tplblrluopde8aq_i, gm_tplblrluopde8aq_s};
const gm_tmpl gm_tplbnt4jnaihcvu = {1u, gm_tplbnt4jnaihcvu_p, gm_tplbnt4jnaihcvu_i, gm_tplbnt4jnaihcvu_s};
const gm_tmpl gm_tplbntllbe37f81 = {1u, gm_tplbntllbe37f81_p, gm_tplbntllbe37f81_i, gm_tplbntllbe37f81_s};
const gm_tmpl gm_tplbo9rmalpf2vj = {4u, gm_tplbo9rmalpf2vj_p, gm_tplbo9rmalpf2vj_i, gm_tplbo9rmalpf2vj_s};
const gm_tmpl gm_tplbog2sc0rf3ot = {1u, gm_tplbog2sc0rf3ot_p, gm_tplbog2sc0rf3ot_i, gm_tplbog2sc0rf3ot_s};
const gm_tmpl gm_tplc6hhdd7vcmvk = {1u, gm_tplc6hhdd7vcmvk_p, gm_tplc6hhdd7vcmvk_i, gm_tplc6hhdd7vcmvk_s};
const gm_tmpl gm_tplcddb08maq348 = {1u, gm_tplcddb08maq348_p, gm_tplcddb08maq348_i, gm_tplcddb08maq348_s};
const gm_tmpl gm_tplcef5l6cvp5lt = {2u, gm_tplcef5l6cvp5lt_p, gm_tplcef5l6cvp5lt_i, gm_tplcef5l6cvp5lt_s};
const gm_tmpl gm_tplcein5d5pq2cs = {2u, gm_tplcein5d5pq2cs_p, gm_tplcein5d5pq2cs_i, gm_tplcein5d5pq2cs_s};
const gm_tmpl gm_tplceqrbdtcd9p5 = {1u, gm_tplceqrbdtcd9p5_p, gm_tplceqrbdtcd9p5_i, gm_tplceqrbdtcd9p5_s};
const gm_tmpl gm_tplclks93pirumq = {2u, gm_tplclks93pirumq_p, gm_tplclks93pirumq_i, gm_tplclks93pirumq_s};
const gm_tmpl gm_tplctspgtksm35f = {1u, gm_tplctspgtksm35f_p, gm_tplctspgtksm35f_i, gm_tplctspgtksm35f_s};
const gm_tmpl gm_tplcvnbkkkji94u = {2u, gm_tplcvnbkkkji94u_p, gm_tplcvnbkkkji94u_i, gm_tplcvnbkkkji94u_s};
const gm_tmpl gm_tpldlrsentitfg3 = {2u, gm_tpldlrsentitfg3_p, gm_tpldlrsentitfg3_i, gm_tpldlrsentitfg3_s};
const gm_tmpl gm_tpldofkl5m8hqug = {1u, gm_tpldofkl5m8hqug_p, gm_tpldofkl5m8hqug_i, gm_tpldofkl5m8hqug_s};
const gm_tmpl gm_tpldrlq7uo0cbrm = {1u, gm_tpldrlq7uo0cbrm_p, gm_tpldrlq7uo0cbrm_i, gm_tpldrlq7uo0cbrm_s};
const gm_tmpl gm_tpldti7tgsj3l9q = {2u, gm_tpldti7tgsj3l9q_p, gm_tpldti7tgsj3l9q_i, gm_tpldti7tgsj3l9q_s};
const gm_tmpl gm_tple4upi9cflnq6 = {4u, gm_tple4upi9cflnq6_p, gm_tple4upi9cflnq6_i, gm_tple4upi9cflnq6_s};
const gm_tmpl gm_tple9tgceob8qlf = {1u, gm_tple9tgceob8qlf_p, gm_tple9tgceob8qlf_i, gm_tple9tgceob8qlf_s};
const gm_tmpl gm_tplec2d6tt24j0q = {1u, gm_tplec2d6tt24j0q_p, gm_tplec2d6tt24j0q_i, gm_tplec2d6tt24j0q_s};
const gm_tmpl gm_tplee1qkrn1cq16 = {2u, gm_tplee1qkrn1cq16_p, gm_tplee1qkrn1cq16_i, gm_tplee1qkrn1cq16_s};
const gm_tmpl gm_tplegelorakvcn7 = {1u, gm_tplegelorakvcn7_p, gm_tplegelorakvcn7_i, gm_tplegelorakvcn7_s};
const gm_tmpl gm_tplekqf1nlvckrn = {1u, gm_tplekqf1nlvckrn_p, gm_tplekqf1nlvckrn_i, gm_tplekqf1nlvckrn_s};
const gm_tmpl gm_tplemu1bmibr9ve = {1u, gm_tplemu1bmibr9ve_p, gm_tplemu1bmibr9ve_i, gm_tplemu1bmibr9ve_s};
const gm_tmpl gm_tplend28usp6tsd = {1u, gm_tplend28usp6tsd_p, gm_tplend28usp6tsd_i, gm_tplend28usp6tsd_s};
const gm_tmpl gm_tplevafblg3gmq9 = {3u, gm_tplevafblg3gmq9_p, gm_tplevafblg3gmq9_i, gm_tplevafblg3gmq9_s};
const gm_tmpl gm_tplf1f7h0f1fo1f = {1u, gm_tplf1f7h0f1fo1f_p, gm_tplf1f7h0f1fo1f_i, gm_tplf1f7h0f1fo1f_s};
const gm_tmpl gm_tplf3e41f3siie3 = {3u, gm_tplf3e41f3siie3_p, gm_tplf3e41f3siie3_i, gm_tplf3e41f3siie3_s};
const gm_tmpl gm_tplf9q60in6m019 = {2u, gm_tplf9q60in6m019_p, gm_tplf9q60in6m019_i, gm_tplf9q60in6m019_s};
const gm_tmpl gm_tplfeqb8rpdovoi = {5u, gm_tplfeqb8rpdovoi_p, gm_tplfeqb8rpdovoi_i, gm_tplfeqb8rpdovoi_s};
const gm_tmpl gm_tplfsmasr3tgalo = {2u, gm_tplfsmasr3tgalo_p, gm_tplfsmasr3tgalo_i, gm_tplfsmasr3tgalo_s};
const gm_tmpl gm_tplft0gl34gb7ed = {1u, gm_tplft0gl34gb7ed_p, gm_tplft0gl34gb7ed_i, gm_tplft0gl34gb7ed_s};
const gm_tmpl gm_tplg05c24rh8peq = {1u, gm_tplg05c24rh8peq_p, gm_tplg05c24rh8peq_i, gm_tplg05c24rh8peq_s};
const gm_tmpl gm_tplg9fiebfrg07k = {4u, gm_tplg9fiebfrg07k_p, gm_tplg9fiebfrg07k_i, gm_tplg9fiebfrg07k_s};
const gm_tmpl gm_tplggs57b0p2or4 = {1u, gm_tplggs57b0p2or4_p, gm_tplggs57b0p2or4_i, gm_tplggs57b0p2or4_s};
const gm_tmpl gm_tplgja2nber62dc = {1u, gm_tplgja2nber62dc_p, gm_tplgja2nber62dc_i, gm_tplgja2nber62dc_s};
const gm_tmpl gm_tplgjeridtvkml4 = {1u, gm_tplgjeridtvkml4_p, gm_tplgjeridtvkml4_i, gm_tplgjeridtvkml4_s};
const gm_tmpl gm_tplgs2l60s65hm3 = {1u, gm_tplgs2l60s65hm3_p, gm_tplgs2l60s65hm3_i, gm_tplgs2l60s65hm3_s};
const gm_tmpl gm_tplh5ff53j0j0d2 = {1u, gm_tplh5ff53j0j0d2_p, gm_tplh5ff53j0j0d2_i, gm_tplh5ff53j0j0d2_s};
const gm_tmpl gm_tplho1kg74nlm64 = {1u, gm_tplho1kg74nlm64_p, gm_tplho1kg74nlm64_i, gm_tplho1kg74nlm64_s};
const gm_tmpl gm_tpli08vvf1bckj4 = {3u, gm_tpli08vvf1bckj4_p, gm_tpli08vvf1bckj4_i, gm_tpli08vvf1bckj4_s};
const gm_tmpl gm_tpli6589k90khul = {1u, gm_tpli6589k90khul_p, gm_tpli6589k90khul_i, gm_tpli6589k90khul_s};
const gm_tmpl gm_tpli7ci7u4snr8b = {1u, gm_tpli7ci7u4snr8b_p, gm_tpli7ci7u4snr8b_i, gm_tpli7ci7u4snr8b_s};
const gm_tmpl gm_tplicg84n3os024 = {2u, gm_tplicg84n3os024_p, gm_tplicg84n3os024_i, gm_tplicg84n3os024_s};
const gm_tmpl gm_tplilne6f8eq90i = {1u, gm_tplilne6f8eq90i_p, gm_tplilne6f8eq90i_i, gm_tplilne6f8eq90i_s};
const gm_tmpl gm_tplivckk5jvcluc = {1u, gm_tplivckk5jvcluc_p, gm_tplivckk5jvcluc_i, gm_tplivckk5jvcluc_s};
const gm_tmpl gm_tplj0kco52pjdd3 = {3u, gm_tplj0kco52pjdd3_p, gm_tplj0kco52pjdd3_i, gm_tplj0kco52pjdd3_s};
const gm_tmpl gm_tplj5oj2b2mgc1e = {1u, gm_tplj5oj2b2mgc1e_p, gm_tplj5oj2b2mgc1e_i, gm_tplj5oj2b2mgc1e_s};
const gm_tmpl gm_tplj6imuu9dopvn = {5u, gm_tplj6imuu9dopvn_p, gm_tplj6imuu9dopvn_i, gm_tplj6imuu9dopvn_s};
const gm_tmpl gm_tpljbco1er3agg5 = {3u, gm_tpljbco1er3agg5_p, gm_tpljbco1er3agg5_i, gm_tpljbco1er3agg5_s};
const gm_tmpl gm_tpljc7kqi31f4d2 = {1u, gm_tpljc7kqi31f4d2_p, gm_tpljc7kqi31f4d2_i, gm_tpljc7kqi31f4d2_s};
const gm_tmpl gm_tpljtosegjj37da = {5u, gm_tpljtosegjj37da_p, gm_tpljtosegjj37da_i, gm_tpljtosegjj37da_s};
const gm_tmpl gm_tpljueetjft1ril = {2u, gm_tpljueetjft1ril_p, gm_tpljueetjft1ril_i, gm_tpljueetjft1ril_s};
const gm_tmpl gm_tplk51k04l6756s = {1u, gm_tplk51k04l6756s_p, gm_tplk51k04l6756s_i, gm_tplk51k04l6756s_s};
const gm_tmpl gm_tplk66j4h09rih6 = {1u, gm_tplk66j4h09rih6_p, gm_tplk66j4h09rih6_i, gm_tplk66j4h09rih6_s};
const gm_tmpl gm_tplk9e7d0kkflr5 = {3u, gm_tplk9e7d0kkflr5_p, gm_tplk9e7d0kkflr5_i, gm_tplk9e7d0kkflr5_s};
const gm_tmpl gm_tplkd07482m1uv1 = {2u, gm_tplkd07482m1uv1_p, gm_tplkd07482m1uv1_i, gm_tplkd07482m1uv1_s};
const gm_tmpl gm_tpll3bcqsckmobi = {1u, gm_tpll3bcqsckmobi_p, gm_tpll3bcqsckmobi_i, gm_tpll3bcqsckmobi_s};
const gm_tmpl gm_tpllfhth9mee4q8 = {2u, gm_tpllfhth9mee4q8_p, gm_tpllfhth9mee4q8_i, gm_tpllfhth9mee4q8_s};
const gm_tmpl gm_tpllihoeldkkkhv = {1u, gm_tpllihoeldkkkhv_p, gm_tpllihoeldkkkhv_i, gm_tpllihoeldkkkhv_s};
const gm_tmpl gm_tplliui9i6kojq8 = {2u, gm_tplliui9i6kojq8_p, gm_tplliui9i6kojq8_i, gm_tplliui9i6kojq8_s};
const gm_tmpl gm_tpllm484u6fuiq3 = {1u, gm_tpllm484u6fuiq3_p, gm_tpllm484u6fuiq3_i, gm_tpllm484u6fuiq3_s};
const gm_tmpl gm_tplm3dvc32djhr7 = {1u, gm_tplm3dvc32djhr7_p, gm_tplm3dvc32djhr7_i, gm_tplm3dvc32djhr7_s};
const gm_tmpl gm_tplme3pul5hs3bf = {1u, gm_tplme3pul5hs3bf_p, gm_tplme3pul5hs3bf_i, gm_tplme3pul5hs3bf_s};
const gm_tmpl gm_tplmk3amvcsk2gu = {2u, gm_tplmk3amvcsk2gu_p, gm_tplmk3amvcsk2gu_i, gm_tplmk3amvcsk2gu_s};
const gm_tmpl gm_tplmsb1klg4n6ap = {1u, gm_tplmsb1klg4n6ap_p, gm_tplmsb1klg4n6ap_i, gm_tplmsb1klg4n6ap_s};
const gm_tmpl gm_tplmtbqa0nc7h18 = {3u, gm_tplmtbqa0nc7h18_p, gm_tplmtbqa0nc7h18_i, gm_tplmtbqa0nc7h18_s};
const gm_tmpl gm_tpln8ctpo9hror7 = {1u, gm_tpln8ctpo9hror7_p, gm_tpln8ctpo9hror7_i, gm_tpln8ctpo9hror7_s};
const gm_tmpl gm_tplnh359qrng71h = {2u, gm_tplnh359qrng71h_p, gm_tplnh359qrng71h_i, gm_tplnh359qrng71h_s};
const gm_tmpl gm_tplnhago9qukj35 = {4u, gm_tplnhago9qukj35_p, gm_tplnhago9qukj35_i, gm_tplnhago9qukj35_s};
const gm_tmpl gm_tploc41q7b5gurn = {3u, gm_tploc41q7b5gurn_p, gm_tploc41q7b5gurn_i, gm_tploc41q7b5gurn_s};
const gm_tmpl gm_tplofbca76togmi = {7u, gm_tplofbca76togmi_p, gm_tplofbca76togmi_i, gm_tplofbca76togmi_s};
const gm_tmpl gm_tplog5nd1gr7f5k = {1u, gm_tplog5nd1gr7f5k_p, gm_tplog5nd1gr7f5k_i, gm_tplog5nd1gr7f5k_s};
const gm_tmpl gm_tploj0vopi0n43l = {1u, gm_tploj0vopi0n43l_p, gm_tploj0vopi0n43l_i, gm_tploj0vopi0n43l_s};
const gm_tmpl gm_tploui9f30uh460 = {1u, gm_tploui9f30uh460_p, gm_tploui9f30uh460_i, gm_tploui9f30uh460_s};
const gm_tmpl gm_tplp7gdl2lerimh = {1u, gm_tplp7gdl2lerimh_p, gm_tplp7gdl2lerimh_i, gm_tplp7gdl2lerimh_s};
const gm_tmpl gm_tplpa4i214gb17v = {1u, gm_tplpa4i214gb17v_p, gm_tplpa4i214gb17v_i, gm_tplpa4i214gb17v_s};
const gm_tmpl gm_tplpntqck8i8f5b = {1u, gm_tplpntqck8i8f5b_p, gm_tplpntqck8i8f5b_i, gm_tplpntqck8i8f5b_s};
const gm_tmpl gm_tplpoe8f3eln4m2 = {1u, gm_tplpoe8f3eln4m2_p, gm_tplpoe8f3eln4m2_i, gm_tplpoe8f3eln4m2_s};
const gm_tmpl gm_tplq5m29vuvogu6 = {3u, gm_tplq5m29vuvogu6_p, gm_tplq5m29vuvogu6_i, gm_tplq5m29vuvogu6_s};
const gm_tmpl gm_tplqbbl1qig0e0s = {2u, gm_tplqbbl1qig0e0s_p, gm_tplqbbl1qig0e0s_i, gm_tplqbbl1qig0e0s_s};
const gm_tmpl gm_tplqbm80mnhskta = {3u, gm_tplqbm80mnhskta_p, gm_tplqbm80mnhskta_i, gm_tplqbm80mnhskta_s};
const gm_tmpl gm_tplqde06emotdbi = {1u, gm_tplqde06emotdbi_p, gm_tplqde06emotdbi_i, gm_tplqde06emotdbi_s};
const gm_tmpl gm_tplqj931pe0994k = {4u, gm_tplqj931pe0994k_p, gm_tplqj931pe0994k_i, gm_tplqj931pe0994k_s};
const gm_tmpl gm_tplql7vfevun5ae = {1u, gm_tplql7vfevun5ae_p, gm_tplql7vfevun5ae_i, gm_tplql7vfevun5ae_s};
const gm_tmpl gm_tplqtueduh1r3n9 = {4u, gm_tplqtueduh1r3n9_p, gm_tplqtueduh1r3n9_i, gm_tplqtueduh1r3n9_s};
const gm_tmpl gm_tplr2tuff1mvdst = {1u, gm_tplr2tuff1mvdst_p, gm_tplr2tuff1mvdst_i, gm_tplr2tuff1mvdst_s};
const gm_tmpl gm_tplr35nagqnpmad = {1u, gm_tplr35nagqnpmad_p, gm_tplr35nagqnpmad_i, gm_tplr35nagqnpmad_s};
const gm_tmpl gm_tplr3ni3ai315ji = {1u, gm_tplr3ni3ai315ji_p, gm_tplr3ni3ai315ji_i, gm_tplr3ni3ai315ji_s};
const gm_tmpl gm_tplrfab517u4o97 = {1u, gm_tplrfab517u4o97_p, gm_tplrfab517u4o97_i, gm_tplrfab517u4o97_s};
const gm_tmpl gm_tplrspdrqd1dpc8 = {2u, gm_tplrspdrqd1dpc8_p, gm_tplrspdrqd1dpc8_i, gm_tplrspdrqd1dpc8_s};
const gm_tmpl gm_tpls6f1h1hgtqgb = {1u, gm_tpls6f1h1hgtqgb_p, gm_tpls6f1h1hgtqgb_i, gm_tpls6f1h1hgtqgb_s};
const gm_tmpl gm_tpls8octb03drbp = {1u, gm_tpls8octb03drbp_p, gm_tpls8octb03drbp_i, gm_tpls8octb03drbp_s};
const gm_tmpl gm_tplsium7cte609m = {1u, gm_tplsium7cte609m_p, gm_tplsium7cte609m_i, gm_tplsium7cte609m_s};
const gm_tmpl gm_tplska2t1f86rr8 = {2u, gm_tplska2t1f86rr8_p, gm_tplska2t1f86rr8_i, gm_tplska2t1f86rr8_s};
const gm_tmpl gm_tplt0qsjg06adbb = {2u, gm_tplt0qsjg06adbb_p, gm_tplt0qsjg06adbb_i, gm_tplt0qsjg06adbb_s};
const gm_tmpl gm_tplt6nq68u4co32 = {3u, gm_tplt6nq68u4co32_p, gm_tplt6nq68u4co32_i, gm_tplt6nq68u4co32_s};
const gm_tmpl gm_tplthkeg7jngn6q = {1u, gm_tplthkeg7jngn6q_p, gm_tplthkeg7jngn6q_i, gm_tplthkeg7jngn6q_s};
const gm_tmpl gm_tpltt9gd20e1v7c = {1u, gm_tpltt9gd20e1v7c_p, gm_tpltt9gd20e1v7c_i, gm_tpltt9gd20e1v7c_s};
const gm_tmpl gm_tplu2tisf3oaee8 = {1u, gm_tplu2tisf3oaee8_p, gm_tplu2tisf3oaee8_i, gm_tplu2tisf3oaee8_s};
const gm_tmpl gm_tplu7gq2cm8aanh = {1u, gm_tplu7gq2cm8aanh_p, gm_tplu7gq2cm8aanh_i, gm_tplu7gq2cm8aanh_s};
const gm_tmpl gm_tpluduaa40ad285 = {1u, gm_tpluduaa40ad285_p, gm_tpluduaa40ad285_i, gm_tpluduaa40ad285_s};
const gm_tmpl gm_tplumuahjb5m8m8 = {2u, gm_tplumuahjb5m8m8_p, gm_tplumuahjb5m8m8_i, gm_tplumuahjb5m8m8_s};
const gm_tmpl gm_tpluue9jh13g9df = {3u, gm_tpluue9jh13g9df_p, gm_tpluue9jh13g9df_i, gm_tpluue9jh13g9df_s};
const gm_tmpl gm_tplv28pi7i8vk84 = {5u, gm_tplv28pi7i8vk84_p, gm_tplv28pi7i8vk84_i, gm_tplv28pi7i8vk84_s};
const gm_tmpl gm_tplv5b4msneucvg = {1u, gm_tplv5b4msneucvg_p, gm_tplv5b4msneucvg_i, gm_tplv5b4msneucvg_s};
const gm_tmpl gm_tplv8s8fgl2lggu = {1u, gm_tplv8s8fgl2lggu_p, gm_tplv8s8fgl2lggu_i, gm_tplv8s8fgl2lggu_s};
const gm_tmpl gm_tplvhp4k8a2f5k6 = {2u, gm_tplvhp4k8a2f5k6_p, gm_tplvhp4k8a2f5k6_i, gm_tplvhp4k8a2f5k6_s};
const gm_tmpl gm_tplvle6f1rmlmjh = {1u, gm_tplvle6f1rmlmjh_p, gm_tplvle6f1rmlmjh_i, gm_tplvle6f1rmlmjh_s};
const gm_tmpl gm_tplvm52cg2hs7v4 = {3u, gm_tplvm52cg2hs7v4_p, gm_tplvm52cg2hs7v4_i, gm_tplvm52cg2hs7v4_s};
const gm_tmpl gm_tplvvtt1jk959m0 = {1u, gm_tplvvtt1jk959m0_p, gm_tplvvtt1jk959m0_i, gm_tplvvtt1jk959m0_s};
const gm_tmpl_piece gm_tpl00nmcu166crh_p[] = {{gm_slpekm89q5lb3, 28}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl09r2acmjpthi_p[] = {{gm_s36bsep98mdo7, 25}, {gm_sg5gdnrith2i6, 2}, {gm_s5t8djk5cpdau, 20}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl0lbbjeb2vhti_p[] = {{gm_sr4utq83odb88, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl0o9c14r51hfo_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sfdbfrv46lihd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl0qht8d5me9ih_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smooaouqmm8dj, 1}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl0stjtt2gdn50_p[] = {{gm_s74ohph6l9htf, 20}, {gm_s0jm0vg43i745, 10}};
const gm_tmpl_piece gm_tpl12e8u6hvkejb_p[] = {{gm_stmsadvf54k73, 2}, {gm_ssnbkpbck3vbo, 21}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl13c887f2o944_p[] = {{gm_sgb7sja94ppju, 25}, {gm_sj1gcl0qo4i9p, 6}};
const gm_tmpl_piece gm_tpl1b6i0i4ofgst_p[] = {{gm_sfbj6mbrj7v0j, 32}, {gm_s6irgfsq8fqgh, 5}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl1hek9uhvdtmo_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl2b904kc90480_p[] = {{gm_sc9p2e0c29ni7, 28}, {gm_s959ni36b80a4, 3}};
const gm_tmpl_piece gm_tpl2cg0ghfdkfbm_p[] = {{gm_siiqktevj2s2h, 24}, {gm_s7t1ot7rgnuch, 10}, {gm_s7c48l6el9tbd, 11}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl2egb012obd94_p[] = {{gm_s6k5k2kcfu4ll, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl2u97uspakqd9_p[] = {{gm_sh40na9qbga3l, 1}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s2cuflhqkkuaq, 1}};
const gm_tmpl_piece gm_tpl36bd3ievounm_p[] = {{gm_s5s1m7053mh3n, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl3crcnfsq9afg_p[] = {{gm_sao63co4ca3js, 33}, {gm_sjef42qppvao3, 4}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl3skngiao4gkl_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s5ppm345dr9s1, 14}};
const gm_tmpl_piece gm_tpl3svm07kenben_p[] = {{gm_srb6jo7bihtpb, 13}, {gm_sk754mj3p1el6, 1}, {gm_s6jlko9gsl7im, 25}, {gm_so2kq3p0d6524, 31}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tpl48fg75b976dc_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_ss9fj8tanu5jn, 50}};
const gm_tmpl_piece gm_tpl4mruu7fp92bn_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sq2lnuj9fmtak, 17}, {gm_s4p1d30cfdofq, 43}};
const gm_tmpl_piece gm_tpl570sljg0ivt5_p[] = {{gm_smooaouqmm8dj, 1}, {gm_srv4dcfccuset, 2}, {gm_sujpen8u5kmon, 9}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl5a82k57h7h7l_p[] = {{gm_scfaafge0117j, 6}, {gm_s883rjv2qnofc, 8}};
const gm_tmpl_piece gm_tpl5c6n9e2iidjc_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_s5ea2jdgum6o9, 32}, {gm_scq06n33arhgv, 4}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl5fsj55qp5br4_p[] = {{gm_s3t74pgkmdntv, 34}, {gm_sh08eitqbtbvu, 14}, {gm_s6akg46qmuksa, 47}, {gm_smd1gf1lpun7c, 60}, {gm_s0l40gug6qpuq, 16}, {gm_sgukm1evmrjal, 3}, {gm_svgqk0opgf2oj, 59}, {gm_sb9k4ip91d7oa, 5}, {gm_si9mfda4b719e, 62}, {gm_sjqp7nokhg4lk, 4}};
const gm_tmpl_piece gm_tpl5igv3ckbutrp_p[] = {{gm_sqfe8a5cd6b60, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5lj49m6u83tb_p[] = {{gm_sftsgqmuh85ap, 53}, {gm_se241kmu3fnpj, 11}, {gm_s0c0b0t3frgo8, 10}};
const gm_tmpl_piece gm_tpl5m0ku1mi16i0_p[] = {{gm_sa525m041ir3n, 16}, {gm_sumvvvaqn43sl, 9}, {gm_sb6c4qgs6rpfi, 7}};
const gm_tmpl_piece gm_tpl5opkscth21e3_p[] = {{gm_sodi7jjra685n, 5}, {gm_sfdbfrv46lihd, 1}, {gm_sfdbfrv46lihd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5q4rr3nd9637_p[] = {{gm_sua4hqf3te7mn, 14}, {gm_s2vmmrs8i9iqs, 3}};
const gm_tmpl_piece gm_tpl5s6q12qjusi2_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sl3q52ep6aa53, 1}, {gm_s2urait735ofq, 4}, {gm_smooaouqmm8dj, 1}, {gm_s1asl1e1tvb0k, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5st0uuf0quab_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sglu5epjv38rl, 91}};
const gm_tmpl_piece gm_tpl65nnuqtjd24o_p[] = {{gm_s88lqrfvhc8i3, 45}, {gm_sq02q1bjdgrej, 122}};
const gm_tmpl_piece gm_tpl6gc9e2atg845_p[] = {{gm_smooaouqmm8dj, 1}, {gm_svhavo13qha5k, 3}, {gm_s1asl1e1tvb0k, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_sqahda31evi4f, 8}, {gm_stc3e0j0moc2h, 4}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tpl6ih523lg42o0_p[] = {{gm_so3dt4eeu93dv, 10}, {gm_siq7gcq2npt93, 137}, {gm_sv1b83kbht4av, 28}};
const gm_tmpl_piece gm_tpl6md5hu7rmp82_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_son8q7pl3pv8g, 71}};
const gm_tmpl_piece gm_tpl6ptbf3l6su1b_p[] = {{gm_sm3sqa0e3amks, 8}, {gm_siscc5ella8ma, 3}};
const gm_tmpl_piece gm_tpl6vpun0o009om_p[] = {{gm_seqct31gk1mcv, 6}, {gm_s2k1sgfic8339, 27}, {gm_svu1o794sairm, 18}, {gm_sg5gdnrith2i6, 2}, {gm_spnr89edksdqp, 3}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl74mr52kbqst5_p[] = {{gm_srnn7edb2gm48, 41}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl7kdhh1egc9gc_p[] = {{gm_sfrrtib86oiig, 22}, {gm_snset5tb694as, 14}, {gm_spajg3q27hr58, 14}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl7ll3166bkl17_p[] = {{gm_s5lqhiu2bn6of, 7}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl7q3877j711qc_p[] = {{gm_s057lt2ftppgt, 20}, {gm_sfnl1bvuudg64, 8}, {gm_s043ej0uvku19, 65}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl896mu4np77il_p[] = {{gm_s16mf4cvajh59, 12}, {gm_stkqau5o4elnq, 14}};
const gm_tmpl_piece gm_tpl8f6cfe0d46ku_p[] = {{gm_sim03rp8pjg4e, 43}, {gm_sd5hivdei6v3s, 21}, {gm_sj0uei3j5t44n, 23}, {gm_sank4l9pbf03j, 18}};
const gm_tmpl_piece gm_tpl8geisveh2vug_p[] = {{gm_smovt8m5cpa13, 6}, {gm_sosa5l0k6d34c, 14}, {gm_s6qvm08vrap69, 3}, {gm_snbihmvq8hfip, 28}, {gm_sg5gdnrith2i6, 2}, {gm_s5epronuu4280, 6}, {gm_s84hftqv0533g, 4}, {gm_s6ab2s9s2fif9, 8}, {gm_stc3e0j0moc2h, 4}, {gm_sb398tg9q30m5, 5}, {gm_suidg89j7tg2d, 4}};
const gm_tmpl_piece gm_tpl8oih2eq1r49d_p[] = {{gm_scl6o9c83k1ou, 22}, {gm_snkicgjk51hem, 12}, {gm_s91vt5u8rghg3, 2}};
const gm_tmpl_piece gm_tpl953juq2iaklp_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sem2htac3j4np, 65}, {gm_sgcporqt2gqqg, 15}};
const gm_tmpl_piece gm_tpl98as72l6ukas_p[] = {{gm_s1ishc3mvan41, 30}, {gm_s64s5a4ht3148, 68}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl9d5e93nnc8t1_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sqjomq37io03j, 150}};
const gm_tmpl_piece gm_tpl9dqq7pjdmqnl_p[] = {{gm_sjpvc4ek9dber, 38}, {gm_s5hr2c7nkokp9, 69}};
const gm_tmpl_piece gm_tpl9gmvk2gm4l5h_p[] = {{gm_so3bl4q7kp6gl, 20}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl9ljuo8s7738q_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_stmdki8kna56a, 23}};
const gm_tmpl_piece gm_tpla6sajpp07b9l_p[] = {{gm_s5pra70i8o734, 13}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpla74als5inv2i_p[] = {{gm_s8eg138piktj1, 11}, {gm_sfm8ps2e26dh1, 2}};
const gm_tmpl_piece gm_tplahe50smef36f_p[] = {{gm_shrtuk3jka1au, 15}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplak3m2u7csc51_p[] = {{gm_sko6jp7sp8n3u, 30}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplaop1mt2b87qp_p[] = {{gm_sqhtkmjf7oi52, 23}, {gm_sm82ddjpduj8m, 55}};
const gm_tmpl_piece gm_tplav4294nbj9c7_p[] = {{gm_sicq1bvp13t5d, 22}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplbahlus43pmvm_p[] = {{gm_s4m36jv5rcfat, 12}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplbaonrrpbr1uh_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sjbtfuea8qauf, 22}};
const gm_tmpl_piece gm_tplbathm90qd36n_p[] = {{gm_siamquc19uikr, 1}, {gm_s69k18vq2gid8, 11}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplbr4481icc4dg_p[] = {{gm_ss15qcn1mmejl, 13}, {gm_s8dbdqj1sqibj, 2}, {gm_stlsa04akhsc6, 520}};
const gm_tmpl_piece gm_tplcd4gbvjrie6h_p[] = {{gm_svm40kab1ldov, 12}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplcttkqubjcaqf_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sdkah956ljhi9, 18}};
const gm_tmpl_piece gm_tpld2oe6ri57dvm_p[] = {{gm_spkmab860bh4d, 8}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpld4u3te7g9c5v_p[] = {{gm_sk2jb5rv3689k, 33}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpldunbbu9dpisn_p[] = {{gm_s9tjtf1373ti5, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpldvh3e1jcen1u_p[] = {{gm_so9fi6r28770a, 2}, {gm_s1asl1e1tvb0k, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tple4upi9cflnq6_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smrba58613c3b, 16}, {gm_sg71mqv9mtu78, 32}, {gm_s0m0qaokk51g0, 3}, {gm_s959ni36b80a4, 3}};
const gm_tmpl_piece gm_tple63p32c9sech_p[] = {{gm_sv0fp97skuiju, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tple7qj0fr2tlub_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_si82ti7ep94be, 10}};
const gm_tmpl_piece gm_tpled61een8fpfm_p[] = {{gm_sqjh8kseu4lti, 5}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplehc5f52ftol1_p[] = {{gm_sl3q52ep6aa53, 1}, {gm_smooaouqmm8dj, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplellk9btkq1f2_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sas87vff32eaf, 42}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplep4rfqi7to9g_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_s66b184memqnd, 3}, {gm_sql0in48r61nd, 4}, {gm_s3kfdt7s6c0hi, 14}, {gm_sf0f3lvsd76jf, 16}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplet6obcbkjbht_p[] = {{gm_s1g69u68g0ra5, 2}, {gm_s4ifh5kc7nc0d, 61}};
const gm_tmpl_piece gm_tplf8er2klne616_p[] = {{gm_s2umangg4hn1g, 14}, {gm_sg5h7btla5ksa, 28}};
const gm_tmpl_piece gm_tplff85tslj1ph5_p[] = {{gm_ss5c184rv03vi, 17}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplfl8u4bjhlh1k_p[] = {{gm_sri1evmj58dr5, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplfoosl93e8k5t_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplftg0h8omro11_p[] = {{gm_sa70lf0p32gn5, 27}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplfvnhs8b2ssfd_p[] = {{gm_sv9pqgtbq4f3r, 20}, {gm_sfdbfrv46lihd, 1}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplg3ifbt1a32e1_p[] = {{gm_sm55k23067j17, 15}, {gm_s24s9g8r9gc0v, 6}, {gm_s23t712hkqlmp, 4}, {gm_sp598n426d61b, 39}};
const gm_tmpl_piece gm_tplg7bh9jeid72i_p[] = {{gm_sj9t4d2ku5m56, 46}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplgclcdp539fpt_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s6f83og3gefc1, 7}, {gm_s2053hhvf16fm, 1}};
const gm_tmpl_piece gm_tplge1jgdcvfbq1_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_su635cbqj0rpd, 2}};
const gm_tmpl_piece gm_tplgniq1bprrgpo_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sboedjgihdapp, 80}, {gm_scv8i3jrgh2rk, 64}, {gm_sq05ai6ts8qlk, 16}};
const gm_tmpl_piece gm_tplhr6emralh8q6_p[] = {{gm_sbg28ee7l5gjs, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplhv087vo2q53g_p[] = {{gm_s7gn2sla7drif, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplicg84n3os024_p[] = {{gm_sd3a17sd7gp5u, 8}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplirssmhh6k0ov_p[] = {{gm_sa349un8b060v, 18}, {gm_sp4m2sm1j5k9e, 22}, {gm_sjltai3b82h79, 3}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpliu52igp1lbt6_p[] = {{gm_sc6a0bb061ml0, 3}, {gm_s3p0rbs9hc3lg, 1}, {gm_stdvq0tcga0vp, 7}, {gm_so514oj5nbhcu, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplj6bgc315nev3_p[] = {{gm_sclhssivsh27a, 36}, {gm_s09jc0n36v9gm, 96}};
const gm_tmpl_piece gm_tplj92mk62u70db_p[] = {{gm_sk175hsmu7b99, 21}, {gm_sjehit11lds9h, 33}};
const gm_tmpl_piece gm_tplk1a5101vtct2_p[] = {{gm_s3p0rbs9hc3lg, 1}, {gm_svt8aldhoetro, 2}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplkqsnkpnsqknj_p[] = {{gm_smenhaait5aek, 50}, {gm_sviqj1rvjikp9, 36}};
const gm_tmpl_piece gm_tplkrvsk434n0j1_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sfn9k9vgl9ged, 27}, {gm_sfqshg80r8j6g, 31}};
const gm_tmpl_piece gm_tplksrq9kcn68vt_p[] = {{gm_sc7bkbe71it8c, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpll4f2ihchoe9c_p[] = {{gm_sv5vs7371a92i, 17}, {gm_sefm4vafv1a3l, 2}, {gm_sq0bes3qstkub, 14}};
const gm_tmpl_piece gm_tpllcp8fo2sqc1r_p[] = {{gm_sl7doakbaoimv, 6}, {gm_s7f8crhgefl4u, 27}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpllfgb42aufjqd_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_snsu3jrv1dbtj, 31}};
const gm_tmpl_piece gm_tpllg65m2i6jvjk_p[] = {{gm_s2u0i5o1ej1mg, 9}, {gm_sd2a8ckkfb013, 25}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpllij295ucsdin_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sl3q52ep6aa53, 1}, {gm_s03ba7ttd9lk4, 51}};
const gm_tmpl_piece gm_tplloue1uueuiig_p[] = {{gm_s9uc7or8diipg, 34}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplm0bsttjtt8b0_p[] = {{gm_sfs5rrntfu3mi, 24}, {gm_slmas8vbhthkn, 19}, {gm_smbgfcmcr0r8n, 10}};
const gm_tmpl_piece gm_tplm3r2aiholmt8_p[] = {{gm_sds1asc07m30k, 15}, {gm_scfppf8naer38, 20}, {gm_sand7bpicpp6t, 25}};
const gm_tmpl_piece gm_tplm61d8mlvmepm_p[] = {{gm_smrahl8ppkcu9, 33}, {gm_sni9iu6vnvsjk, 43}};
const gm_tmpl_piece gm_tplmebto0o1gmln_p[] = {{gm_slmeqnp27emg7, 8}, {gm_slnqcu8l15gll, 11}, {gm_st35tcurhvabs, 30}, {gm_sgdrhdkbtd5gr, 18}, {gm_scold1pf1iq8n, 10}, {gm_sj4nhb5mobdan, 36}, {gm_sa16a135q4am6, 12}, {gm_sl7pe4skltkbu, 8}, {gm_s31g9ftlb6lgj, 10}, {gm_saempncqkf91r, 2}};
const gm_tmpl_piece gm_tplmo458jpb0n1e_p[] = {{gm_sim03rp8pjg4e, 43}, {gm_s967vts9f19o3, 10}, {gm_stbjrsoqc456r, 11}, {gm_sqjlosotosjfp, 17}};
const gm_tmpl_piece gm_tplmo7la5fccbum_p[] = {{gm_sric20bq77i34, 30}, {gm_sln8fsf91t26l, 11}};
const gm_tmpl_piece gm_tpln3pn1n1dh0up_p[] = {{gm_su8nnhdqkf7vp, 14}, {gm_spr959sr1jhja, 4}};
const gm_tmpl_piece gm_tpln4k7ltoriuv9_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_slrd70lo3b6iq, 14}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplnc4en2s3t0da_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s2d9sjnr88ud8, 15}, {gm_stuutd7nfq21h, 2}, {gm_sao9h06bhkdja, 25}};
const gm_tmpl_piece gm_tplnr2qhie4t5ta_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sgh0dvu15b9ta, 9}, {gm_sg5gdnrith2i6, 2}, {gm_shrelr880pj0m, 6}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplo4cs7gli8ts2_p[] = {{gm_s03c24qg7i06q, 12}, {gm_s7c8ep4trp7bk, 6}, {gm_sg4nlara1m052, 13}, {gm_suevj69t71tjc, 34}};
const gm_tmpl_piece gm_tplod6iso1fh3co_p[] = {{gm_sauf6ibu7mnba, 4}, {gm_s7c9tkfjfc169, 25}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplog5nd1gr7f5k_p[] = {{gm_sicbi0f2lpkk2, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplotas2madniqp_p[] = {{gm_ssuuud2f0uns5, 8}, {gm_s5m9qimbv7e8k, 2}};
const gm_tmpl_piece gm_tplpl5slbegbu93_p[] = {{gm_se8v3b7tfvt0e, 22}, {gm_sh9ju7u678u0l, 27}};
const gm_tmpl_piece gm_tplpqhpj0im1h7j_p[] = {{gm_si2gdqtjhhpk6, 15}, {gm_sf93gl3ml6fhc, 3}};
const gm_tmpl_piece gm_tplpv6nab1nov2l_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s87e746eia9j4, 5}};
const gm_tmpl_piece gm_tplq0mvos8lisnf_p[] = {{gm_sg5o5gf2u71g7, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplq54tg5m6aueh_p[] = {{gm_sst2khrvr4nus, 9}, {gm_s3sb6rrf98gpi, 19}};
const gm_tmpl_piece gm_tplqbbl1qig0e0s_p[] = {{gm_sa8neoommnpov, 23}, {gm_sf0p9o7g7fr6l, 6}, {gm_saempncqkf91r, 2}};
const gm_tmpl_piece gm_tplqf4sdp4e4jgr_p[] = {{gm_skkn17ehnj0b2, 23}, {gm_sqt8gk1nsci25, 4}};
const gm_tmpl_piece gm_tplqhs9rq8p7che_p[] = {{gm_s8ctm0r9etgnl, 47}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplql7vfevun5ae_p[] = {{gm_s4lj2bemc87jp, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplqstpsk3jkk1c_p[] = {{gm_sdjk9c005ec9t, 12}, {gm_s7nnecs6i9eki, 40}};
const gm_tmpl_piece gm_tplr976guo57cat_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s7hc5dru68qbt, 14}, {gm_se0plntg0il3g, 13}, {gm_s985n04e0mov8, 15}, {gm_s8hhhdlan8pqr, 7}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplrgrenp48d2mr_p[] = {{gm_ssdi9g220if8h, 1}, {gm_shsflvr412bo6, 17}};
const gm_tmpl_piece gm_tplrp27aeu2njq5_p[] = {{gm_smooaouqmm8dj, 1}, {gm_stk8d37tct5rs, 4}, {gm_s1asl1e1tvb0k, 1}, {gm_s34sbia23trj3, 2}, {gm_sa5kad76tohle, 2}};
const gm_tmpl_piece gm_tplrsj391bsgr1p_p[] = {{gm_sonj11h81op8f, 69}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplrtgv8em132rl_p[] = {{gm_s34hhp1ucrags, 11}, {gm_shi7nidbc64qf, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpls5bjfpqmr7e0_p[] = {{gm_sjmhgc2b6rnks, 9}, {gm_sg5gdnrith2i6, 2}};
const gm_tmpl_piece gm_tpls80s4u4ujepk_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_spm33surstj1l, 7}, {gm_sf9regh1oaao3, 13}, {gm_s81trlqpvp2do, 10}, {gm_sg5gdnrith2i6, 2}, {gm_sjcm18p35o9rq, 3}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplsk9b8o9jgshf_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sb11lrfd85gub, 13}, {gm_sdfa87va44k3m, 23}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplslqhr3ac3ilc_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_stkc6efbvodm1, 13}};
const gm_tmpl_piece gm_tplsnrba0kus10a_p[] = {{gm_som0q53jqvjh3, 4}, {gm_s0rme3mhdbdsd, 12}, {gm_smooaouqmm8dj, 1}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplt1si3io9mdpe_p[] = {{gm_stmsadvf54k73, 2}, {gm_sjnv3p8t49clu, 8}, {gm_sse5id8rmv069, 7}, {gm_sm4ujt9jgj9au, 7}, {gm_sjfqm9gvu1om9, 7}};
const gm_tmpl_piece gm_tplt3d4sltsd44m_p[] = {{gm_sf5brl3u7mr5h, 6}, {gm_sg5gdnrith2i6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplt5ks894658kl_p[] = {{gm_sahd19pngn4vn, 13}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplthkeg7jngn6q_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s8r83g99aqvfj, 51}};
const gm_tmpl_piece gm_tplu445e39mmi7b_p[] = {{gm_sjchflvcl3bfj, 8}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplubjng587610o_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplud75n1k6o39i_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sovn1qud9dmh0, 69}};
const gm_tmpl_piece gm_tpluetglub2muf2_p[] = {{gm_svsf0pu3t8u6m, 6}, {gm_sqcjuf1r2epl2, 6}};
const gm_tmpl_piece gm_tplugmq0iksatjg_p[] = {{gm_s7s5thcg1q6e2, 25}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpluuksm24afvp0_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sbbucsktpih4c, 43}};
const gm_tmpl_piece gm_tplv9sqjp27m76e_p[] = {{gm_s5kue8bfcvqfr, 26}, {gm_sbpf3hgo18oq5, 51}, {gm_sjnkguo0atpm5, 2}};
const gm_tmpl_piece gm_tplvdf3kbq8rjbi_p[] = {{gm_svkk03nujpn4k, 7}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplvf2bf6hftf4i_p[] = {{gm_se8cpd8s09lkc, 12}, {gm_s221m8qkvkf71, 22}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplvm3qupt9dved_p[] = {{gm_s62k5o20indcj, 11}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplvm7e7lfhcheu_p[] = {{gm_stpdu6olnph3l, 32}, {gm_sr04t1tcf6jsd, 5}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplvv610d042tt6_p[] = {{gm_sauf6ibu7mnba, 4}, {gm_s3e9133b3pasn, 2}, {gm_sj6enltl2qi3c, 20}, {gm_sr4qbrk6tlgaa, 0}};
const gm_type gm_tya1ut6jr0fc = {.size = 1, .align = 1, .name = "Cc", .kind = GM_K_UNION, .nvariants = 10, .variants = gm_tya1ut6jr0fc_v, .tag_offset = 0, .payload_offset = 0, .tag_size = 1, .bits = 8, .tag_signed = false};
const gm_type gm_tya1ut6jr0fc;
const gm_type gm_tyiiln09e647 = {.size = 16, .align = 16, .kind = GM_K_INT, .bits = 128, .is_signed = true};
const gm_type gm_tyiiln09e647;
const uint32_t gm_tpl00cra9g0k45s_i[] = {0u, 1u};
const uint32_t gm_tpl0e782j7cr191_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl0lggla435q5r_i[] = {0u};
const uint32_t gm_tpl0qlvf3bfgtip_i[] = {0u, 1u};
const uint32_t gm_tpl0sb47rg6hcij_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl149k5asebpko_i[] = {0u};
const uint32_t gm_tpl1dleoebfmvhp_i[] = {0u, 1u};
const uint32_t gm_tpl1f5t4gadpj5n_i[] = {0u};
const uint32_t gm_tpl1g1lh0kp24oa_i[] = {0u, 1u};
const uint32_t gm_tpl1lj3ah7qeq42_i[] = {0u};
const uint32_t gm_tpl1ut7q7afn48u_i[] = {0u, 1u};
const uint32_t gm_tpl24fci6dm83eo_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl2aofg9dsfuds_i[] = {0u, 1u};
const uint32_t gm_tpl2re1r0fre48m_i[] = {0u};
const uint32_t gm_tpl32a3esdpchum_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl335dut97l9dl_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl352s0p85j412_i[] = {0u};
const uint32_t gm_tpl43224j8old0s_i[] = {0u};
const uint32_t gm_tpl43ga74tkr85q_i[] = {0u};
const uint32_t gm_tpl4aenjc55fjmk_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl4clb07vpsm45_i[] = {0u, 1u};
const uint32_t gm_tpl4ibp8q7a1cpp_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl4phv0vr9as7f_i[] = {0u, 1u};
const uint32_t gm_tpl578lpoev0s9s_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tpl59lqltdr0h0r_i[] = {0u};
const uint32_t gm_tpl5igv3ckbutrp_i[] = {0u};
const uint32_t gm_tpl5rd4283boomi_i[] = {0u};
const uint32_t gm_tpl60bi48lvp2qn_i[] = {0u};
const uint32_t gm_tpl6q4b2p6tude6_i[] = {0u};
const uint32_t gm_tpl7apsnqatih57_i[] = {0u};
const uint32_t gm_tpl7jcipkfrf2s5_i[] = {0u};
const uint32_t gm_tpl7kp6007qjdtb_i[] = {0u};
const uint32_t gm_tpl8bar0du85qu4_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl8ibqu193m6kd_i[] = {0u};
const uint32_t gm_tpl8in37qe3omcj_i[] = {0u};
const uint32_t gm_tpl8lt5kipnmd64_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl9ft3vu1e30uh_i[] = {0u};
const uint32_t gm_tpl9ibjmfjq0iar_i[] = {0u};
const uint32_t gm_tpl9l4fqsojrjsa_i[] = {0u};
const uint32_t gm_tpl9p5406jtlms7_i[] = {0u};
const uint32_t gm_tpl9v8qcr7jilen_i[] = {0u, 1u};
const uint32_t gm_tpl9vu8tqcv1d9s_i[] = {0u, 1u};
const uint32_t gm_tpla6b7o385jo3o_i[] = {0u};
const uint32_t gm_tplalgvrfo85soq_i[] = {0u};
const uint32_t gm_tplamv2e4uailq7_i[] = {0u, 1u};
const uint32_t gm_tplaoj5r4tauejk_i[] = {0u};
const uint32_t gm_tplaos6tmpdtrie_i[] = {0u, 1u};
const uint32_t gm_tplastf5j9ge45b_i[] = {0u};
const uint32_t gm_tplb0pnfmak0d3p_i[] = {0u};
const uint32_t gm_tplb1gestv9ofck_i[] = {0u, 1u};
const uint32_t gm_tplb52vln6fobrq_i[] = {0u};
const uint32_t gm_tplbckos3fl05qe_i[] = {0u, 1u};
const uint32_t gm_tplbgu1ah9e6d87_i[] = {0u};
const uint32_t gm_tplbo9m7g1k1pso_i[] = {0u, 1u};
const uint32_t gm_tplc2ekf83ggtj3_i[] = {0u, 1u, 2u};
const uint32_t gm_tplcre592qvlrqu_i[] = {0u, 1u};
const uint32_t gm_tplcudcaj1iluqd_i[] = {0u, 1u};
const uint32_t gm_tpldhlg8liga08k_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpldueenbh2sgd4_i[] = {0u, 1u};
const uint32_t gm_tpldvbj2judb6g5_i[] = {0u};
const uint32_t gm_tple4tgekhme8ch_i[] = {0u};
const uint32_t gm_tple9knq1gkrpqp_i[] = {0u, 1u};
const uint32_t gm_tpleeuqgcr11ngn_i[] = {0u, 1u, 2u};
const uint32_t gm_tpleg5u95laqcd0_i[] = {0u, 1u, 2u};
const uint32_t gm_tplegelorakvcn7_i[] = {0u};
const uint32_t gm_tplenbiibap8tk7_i[] = {0u, 1u};
const uint32_t gm_tplf13m40qk0qd0_i[] = {0u};
const uint32_t gm_tplf1f7h0f1fo1f_i[] = {0u};
const uint32_t gm_tplf579fe8ol0qp_i[] = {0u, 1u, 2u};
const uint32_t gm_tplfl8u4bjhlh1k_i[] = {0u};
const uint32_t gm_tplfuemip10iqt4_i[] = {0u, 1u, 2u};
const uint32_t gm_tplg0lh6vujmm6o_i[] = {0u};
const uint32_t gm_tplg2qlrjk1sunc_i[] = {0u};
const uint32_t gm_tplg575kk57c4i8_i[] = {0u, 1u};
const uint32_t gm_tplgniq1bprrgpo_i[] = {0u, 1u, 2u};
const uint32_t gm_tplgnp9u7qeb3h6_i[] = {0u, 1u};
const uint32_t gm_tplhcdgfv6kmmph_i[] = {0u, 1u};
const uint32_t gm_tplhp4k6h527j3k_i[] = {0u, 1u, 2u};
const uint32_t gm_tplhphg08jcb4qr_i[] = {0u};
const uint32_t gm_tpli3i5m2srtl1a_i[] = {0u};
const uint32_t gm_tplibfhnj0illo7_i[] = {0u, 1u};
const uint32_t gm_tplicuqpjvsak60_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplipqn9urt53l3_i[] = {0u};
const uint32_t gm_tpliu52igp1lbt6_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplj59nljfnis09_i[] = {0u, 1u, 2u};
const uint32_t gm_tpljc7kqi31f4d2_i[] = {0u};
const uint32_t gm_tpljlq7g92vhf83_i[] = {0u, 1u};
const uint32_t gm_tplk13976gpibvh_i[] = {0u};
const uint32_t gm_tplk2nk1v0q7fq6_i[] = {0u};
const uint32_t gm_tplk7hjamhd5jcl_i[] = {0u, 1u, 2u};
const uint32_t gm_tplka8uag807gql_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tplkd07482m1uv1_i[] = {0u, 1u};
const uint32_t gm_tplkqsnkpnsqknj_i[] = {0u};
const uint32_t gm_tplkrvsk434n0j1_i[] = {0u, 1u};
const uint32_t gm_tpll1t63hmppo21_i[] = {0u};
const uint32_t gm_tpll60ng9eo3ai8_i[] = {0u};
const uint32_t gm_tpll9g0ell7ocpk_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tpllni7ogbav7ln_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tpllovel7a2ips1_i[] = {0u, 1u};
const uint32_t gm_tpllqbinchipsao_i[] = {0u, 1u};
const uint32_t gm_tplm511o9lpn0tb_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplmj3d4h2pi7q3_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplmn77qas0g7s4_i[] = {0u};
const uint32_t gm_tpln54me92nbia5_i[] = {0u};
const uint32_t gm_tpln8ual3f7nvfq_i[] = {0u};
const uint32_t gm_tplne0l0lciidvr_i[] = {0u, 1u};
const uint32_t gm_tplnevoink17fov_i[] = {0u, 1u};
const uint32_t gm_tplni8hldscvkpt_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplnm0o65j76qg0_i[] = {0u, 1u};
const uint32_t gm_tplo38nq02vgfo5_i[] = {0u};
const uint32_t gm_tplo66949vs5pfo_i[] = {0u, 1u};
const uint32_t gm_tplob0n62u6gqqu_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tplolsc5tfmth66_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplpfavv7btb1m5_i[] = {0u, 1u};
const uint32_t gm_tplpkq4i4j83tmk_i[] = {0u};
const uint32_t gm_tplpl5slbegbu93_i[] = {0u};
const uint32_t gm_tplpnk24geo6qd8_i[] = {0u, 1u};
const uint32_t gm_tplqg9a6t74ffg7_i[] = {0u, 1u};
const uint32_t gm_tplqjo10upi8bs6_i[] = {0u};
const uint32_t gm_tplqn8qbim70q76_i[] = {0u, 1u};
const uint32_t gm_tplqrbhvccemc9k_i[] = {0u};
const uint32_t gm_tplr6gpvg4qprtn_i[] = {0u};
const uint32_t gm_tplrmoc4ag4eqrb_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplrpvalpqjvipe_i[] = {0u, 1u};
const uint32_t gm_tpls5bjfpqmr7e0_i[] = {0u};
const uint32_t gm_tpls85ptecv5rkj_i[] = {0u};
const uint32_t gm_tplsf6r3t44km8l_i[] = {0u, 1u};
const uint32_t gm_tplsium7cte609m_i[] = {0u};
const uint32_t gm_tplspgpn4qu6rd4_i[] = {0u};
const uint32_t gm_tplsr04d24s66dg_i[] = {0u};
const uint32_t gm_tplsrr43aau9tgs_i[] = {0u};
const uint32_t gm_tplt6nq68u4co32_i[] = {0u, 1u, 2u};
const uint32_t gm_tplthkeg7jngn6q_i[] = {0u};
const uint32_t gm_tplu0n2ra1s30o8_i[] = {0u, 1u};
const uint32_t gm_tplu2g08gg1kb39_i[] = {0u};
const uint32_t gm_tplu3gnb6pu4f3h_i[] = {0u, 1u};
const uint32_t gm_tplua69gir871ue_i[] = {0u};
const uint32_t gm_tpluduaa40ad285_i[] = {0u};
const uint32_t gm_tpluetglub2muf2_i[] = {0u};
const uint32_t gm_tplupuvr4efpn1v_i[] = {0u};
const uint32_t gm_tpluuksm24afvp0_i[] = {0u};
const uint32_t gm_tplv5b4msneucvg_i[] = {0u};
const uint32_t gm_tplvh6h6ohtn4gb_i[] = {0u};
const uint32_t gm_tplvi7pmohm1ihu_i[] = {0u};
const uint32_t gm_tplvs00lnqri3p8_i[] = {0u, 1u, 2u};
const uint8_t gm_c0cgpgdcro7[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c0fhj0gi05s[2] __attribute__((aligned(1))) = {111,114};
const uint8_t gm_c0g9i7mhq15[4] __attribute__((aligned(1))) = {1,2,8,9};
const uint8_t gm_c0j44rfmkni[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,111,95,99,95,102,110};
const uint8_t gm_c0u09tvsmdv[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c0ug5g365mp[12] __attribute__((aligned(1))) = {101,109,112,116,121,45,98,114,97,110,99,104};
const uint8_t gm_c159audur3k[18] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,115,108,97,98,95,117,115,101,100};
const uint8_t gm_c23k1krmdun[8] __attribute__((aligned(1))) = {105,110,100,101,120,95,111,102};
const uint8_t gm_c2keo1qaake[2] __attribute__((aligned(1))) = {99,120};
const uint8_t gm_c2t4q8gsqsl[3] __attribute__((aligned(1))) = {97,110,100};
const uint8_t gm_c378qsc78ck[15] __attribute__((aligned(1))) = {103,109,95,116,104,114,101,97,100,95,115,116,97,99,107};
const uint8_t gm_c3i8biff6gm[11] __attribute__((aligned(1))) = {79,112,101,110,79,112,116,105,111,110,115};
const uint8_t gm_c4f2cgckmo6[7] __attribute__((aligned(1))) = {99,111,109,112,108,101,120};
const uint8_t gm_c52um7bf20r[23] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,116,111,109,105,99,95,97,117,120,95,108,111,97,100};
const uint8_t gm_c59qnp0q4ms[63] __attribute__((aligned(1))) = {97,32,96,100,101,102,101,114,96,32,111,114,32,96,101,114,114,100,101,102,101,114,96,32,116,104,97,116,32,105,115,32,116,104,101,32,108,97,115,116,32,115,116,97,116,101,109,101,110,116,32,111,102,32,105,116,115,32,98,108,111,99,107};
const uint8_t gm_c5c1k4hoivo[20] __attribute__((aligned(1))) = {98,117,105,108,100,32,114,117,110,32,116,101,115,116,32,98,101,110,99,104};
const uint8_t gm_c6bnchvcedv[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,104,101,99,107,95,111,117,116};
const uint8_t gm_c6iptqebh84[6] __attribute__((aligned(1))) = {99,102,108,97,103,115};
const uint8_t gm_c7gukvo7rv6[19] __attribute__((aligned(1))) = {103,109,95,111,118,101,114,102,108,111,119,95,104,97,110,100,108,101,114};
const uint8_t gm_c82vphsr7gl[39] __attribute__((aligned(1))) = {108,105,115,116,32,116,104,101,32,114,117,108,101,115,32,97,110,100,32,116,104,101,105,114,32,100,101,102,97,117,108,116,32,108,101,118,101,108,115};
const uint8_t gm_c8gbqs1el1o[5] __attribute__((aligned(1))) = {100,101,100,117,112};
const uint8_t gm_c8pjqouuqsv[13] __attribute__((aligned(1))) = {117,115,101,108,101,115,115,45,100,101,102,101,114};
const uint8_t gm_c91cd7lu02a[10] __attribute__((aligned(1))) = {103,109,95,114,101,115,111,108,118,101};
const uint8_t gm_c97e91sa19p[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,112,116,114,95,116,97,103,103,101,100};
const uint8_t gm_c9agl51horb[10] __attribute__((aligned(1))) = {103,109,95,99,108,95,122,111,110,101};
const uint8_t gm_c9cch2tm6i7[13] __attribute__((aligned(1))) = {103,109,95,104,101,97,112,95,97,108,108,111,99};
const uint8_t gm_c9m64jr0d3h[21] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,104,101,97,112,95,112,97,114,116,95,101,110,100};
const uint8_t gm_c9oe5gg82p1[2] __attribute__((aligned(1))) = {45,119};
const uint8_t gm_c9s1bhtkua2[18] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,109,105,115,97,108,105,103,110,101,100};
const uint8_t gm_c9ulu8vmran[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,121,115,95,101,110,100};
const uint8_t gm_ca17ie33vf7[13] __attribute__((aligned(1))) = {103,109,95,115,112,101,99,95,114,97,100,105,120};
const uint8_t gm_caip1m9o9dh[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,120,115,95,108,101,110};
const uint8_t gm_cajeglacjl3[18] __attribute__((aligned(1))) = {116,101,115,116,45,119,105,116,104,111,117,116,45,99,104,101,99,107};
const uint8_t gm_cas4sbdf6ub[12] __attribute__((aligned(1))) = {116,104,114,101,97,100,95,108,111,99,97,108};
const uint8_t gm_cbnmddokmnh[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,104,101,97,112,95,112,97,114,116};
const uint8_t gm_cbt7geuvcis[3] __attribute__((aligned(1))) = {109,97,120};
const uint8_t gm_cc482krsenj[23] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,114,101,102,114,101,115,104,95,111,117,116,95,112,116,114};
const uint8_t gm_cck3vc149v3[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,111,95,99,95,102,110};
const uint8_t gm_ccq1ic72nb2[14] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,117,110,119,114,97,112};
const uint8_t gm_cd2o7e5h220[15] __attribute__((aligned(1))) = {103,109,95,99,104,95,114,101,103,105,111,110,95,97,116};
const uint8_t gm_cd486pgpfc0[14] __attribute__((aligned(1))) = {103,109,95,115,99,114,97,116,99,104,95,116,111,112};
const uint8_t gm_cdeitfka372_2[1] __attribute__((aligned(1))) = {6};
const uint8_t gm_cdvl4a09e32[18] __attribute__((aligned(1))) = {103,97,109,109,97,32,99,97,110,110,111,116,32,99,104,101,99,107};
const uint8_t gm_ce18s89m2u2[35] __attribute__((aligned(1))) = {99,104,101,99,107,32,98,117,105,108,100,32,114,117,110,32,116,101,115,116,32,98,101,110,99,104,32,108,105,110,116,32,102,105,120};
const uint8_t gm_ce25dls3u3j[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,113,117,105,101,115,99,101};
const uint8_t gm_ce521kfovcl[6] __attribute__((aligned(1))) = {103,109,95,114,111,112};
const uint8_t gm_ce543dic6fe[6] __attribute__((aligned(1))) = {105,105,105,105,58,105};
const uint8_t gm_cenbs8unhg6[4] __attribute__((aligned(1))) = {103,111,116,111};
const uint8_t gm_cgl3c0oijit[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,114,97,112,95,102,110};
const uint8_t gm_cgmt38nbmrp[17] __attribute__((aligned(1))) = {35,108,105,110,101,32,71,77,95,67,95,83,79,85,82,67,69};
const uint8_t gm_cgubaa9i3ph[9] __attribute__((aligned(1))) = {105,105,105,105,105,105,105,58,105};
const uint8_t gm_cgulv3d2peg[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,102,49,54,95,115,101,116};
const uint8_t gm_ch70o9r96kg[16] __attribute__((aligned(1))) = {48,49,50,51,52,53,54,55,56,57,97,98,99,100,101,102};
const uint8_t gm_ch8vssm8l18[20] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,115,121,110,99,95,111,98,106};
const uint8_t gm_chdt6dfri26[2] __attribute__((aligned(1))) = {105,58};
const uint8_t gm_ci55cfu45il[1] __attribute__((aligned(8))) = {0};
const uint8_t gm_ci7lmabjiao[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_cidin35pum3[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,109,117,108,104,105,95,117};
const uint8_t gm_cif30m7e0qt[15] __attribute__((aligned(1))) = {103,109,95,116,104,114,101,97,100,95,115,112,97,119,110};
const uint8_t gm_cifoj5336qd[18] __attribute__((aligned(1))) = {99,111,110,115,116,97,110,116,45,99,111,110,100,105,116,105,111,110};
const uint8_t gm_cii46np4h0j[14] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,117,110,119,114,97,112};
const uint8_t gm_ciuibkufnof[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,114,101,99,111,114,100};
const uint8_t gm_ckflt900gv6[19] __attribute__((aligned(1))) = {103,109,95,97,115,97,110,95,108,101,97,118,101,95,102,105,98,101,114};
const uint8_t gm_cl1679u3lhc[21] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,118,105,101,119,95,108,111,97,100,95,112,116,114};
const uint8_t gm_cl9v6pug2jq[5] __attribute__((aligned(1))) = {97,108,108,111,99};
const uint8_t gm_clj49qvgrpn[3] __attribute__((aligned(1))) = {99,116,108};
const uint8_t gm_clk7tk9kjif[7] __attribute__((aligned(1))) = {105,108,105,105,105,105,58};
const uint8_t gm_clkgmp93f31[6] __attribute__((aligned(1))) = {105,105,105,105,105,58};
const uint8_t gm_cm9aodfhip7[5] __attribute__((aligned(1))) = {110,101,101,100,115};
const uint8_t gm_cmdkb3g3vsh[79] __attribute__((aligned(1))) = {97,32,102,117,110,99,116,105,111,110,32,98,111,100,121,32,111,114,32,96,105,102,96,32,98,114,97,110,99,104,101,115,32,111,102,32,111,110,101,32,101,120,112,114,101,115,115,105,111,110,32,105,110,32,98,114,97,99,101,115,44,32,119,104,105,99,104,32,96,61,62,96,32,119,114,105,116,101,115};
const uint8_t gm_cmur17igjml[14] __attribute__((aligned(1))) = {103,109,95,119,97,115,105,95,115,101,116,95,115,112};
const uint8_t gm_cna7sih2sb1[12] __attribute__((aligned(1))) = {103,109,95,102,115,95,114,101,110,97,109,101};
const uint8_t gm_cnogs6l8tt8[12] __attribute__((aligned(1))) = {103,109,95,97,116,97,103,95,102,105,110,100};
const uint8_t gm_cntbbgg0ksv[5] __attribute__((aligned(1))) = {103,109,95,115,98};
const uint8_t gm_co3n6h3m6ee[10] __attribute__((aligned(1))) = {103,109,95,99,108,95,102,114,101,101};
const uint8_t gm_cq1tjr228o4[5] __attribute__((aligned(1))) = {105,105,105,58,105};
const uint8_t gm_cq9lk6ce28a[4] __attribute__((aligned(1))) = {99,104,97,114};
const uint8_t gm_cqm5n0ldo0h[13] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,99,111,110,116};
const uint8_t gm_cqnl7knnepi[14] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,107,101,121,101,100};
const uint8_t gm_cqth171db5e[5] __attribute__((aligned(1))) = {46,100,97,116,97};
const uint8_t gm_cr6uj7150ti[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,101,120,112,111,115,101,100,95,97,116};
const uint8_t gm_cr9tkd1skqs[4] __attribute__((aligned(1))) = {80,114,111,99};
const uint8_t gm_crthrtmpk9i[2] __attribute__((aligned(1))) = {45,83};
const uint8_t gm_crvo8fse4ep[18] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,102,114,101,101,95,115,105,122,101,100};
const uint8_t gm_cs9chjaevv8[11] __attribute__((aligned(1))) = {103,109,95,102,115,95,99,108,111,115,101};
const uint8_t gm_csbl7a9gd62[15] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,117,110,108,101,110,100};
const uint8_t gm_cscdkaq27uu[10] __attribute__((aligned(1))) = {115,101,108,101,99,116,95,110,116,104};
const uint8_t gm_ctd4c52p0f8[60] __attribute__((aligned(1))) = {35,32,84,104,105,115,32,102,105,108,101,32,105,115,32,103,101,110,101,114,97,116,101,100,32,98,121,32,96,103,97,109,109,97,96,46,32,68,111,32,110,111,116,32,101,100,105,116,32,105,116,32,98,121,32,104,97,110,100,46};
const uint8_t gm_ctdcapglo96[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,105,110,116,95,116,111,95,112,116,114};
const uint8_t gm_cterc4l1j7m[22] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,118,105,101,119,95,115,116,111,114,101,95,112,116,114};
const uint8_t gm_ctqik1e65jr[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,108,111,97,100,95,115,98};
const uint8_t gm_cu1be7458gk[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,105,115,95,102,111,114,101,105,103,110};
const uint8_t gm_cu5dsn94a9p[3] __attribute__((aligned(1))) = {103,101,116};
const uint8_t gm_cu7o6qqamdf[77] __attribute__((aligned(1))) = {96,97,91,117,115,105,122,101,40,105,41,93,96,32,119,104,101,114,101,32,96,105,96,32,104,97,115,32,97,110,32,117,110,115,105,103,110,101,100,32,116,121,112,101,32,97,108,114,101,97,100,121,44,32,119,104,105,99,104,32,97,110,32,105,110,100,101,120,32,109,97,121,32,104,97,118,101};
const uint8_t gm_cubo88ud89t[3] __attribute__((aligned(1))) = {105,105,58};
const uint8_t gm_cunmn6cn3je[11] __attribute__((aligned(1))) = {115,111,114,116,95,98,121,95,107,101,121};
const uint8_t gm_currjt956ml[15] __attribute__((aligned(1))) = {103,109,95,119,97,115,105,95,114,117,110,110,105,110,103};
const uint8_t gm_cv71b3tqo13[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,102,49,54,95,115,101,116};
const uint8_t gm_cvb6p4k5uev[16] __attribute__((aligned(1))) = {103,109,95,115,104,97,50,53,54,95,98,108,111,99,107,115};
const uint8_t gm_cvsek5bei2k[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_s00odc15r3q8f[16] = "invalid value `";
const uint8_t gm_s00pihipe0jga[6] = "ToPtr";
const uint8_t gm_s0147vgtvilnq[19] = "` does not embed `";
const uint8_t gm_s07uh61s060o9[25] = "expected a constant here";
const uint8_t gm_s09tkid4cqjmm[62] = "` is an effect set, not a type; use it after `needs` (\302\24716.6)";
const uint8_t gm_s0doambt0iqhe[4] = "\\u{";
const uint8_t gm_s0ek1hibl01t2[47] = "`^` dereferences a pointer `^T`, but this is `";
const uint8_t gm_s0f7epcithn0r[18] = "kind = GM_K_ARRAY";
const uint8_t gm_s0h9r2boh81d2[65] = "(void *code, void *env, gm_node *cx, const void *d, uintptr_t n)";
const uint8_t gm_s0johk446liuj[28] = "` does not apply to a field";
const uint8_t gm_s0kajv5j53ub7[38] = "not supported by the C back end yet: ";
const uint8_t gm_s0l40gug6qpuq[17] = " && memcmp(mp, \"";
const uint8_t gm_s0nad8bs1qlvl[76] = "the field `{}` of `{}` is visible only in the package of its module (\302\2473.3)";
const uint8_t gm_s0oocf03eil44[6] = " len ";
const uint8_t gm_s12khqa42i680[29] = "a literal is too large for `";
const uint8_t gm_s13b5om17s13f[8] = "{}: {}\012";
const uint8_t gm_s187rb18i1kgk[4] = "Min";
const uint8_t gm_s1crsce68cmnd[20] = "GM_RUN_EXPORT(gm_xt";
const uint8_t gm_s1h3hvq26g2dl[47] = "`{}` is a module, which is not a value (\302\2473.2)";
const uint8_t gm_s1idibqkta392[7] = "value ";
const uint8_t gm_s1lfsmjv8evdo[9] = "a vector";
const uint8_t gm_s1n4l05blor5r[40] = "`_` cannot be the name of a declaration";
const uint8_t gm_s1r58jmps9mcc[7] = "coerce";
const uint8_t gm_s1spbnihet3ou[25] = "-Wl,--thinlto-cache-dir=";
const uint8_t gm_s1tdqlhdsnu5l[14] = "this returns ";
const uint8_t gm_s1tkkenmpa3aa[13] = "source = {}\012";
const uint8_t gm_s1ul47vja8nnc[16] = "gm_cover_counts";
const uint8_t gm_s1vmtsmtbio1j[15] = "cannot create ";
const uint8_t gm_s20t5qopq8n9u[5] = "args";
const uint8_t gm_s23nh5dll9e7l[14] = "` fails with ";
const uint8_t gm_s25vte7651epu[81] = "a declaration in the namespace of a type is a function: `{} :: fn(\342\200\246)` (\302\2477.10)";
const uint8_t gm_s2cggkdrv9tbs[21] = "v{} is in two places";
const uint8_t gm_s2ma5cp41jk1a[7] = "Center";
const uint8_t gm_s2q81sartj882[42] = "gm_alloc_tag({}, {}, {}, {}, {}, {}, {});";
const uint8_t gm_s2qbs3tkjm8mp[25] = "clang compatible (gamma)";
const uint8_t gm_s2svafu2na27p[17] = "`~` on this type";
const uint8_t gm_s2u0i5o1ej1mg[10] = "the URL `";
const uint8_t gm_s2v0mmbl3fojp[55] = "` is visible only in the package of its module (\302\2473.3)";
const uint8_t gm_s31vj4bjbj0gj[36] = "static void gm_init_consts(void) {\012";
const uint8_t gm_s33c56frga5ej[9] = "    {};\012";
const uint8_t gm_s34flpapqdf4s[14] = "--run-test={}";
const uint8_t gm_s3h504f8epu8t[34] = "gm_sview_at((gm_sview){r.b, r.c, ";
const uint8_t gm_s3hali1afgel3[28] = "a fiber's function returned";
const uint8_t gm_s3hrsavigl7la[19] = "to begin the block";
const uint8_t gm_s3k4homl43m7q[74] = "    GM_ST(uint32_t, loc + {}, line);\012    GM_ST(uint32_t, loc + {}, col);\012";
const uint8_t gm_s3kb1s8gjgsi2[9] = "__i386__";
const uint8_t gm_s3ngn7me40qa4[5] = "arch";
const uint8_t gm_s3s6risln4i16[37] = "gm_safe_from_c((void *)({}), {}, {})";
const uint8_t gm_s3svhagp75tqj[38] = "static const uint8_t vs{}[] = {{{}}};";
const uint8_t gm_s3tq0it1q02n5[56] = "gamma: `--brief` writes one file, and {} is a directory";
const uint8_t gm_s41sp7ht9l505[67] = "unknown lint rule `{}` in [lint] (`gamma lint --rules` lists them)";
const uint8_t gm_s42b9o00en8pl[34] = "`{}` is not an operator; use `{}`";
const uint8_t gm_s437q2hupict9[17] = "no handler for `";
const uint8_t gm_s449uaav7f0l0[11] = "--asyncify";
const uint8_t gm_s460n81rl2c9c[5] = "'\\n'";
const uint8_t gm_s467d5cm1d5us[4] = "u32";
const uint8_t gm_s480gcu6od53p[61] = "invalid memory access: write to read-only memory at address ";
const uint8_t gm_s48o8olsbqnph[12] = ".body_cx = ";
const uint8_t gm_s495moo6tjeh0[20] = "the slice method `.";
const uint8_t gm_s49muee7g8vco[14] = "gm_heap_remap";
const uint8_t gm_s4ccl84nrk27k[55] = "cannot read {}: No such file or directory (os error 2)";
const uint8_t gm_s4cdme6b7eogn[56] = "dependency `{}` has both `{}` and `{}`; use one of them";
const uint8_t gm_s4e3q3n6msi6m[6] = ")));\012";
const uint8_t gm_s4hv5fsmnuq3r[15] = "; return 0; }\012";
const uint8_t gm_s4inmcuim4088[46] = "an expression left over from generic checking";
const uint8_t gm_s4puodol85qqo[55] = "an arithmetic operand of a shift must be parenthesized";
const uint8_t gm_s4qg6lddtahb8[4] = "\302\265s";
const uint8_t gm_s4qqlf0cno16q[45] = "{} {} = __builtin_shufflevector({}, {}, {});";
const uint8_t gm_s4t89div5i959[80] = "an array indexed by a type needs a concrete enum type, not the type parameter `";
const uint8_t gm_s4to5figdcmmn[8] = "largest";
const uint8_t gm_s50fbjkgs3ote[11] = "); return ";
const uint8_t gm_s54emlnl8lmoe[38] = ": stream did not contain valid UTF-8\012";
const uint8_t gm_s54jmbv61vfjv[12] = "placeholder";
const uint8_t gm_s557bv2sfqcom[6] = "enum ";
const uint8_t gm_s579fb7l5l6df[3] = "fn";
const uint8_t gm_s589bsqckia3s[8] = "Sys({})";
const uint8_t gm_s5958kaiuh54g[84] = "the members of a tuple compared by `in` must have one type, but found `{}` and `{}`";
const uint8_t gm_s5a8tr3bqnvlb[9] = "&gm_ga{}";
const uint8_t gm_s5cmg64f6av8k[70] = "internal error: an integer operator on a value that is not an integer";
const uint8_t gm_s5cpmumv7vkcr[7] = "error\012";
const uint8_t gm_s5dhdddu73608[25] = "unwrap of error value {}";
const uint8_t gm_s5ea2jdgum6o9[33] = ") gm_trap(\"integer overflow in `";
const uint8_t gm_s5eb9k2jqm2rq[71] = "\012Print a section with `gamma spec <section>`, e.g. `gamma spec 12.3`.\012";
const uint8_t gm_s5fp4pem84feo[14] = ", &ev, &evn);";
const uint8_t gm_s5glpb7fbtk4c[27] = "GM_ST(void *, (uint8_t *)&";
const uint8_t gm_s5hr2c7nkokp9[70] = "`, whose operations can exit or suspend, unless it handles it (\302\2478.8)";
const uint8_t gm_s5k6emuk51u47[27] = "` is not defined on floats";
const uint8_t gm_s5kvaetfehsvi[13] = "is_signed = ";
const uint8_t gm_s5n7j87m9k09e[36] = "`{}` requires {} operands, not `{}`";
const uint8_t gm_s5ndb61nne1fg[58] = "`: `subdir` must be a relative path inside the repository";
const uint8_t gm_s5qukklsuqpi4[17] = "unused-parameter";
const uint8_t gm_s5rv6umk4akl0[6] = "while";
const uint8_t gm_s5s758m9u7gle[26] = "gm_cancel_cont(inst->fw, ";
const uint8_t gm_s5uu882g5sn42[11] = "({}){} [0]";
const uint8_t gm_s5v7o1bkddp5s[7] = "unpack";
const uint8_t gm_s64vef3if6vik[23] = "to close `pub(package`";
const uint8_t gm_s65qt8qo64cje[3] = "-o";
const uint8_t gm_s66b184memqnd[4] = " > ";
const uint8_t gm_s66fbu3uhl900[20] = "unknown lint rule `";
const uint8_t gm_s6ab2s9s2fif9[9] = ")) | (((";
const uint8_t gm_s6aiq6b6gsv1o[18] = "character literal";
const uint8_t gm_s6cchf3tcs9e4[21] = "` has no operation `";
const uint8_t gm_s6ecg17hs903q[9] = ".next = ";
const uint8_t gm_s6iln1emufss5[20] = "unmatched closing `";
const uint8_t gm_s6jmmtcldo3oo[6] = ", 4, ";
const uint8_t gm_s6mbgmftd5pen[18] = "gm_nt_flight_copy";
const uint8_t gm_s6r46262afe2h[7] = ")) - (";
const uint8_t gm_s6sv4vhunlp6l[9] = " became ";
const uint8_t gm_s6ths5rchgo8g[6] = "fn {}";
const uint8_t gm_s6u49d04cqlg1[17] = "the clause for `";
const uint8_t gm_s6uj264q9k1a4[14] = "gm_nt_mulhi_s";
const uint8_t gm_s6uo8vuok1rk4[10] = "name = {}";
const uint8_t gm_s70ks96e05b2g[39] = "static int gm_entry{}(gm_node *cx) {{\012";
const uint8_t gm_s727uqd76kmdk[31] = "control character in a comment";
const uint8_t gm_s73vt0nuu7890[28] = "` (supplied by this spread)";
const uint8_t gm_s77fggjckb5ln[41] = "the directory {} exists and is not empty";
const uint8_t gm_s77n5hibks91d[30] = "gm_format(&{}, {}, {}, true);";
const uint8_t gm_s782upvbe60fj[42] = "` is never assigned: declare it with `::`";
const uint8_t gm_s79fsf3j19oj8[39] = "if ({} != 0) memmove({}, {}, {} * {});";
const uint8_t gm_s7cu0m5qc7arr[43] = " repl; :help for commands, :quit to leave\012";
const uint8_t gm_s7fl8t4aje2e7[24] = "{} {} = ({})({} {} {});";
const uint8_t gm_s7fto4aj9q7su[5] = "Sub(";
const uint8_t gm_s7gn2sla7drif[3] = "nf";
const uint8_t gm_s7i80akiq0d95[5] = "Hash";
const uint8_t gm_s7j165k7b6shl[32] = "double free of heap block {:#x}";
const uint8_t gm_s7qhcf46f682d[21] = "kind = GM_K_OPTIONAL";
const uint8_t gm_s7t1ot7rgnuch[11] = ", (double)";
const uint8_t gm_s7umjdfqes00m[52] = "`{}` needs an element for every variant: missing {}";
const uint8_t gm_s80ocbi8o2m9t[37] = "if (!{}) gm_trap_unwrap({}, {}, {});";
const uint8_t gm_s816k7tjkmf5c[6] = "gm_nt";
const uint8_t gm_s84p47580vnhr[12] = "proc_launch";
const uint8_t gm_s86hrpo8kpcjh[24] = "compiler/native/licm.gm";
const uint8_t gm_s87cn2r2lvr9o[11] = "        {&";
const uint8_t gm_s87ihcal2vicq[10] = " gm_gr = ";
const uint8_t gm_s89ntm9oqg9m0[12] = "views_begin";
const uint8_t gm_s89somet4imo6[40] = "main :: fn() -> IoError!() needs {} {{\012";
const uint8_t gm_s8gkio2134kd6[70] = "this array lives until the end of the block of the statement it is in";
const uint8_t gm_s8krlr0c92m1s[15] = ",\"end_offset\":";
const uint8_t gm_s8o3vqolbfl8t[11] = "clock_wall";
const uint8_t gm_s8ok287s0vtoq[38] = "the `url` of dependency `{}` is empty";
const uint8_t gm_s8om6eh91209b[19] = "test-without-check";
const uint8_t gm_s8pk5tcnrk6p2[8] = "LaneMin";
const uint8_t gm_s8q575q0mjt4k[6] = " the ";
const uint8_t gm_s8r83g99aqvfj[52] = "` does not exist on a freestanding target (\302\2473.7.1)";
const uint8_t gm_s8r9ck2pas87p[27] = "; `gamma spec` lists them\012";
const uint8_t gm_s8sv6qdepk5ba[4] = "std";
const uint8_t gm_s8sv99c8q8gbc[71] = "`, since a field has a type with invalid bit patterns; build it with `";
const uint8_t gm_s8vc2vnteckpm[21] = " is out of bounds: `";
const uint8_t gm_s91mn5q6gq6th[66] = "if ({} > {} || {} > (uintptr_t){}) gm_trap_slice({}, {}, {}, {});";
const uint8_t gm_s97q11qpdjac4[16] = "an enum literal";
const uint8_t gm_s9hdvuc1np1st[10] = "trap: {}\012";
const uint8_t gm_s9ho62fptngvi[90] = "cannot run `dsymutil`, which gathers the debug information of a build with -g for macOS: ";
const uint8_t gm_s9qu470anjl4i[8] = "warning";
const uint8_t gm_s9r2a03bnhj06[58] = "internal error: a shift by a value that is not an integer";
const uint8_t gm_s9r64t1166q1f[5] = "test";
const uint8_t gm_s9rujqsrrjcho[110] = "` of a `#bits` struct must be `bool`, an integer, an enum with an explicit tag type or another `#bits` struct";
const uint8_t gm_s9sakn2pk9s4e[19] = "l{} is not a local";
const uint8_t gm_s9tjtf1373ti5[5] = "_ = ";
const uint8_t gm_s9tr38mqso4n7[93] = "`needs not` ends the signature: it means the empty effect set, not \"everything but\" (\302\24719.2)";
const uint8_t gm_s9ttitaupbi7k[12] = "split_slots";
const uint8_t gm_s9tvao57trv3v[11] = "gm_nt_bits";
const uint8_t gm_sa02hnnbcobh9[36] = " loc; memset(&loc, 0, sizeof loc);\012";
const uint8_t gm_sa0i49p2cqkrg[5] = "mv{}";
const uint8_t gm_sa0l93d5jbk7k[69] = "destructuring is not allowed at top level; bind each name separately";
const uint8_t gm_sa1fi6rhoit0d[20] = "{}({}) => {}.{}({})";
const uint8_t gm_sa525m041ir3n[17] = "does not target ";
const uint8_t gm_sa66bmdtvuttp[34] = "] = gm_safe_from_c(GM_LD(void *, ";
const uint8_t gm_sadro4rtbl6pp[16] = ".note.GNU-stack";
const uint8_t gm_saernrvgg12g8[38] = "` is used after it was freed (\302\24715.6)";
const uint8_t gm_sahl5dv94ffdp[64] = "this `if` is a fallback or a chain: write it with `or` or `and`";
const uint8_t gm_saja8vc684oud[41] = "invalid `git` URL of dependency `{}`: {}";
const uint8_t gm_salin070nim24[30] = "signed integer or float lanes";
const uint8_t gm_san7he7q20qtj[7] = "__size";
const uint8_t gm_saoprtd6rfhf7[4] = ")->";
const uint8_t gm_saq0ier99o235[35] = "` cannot take a receiver of type `";
const uint8_t gm_sar4n0d7fnemh[16] = "declare `#tied(";
const uint8_t gm_sasgv00j2p5nu[18] = "--connect-timeout";
const uint8_t gm_sat5jmu7f8npq[30] = "`{` or `=>` to begin the body";
const uint8_t gm_sb2nfo787ropg[6] = "the `";
const uint8_t gm_sb35te3dpkhv1[13] = " = bits-get ";
const uint8_t gm_sb3sdaa9odag6[13] = "capabilities";
const uint8_t gm_sb4m5qm2daehm[22] = "compiler/check/soa.gm";
const uint8_t gm_sbbd5pf6q1pg0[36] = "    if (!{}({}, {})) return false;\012";
const uint8_t gm_sbe3dkgg2eh0v[29] = "{} = (uint8_t)({} == {}ULL);";
const uint8_t gm_sbe9uv194cpmc[16] = "` (known keys: ";
const uint8_t gm_sbf1f7fu8bvpt[5] = " or ";
const uint8_t gm_sbfc2b8kquvq8[9] = "float 0x";
const uint8_t gm_sbgcsq0m3astj[43] = "this `if` gives the value of its condition";
const uint8_t gm_sbhui4f7fb5q5[9] = "Variants";
const uint8_t gm_sbjj41cb5lph3[60] = "internal error: unresolved coercion reached the interpreter";
const uint8_t gm_sblsu018nl4o3[3] = "cc";
const uint8_t gm_sbq9k9kvdokbf[20] = "compiler/pkg/git.gm";
const uint8_t gm_sbsb3nmbfgbv2[4] = "Hex";
const uint8_t gm_sbsu8rcurukea[25] = "this operator on `bool`s";
const uint8_t gm_sbueu6r1s1h3m[21] = ": its success type `";
const uint8_t gm_sbui4p06qp6ck[29] = "((((unsigned __int128)1) << ";
const uint8_t gm_sbupitjaj376b[34] = " m;\012    memset(&m, 0, sizeof m);\012";
const uint8_t gm_sc0gdocdik6sv[7] = "<item>";
const uint8_t gm_sc1u2cdj0a900[19] = ", gm_safe_bytes(cn";
const uint8_t gm_sc45n9q2m9lve[24] = "integer overflow in `-`";
const uint8_t gm_sc61gdfjf1pvd[38] = " names cannot destructure a tuple of ";
const uint8_t gm_sccadmt684uri[23] = "invalid library name `";
const uint8_t gm_scd599tsljaee[5] = "Cast";
const uint8_t gm_scdj734mhh9f0[17] = "__atomic_load_n(";
const uint8_t gm_scj1kuqp0242l[6] = "gm_hd";
const uint8_t gm_scnj362636897[25] = "a temporary `#soa` array";
const uint8_t gm_scold1pf1iq8n[11] = ", .hctx = ";
const uint8_t gm_scq7qb5df34b0[14] = "a declaration";
const uint8_t gm_sct07pl02n02h[27] = "invalid leading zero in {}";
const uint8_t gm_scueeuhqhtotc[30] = "cannot unpack the archive: {}";
const uint8_t gm_sd1d50j1ea4vf[46] = "this `if` gives the negation of its condition";
const uint8_t gm_sd4ibvv64si9n[45] = "internal error: float widening of non-floats";
const uint8_t gm_sd4qrpv3lpilp[4] = "u{}";
const uint8_t gm_sd5fg79k33phf[37] = "static void {}(void *req, gm_cont k)";
const uint8_t gm_sdeq555foclko[3] = "+=";
const uint8_t gm_sdg7bdfivjinb[3] = "Ge";
const uint8_t gm_sdi44r3kug6n6[14] = "gm_node *inst";
const uint8_t gm_sdjbnp04akbbb[50] = "`[_]T(fill: x)` cannot infer the length; write it";
const uint8_t gm_sdlumbvroiufa[3] = "Fs";
const uint8_t gm_sdnjmvrkc1r7r[12] = "gm_with_go(";
const uint8_t gm_sdslahffv7339[17] = "    uint8_t loc[";
const uint8_t gm_se0psjrtkn8ee[11] = "type_index";
const uint8_t gm_se19nf1421e37[4] = "Neg";
const uint8_t gm_se1le44aphtas[15] = " | GM_FFI_PTRS";
const uint8_t gm_se2825l04cfqv[10] = "GM_TRUNC(";
const uint8_t gm_se64as7gfqfsc[36] = ")-1) gm_trap(\"integer overflow in `";
const uint8_t gm_se7gs48u9l3d7[10] = "gen_fiber";
const uint8_t gm_seak3hcpfjfp2[70] = "an array length is a constant `usize` or an enum type (`[E]T`), and `";
const uint8_t gm_sef45itn5vp0c[39] = "    {} = gm_safe_reg_tls(gm_g{}, {});\012";
const uint8_t gm_sefrps06g7jfu[11] = "a slice of";
const uint8_t gm_seg9l1usqbs3j[4] = "Bin";
const uint8_t gm_segcvuj6bu7e4[17] = "positionEncoding";
const uint8_t gm_seor1k5gntiuc[52] = "` needs a package, but no gamma.toml was found for ";
const uint8_t gm_sepo1h9bofnod[30] = "expected {} digits after `{}`";
const uint8_t gm_setv7ejg35cg9[43] = "gamma: the program has no `main` function\012";
const uint8_t gm_seuvbccnpe8q7[9] = "new_body";
const uint8_t gm_sf4qi8ut6u3p1[5] = "\015\012\015\012";
const uint8_t gm_sf7l7ca9coehi[85] = "a type declared inside a function cannot be generic; declare it at top level (\302\2473.5)";
const uint8_t gm_sf9jhv1caf29e[73] = "`and v => d` needs an optional or a result on its left, but this is `{}`";
const uint8_t gm_sf9regh1oaao3[14] = " = __builtin_";
const uint8_t gm_sfd9hctnph9ef[12] = "fs_set_mode";
const uint8_t gm_sfdq8ss0dnpe2[8] = "--rules";
const uint8_t gm_sfiakv2ufbmik[189] = "{} needs the fields of `{}`, which a generic function does not know; a `#soa` of a type parameter has whole elements (`a[i]`), `len`, slicing, `copy_from`, `make_fill` and `free` (\302\2475.6.4)";
const uint8_t gm_sfj8otp2pq7qq[55] = "without the marker it is private to its module (\302\2473.3)";
const uint8_t gm_sfku76mf5fn5d[9] = "fs_close";
const uint8_t gm_sfm6vc4bhnr4s[44] = ", the limit of this implementation (\302\24723.5)";
const uint8_t gm_sfm739ta4hkl2[6] = "_s};\012";
const uint8_t gm_sfm9elkq6bn2e[2] = "`";
const uint8_t gm_sfmofjj2ftrjd[23] = "compiler/native/elf.gm";
const uint8_t gm_sfmon6121k3h6[13] = " y` (\302\24710.5)";
const uint8_t gm_sfpopfqbubj89[35] = "`@type_of(e)` takes one expression";
const uint8_t gm_sfv61btcutqd4[21] = "-Wl,-z,stack-size={}";
const uint8_t gm_sg0997vvtiund[65] = "this calls a function value whose target is not known statically";
const uint8_t gm_sg327tjijokbm[67] = "(x)`, which gives `null` for an integer that is not a tag (\302\2475.11)";
const uint8_t gm_sg4ma9dac967c[10] = "{}{}{}\012{}";
const uint8_t gm_sg4u1qvcufkum[5] = " yet";
const uint8_t gm_sg5uvbf14q54s[21] = " __attribute__(({}))";
const uint8_t gm_sg7920c5gghpv[13] = "gm_heap_free";
const uint8_t gm_sg9102k54psou[16] = "expr_to_pattern";
const uint8_t gm_sg9g5p2e4brnh[62] = "{}:{}: dependency `{}` is a url dependency; run `gamma fetch`";
const uint8_t gm_sgbumttiou4de[8] = "effects";
const uint8_t gm_sgc342kkehoor[18] = "gm_safe_cstr_len(";
const uint8_t gm_sgdvb6gobbii2[8] = "    {}\012";
const uint8_t gm_sgh0dvu15b9ta[10] = "((void *)";
const uint8_t gm_sghk06svnbp7m[40] = "too many arguments: the function takes ";
const uint8_t gm_sgls2f653rbea[17] = "parse_effect_lit";
const uint8_t gm_sgnue6os4vmvd[29] = "compiler/native/emit_wasm.gm";
const uint8_t gm_sgqcrkl2nh339[4] = "Dir";
const uint8_t gm_sgr5hvs6tocci[12] = "from_worker";
const uint8_t gm_sgs4qi36v3o5v[8] = "bit-not";
const uint8_t gm_sgs96ai7rj93j[17] = "compiler/main.gm";
const uint8_t gm_sgvvkov5kvprt[10] = "copy_from";
const uint8_t gm_sh08eitqbtbvu[15] = "; size_t ml = ";
const uint8_t gm_sh08f8dq9lenu[41] = "if the function must take it, name it `_";
const uint8_t gm_sh5k7nstldaeg[7] = " [N]T`";
const uint8_t gm_sh72b32nje74f[15] = "{}{}, {}, {});";
const uint8_t gm_sh9c5r5cfvvh4[32] = " r = __builtin_ia32_pshufb128((";
const uint8_t gm_shcu73rsj445k[13] = ",\"end_line\":";
const uint8_t gm_shes0dtqt9sqq[28] = "{} is not an array or slice";
const uint8_t gm_shfo02nl7ipbi[22] = "parenthesize the type";
const uint8_t gm_shh35vtq9t5v9[17] = "{}.body_cx = {};";
const uint8_t gm_shl0ucmfrvk77[54] = "`--timeout` needs a positive number of seconds, not `";
const uint8_t gm_shmp5rgk5k98e[5] = "<ok>";
const uint8_t gm_shofa8pdml9fb[13] = "pub(package)";
const uint8_t gm_shrelr880pj0m[7] = ", NULL";
const uint8_t gm_shsqur3mdh4ln[41] = "GM_ST(uint{}_t, (uint8_t *)&{} + {}, 0);";
const uint8_t gm_shtf7adqk4241[37] = "`{}` does not apply to `{}` here: {}";
const uint8_t gm_shtiokhdiebr1[3] = "-=";
const uint8_t gm_shtvnkmjp804q[23] = ";\012static void gm_ginit";
const uint8_t gm_shvsrhoqiq5c3[32] = "` takes a result, but this is `";
const uint8_t gm_si2s3gai2c29i[16] = "else capture {}";
const uint8_t gm_si33msf4t0sbn[8] = "--force";
const uint8_t gm_si36esftccfoa[32] = " != 0) (void)gm_safe_check_r(tp";
const uint8_t gm_si3f75dnj7pb9[26] = "more than one input given";
const uint8_t gm_si3gl13ja6i29[7] = "(..x)`";
const uint8_t gm_si430gujtnl9u[11] = "GM_ST(uint";
const uint8_t gm_si4grd8l1q18d[21] = "(\342\200\246)(\342\200\246)` (\302\24716.4)";
const uint8_t gm_sia905jpmeo5f[4] = "=>\012";
const uint8_t gm_sibf0f5c3eevi[44] = "a struct is constructed, never converted: `";
const uint8_t gm_sibhnokbm1m1v[27] = ", which allows it for `{}`";
const uint8_t gm_sif0dkn6qfr02[23] = "gm_safe_val_store_ptr(";
const uint8_t gm_sifq8gd3d748j[36] = "the element for `{}` is given twice";
const uint8_t gm_sigr245qbgr4o[14] = "gm_trap_slice";
const uint8_t gm_sihsae37m31pr[15] = "h = {}({}, h);";
const uint8_t gm_sijd693t5ccnb[4] = "box";
const uint8_t gm_sim03rp8pjg4e[44] = "    for (uintptr_t i = 0; i < n; i++) if (!";
const uint8_t gm_sinmpfqtbo9in[5] = "trap";
const uint8_t gm_sinogveu00g7m[36] = ": the process cannot be waited for\012";
const uint8_t gm_siq7gcq2npt93[138] = ", which UTF-8 encodes in more than one byte, so no byte of UTF-8 text equals it; compare a decoded `u32` code point instead, or write `0x";
const uint8_t gm_siqa65grpcsk9[99] = "an exported function's effects must be empty or `{Sys}`: C callers cannot supply handlers (\302\24719.4)";
const uint8_t gm_sitbu884cbr46[96] = "the `else` of a pattern binding cannot capture an error; match the error with `!e` in a `match`";
const uint8_t gm_sj2ngf6ro6oja[65] = "a generic function cannot have a calling convention other than C";
const uint8_t gm_sj62oio2kg58e[20] = ", &p, sizeof p); }\012";
const uint8_t gm_sj7gfkb5eknah[76] = "gm_unw.kind = {}; gm_unw.frame = {}; gm_unw.label = {}; gm_unw.is_err = {};";
const uint8_t gm_sj7kfef17i9q2[9] = "lir_body";
const uint8_t gm_sj85nechopaet[54] = "internal error: the address of a local without memory";
const uint8_t gm_sj8b32e846r90[11] = "pat-range ";
const uint8_t gm_sjdbk1ada1ddm[8] = ", gm_r)";
const uint8_t gm_sjdv8icqpfhc5[6] = "MacOS";
const uint8_t gm_sjeh66tmmrhop[3] = "kb";
const uint8_t gm_sjfg2291kjugh[4] = "---";
const uint8_t gm_sjfrmur8rvp24[34] = "` (in an instantiation used here)";
const uint8_t gm_sjh9bnndapfc7[13] = "{} (handler)";
const uint8_t gm_sjiaitbr3bp01[10] = "reference";
const uint8_t gm_sjirdmoe0hp1g[80] = ": the tag type of `{}` is `{}`, which `{}` does not hold every value of (\302\2476.5)";
const uint8_t gm_sjkqdj35ksd9p[3] = "wn";
const uint8_t gm_sjm163621vume[50] = "gm_safe_atomic_load_ptr({}, __ATOMIC_SEQ_CST, {})";
const uint8_t gm_sjngmi12bbcu5[30] = "a `match` that no arm matches";
const uint8_t gm_sjq0dshsov83m[20] = "first declared here";
const uint8_t gm_sk04qg20jmac0[4] = "{}\012";
const uint8_t gm_sk0bnuggr6sri[14] = "proc_write_in";
const uint8_t gm_sk2jetusccfle[14] = " = (uint8_t)(";
const uint8_t gm_sk8fkllqjst4j[13] = "builtin type";
const uint8_t gm_sk9je4q2e9rn0[85] = "`{}` is not a type but a generic type; apply it to its arguments: `{}(\342\200\246)` (\302\24716.4)";
const uint8_t gm_ska23dbjvthl3[15] = "renameProvider";
const uint8_t gm_ske6jjg1tns3b[9] = "lines_of";
const uint8_t gm_ske882p1cpf5s[10] = "site_fill";
const uint8_t gm_skg1c046vhqs5[45] = "with completed while {} fiber{} {} suspended";
const uint8_t gm_skj1a463v050q[79] = "if (!gm_unw.kind) gm_trap(\"internal error: a `ctl` clause finished normally\", ";
const uint8_t gm_skj8jeeu8oos3[34] = "(void)gm_safe_check_r({}, 0, {});";
const uint8_t gm_skkpbu0t25nrh[28] = "compiler/check/dead_lint.gm";
const uint8_t gm_sko4cgkdijve3[57] = "`: `archive` must be `sha256:` and 64 hexadecimal digits";
const uint8_t gm_skq72cdqu9i8q[20] = "gm_nt_thread_object";
const uint8_t gm_sks4g7rc6a1af[16] = "(GM_LD(void *, ";
const uint8_t gm_sl34pggfk1a23[38] = "for (size_t {} = 1; {} < {}; {}++) {{";
const uint8_t gm_sl3q52ep6aa53[2] = ".";
const uint8_t gm_sl4ns6hobicht[6] = "range";
const uint8_t gm_sl55obh2ok05j[4] = "{}=";
const uint8_t gm_slasd9g26mfnt[12] = "attribute #";
const uint8_t gm_slbmfdf2lr7u3[15] = "gm_ctl_perform";
const uint8_t gm_slekeb8da8in6[5] = " + 1";
const uint8_t gm_slf2kl43ogurh[17] = "division by zero";
const uint8_t gm_slh6d6uosdbkg[35] = "expected a closing run of exactly ";
const uint8_t gm_slh8704bfprt7[7] = "set_up";
const uint8_t gm_slhtvs1n3f2vk[26] = "__indirect_function_table";
const uint8_t gm_slid0t765a4ff[9] = "store_sb";
const uint8_t gm_slikoo8r5oupm[18] = "this trap message";
const uint8_t gm_sllgtfi45c44a[8] = "archive";
const uint8_t gm_sllrmadmbrcvv[54] = "this condition is always false: the branch never runs";
const uint8_t gm_slmqf5nrs9f6b[13] = "((uint8_t)0)";
const uint8_t gm_slnp0q486l2rc[20] = "gamma: cannot read ";
const uint8_t gm_slphk0n858mv9[13] = " type, not `";
const uint8_t gm_slqtt99r493q9[102] = "`, which points outside the package through other links; links must stay inside the package directory";
const uint8_t gm_slskjtl6alfrd[6] = "clean";
const uint8_t gm_sm06nsg0msdgd[9] = "markdown";
const uint8_t gm_sm1o7qid8a0r2[79] = "`#tied` needs a result that can hold a pointer, but `{}` returns `{}` (\302\24715.7)";
const uint8_t gm_sm1shkb8cv9r4[26] = "` is not a parameter of `";
const uint8_t gm_sm3fgo8acha61[13] = "__riscv_xlen";
const uint8_t gm_sm45hr1ii6g4s[28] = "` after the element, found ";
const uint8_t gm_sm8ces9ugavp2[169] = "{} {{ struct {} *r = (struct {} *)req; gm_node *n = r->n; {} kb; memset(&kb, 0, sizeof kb); memcpy(&kb, &k, sizeof k); (({})n->clauses[{}])(n->env, n->hctx, n, {}); }}\012";
const uint8_t gm_sm9iv4f7cjs9t[62] = "a `while` loop has no value, so `break` takes no operand here";
const uint8_t gm_sma4mtg5oj0hu[6] = ", 0})";
const uint8_t gm_smd1gf1lpun7c[61] = "); const uint8_t *mp = (const uint8_t *)mp_s.ptr; if (ml == ";
const uint8_t gm_smeu8adf6pdko[38] = ")));\012    memset(loc, 0, sizeof loc);\012";
const uint8_t gm_smfprcpea3ibe[10] = "proc_wait";
const uint8_t gm_smglbbtmdmip2[6] = "where";
const uint8_t gm_smhli04hme60d[30] = "unknown format spec `{{:{}}}`";
const uint8_t gm_smhs805pum0dn[26] = "top-level intrinsic calls";
const uint8_t gm_smi7k9v6u7cmo[11] = "`@type_of`";
const uint8_t gm_smk33hl0qg9hs[4] = "h{}";
const uint8_t gm_sml8k4s0jrt7p[62] = "static bool {}(gm_node *cx, const gm_type *d, gm_sview v, {})";
const uint8_t gm_smq842qg8d7u6[119] = "to pass its result, call it: `{}(\342\200\246)`; to pass its address, give it a function pointer type first: `p: ^fn(\342\200\246) = {}`";
const uint8_t gm_smqa4hslv346f[70] = "` is used after the temporary array it points into has ended (\302\24715.6)";
const uint8_t gm_smqvj9ql7514n[14] = " and ends at ";
const uint8_t gm_smr2fm6cfetj8[5] = "pr{}";
const uint8_t gm_smraeij5q6ubc[11] = "parameter ";
const uint8_t gm_smrjh1cav0e2v[37] = " (a fill `..x` is the only argument)";
const uint8_t gm_smsrao7h22muv[61] = "internal error: a conversion to a value that is not a vector";
const uint8_t gm_smvgcg1j21t6v[27] = "use `}}` for a literal `}`";
const uint8_t gm_sn449k8j7bj3v[51] = "`@stack_size` takes one function: `@stack_size(f)`";
const uint8_t gm_sn87kk18o0rc0[53] = "    return GM_LD({}, {} + {}) < GM_LD({}, {} + {});\012";
const uint8_t gm_sn88c2jg5b9gv[4] = "`--";
const uint8_t gm_snb8htg7a7p5u[16] = "identifier `{}`";
const uint8_t gm_snbn61h56c5fj[52] = "__atomic_compare_exchange_n({}, &{}, {}, 0, {}, {})";
const uint8_t gm_snc8fbp1a7m98[31] = "static void {}(gm_fiber *fb);\012";
const uint8_t gm_snf4l98ljss2u[89] = "to write its address, give it a function pointer type first: `p: ^fn(\342\200\246) = fn(\342\200\246) \342\200\246`";
const uint8_t gm_sng1etfak4lkp[5] = "_s{}";
const uint8_t gm_sngdu4l8vh3l8[5] = "-not";
const uint8_t gm_snh86nvrv0us3[19] = "`not not x` is `x`";
const uint8_t gm_snhmu20ccir10[16] = "missing field `";
const uint8_t gm_snkoid4rci4vn[15] = "docs/primer.md";
const uint8_t gm_snlpcspgan3ri[16] = "(({})[{}] != 0)";
const uint8_t gm_sno2v4rqn9iav[61] = "`#{}` makes {} of an array type with a constant length: `{}`";
const uint8_t gm_snokcvhtidt97[6] = "_Bool";
const uint8_t gm_snsbucnh3690u[19] = "(int64_t)({}) >= 0";
const uint8_t gm_so3t10be8g68d[10] = "gm_ga{}()";
const uint8_t gm_so6lu2e8ofi9v[69] = "internal error: a lane operation giving a value that is not a vector";
const uint8_t gm_so77ks9ivg559[9] = " = addr ";
const uint8_t gm_so78814tnt5g5[2] = "a";
const uint8_t gm_so7em1q8clnib[8] = "a label";
const uint8_t gm_soagla4mogslf[8] = "): the ";
const uint8_t gm_sod9r7r024h9q[6] = " bits";
const uint8_t gm_soefp7bosmvt1[12] = "remove `()`";
const uint8_t gm_soh4f7ata61fb[42] = "`#{}` applies only to a function (\302\24715.7)";
const uint8_t gm_sohov54q15uqf[24] = "gm_safe_stack_pop(gm_bm";
const uint8_t gm_soktigc8rku2m[8] = "lc_runs";
const uint8_t gm_soo0b43e4t7sn[12] = "layout of `";
const uint8_t gm_sopacnadlsnva[99] = "`@asm` takes a template, outputs, inputs and clobbers: `@asm(template, outputs, inputs, clobbers)`";
const uint8_t gm_sou5f0qr4vdgr[8] = "core/{}";
const uint8_t gm_sovqp4emsh0q8[5] = "_.+-";
const uint8_t gm_sp02qqgucmpt7[3] = " (";
const uint8_t gm_sp0hmouoaumsl[10] = " = GM_LD(";
const uint8_t gm_sp0kv61jd1btm[5] = "-l{}";
const uint8_t gm_sp4ehfccpg5pf[4] = "Dec";
const uint8_t gm_sp6l5tr58ip76[23] = "this stops the program";
const uint8_t gm_sp9i9tubgmd3s[21] = "gm_with_go(&{}, {});";
const uint8_t gm_spahjd22mjgtd[27] = "; gm_safe_ffi_begin(&gm_ff";
const uint8_t gm_spchsf3taendr[3] = "\\f";
const uint8_t gm_spdkbvjffkg4b[11] = ") < GM_LD(";
const uint8_t gm_spfe58u39phsl[21] = "cannot infer which `";
const uint8_t gm_spjb8m06hhs0j[15] = "gm_safe_from_c";
const uint8_t gm_spnr4ftjbm9m9[61] = "internal error: a conversion of a value that is not a vector";
const uint8_t gm_sppb0jqh4s254[25] = "this test checks nothing";
const uint8_t gm_sppi971hm2k0k[15] = "static {} {};\012";
const uint8_t gm_sps1dthki4jpu[50] = "cannot ask the C compiler `{}` for its target:\012{}";
const uint8_t gm_spsjkc9sqdvl6[61] = "dependency `{}` of `{}`: the path `{}` leaves the repository";
const uint8_t gm_spts1f8sg22km[18] = ")) gm_trap_index(";
const uint8_t gm_spu32ed945op3[49] = "gm_bt B = { gm_bt_top \077 gm_bt_top->prev : NULL, ";
const uint8_t gm_sq04b9k48f4uo[65] = "`{}` may free or move what `{}` owns, through the calls it makes";
const uint8_t gm_sq0573h7j28rq[23] = "invalid profile name `";
const uint8_t gm_sq12h87ngj5nl[9] = ", true);";
const uint8_t gm_sq1tjja67rcah[17] = "gm_safe_ptr_tag(";
const uint8_t gm_sq2nq633vln39[18] = "expected `;` or `";
const uint8_t gm_sq3gttsb9r06s[11] = "(int64_t)(";
const uint8_t gm_sq7hosdc1dcud[25] = "compiler/lir/versions.gm";
const uint8_t gm_sq9f8k00ocil6[35] = "` is private to its module (\302\2473.3)";
const uint8_t gm_sq9pusqm0kq2f[7] = "gm_out";
const uint8_t gm_sqa5rf17c57e4[5] = "`{}`";
const uint8_t gm_sqaji2d91cvct[19] = "; const void *argp";
const uint8_t gm_sqc0827akcmi8[40] = "this loop never ends: it has no `break`";
const uint8_t gm_sqhghq789nvm0[8] = "decimal";
const uint8_t gm_sqhumdq977996[19] = ", which contains `";
const uint8_t gm_sqj9769nr8pm0[48] = "numeric field names may not have a leading zero";
const uint8_t gm_sqlorrkumh3an[23] = "` is not an identifier";
const uint8_t gm_sqpitork4qoam[21] = "%{} = aggregate ({})";
const uint8_t gm_sqqaphhmqv39s[5] = "&a{}";
const uint8_t gm_sqqrk03ftms50[118] = "`: a name bound by a pattern is immutable (a copy of the matched part); to change it, copy it into a variable: `v := ";
const uint8_t gm_sqslcbfraugjg[8] = " type `";
const uint8_t gm_squv1ktk9abst[41] = "a bounds check against a length of type ";
const uint8_t gm_sqvgecd0v5l54[208] = "GM_NOINLINE {} {{\012    {} a;\012    GM_ST(void *, (uint8_t *)&a, (void *)(d));\012    GM_ST(uintptr_t, (uint8_t *)&a + {}, (uintptr_t)(n));\012    if (GM_PTR_TAGGED(code)) {}; else {};\012    return gm_unw.kind != 0;\012}}\012";
const uint8_t gm_sr04t1tcf6jsd[6] = " in `";
const uint8_t gm_sr1bm2v312fv6[15] = "UpperCamelCase";
const uint8_t gm_sr43s52rmecnf[33] = "`cache clean` takes no arguments";
const uint8_t gm_sr462lclo52fq[8] = ": \342\200\246)`";
const uint8_t gm_sr87tgv3ltq65[13] = "type-name {}";
const uint8_t gm_sr8plc781smp0[8] = " \077 a[x[";
const uint8_t gm_sr8vd284lv1me[6] = "\017\037D\000\000";
const uint8_t gm_srav7444q331a[37] = "` cannot be constructed outside its ";
const uint8_t gm_srb1158jlk9u7[75] = "`#callconv` applies only to a function, a foreign function or a `^fn` type";
const uint8_t gm_sreop6h89ulb0[18] = " must be a string";
const uint8_t gm_srfagufvviad7[6] = "bench";
const uint8_t gm_srjdrn9cldsu5[57] = "cannot read `{}`: No such file or directory (os error 2)";
const uint8_t gm_srna48cropv35[65] = "cannot run `git` (is it installed\077): file or directory not found";
const uint8_t gm_sruepcqtlt6q4[15] = "a `while` loop";
const uint8_t gm_srv05plrkjhf8[7] = "  std\012";
const uint8_t gm_srv0b9jht81lt[18] = "_p, NULL, NULL};\012";
const uint8_t gm_ss15qcn1mmejl[14] = "# Working on ";
const uint8_t gm_ss1ntuh8relgg[19] = "{} = {} \077 {} : {};";
const uint8_t gm_ss3kah49g222u[33] = "(void)env; (void)cx; (void)inst;";
const uint8_t gm_ss3op0i298nem[69] = "void *env = fb->env; gm_node *cx = fb->cx; gm_node *inst = fb->inst;";
const uint8_t gm_ss68frkanf9nm[56] = "(({})gm_safe_check_fn({}, {}ULL, {}))({}{}, {}, NULL{})";
const uint8_t gm_ss7moisvq3l8h[6] = " is `";
const uint8_t gm_ssd7h3tuipgq5[55] = "` is not available on vectors: a lane cannot be `null`";
const uint8_t gm_sse5id8rmv069[8] = ", and `";
const uint8_t gm_ssi8bk0pvfr56[22] = "`{}` cannot be called";
const uint8_t gm_ssmeaumlrdi7h[7] = "{} {};";
const uint8_t gm_ssnb4or831s5l[78] = "`#soa` precedes an array or slice type of a struct: `#soa [N]S` or `#soa []S`";
const uint8_t gm_ssodrg3kfal6u[4] = "MIN";
const uint8_t gm_ssokhg2rivkde[18] = "gm_safe_stack_top";
const uint8_t gm_ssoql90i47eij[46] = "` is not a type, so it has no namespace for `";
const uint8_t gm_ssqijaiieh11m[97] = "    gm_sview va = gm_safe_mem_view(gm_safe_val_load_ptr(a.p, a.c, a.c_len, 0), gm_safe_bytes(n, ";
const uint8_t gm_ssqnq2c6rlomr[60] = "(x)` gives the variant whose tag is `x`, or `null` (\302\2475.11)";
const uint8_t gm_sstll9dvi9l8e[40] = "gm_safe_val_clear_caps({}, {}, {}, {});";
const uint8_t gm_st0nvqvhcht82[29] = "native: a value has no place";
const uint8_t gm_st41kcig385p4[25] = "compiler/sema/program.gm";
const uint8_t gm_st518h9bgt9n7[22] = ", &ml, sizeof ml); }\012";
const uint8_t gm_statg339o37k1[42] = "    return ({}[0] != 0) == ({}[0] != 0);\012";
const uint8_t gm_stco696vp9tto[14] = "gm_buf_free(&";
const uint8_t gm_std59a9b6lpnn[10] = "ReduceSum";
const uint8_t gm_stdefoi5sk91c[12] = "ProcReadOut";
const uint8_t gm_stdqpb75mohj1[53] = "attribute `#{}` does not apply to an enum or a union";
const uint8_t gm_stfhv28imtfkb[6] = "goto ";
const uint8_t gm_stjcnmhlho5kn[41] = "`{}` is used after it was freed (\302\24715.6)";
const uint8_t gm_stjlu12rqiie7[13] = "--speed-time";
const uint8_t gm_stk678hojgu6q[24] = "from_tag on a non-union";
const uint8_t gm_stkh9r1ip5q2v[35] = "indexing this type at compile time";
const uint8_t gm_stmdki8kna56a[24] = "` is a foreign function";
const uint8_t gm_storp3otq7orh[59] = "static {}uint8_t gm_g{}[{}] __attribute__((aligned({})));\012";
const uint8_t gm_stpnhgp46l3tu[9] = "wasm-opt";
const uint8_t gm_strsld72u30ds[9] = "(double)";
const uint8_t gm_su01gdacg3ppp[9] = "_f[] = {";
const uint8_t gm_su1mil1q3eqgp[16] = "((uint8_t *){})";
const uint8_t gm_su3b25gcjbmg1[22] = "compile-time argument";
const uint8_t gm_su635cbqj0rpd[3] = " \077";
const uint8_t gm_su6s568b7b4kr[5] = "wn{}";
const uint8_t gm_subcm6amchfvv[5] = "ULL)";
const uint8_t gm_suc8j26sg964k[5] = ", tl";
const uint8_t gm_suce2btqt0b6r[2] = "\220";
const uint8_t gm_sucs0qmdapqe8[41] = "expected a value, found the effect set `";
const uint8_t gm_sud4o49sgtb17[28] = "static inline {} {}({}) {{\012";
const uint8_t gm_sudmia4gv30k3[8] = "__arm__";
const uint8_t gm_suhnii5dt7q7u[36] = "a key cannot be a multi-line string";
const uint8_t gm_suk7nc9hc39vu[13] = "parse_string";
const uint8_t gm_sup2jn5hml593[6] = "ident";
const uint8_t gm_suucd16gc847a[10] = "` (\302\2479.2)";
const uint8_t gm_suuphrufuvh4m[12] = "GM_LONG_FN ";
const uint8_t gm_sv0o0mfb8qq08[83] = "    uint8_t loc[{}] __attribute__((aligned({})));\012    memset(loc, 0, sizeof loc);\012";
const uint8_t gm_sv0pi8lprf2k8[55] = "` is not a target triple (such as `aarch64-linux-gnu`)";
const uint8_t gm_svaibtfuu0gf2[48] = "gamma: cannot create a temporary directory in `";
const uint8_t gm_svbtrqhafet22[17] = ", foreign = true";
const uint8_t gm_svgn73l5s66lk[7] = "wasm32";
const uint8_t gm_svhavo13qha5k[4] = ")((";
const uint8_t gm_sviqj1rvjikp9[37] = "`; a cast keeps every effect (\302\2476.6)";
const uint8_t gm_svkkls864r4t4[30] = "` does not fit the tag type `";
const uint8_t gm_svklio0qebpog[9] = "constant";
const uint8_t gm_svkrg5dctlh9m[7] = "{}[{}]";
const uint8_t gm_svl4l2v56ma30[8] = "effect ";
const uint8_t gm_svln5ui59rjil[6] = "Other";
const uint8_t gm_svmo2cukmep6f[9] = "{}__size";
const uint8_t gm_svsiu4jgdp97c[12] = " = variant ";
const uint8_t gm_svtut88rj5dr8[15] = "gamma: `gamma ";
const uint8_t gm_svu2guaq187mi[9] = "asyncify";
void *const gm_hdgeou7r8me4[] = {(void *)gm_dtgeou7r8me4_0, (void *)gm_dtgeou7r8me4_1};
void *const gm_hl25ftv88h4s[] = {(void *)gm_f_for_body_qto78er};
void *const gm_hl6s5gct9vkh[] = {(void *)gm_f_for_body_terksaa};
void *const gm_hl8ku8seu99d[] = {(void *)gm_f_for_body_mmilfv4};
void *const gm_hl9mmiqnlj0i[] = {(void *)gm_f_for_body_5cm46k3};
void *const gm_hlarg5d6lq9s[] = {(void *)gm_f_for_body_q76qj5u};
void *const gm_hlfqmdb8o0vf[] = {(void *)gm_f_for_body_vnrhqrs};
void *const gm_hlj15r2dab4r[] = {(void *)gm_f_for_body_dibr4n0};
void *const gm_hlmerj10poo3[] = {(void *)gm_f_for_body_7ac47cr};
void *const gm_hlnpsk6nk0it_sso7d0d[] = {(void *)gm_f_for_body_sc4ajse_sso7d0d};
void *const gm_hlploe5j6mbv_sso7d0d[] = {(void *)gm_f_for_body_uc3ct2k_sso7d0d};
