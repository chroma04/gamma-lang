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
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3id17vjpra_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k8pbg2ekhie_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kfdtaoae0ak_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ki4lich9lsn_t;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { int64_t f0; } gm_tm98ap4112hee;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_t2lqu8jsj511d f0; uint8_t f1; uint8_t pe[7]; } gm_tc70a9dbbmgkg;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
_Static_assert(sizeof(gm_tm98ap4112hee) == 8 && _Alignof(gm_tm98ap4112hee) == 8 && offsetof(gm_tm98ap4112hee, f0) == 0, "layout of `File`");
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t pe[3]; } gm_toceffb697p0u;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_trqfvmjtt4sij f0; gm_b16_8 f1; } gm_t6igi6646q59o;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; } gm_t6ok5tvcjc200;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint8_t v0; gm_tnpifv20irnph v1; gm_b16_8 v2; gm_b16_8 v3; gm_b16_8 v4; } f1; } gm_t8vuock3jnv59;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tc70a9dbbmgkg) == 24 && _Alignof(gm_tc70a9dbbmgkg) == 8 && offsetof(gm_tc70a9dbbmgkg, f0) == 0 && offsetof(gm_tc70a9dbbmgkg, f1) == 16, "layout of `?(u64, u64)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
typedef struct { gm_trqfvmjtt4sij f0; } gm_tin97tt4ud0s1;
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_toceffb697p0u) == 16 && _Alignof(gm_toceffb697p0u) == 4 && offsetof(gm_toceffb697p0u, f0) == 0 && offsetof(gm_toceffb697p0u, f1) == 12, "layout of `?Span`");
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t6j6smj7qoctu f0; uint8_t f1; uint8_t pe[7]; } gm_ttu09lij36f8c;
typedef struct { uint64_t f0; uint64_t f1; gm_th2lqbo77pvsc f2; } gm_tvin65ttqbr1d;
typedef struct { gm_t8vuock3jnv59 f0; uint8_t f1; uint8_t pe[7]; } gm_t3ph3kbiqt1ah;
_Static_assert(sizeof(gm_t6igi6646q59o) == 56 && _Alignof(gm_t6igi6646q59o) == 8 && offsetof(gm_t6igi6646q59o, f0) == 0 && offsetof(gm_t6igi6646q59o, f1) == 40, "layout of `InferTable`");
_Static_assert(sizeof(gm_t6ok5tvcjc200) == 40 && _Alignof(gm_t6ok5tvcjc200) == 8 && offsetof(gm_t6ok5tvcjc200, f0) == 0 && offsetof(gm_t6ok5tvcjc200, f1) == 16, "layout of `Key`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_t6ok5tvcjc200 f1; } gm_t8scu1osgcra5;
_Static_assert(sizeof(gm_t8vuock3jnv59) == 24 && _Alignof(gm_t8vuock3jnv59) == 8 && offsetof(gm_t8vuock3jnv59, f0) == 0 && offsetof(gm_t8vuock3jnv59, f1) == 8, "layout of `Value`");
typedef struct { gm_tvin65ttqbr1d f0; uint8_t f1; uint8_t pe[7]; } gm_t9nnki79sf2e1;
typedef struct { gm_t6igi6646q59o f0; uint8_t f1; uint8_t pe[7]; } gm_tec7dnv8fjfj8;
_Static_assert(sizeof(gm_tin97tt4ud0s1) == 40 && _Alignof(gm_tin97tt4ud0s1) == 8 && offsetof(gm_tin97tt4ud0s1, f0) == 0, "layout of `SourceMap`");
typedef struct { gm_t8vuock3jnv59 a[1]; } gm_tq47bkpmd2b9a;
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_ttu09lij36f8c) == 40 && _Alignof(gm_ttu09lij36f8c) == 8 && offsetof(gm_ttu09lij36f8c, f0) == 0 && offsetof(gm_ttu09lij36f8c, f1) == 32, "layout of `?Split`");
_Static_assert(sizeof(gm_tvin65ttqbr1d) == 40 && _Alignof(gm_tvin65ttqbr1d) == 8 && offsetof(gm_tvin65ttqbr1d, f0) == 0 && offsetof(gm_tvin65ttqbr1d, f1) == 8 && offsetof(gm_tvin65ttqbr1d, f2) == 16, "layout of `CallContext`");
_Static_assert(sizeof(gm_t3ph3kbiqt1ah) == 32 && _Alignof(gm_t3ph3kbiqt1ah) == 8 && offsetof(gm_t3ph3kbiqt1ah, f0) == 0 && offsetof(gm_t3ph3kbiqt1ah, f1) == 24, "layout of `?Value`");
_Static_assert(sizeof(gm_t8scu1osgcra5) == 56 && _Alignof(gm_t8scu1osgcra5) == 8 && offsetof(gm_t8scu1osgcra5, f0) == 0 && offsetof(gm_t8scu1osgcra5, f1) == 16, "layout of `Slot(Span, Hover)`");
_Static_assert(sizeof(gm_t9nnki79sf2e1) == 48 && _Alignof(gm_t9nnki79sf2e1) == 8 && offsetof(gm_t9nnki79sf2e1, f0) == 0 && offsetof(gm_t9nnki79sf2e1, f1) == 40, "layout of `?CallContext`");
_Static_assert(sizeof(gm_tec7dnv8fjfj8) == 64 && _Alignof(gm_tec7dnv8fjfj8) == 8 && offsetof(gm_tec7dnv8fjfj8, f0) == 0 && offsetof(gm_tec7dnv8fjfj8, f1) == 56, "layout of `?SplitSignature`");
typedef struct { gm_t8scu1osgcra5 f0; uint8_t f1; uint8_t pe[7]; } gm_teijtv56moffm;
_Static_assert(sizeof(gm_tq47bkpmd2b9a) == 24 && _Alignof(gm_tq47bkpmd2b9a) == 8 && offsetof(gm_tq47bkpmd2b9a, a) == 0, "layout of `[1]Value`");
_Static_assert(sizeof(gm_teijtv56moffm) == 64 && _Alignof(gm_teijtv56moffm) == 8 && offsetof(gm_teijtv56moffm, f0) == 0 && offsetof(gm_teijtv56moffm, f1) == 56, "layout of `?HoverResult`");
struct gm_fr_array_k32ana3 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* l */
    gm_t8vuock3jnv59 ret;
};
struct gm_fr_call_context_r6lbirq {
    gm_frame h;
    gm_t9nnki79sf2e1 ret;
};
struct gm_fr_code_fence_esnpbqp {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* out */
    gm_b16_8 ret;
};
struct gm_fr_completion_kind_flii2l4 {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_contains_57n7jqd {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_contains_gkki4kq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_definition_kaqo3c6 {
    gm_frame h;
    gm_t8vuock3jnv59 ret;
};
struct gm_fr_document_symbols_0nlnk2i {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_t8vuock3jnv59 ret;
};
struct gm_fr_dupe_g9iqpvn {
    gm_frame h;
    gm_tb40qn7hk0tl9 l1; /* site */
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ab79bmt_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dheabhi_4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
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
struct gm_fr_extend_qmfcuqk_3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_file_o15fqku {
    gm_frame h;
    void * ret;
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
struct gm_fr_fn_m52tq8c {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_format_8n626pi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9ug250p {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_gej351p {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_full_edit_82h286k {
    gm_frame h;
    gm_tin97tt4ud0s1 l4; /* e */
    gm_t8vuock3jnv59 ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_ffgu6bs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hover_ub02g3b {
    gm_frame h;
    gm_t8scu1osgcra5 l3; /* h */
    gm_tin97tt4ud0s1 l4; /* contents */
    gm_tin97tt4ud0s1 l5; /* o */
    gm_t8vuock3jnv59 ret;
};
struct gm_fr_int_95caidg {
    gm_frame h;
    gm_t8vuock3jnv59 ret;
};
struct gm_fr_is_alnum_n81ervr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_alpha_12215ga {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_char_boundary_h62fhaa {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_digit_2hoggnj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_ident_cont_317fpdb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_lower_4ebokoh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_space_uen38t5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_upper_iekrftp {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_item_json_ml3fbup {
    gm_frame h;
    gm_tin97tt4ud0s1 l2; /* o */
    gm_tin97tt4ud0s1 l4; /* m */
    gm_t8vuock3jnv59 ret;
};
struct gm_fr_key_eq_7nhp7gb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_odgtuo9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_line_index_2necgtf {
    gm_frame h;
    gm_t6j6smj7qoctu ret;
};
struct gm_fr_list_0202sdh_4 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_792g2go_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_location_i7gnofg {
    gm_frame h;
    gm_tin97tt4ud0s1 l3; /* o */
    gm_t3ph3kbiqt1ah ret;
};
struct gm_fr_markdown_posoa59 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_b16_8 ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_member_context_p58kq5l {
    gm_frame h;
    gm_tc70a9dbbmgkg ret;
};
struct gm_fr_members_8m2g0sl {
    gm_frame h;
    gm_trqfvmjtt4sij l9; /* out */
    gm_tqetrgo0q24b5 ret;
};
struct gm_fr_members_at_do67lp0 {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_names_ms1jmv4 {
    gm_frame h;
    gm_ti1pf1a08scv7 l4; /* seen */
    gm_trqfvmjtt4sij l5; /* out */
    gm_trqfvmjtt4sij l6; /* locals */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_obj_aoa7fl7 {
    gm_frame h;
    gm_tin97tt4ud0s1 ret;
};
struct gm_fr_offset_at_73sli4j {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_push_0pgacsj_4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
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
struct gm_fr_references_pd7nt1t {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* spans */
    gm_trqfvmjtt4sij l6; /* out */
    gm_t8vuock3jnv59 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ddqa9t6_4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_signature_help_16c2a8f {
    gm_frame h;
    gm_tvin65ttqbr1d l4; /* cc */
    gm_t8scu1osgcra5 l6; /* h */
    gm_t6igi6646q59o l8; /* sp */
    gm_trqfvmjtt4sij l9; /* params */
    gm_trqfvmjtt4sij l13; /* kept */
    gm_trqfvmjtt4sij l24; /* ps */
    gm_tin97tt4ud0s1 l28; /* po */
    gm_tin97tt4ud0s1 l29; /* sig */
    gm_tin97tt4ud0s1 l31; /* m */
    gm_tin97tt4ud0s1 l32; /* o */
    gm_t8vuock3jnv59 ret;
};
struct gm_fr_source_text_7ru912k {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_split_signature_3r31d7h {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* params */
    gm_tec7dnv8fjfj8 ret;
};
struct gm_fr_stable_sort_by_qutfkbd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_symbol_json_b065ihj {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* children */
    gm_tin97tt4ud0s1 l6; /* o */
    gm_t8vuock3jnv59 ret;
};
struct gm_fr_symbol_kind_g6njvq1 {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_text_ls49dp6 {
    gm_frame h;
    gm_t8vuock3jnv59 ret;
};
struct gm_fr_trim_fdrfe6i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_uri_of_t6r79gp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_value_pkuqal3 {
    gm_frame h;
    gm_t8vuock3jnv59 ret;
};
struct gm_fr_write_8qoqt62 {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b16_8 gm_f_alloc_slice_o3rkdn6(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2);
inline __attribute__((aligned(4))) void gm_f_array_k32ana3(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_call_context_r6lbirq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_code_fence_esnpbqp(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) int64_t gm_f_completion_kind_flii2l4(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_57n7jqd(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_toceffb697p0u gm_f_definition_at_9jj9uuu(void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_definition_kaqo3c6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_document_symbols_0nlnk2i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dupe_g9iqpvn(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ab79bmt_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi_4(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) uint8_t gm_f_ends_with_biriu5l(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_2955pua(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_qmfcuqk_3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_722uua4(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_2buf226(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_nab29co(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_4(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_m52tq8c(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ug250p(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_eara94q(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gej351p(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_he6jnp0(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_full_edit_82h286k(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) void gm_f_get_7o29gjt(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) void gm_f_get_e3joqcc(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ffgu6bs(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) void gm_f_hash_map_cuh4fs9(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hover_at_19okc4g(void *gm_out, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_hover_ub02g3b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_hdeg351(gm_b16_8 a0, uint8_t a1);
inline __attribute__((aligned(4))) void gm_f_int_95caidg(void *gm_out, void *env, gm_node *cx, gm_node *inst, int64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_alnum_n81ervr(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_alpha_12215ga(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_char_boundary_h62fhaa(gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_digit_2hoggnj(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_ident_cont_317fpdb(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_lower_4ebokoh(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_space_uen38t5(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_upper_iekrftp(uint8_t a0);
__attribute__((aligned(4))) void gm_f_item_json_ml3fbup(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_line_index_2necgtf(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_line_starts_oja6lfl(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_lines_0mpphhg(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_4(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_792g2go_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_locals_at_2n5h0d6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_location_i7gnofg(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_markdown_posoa59(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) void gm_f_member_context_p58kq5l(void *gm_out, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_tc70a9dbbmgkg gm_f_member_context_p58kq5l_c(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_members_8m2g0sl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
inline __attribute__((aligned(4))) void gm_f_members_at_do67lp0(void *gm_out, void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) void gm_f_merge_sort_qr74lj4(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_names_ms1jmv4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_obj_aoa7fl7(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) uint32_t gm_f_offset_at_73sli4j(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint64_t gm_f_offset_hdhse2v(void * a0, uint32_t a1, uint32_t a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) void gm_f_open_path_6gmq4nk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_outline_of_01eujq2(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_path_to_uri_as8bikc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_91stqpj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_range_demc0bt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) void gm_f_range_json_hlsolbo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) void gm_f_references_pd7nt1t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint8_t a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_remove_qvip58u(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_signature_help_16c2a8f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_source_text_7ru912k(void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_split_once_mqcu1ce(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_split_signature_3r31d7h(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_stable_sort_by_qutfkbd(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_symbol_json_b065ihj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) int64_t gm_f_symbol_kind_g6njvq1(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_text_ls49dp6(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_6sjv6rg(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_179crak(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_uri_of_t6r79gp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_uses_of_nalefva(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) void gm_f_value_pkuqal3(void *gm_out, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_8qoqt62(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_s3v41br(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
extern const uint8_t gm_cro0h2panct[24] __attribute__((aligned(8)));
extern const gm_k3id17vjpra_t gm_k3id17vjpra[1] __attribute__((aligned(8)));
extern const gm_k8pbg2ekhie_t gm_k8pbg2ekhie[1] __attribute__((aligned(8)));
extern const gm_kfdtaoae0ak_t gm_kfdtaoae0ak[1] __attribute__((aligned(8)));
extern const gm_ki4lich9lsn_t gm_ki4lich9lsn[1] __attribute__((aligned(8)));
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1b629p19p3qq[4];
extern const uint8_t gm_s22mk3qhbqci2[11];
extern const uint8_t gm_s2dssfe3261t2[2];
extern const uint8_t gm_s2urait735ofq[5];
extern const uint8_t gm_s39mljh669qgl[2];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s54psrmgl6ti7[9];
extern const uint8_t gm_s5qkai093c1q0[6];
extern const uint8_t gm_s677r76pa1oks[7];
extern const uint8_t gm_s7b8bvi5kqaqt[7];
extern const uint8_t gm_s7j2u3ofu66j8[5];
extern const uint8_t gm_s7unnudd0kkri[14];
extern const uint8_t gm_s8dbdqj1sqibj[3];
extern const uint8_t gm_sb6smklmjl60o[7];
extern const uint8_t gm_sbo52miqad506[4];
extern const uint8_t gm_schvua5hkahp9[16];
extern const uint8_t gm_sd6a57g2jmtks[11];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sgekdmqbrecpp[9];
extern const uint8_t gm_si1j2hanh22ll[16];
extern const uint8_t gm_sicgmpca63jln[2];
extern const uint8_t gm_sirpcjgkmlehr[8];
extern const uint8_t gm_sius9pki5u4e3[5];
extern const uint8_t gm_sl4ns6hobicht[6];
extern const uint8_t gm_sl5h9isb3bijl[5];
extern const uint8_t gm_sm06nsg0msdgd[9];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src3d0v42kavhv7[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcv1nri2247d2r[];
extern const char gm_srcvksed7nkdegg[];
extern const uint8_t gm_srdnkonbfvqdq[9];
extern const uint8_t gm_srplcc0p49iui[9];
extern const uint8_t gm_st562h9so873c[14];
extern const uint8_t gm_sttp5u65omp7t[15];
extern const uint8_t gm_su137hja0ebcd[6];
extern const uint8_t gm_sum9vj65rg4jb[4];
extern const uint8_t gm_svubtddeidu1d[2];
extern const gm_tmpl gm_tplei8v65ors6jc;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplpcqqtntqphus;
extern const gm_tmpl gm_tplrtd64pk59l9s;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline __attribute__((aligned(4))) void gm_f_array_k32ana3(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_array_k32ana3 F;
    gm_b16_8 gm_l0; /* items */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_0202sdh_4((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t4 = gm_l0;
    gm_b0_1 t5 = gm_f_extend_qmfcuqk_3((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 0), ((uint8_t)4ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 8), t6);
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
inline __attribute__((aligned(4))) uint8_t gm_f_contains_57n7jqd(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_contains_57n7jqd F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    GM_STACK_CHECK(&F, 77u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_tf5srh4mp4b3i gm_l3;
    void * t5 = gm_l0;
    void * t6 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t7 = gm_f_find_722uua4(t5, t6);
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
        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 245, 12);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dupe_g9iqpvn(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_dupe_g9iqpvn F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l2; /* d */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b16_8 t3 = gm_f_alloc_slice_o3rkdn6((void *)NULL, cx, NULL, t2, ((uint64_t)1ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)a1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t3;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t5 = (t4 > ((uint64_t)0ULL));
    if (t5) {
        gm_b16_8 t6 = gm_l2;
        gm_b16_8 t7 = gm_l0;
        if (GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t6)), GM_LD(void *, ((uint8_t *)&t7)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) * 1);
    }
    gm_b16_8 t8 = gm_l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ab79bmt_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ab79bmt_2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi_4(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dheabhi_4 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_qmfcuqk_3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_qmfcuqk_3 F;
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
        gm_b0_1 t16 = gm_f_regrow_ddqa9t6_4((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 24);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
inline __attribute__((aligned(4))) uint8_t gm_f_fn_m52tq8c(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_m52tq8c F;
    void * gm_l0; /* x */
    void * gm_l1; /* y */
    GM_STACK_CHECK_SHALLOW(&F, 43u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((((uint8_t *)t2) + 64) + 4));
    void * t4 = gm_l1;
    uint32_t t5 = GM_LD(uint32_t, ((((uint8_t *)t4) + 64) + 4));
    uint8_t t6 = (t3 > t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_8n626pi F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(4));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplei8v65ors6jc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gej351p(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0) {
    struct gm_fr_format_gej351p F;
    gm_tm98ap4112hee gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tm98ap4112hee t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_eara94q((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) void gm_f_int_95caidg(void *gm_out, void *env, gm_node *cx, gm_node *inst, int64_t a0) {
    struct gm_fr_int_95caidg F;
    int64_t gm_l0; /* n */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t t2 = gm_l0;
    gm_tm98ap4112hee t3;
    GM_ST(int64_t, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_gej351p((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_tnpifv20irnph t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t5);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 0), ((uint8_t)2ULL));
    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 8), t6);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_char_boundary_h62fhaa(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_char_boundary_h62fhaa F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l1; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 87u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t4 = (t2 >= t3);
    if (t4) {
        uint64_t t5 = gm_l1;
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t7 = ((t5 == t6));
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t10 = gm_l1;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t8) + (uintptr_t)t10 * 1));
    uint8_t t12 = (uint8_t)(t11 & ((uint8_t)192ULL));
    uint8_t t13 = (!(t12 == ((uint8_t)128ULL)));
    F.ret = t13;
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
inline __attribute__((aligned(4))) void gm_f_line_index_2necgtf(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_line_index_2necgtf F;
    gm_b16_8 gm_l0; /* text */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph gm_l1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l0;
    gm_tnpifv20irnph t4 = gm_f_line_starts_oja6lfl((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t4;
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l1));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t6j6smj7qoctu *)gm_out) + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t6j6smj7qoctu *)gm_out) + 16), t5);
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
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_4(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh_4 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_4();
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
inline __attribute__((aligned(4))) void gm_f_list_792g2go_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_792g2go_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ab79bmt_2();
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
inline __attribute__((aligned(4))) void gm_f_members_at_do67lp0(void *gm_out, void * a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_members_at_do67lp0 F;
    void * gm_l0; /* ix */
    uint32_t gm_l1; /* file */
    uint32_t gm_l2; /* lo */
    uint32_t gm_l3; /* hi */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 288);
    uint32_t t4 = gm_l1;
    uint32_t t5 = gm_l2;
    uint32_t t6 = gm_l3;
    gm_tl874t2atnlh3 t7;
    GM_ST(uint32_t, ((uint8_t *)&t7 + 0), t4);
    GM_ST(uint32_t, ((uint8_t *)&t7 + 4), t5);
    GM_ST(uint32_t, ((uint8_t *)&t7 + 8), t6);
    gm_f_get_7o29gjt((void *)&(*(gm_th2lqbo77pvsc *)gm_out), t3, GM_CONV(gm_cseahvg8v7p0vs, t7));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_obj_aoa7fl7(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_obj_aoa7fl7 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_792g2go_2((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tin97tt4ud0s1 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) uint32_t gm_f_offset_at_73sli4j(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_offset_at_73sli4j F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* file */
    uint32_t gm_l2; /* line */
    uint32_t gm_l3; /* character */
    gm_t6j6smj7qoctu gm_l4; /* ix */
    GM_STACK_CHECK(&F, 149u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint32_t t4 = gm_l1;
    gm_t6j6smj7qoctu t5;
    gm_f_lines_0mpphhg((void *)&t5, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t5;
    void * t6 = (void *)((uint8_t *)&gm_l4);
    uint32_t t7 = gm_l2;
    uint32_t t8 = gm_l3;
    void * t9 = gm_l0;
    gm_t9qkh0rsooc8d t10 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t9) + 8));
    uint64_t t11 = gm_f_offset_hdhse2v(t6, t7, t8, t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj_4 F;
    void * gm_l0; /* l */
    gm_t8vuock3jnv59 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi_4();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6_4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6_4 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_source_text_7ru912k(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_source_text_7ru912k F;
    void * gm_l0; /* a */
    uint32_t gm_l1; /* file */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_l1;
    void * t5 = gm_f_file_o15fqku(t3, t4);
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t5) + 16));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_stable_sort_by_qutfkbd(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stable_sort_by_qutfkbd F;
    gm_b16_8 gm_l0; /* s */
    gm_closure gm_l1; /* less */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = gm_l1;
    gm_f_merge_sort_qr74lj4(t2, t3);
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
inline __attribute__((aligned(4))) void gm_f_text_ls49dp6(void *gm_out, gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_text_ls49dp6 F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 0), ((uint8_t)3ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 8), t2);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_fdrfe6i F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_trim_start_179crak(t2);
    gm_b16_8 t4 = gm_f_trim_end_6sjv6rg(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_uri_of_t6r79gp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_uri_of_t6r79gp F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* path */
    gm_b16_8 gm_l2; /* u */
    GM_STACK_CHECK(&F, 193u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l3;
    {
        {
            void * t4 = gm_l0;
            void * t5 = (void *)((uint8_t *)t4);
            gm_b16_8 t6 = gm_l1;
            gm_f_get_e3joqcc((void *)&gm_l3, t5, t6);
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            gm_l2 = t8;
            gm_b16_8 t9 = gm_l2;
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t10 = gm_l1;
    gm_b16_8 t11 = gm_f_path_to_uri_as8bikc((void *)NULL, cx, NULL, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t11;
    goto gm_fret;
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
inline __attribute__((aligned(4))) void gm_f_value_pkuqal3(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_value_pkuqal3 F;
    void * gm_l0; /* o */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 0), ((uint8_t)5ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t8vuock3jnv59 *)gm_out) + 8), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_8qoqt62(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_8qoqt62 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_st562h9so873c));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b0_1 t4 = gm_f_write_s3v41br((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplpcqqtntqphus), t3);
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
__attribute__((aligned(4))) void gm_f_call_context_r6lbirq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_call_context_r6lbirq F;
    gm_b16_8 gm_l0; /* t */
    uint64_t gm_l1; /* off_in */
    gm_b16_8 gm_l2; /* b */
    uint64_t gm_l3; /* off */
    uint64_t gm_l4; /* depth */
    uint64_t gm_l5; /* commas */
    uint64_t gm_l6; /* i */
    gm_tf5srh4mp4b3i gm_l7; /* last_comma */
    uint64_t gm_l8; /* open */
    uint8_t gm_l9; /* c */
    uint64_t gm_l10; /* j */
    uint64_t gm_l11; /* end */
    uint64_t gm_l12; /* start */
    uint64_t gm_l13; /* c */
    gm_b16_8 gm_l14; /* seg */
    gm_th2lqbo77pvsc gm_l15; /* named */
    gm_t6j6smj7qoctu gm_l16; /* sp */
    gm_b16_8 gm_l17; /* n */
    uint8_t gm_l18; /* ok */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint8_t gm_l21; /* ch */
    GM_STACK_CHECK(&F, 1306u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    gm_ttu09lij36f8c gm_l29;
    {
        gm_b16_8 t33 = gm_l0;
        gm_l2 = t33;
        uint64_t t34 = gm_l1;
        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t36 = (t34 < t35 ? t34 : t35);
        gm_l3 = t36;
        gm_l4 = ((uint64_t)0ULL);
        gm_l5 = ((uint64_t)0ULL);
        uint64_t t37 = gm_l3;
        gm_l6 = t37;
        gm_tf5srh4mp4b3i t38;
        memset(&t38, 0, sizeof t38);
        gm_l7 = t38;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                if (!((uint8_t)1)) {
                    goto gm_lb1;
                }
                {
                    uint64_t t39 = gm_l6;
                    uint8_t t40 = ((t39 == ((uint64_t)0ULL)));
                    if (t40) {
                        memset(&(*(gm_t9nnki79sf2e1 *)gm_out), 0, sizeof (*(gm_t9nnki79sf2e1 *)gm_out));
                        goto gm_fdone;
                    }
                    uint64_t t41 = gm_l6;
                    uint64_t x44 = t41;
                    uint64_t r42 = (uint64_t)(x44 - ((uint64_t)1ULL)); bool o43 = r42 > x44;
                    if (o43) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 254, 9);
                    uint64_t t45 = r42;
                    gm_l6 = t45;
                    void * t46 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t48 = gm_l6;
                    if ((uintptr_t)t48 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t48, t47, gm_srcvksed7nkdegg, 255, 14);
                    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)t46) + (uintptr_t)t48 * 1));
                    gm_l9 = t49;
                    uint8_t t50 = gm_l9;
                    uint8_t t51 = ((t50 == ((uint8_t)41ULL)));
                    if (t51) {
                        gm_l23 = ((uint8_t)1);
                    } else {
                        uint8_t t52 = gm_l9;
                        uint8_t t53 = ((t52 == ((uint8_t)93ULL)));
                        gm_l23 = t53;
                    }
                    uint8_t t54 = gm_l23;
                    if (t54) {
                        gm_l22 = ((uint8_t)1);
                    } else {
                        uint8_t t55 = gm_l9;
                        uint8_t t56 = ((t55 == ((uint8_t)125ULL)));
                        gm_l22 = t56;
                    }
                    uint8_t t57 = gm_l22;
                    if (t57) {
                        uint64_t t58 = gm_l4;
                        uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
                        if (o60) gm_trap("integer overflow in `+`", gm_srcvksed7nkdegg, 257, 13);
                        uint64_t t61 = r59;
                        gm_l4 = t61;
                    } else {
                        {
                            {
                                uint8_t t62 = gm_l9;
                                uint8_t t63 = ((t62 == ((uint8_t)40ULL)));
                                if (!t63) {
                                    goto gm_lb5;
                                }
                                uint64_t t64 = gm_l4;
                                uint8_t t65 = ((t64 == ((uint64_t)0ULL)));
                                if (!t65) {
                                    goto gm_lb5;
                                }
                                uint64_t t66 = gm_l6;
                                gm_l8 = t66;
                                goto gm_lb1;
                            }
gm_lb5:;
                            uint8_t t67 = gm_l9;
                            uint8_t t68 = ((t67 == ((uint8_t)40ULL)));
                            if (t68) {
                                uint64_t t69 = gm_l4;
                                uint64_t x72 = t69;
                                uint64_t r70 = (uint64_t)(x72 - ((uint64_t)1ULL)); bool o71 = r70 > x72;
                                if (o71) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 262, 13);
                                uint64_t t73 = r70;
                                gm_l4 = t73;
                            } else {
                                {
                                    {
                                        uint8_t t74 = gm_l9;
                                        uint8_t t75 = ((t74 == ((uint8_t)91ULL)));
                                        if (t75) {
                                            gm_l24 = ((uint8_t)1);
                                        } else {
                                            uint8_t t76 = gm_l9;
                                            uint8_t t77 = ((t76 == ((uint8_t)123ULL)));
                                            gm_l24 = t77;
                                        }
                                        uint8_t t78 = gm_l24;
                                        if (!t78) {
                                            goto gm_lb7;
                                        }
                                        uint64_t t79 = gm_l4;
                                        uint8_t t80 = ((t79 == ((uint64_t)0ULL)));
                                        if (!t80) {
                                            goto gm_lb7;
                                        }
                                        memset(&(*(gm_t9nnki79sf2e1 *)gm_out), 0, sizeof (*(gm_t9nnki79sf2e1 *)gm_out));
                                        goto gm_fdone;
                                    }
gm_lb7:;
                                    uint8_t t81 = gm_l9;
                                    uint8_t t82 = ((t81 == ((uint8_t)91ULL)));
                                    if (t82) {
                                        gm_l25 = ((uint8_t)1);
                                    } else {
                                        uint8_t t83 = gm_l9;
                                        uint8_t t84 = ((t83 == ((uint8_t)123ULL)));
                                        gm_l25 = t84;
                                    }
                                    uint8_t t85 = gm_l25;
                                    if (t85) {
                                        uint64_t t86 = gm_l4;
                                        uint64_t x89 = t86;
                                        uint64_t r87 = (uint64_t)(x89 - ((uint64_t)1ULL)); bool o88 = r87 > x89;
                                        if (o88) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 266, 13);
                                        uint64_t t90 = r87;
                                        gm_l4 = t90;
                                    } else {
                                        {
                                            {
                                                uint8_t t91 = gm_l9;
                                                uint8_t t92 = ((t91 == ((uint8_t)44ULL)));
                                                if (!t92) {
                                                    goto gm_lb9;
                                                }
                                                uint64_t t93 = gm_l4;
                                                uint8_t t94 = ((t93 == ((uint64_t)0ULL)));
                                                if (!t94) {
                                                    goto gm_lb9;
                                                }
                                                uint64_t t95 = gm_l5;
                                                uint64_t r96; bool o97 = __builtin_add_overflow(t95, ((uint64_t)1ULL), &r96);
                                                if (o97) gm_trap("integer overflow in `+`", gm_srcvksed7nkdegg, 268, 13);
                                                uint64_t t98 = r96;
                                                gm_l5 = t98;
                                                {
                                                    {
                                                        uint8_t t99 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
                                                        if (t99) {
                                                            goto gm_lb11;
                                                        }
                                                        gm_l26 = ((uint8_t)1);
                                                        goto gm_lb10;
                                                    }
gm_lb11:;
                                                    {
                                                        gm_l26 = ((uint8_t)0);
                                                        goto gm_lb10;
                                                    }
gm_lb12:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 269, 16);
                                                }
gm_lb10:;
                                                uint8_t t100 = gm_l26;
                                                if (t100) {
                                                    uint64_t t101 = gm_l6;
                                                    gm_tf5srh4mp4b3i t102;
                                                    GM_ST(uint8_t, (uint8_t *)&t102 + 9, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t102 + 10, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t102 + 12, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&t102), t101);
                                                    ((uint8_t *)&t102)[8] = 1;
                                                    gm_l7 = t102;
                                                }
                                                goto gm_lb8;
                                            }
gm_lb9:;
                                            uint8_t t103 = gm_l9;
                                            uint8_t t104 = ((t103 == ((uint8_t)34ULL)));
                                            if (t104) {
                                                uint64_t t105 = gm_l6;
                                                gm_l10 = t105;
                                                {
                                                    for (;;) {
                                                        uint64_t t106 = gm_l10;
                                                        uint8_t t107 = (t106 > ((uint64_t)0ULL));
                                                        if (!t107) {
                                                            goto gm_lb13;
                                                        }
                                                        void * t108 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                        uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                        uint64_t t110 = gm_l10;
                                                        uint64_t x113 = t110;
                                                        uint64_t r111 = (uint64_t)(x113 - ((uint64_t)1ULL)); bool o112 = r111 > x113;
                                                        if (o112) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 273, 31);
                                                        uint64_t t114 = r111;
                                                        if ((uintptr_t)t114 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t114, t109, gm_srcvksed7nkdegg, 273, 29);
                                                        uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)t108) + (uintptr_t)t114 * 1));
                                                        uint8_t t116 = (!(t115 == ((uint8_t)10ULL)));
                                                        if (!t116) {
                                                            goto gm_lb13;
                                                        }
                                                        {
                                                            uint64_t t117 = gm_l10;
                                                            uint64_t x120 = t117;
                                                            uint64_t r118 = (uint64_t)(x120 - ((uint64_t)1ULL)); bool o119 = r118 > x120;
                                                            if (o119) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 274, 17);
                                                            uint64_t t121 = r118;
                                                            gm_l10 = t121;
                                                            {
                                                                {
                                                                    void * t122 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                                    uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                    uint64_t t124 = gm_l10;
                                                                    if ((uintptr_t)t124 >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)t124, t123, gm_srcvksed7nkdegg, 275, 20);
                                                                    uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)t122) + (uintptr_t)t124 * 1));
                                                                    uint8_t t126 = ((t125 == ((uint8_t)34ULL)));
                                                                    if (!t126) {
                                                                        goto gm_lb17;
                                                                    }
                                                                    uint64_t t127 = gm_l10;
                                                                    uint8_t t128 = ((t127 == ((uint64_t)0ULL)));
                                                                    if (t128) {
                                                                        gm_l27 = ((uint8_t)1);
                                                                    } else {
                                                                        void * t129 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                                        uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                        uint64_t t131 = gm_l10;
                                                                        uint64_t x134 = t131;
                                                                        uint64_t r132 = (uint64_t)(x134 - ((uint64_t)1ULL)); bool o133 = r132 > x134;
                                                                        if (o133) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 275, 49);
                                                                        uint64_t t135 = r132;
                                                                        if ((uintptr_t)t135 >= (uintptr_t)(t130)) gm_trap_index((uintptr_t)t135, t130, gm_srcvksed7nkdegg, 275, 47);
                                                                        uint8_t t136 = GM_LD(uint8_t, (((uint8_t *)t129) + (uintptr_t)t135 * 1));
                                                                        uint8_t t137 = (!(t136 == ((uint8_t)92ULL)));
                                                                        gm_l27 = t137;
                                                                    }
                                                                    uint8_t t138 = gm_l27;
                                                                    if (!t138) {
                                                                        goto gm_lb17;
                                                                    }
                                                                    goto gm_lb13;
                                                                }
gm_lb17:;
                                                            }
gm_lb16:;
                                                        }
gm_lb15:;
                                                    }
                                                }
gm_lb13:;
                                                uint64_t t139 = gm_l10;
                                                gm_l6 = t139;
                                            }
                                        }
gm_lb8:;
                                    }
                                }
gm_lb6:;
                            }
                        }
gm_lb4:;
                    }
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    {
        uint64_t t140 = gm_l8;
        gm_l11 = t140;
        {
            for (;;) {
                uint64_t t141 = gm_l11;
                uint8_t t142 = (t141 > ((uint64_t)0ULL));
                if (!t142) {
                    goto gm_lb18;
                }
                void * t143 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t145 = gm_l11;
                uint64_t x148 = t145;
                uint64_t r146 = (uint64_t)(x148 - ((uint64_t)1ULL)); bool o147 = r146 > x148;
                if (o147) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 281, 40);
                uint64_t t149 = r146;
                if ((uintptr_t)t149 >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)t149, t144, gm_srcvksed7nkdegg, 281, 38);
                uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)t143) + (uintptr_t)t149 * 1));
                uint8_t t151 = gm_f_is_space_uen38t5(t150);
                if (!t151) {
                    goto gm_lb18;
                }
                void * t152 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t154 = gm_l11;
                uint64_t x157 = t154;
                uint64_t r155 = (uint64_t)(x157 - ((uint64_t)1ULL)); bool o156 = r155 > x157;
                if (o156) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 281, 56);
                uint64_t t158 = r155;
                if ((uintptr_t)t158 >= (uintptr_t)(t153)) gm_trap_index((uintptr_t)t158, t153, gm_srcvksed7nkdegg, 281, 54);
                uint8_t t159 = GM_LD(uint8_t, (((uint8_t *)t152) + (uintptr_t)t158 * 1));
                uint8_t t160 = (!(t159 == ((uint8_t)10ULL)));
                if (!t160) {
                    goto gm_lb18;
                }
                {
                    uint64_t t161 = gm_l11;
                    uint64_t x164 = t161;
                    uint64_t r162 = (uint64_t)(x164 - ((uint64_t)1ULL)); bool o163 = r162 > x164;
                    if (o163) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 281, 79);
                    uint64_t t165 = r162;
                    gm_l11 = t165;
                }
gm_lb20:;
            }
        }
gm_lb18:;
        uint64_t t166 = gm_l11;
        uint8_t t167 = ((t166 == ((uint64_t)0ULL)));
        if (t167) {
            gm_l28 = ((uint8_t)1);
        } else {
            void * t168 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint64_t t170 = gm_l11;
            uint64_t x173 = t170;
            uint64_t r171 = (uint64_t)(x173 - ((uint64_t)1ULL)); bool o172 = r171 > x173;
            if (o172) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 282, 47);
            uint64_t t174 = r171;
            if ((uintptr_t)t174 >= (uintptr_t)(t169)) gm_trap_index((uintptr_t)t174, t169, gm_srcvksed7nkdegg, 282, 45);
            uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)t168) + (uintptr_t)t174 * 1));
            uint8_t t176 = gm_f_is_ident_cont_317fpdb(t175);
            uint8_t t177 = (uint8_t)!t176;
            gm_l28 = t177;
        }
        uint8_t t178 = gm_l28;
        if (t178) {
            memset(&(*(gm_t9nnki79sf2e1 *)gm_out), 0, sizeof (*(gm_t9nnki79sf2e1 *)gm_out));
            goto gm_fdone;
        }
        uint64_t t179 = gm_l8;
        uint64_t r180; bool o181 = __builtin_add_overflow(t179, ((uint64_t)1ULL), &r180);
        if (o181) gm_trap("integer overflow in `+`", gm_srcvksed7nkdegg, 284, 14);
        uint64_t t182 = r180;
        gm_l12 = t182;
        {
            {
                uint8_t t183 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
                if (!t183) {
                    goto gm_lb22;
                }
                uint64_t t184 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                gm_l13 = t184;
                uint64_t t185 = gm_l13;
                uint64_t r186; bool o187 = __builtin_add_overflow(t185, ((uint64_t)1ULL), &r186);
                if (o187) gm_trap("integer overflow in `+`", gm_srcvksed7nkdegg, 285, 34);
                uint64_t t188 = r186;
                gm_l12 = t188;
                goto gm_lb21;
            }
gm_lb22:;
        }
gm_lb21:;
        gm_b16_8 t189;
        GM_ST(void *, (uint8_t *)&t189, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(0));
        gm_l14 = t189;
        {
            {
                uint64_t t190 = gm_l12;
                uint64_t t191 = gm_l3;
                uint8_t t192 = (t190 <= t191);
                if (!t192) {
                    goto gm_lb24;
                }
                gm_b16_8 t193 = gm_l0;
                uint64_t t194 = gm_l12;
                uint8_t t195 = gm_f_is_char_boundary_h62fhaa(t193, t194);
                if (!t195) {
                    goto gm_lb24;
                }
                gm_b16_8 t196 = gm_l0;
                uint64_t t197 = gm_l3;
                uint8_t t198 = gm_f_is_char_boundary_h62fhaa(t196, t197);
                if (!t198) {
                    goto gm_lb24;
                }
                void * t199 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t200 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t201 = gm_l12;
                uint64_t t202 = gm_l3;
                uint64_t t203 = (uintptr_t)t201;
                uint64_t t204 = (uintptr_t)t202;
                if (t203 > t204 || t204 > (uintptr_t)t200) gm_trap_slice(t203, t204, t200, gm_srcvksed7nkdegg, 287, 104);
                uint64_t t205 = ((uintptr_t)t202) - (uintptr_t)t201;
                gm_b16_8 t206;
                GM_ST(void *, (uint8_t *)&t206, (void *)(((uint8_t *)t199 + (uintptr_t)t201 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t206 + 8, (uintptr_t)(t205));
                gm_b16_8 t207 = gm_f_trim_start_179crak(t206);
                gm_l14 = t207;
                goto gm_lb23;
            }
gm_lb24:;
        }
gm_lb23:;
    }
    {
        memset(&gm_l15, 0, sizeof gm_l15);
        {
            {
                {
                    gm_b16_8 t208 = gm_l14;
                    gm_b16_8 t209;
                    GM_ST(void *, (uint8_t *)&t209, (void *)(gm_s39mljh669qgl));
                    GM_ST(uintptr_t, (uint8_t *)&t209 + 8, (uintptr_t)(1));
                    gm_f_split_once_mqcu1ce((void *)&gm_l29, t208, t209);
                }
                uint8_t t210 = (uint8_t)((((uint8_t *)&gm_l29))[32] != 0);
                if (!t210) {
                    goto gm_lb26;
                }
                {
                    memmove(((uint8_t *)&gm_l16), ((uint8_t *)&gm_l29), 32);
                }
                gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                gm_b16_8 t212 = gm_f_trim_fdrfe6i(t211);
                gm_l17 = t212;
                uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint8_t t214 = (t213 > ((uint64_t)0ULL));
                gm_l18 = t214;
                gm_b16_8 t215 = gm_l17;
                gm_l19 = t215;
                gm_l20 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t216 = gm_l20;
                        uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                        uint8_t t218 = (t216 < t217);
                        if (!t218) {
                            goto gm_lb27;
                        }
                        {
                            void * t219 = GM_LD(void *, ((uint8_t *)&gm_l19));
                            uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                            uint64_t t221 = gm_l20;
                            {
                                {
                                    uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)t219) + (uintptr_t)t221 * 1));
                                    gm_l21 = t222;
                                    uint8_t t223 = gm_l21;
                                    uint8_t t224 = gm_f_is_ident_cont_317fpdb(t223);
                                    uint8_t t225 = (uint8_t)!t224;
                                    if (t225) {
                                        gm_l18 = ((uint8_t)0);
                                    }
                                    goto gm_lb30;
                                }
gm_lb31:;
                                gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 292, 9);
                            }
gm_lb30:;
                        }
gm_lb29:;
                        uint64_t t226 = gm_l20;
                        uint64_t t227 = (uint64_t)((uint64_t)t226 + (uint64_t)((uint64_t)1ULL));
                        gm_l20 = t227;
                    }
                }
gm_lb27:;
                uint8_t t228 = gm_l18;
                if (t228) {
                    gm_b16_8 t229 = gm_l17;
                    GM_ST(uint8_t, (uint8_t *)&gm_l15 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l15 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l15 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l15), t229);
                    ((uint8_t *)&gm_l15)[16] = 1;
                }
                goto gm_lb25;
            }
gm_lb26:;
        }
gm_lb25:;
        uint64_t t230 = gm_l11;
        uint64_t t231 = gm_l5;
        gm_th2lqbo77pvsc t232 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l15));
        gm_tvin65ttqbr1d t233;
        GM_ST(uint64_t, ((uint8_t *)&t233 + 0), t230);
        GM_ST(uint64_t, ((uint8_t *)&t233 + 8), t231);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t233 + 16), t232);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t9nnki79sf2e1 *)gm_out) + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t9nnki79sf2e1 *)gm_out) + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t9nnki79sf2e1 *)gm_out) + 44, 0);
        GM_ST(gm_tvin65ttqbr1d, ((uint8_t *)&(*(gm_t9nnki79sf2e1 *)gm_out)), t233);
        ((uint8_t *)&(*(gm_t9nnki79sf2e1 *)gm_out))[40] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_code_fence_esnpbqp(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_code_fence_esnpbqp F;
    gm_b16_8 gm_l0; /* content */
    uint64_t gm_l1; /* longest */
    uint64_t gm_l2; /* run */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint8_t gm_l5; /* c */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 374u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l9;
    gm_l1 = ((uint64_t)0ULL);
    gm_l2 = ((uint64_t)0ULL);
    gm_b16_8 t12 = gm_l0;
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
                        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)t18 * 1));
                        gm_l5 = t19;
                        uint8_t t20 = gm_l5;
                        uint8_t t21 = ((t20 == ((uint8_t)96ULL)));
                        if (t21) {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_srcvksed7nkdegg, 27, 30);
                            uint64_t t25 = r23;
                            gm_l9 = t25;
                        } else {
                            gm_l9 = ((uint64_t)0ULL);
                        }
                        uint64_t t26 = gm_l9;
                        gm_l2 = t26;
                        uint64_t t27 = gm_l1;
                        uint64_t t28 = gm_l2;
                        uint64_t t29 = (t27 > t28 ? t27 : t28);
                        gm_l1 = t29;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 26, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t30 = gm_l4;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t31;
        }
    }
gm_lb1:;
    gm_trqfvmjtt4sij t32;
    gm_f_list_uvfu1k1((void *)&t32, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t32;
    gm_l8 = ((uint64_t)0ULL);
    uint64_t t33 = gm_l1;
    uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
    if (o35) gm_trap("integer overflow in `+`", gm_srcvksed7nkdegg, 31, 18);
    uint64_t t36 = r34;
    uint64_t t37 = (t36 > ((uint64_t)3ULL) ? t36 : ((uint64_t)3ULL));
    gm_l7 = t37;
    {
        for (;;) {
            uint64_t t38 = gm_l8;
            uint64_t t39 = gm_l7;
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb6;
            }
            {
                {
                    {
                        void * t41 = (void *)((uint8_t *)&F.l6);
                        gm_b0_1 t42 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t41, ((uint8_t)96ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 31, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t43 = gm_l8;
            uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t44;
        }
    }
gm_lb6:;
    gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
    F.ret = t46;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int64_t gm_f_completion_kind_flii2l4(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_completion_kind_flii2l4 F;
    gm_t9qkh0rsooc8d gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t gm_l1;
    {
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)0ULL));
            if (!t27) {
                goto gm_lb2;
            }
            gm_l1 = ((int64_t)9LL);
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
                    if (!t29) {
                        goto gm_lb5;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t31 = (uint8_t)(t30 == ((uint8_t)13ULL));
                    if (!t31) {
                        goto gm_lb6;
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                goto gm_lb3;
            }
gm_lb4:;
            gm_l1 = ((int64_t)3LL);
            goto gm_lb1;
        }
gm_lb3:;
        {
            {
                {
                    uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)2ULL));
                    if (!t33) {
                        goto gm_lb9;
                    }
                    goto gm_lb8;
                }
gm_lb9:;
                {
                    uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t35 = (uint8_t)(t34 == ((uint8_t)12ULL));
                    if (!t35) {
                        goto gm_lb10;
                    }
                    goto gm_lb8;
                }
gm_lb10:;
                goto gm_lb7;
            }
gm_lb8:;
            gm_l1 = ((int64_t)2LL);
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)3ULL));
            if (!t37) {
                goto gm_lb11;
            }
            gm_l1 = ((int64_t)22LL);
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)4ULL));
            if (!t39) {
                goto gm_lb12;
            }
            gm_l1 = ((int64_t)13LL);
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)5ULL));
            if (!t41) {
                goto gm_lb13;
            }
            gm_l1 = ((int64_t)8LL);
            goto gm_lb1;
        }
gm_lb13:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)6ULL));
            if (!t43) {
                goto gm_lb14;
            }
            gm_l1 = ((int64_t)7LL);
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)7ULL));
            if (!t45) {
                goto gm_lb15;
            }
            gm_l1 = ((int64_t)21LL);
            goto gm_lb1;
        }
gm_lb15:;
        {
            {
                {
                    uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t47 = (uint8_t)(t46 == ((uint8_t)8ULL));
                    if (!t47) {
                        goto gm_lb18;
                    }
                    goto gm_lb17;
                }
gm_lb18:;
                {
                    uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t49 = (uint8_t)(t48 == ((uint8_t)9ULL));
                    if (!t49) {
                        goto gm_lb19;
                    }
                    goto gm_lb17;
                }
gm_lb19:;
                goto gm_lb16;
            }
gm_lb17:;
            gm_l1 = ((int64_t)6LL);
            goto gm_lb1;
        }
gm_lb16:;
        {
            uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)10ULL));
            if (!t51) {
                goto gm_lb20;
            }
            gm_l1 = ((int64_t)5LL);
            goto gm_lb1;
        }
gm_lb20:;
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)11ULL));
            if (!t53) {
                goto gm_lb21;
            }
            gm_l1 = ((int64_t)20LL);
            goto gm_lb1;
        }
gm_lb21:;
        {
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)14ULL));
            if (!t55) {
                goto gm_lb22;
            }
            gm_l1 = ((int64_t)7LL);
            goto gm_lb1;
        }
gm_lb22:;
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)15ULL));
            if (!t57) {
                goto gm_lb23;
            }
            gm_l1 = ((int64_t)25LL);
            goto gm_lb1;
        }
gm_lb23:;
        {
            uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)16ULL));
            if (!t59) {
                goto gm_lb24;
            }
            gm_l1 = ((int64_t)14LL);
            goto gm_lb1;
        }
gm_lb24:;
        gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 92, 46);
    }
gm_lb1:;
    int64_t t60 = gm_l1;
    F.ret = t60;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_definition_kaqo3c6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_definition_kaqo3c6 F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* file */
    uint32_t gm_l2; /* off */
    gm_tl874t2atnlh3 gm_l3; /* s */
    GM_STACK_CHECK(&F, 182u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_toceffb697p0u gm_l4;
    gm_t8vuock3jnv59 gm_l5;
    gm_t3ph3kbiqt1ah gm_l6;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 120);
    uint32_t t5 = gm_l1;
    uint32_t t6 = gm_l2;
    gm_toceffb697p0u t7 = gm_f_definition_at_9jj9uuu(t4, t5, t6);
    gm_l4 = t7;
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l4))[12] != 0);
    if (t8) {
        gm_tl874t2atnlh3 t9 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l4));
        gm_l3 = t9;
    } else {
        memmove(gm_out, ((uint8_t *)gm_cro0h2panct), 24);
        goto gm_fdone;
    }
    {
        void * t10 = gm_l0;
        gm_tl874t2atnlh3 t11 = gm_l3;
        gm_f_location_i7gnofg((void *)&gm_l6, (void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l6))[24] != 0);
    if (t12) {
        memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l6), 24);
    } else {
        memmove(((uint8_t *)&gm_l5), ((uint8_t *)gm_cro0h2panct), 24);
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l5), 24);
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
inline __attribute__((aligned(4))) void gm_f_document_symbols_0nlnk2i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_document_symbols_0nlnk2i F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* file */
    gm_b16_8 gm_l2; /* syms */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK(&F, 289u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    void * t9 = (void *)(((uint8_t *)t8) + 120);
    uint32_t t10 = gm_l1;
    gm_b16_8 t11 = gm_f_outline_of_01eujq2(t9, t10);
    gm_l2 = t11;
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_0202sdh_4((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t12;
    }
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_l4 = t13;
    {
        for (;;) {
            uint64_t t14 = gm_l5;
            uint64_t t15 = gm_l4;
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t17 = gm_l5;
                        gm_l6 = t17;
                        void * t18 = (void *)((uint8_t *)&F.l3);
                        void * t19 = gm_l0;
                        void * t20 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t22 = gm_l6;
                        void * t23 = (void *)(((uint8_t *)t20) + (uintptr_t)t22 * 80);
                        gm_t8vuock3jnv59 t24;
                        gm_f_symbol_json_b065ihj((void *)&t24, (void *)NULL, cx, NULL, t19, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t25 = gm_f_push_0pgacsj_4((void *)NULL, cx, NULL, t18, &t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 125, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t26 = gm_l5;
            uint64_t t27 = (uint64_t)((uint64_t)t26 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t27;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
        gm_f_array_k32ana3((void *)&(*(gm_t8vuock3jnv59 *)gm_out), (void *)NULL, cx, NULL, t29);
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
extern __attribute__((aligned(4))) uint8_t gm_f_fn_m52tq8c(void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_full_edit_82h286k(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_full_edit_82h286k F;
    gm_b16_8 gm_l0; /* old */
    gm_b16_8 gm_l1; /* new */
    gm_t9qkh0rsooc8d gm_l2; /* enc */
    gm_t6j6smj7qoctu gm_l3; /* ix */
    gm_tq47bkpmd2b9a gm_l5; /* <temporary array> */
    GM_STACK_CHECK(&F, 394u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_b16_8 t2 = gm_l0;
        gm_t6j6smj7qoctu t3;
        gm_f_line_index_2necgtf((void *)&t3, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t3;
    }
    {
        gm_tin97tt4ud0s1 t4;
        gm_f_obj_aoa7fl7((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t4;
    }
    {
        void * t5 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t6;
        GM_ST(void *, (uint8_t *)&t6, (void *)(gm_sl4ns6hobicht));
        GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(5));
        void * t7 = (void *)((uint8_t *)&gm_l3);
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        gm_t9qkh0rsooc8d t9 = gm_l2;
        gm_t8vuock3jnv59 t10;
        gm_f_range_json_hlsolbo((void *)&t10, (void *)NULL, cx, NULL, t7, ((uint64_t)0ULL), t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t11 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t5, t6, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t12 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_sirpcjgkmlehr));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(7));
        gm_b16_8 t14 = gm_l1;
        gm_t8vuock3jnv59 t15;
        gm_f_text_ls49dp6((void *)&t15, t14);
        gm_b0_1 t16 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t12, t13, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t17 = (void *)((uint8_t *)&F.l4);
        gm_t8vuock3jnv59 t18;
        gm_f_value_pkuqal3((void *)&t18, t17);
        gm_tq47bkpmd2b9a t19;
        GM_ST(gm_t8vuock3jnv59, ((uint8_t *)&t19 + 0), t18);
        gm_l5 = t19;
    }
    {
        void * t20 = (void *)((uint8_t *)&gm_l5);
        uint64_t t21 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
        gm_f_array_k32ana3((void *)&(*(gm_t8vuock3jnv59 *)gm_out), (void *)NULL, cx, NULL, t22);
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
inline __attribute__((aligned(4))) void gm_f_hover_ub02g3b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_hover_ub02g3b F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* file */
    uint32_t gm_l2; /* off */
    GM_STACK_CHECK(&F, 486u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_teijtv56moffm gm_l6;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        void * t4 = (void *)(((uint8_t *)t3) + 120);
        uint32_t t5 = gm_l1;
        uint32_t t6 = gm_l2;
        gm_f_hover_at_19okc4g((void *)&gm_l6, t4, t5, t6);
    }
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l6))[56] != 0);
    if (t7) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l6), 56);
    } else {
        memmove(gm_out, ((uint8_t *)gm_cro0h2panct), 24);
        goto gm_fdone;
    }
    {
        gm_tin97tt4ud0s1 t8;
        gm_f_obj_aoa7fl7((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t8;
    }
    {
        void * t9 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_s7j2u3ofu66j8));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(4));
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sm06nsg0msdgd));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(8));
        gm_t8vuock3jnv59 t12;
        gm_f_text_ls49dp6((void *)&t12, t11);
        gm_b0_1 t13 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t9, t10, &t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t14 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t15;
        GM_ST(void *, (uint8_t *)&t15, (void *)(gm_s5qkai093c1q0));
        GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(5));
        gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 16));
        gm_b16_8 t17 = gm_f_markdown_posoa59((void *)NULL, cx, NULL, t16, &(*(gm_th2lqbo77pvsc *)((((uint8_t *)&F.l3) + 16) + 16)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t8vuock3jnv59 t18;
        gm_f_text_ls49dp6((void *)&t18, t17);
        gm_b0_1 t19 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t14, t15, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_tin97tt4ud0s1 t20;
        gm_f_obj_aoa7fl7((void *)&t20, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t20;
    }
    {
        void * t21 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_srplcc0p49iui));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(8));
        void * t23 = (void *)((uint8_t *)&F.l4);
        gm_t8vuock3jnv59 t24;
        gm_f_value_pkuqal3((void *)&t24, t23);
        gm_b0_1 t25 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t21, t22, &t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t26 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sl4ns6hobicht));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(5));
        void * t28 = gm_l0;
        void * t29 = GM_LD(void *, ((uint8_t *)t28));
        gm_tl874t2atnlh3 t30 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l3));
        void * t31 = gm_l0;
        gm_t9qkh0rsooc8d t32 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t31) + 8));
        gm_t8vuock3jnv59 t33;
        gm_f_range_demc0bt((void *)&t33, (void *)NULL, cx, NULL, t29, t30, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t34 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t26, t27, &t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t35 = (void *)((uint8_t *)&F.l5);
        gm_f_value_pkuqal3((void *)&(*(gm_t8vuock3jnv59 *)gm_out), t35);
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
__attribute__((aligned(4))) void gm_f_item_json_ml3fbup(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_item_json_ml3fbup F;
    void * gm_l0; /* i */
    gm_th2lqbo77pvsc gm_l1; /* sort */
    gm_b16_8 gm_l3; /* d */
    gm_b16_8 gm_l5; /* s */
    GM_STACK_CHECK(&F, 852u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    {
        gm_tin97tt4ud0s1 t6;
        gm_f_obj_aoa7fl7((void *)&t6, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t6;
    }
    {
        void * t7 = (void *)((uint8_t *)&F.l2);
        gm_b16_8 t8;
        GM_ST(void *, (uint8_t *)&t8, (void *)(gm_su137hja0ebcd));
        GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(5));
        void * t9 = gm_l0;
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)t9));
        gm_b16_8 t11 = gm_f_dupe_g9iqpvn((void *)NULL, cx, NULL, t10, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k8pbg2ekhie)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&t11));
        gm_t8vuock3jnv59 t13;
        gm_f_text_ls49dp6((void *)&t13, t12);
        gm_b0_1 t14 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t7, t8, &t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t15 = (void *)((uint8_t *)&F.l2);
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(gm_s7j2u3ofu66j8));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(4));
        void * t17 = gm_l0;
        gm_t9qkh0rsooc8d t18 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t17) + 16));
        int64_t t19 = gm_f_completion_kind_flii2l4(t18);
        gm_t8vuock3jnv59 t20;
        gm_f_int_95caidg((void *)&t20, (void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t21 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t15, t16, &t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t22) + 24) + 8));
    uint8_t t24 = (t23 > ((uint64_t)0ULL));
    if (t24) {
        void * t25 = (void *)((uint8_t *)&F.l2);
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sb6smklmjl60o));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(6));
        void * t27 = gm_l0;
        gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)t27) + 24));
        gm_b16_8 t29 = gm_f_dupe_g9iqpvn((void *)NULL, cx, NULL, t28, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k3id17vjpra)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
        gm_t8vuock3jnv59 t31;
        gm_f_text_ls49dp6((void *)&t31, t30);
        gm_b0_1 t32 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t25, t26, &t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t33 = gm_l0;
            uint8_t t34 = (uint8_t)(((((uint8_t *)t33) + 40))[16] != 0);
            if (!t34) {
                goto gm_lb2;
            }
            gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t33) + 40));
            gm_l3 = t35;
            {
                gm_tin97tt4ud0s1 t36;
                gm_f_obj_aoa7fl7((void *)&t36, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l4 = t36;
            }
            {
                void * t37 = (void *)((uint8_t *)&F.l4);
                gm_b16_8 t38;
                GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s7j2u3ofu66j8));
                GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(4));
                gm_b16_8 t39;
                GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sm06nsg0msdgd));
                GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(8));
                gm_t8vuock3jnv59 t40;
                gm_f_text_ls49dp6((void *)&t40, t39);
                gm_b0_1 t41 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t37, t38, &t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t42 = (void *)((uint8_t *)&F.l4);
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s5qkai093c1q0));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(5));
                gm_b16_8 t44 = gm_l3;
                gm_b16_8 t45 = gm_f_dupe_g9iqpvn((void *)NULL, cx, NULL, t44, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ki4lich9lsn)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
                gm_t8vuock3jnv59 t47;
                gm_f_text_ls49dp6((void *)&t47, t46);
                gm_b0_1 t48 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t42, t43, &t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t49 = (void *)((uint8_t *)&F.l2);
                gm_b16_8 t50;
                GM_ST(void *, (uint8_t *)&t50, (void *)(gm_s7unnudd0kkri));
                GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(13));
                void * t51 = (void *)((uint8_t *)&F.l4);
                gm_t8vuock3jnv59 t52;
                gm_f_value_pkuqal3((void *)&t52, t51);
                gm_b0_1 t53 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t49, t50, &t52);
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
            uint8_t t54 = (uint8_t)((((uint8_t *)&gm_l1))[16] != 0);
            if (!t54) {
                goto gm_lb4;
            }
            gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l1));
            gm_l5 = t55;
            {
                void * t56 = (void *)((uint8_t *)&F.l2);
                gm_b16_8 t57;
                GM_ST(void *, (uint8_t *)&t57, (void *)(gm_s54psrmgl6ti7));
                GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(8));
                gm_b16_8 t58 = gm_l5;
                void * t59 = gm_l0;
                gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)t59));
                gm_t6j6smj7qoctu t61;
                GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t58);
                GM_ST(gm_b16_8, ((uint8_t *)&t61 + 16), t60);
                gm_b16_8 t62 = gm_f_format_8n626pi((void *)NULL, cx, NULL, &t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                gm_t8vuock3jnv59 t64;
                gm_f_text_ls49dp6((void *)&t64, t63);
                gm_b0_1 t65 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t56, t57, &t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        void * t66 = (void *)((uint8_t *)&F.l2);
        gm_f_value_pkuqal3((void *)&(*(gm_t8vuock3jnv59 *)gm_out), t66);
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
inline __attribute__((aligned(4))) void gm_f_location_i7gnofg(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_location_i7gnofg F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* path */
    GM_STACK_CHECK(&F, 350u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l4;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        uint32_t t4 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        gm_f_open_path_6gmq4nk((void *)&gm_l4, (void *)NULL, cx, NULL, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
    if (t5) {
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
        gm_l2 = t6;
    } else {
        memset(&(*(gm_t3ph3kbiqt1ah *)gm_out), 0, sizeof (*(gm_t3ph3kbiqt1ah *)gm_out));
        goto gm_fdone;
    }
    {
        gm_tin97tt4ud0s1 t7;
        gm_f_obj_aoa7fl7((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t7;
    }
    {
        void * t8 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t9;
        GM_ST(void *, (uint8_t *)&t9, (void *)(gm_sbo52miqad506));
        GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(3));
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, (((uint8_t *)t10) + 16));
        gm_b16_8 t12 = gm_l2;
        gm_b16_8 t13 = gm_f_uri_of_t6r79gp((void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t8vuock3jnv59 t14;
        gm_f_text_ls49dp6((void *)&t14, t13);
        gm_b0_1 t15 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t8, t9, &t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t16 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sl4ns6hobicht));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(5));
        void * t18 = gm_l0;
        void * t19 = GM_LD(void *, ((uint8_t *)t18));
        gm_tl874t2atnlh3 t20 = gm_l1;
        void * t21 = gm_l0;
        gm_t9qkh0rsooc8d t22 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t21) + 8));
        gm_t8vuock3jnv59 t23;
        gm_f_range_demc0bt((void *)&t23, (void *)NULL, cx, NULL, t19, t20, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t24 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t16, t17, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t25 = (void *)((uint8_t *)&F.l3);
        gm_t8vuock3jnv59 t26;
        gm_f_value_pkuqal3((void *)&t26, t25);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ph3kbiqt1ah *)gm_out) + 25, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ph3kbiqt1ah *)gm_out) + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ph3kbiqt1ah *)gm_out) + 28, 0);
        GM_ST(gm_t8vuock3jnv59, ((uint8_t *)&(*(gm_t3ph3kbiqt1ah *)gm_out)), t26);
        ((uint8_t *)&(*(gm_t3ph3kbiqt1ah *)gm_out))[24] = 1;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_markdown_posoa59(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_markdown_posoa59 F;
    gm_b16_8 gm_l0; /* code */
    gm_th2lqbo77pvsc gm_l1; /* doc_text */
    gm_b16_8 gm_l2; /* fence */
    gm_b16_8 gm_l4; /* d */
    GM_STACK_CHECK(&F, 377u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t4 = gm_l0;
    gm_b16_8 t5 = gm_f_code_fence_esnpbqp((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t5;
    {
        gm_trqfvmjtt4sij t6;
        gm_f_list_uvfu1k1((void *)&t6, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t6;
    }
    {
        void * t7 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t8 = gm_l2;
        gm_b16_8 t9 = gm_l0;
        gm_b16_8 t10 = gm_l2;
        gm_tfeab279c16rr t11;
        GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t8);
        GM_ST(gm_b16_8, ((uint8_t *)&t11 + 16), t9);
        GM_ST(gm_b16_8, ((uint8_t *)&t11 + 32), t10);
        gm_b0_1 t12 = gm_f_write_8qoqt62((void *)NULL, cx, NULL, t7, &t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t13 = (uint8_t)((((uint8_t *)a1))[16] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)a1));
            gm_l4 = t14;
            void * t15 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t16;
            GM_ST(void *, (uint8_t *)&t16, (void *)(gm_s8dbdqj1sqibj));
            GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(2));
            gm_b0_1 t17 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t15, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t18 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t19 = gm_l4;
            gm_b0_1 t20 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t18, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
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
__attribute__((aligned(4))) void gm_f_member_context_p58kq5l(void *gm_out, gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_member_context_p58kq5l F;
    gm_b16_8 gm_l0; /* t */
    uint64_t gm_l1; /* off */
    gm_b16_8 gm_l2; /* b */
    uint64_t gm_l3; /* p */
    uint64_t gm_l4; /* dot */
    uint64_t gm_l5; /* i */
    uint8_t gm_l6; /* c */
    uint8_t gm_l7; /* open */
    uint8_t gm_l8; /* close */
    int64_t gm_l9; /* depth */
    uint64_t gm_l10; /* j */
    GM_STACK_CHECK(&F, 730u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_b16_8 t17 = gm_l0;
    gm_l2 = t17;
    uint64_t t18 = gm_l1;
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t20 = (t18 < t19 ? t18 : t19);
    gm_l3 = t20;
    {
        for (;;) {
            uint64_t t21 = gm_l3;
            uint8_t t22 = (t21 > ((uint64_t)0ULL));
            if (!t22) {
                goto gm_lb1;
            }
            void * t23 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint64_t t25 = gm_l3;
            uint64_t x28 = t25;
            uint64_t r26 = (uint64_t)(x28 - ((uint64_t)1ULL)); bool o27 = r26 > x28;
            if (o27) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 200, 44);
            uint64_t t29 = r26;
            if ((uintptr_t)t29 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t29, t24, gm_srcvksed7nkdegg, 200, 42);
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t23) + (uintptr_t)t29 * 1));
            uint8_t t31 = gm_f_is_ident_cont_317fpdb(t30);
            if (!t31) {
                goto gm_lb1;
            }
            {
                uint64_t t32 = gm_l3;
                uint64_t x35 = t32;
                uint64_t r33 = (uint64_t)(x35 - ((uint64_t)1ULL)); bool o34 = r33 > x35;
                if (o34) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 200, 54);
                uint64_t t36 = r33;
                gm_l3 = t36;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t37 = gm_l3;
    uint8_t t38 = ((t37 == ((uint64_t)0ULL)));
    if (t38) {
        gm_l12 = ((uint8_t)1);
    } else {
        void * t39 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t41 = gm_l3;
        uint64_t x44 = t41;
        uint64_t r42 = (uint64_t)(x44 - ((uint64_t)1ULL)); bool o43 = r42 > x44;
        if (o43) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 201, 20);
        uint64_t t45 = r42;
        if ((uintptr_t)t45 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t45, t40, gm_srcvksed7nkdegg, 201, 18);
        uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)t39) + (uintptr_t)t45 * 1));
        uint8_t t47 = (!(t46 == ((uint8_t)46ULL)));
        gm_l12 = t47;
    }
    uint8_t t48 = gm_l12;
    if (t48) {
        gm_l11 = ((uint8_t)1);
    } else {
        uint64_t t49 = gm_l3;
        uint8_t t50 = (t49 >= ((uint64_t)2ULL));
        if (t50) {
            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint64_t t53 = gm_l3;
            uint64_t x56 = t53;
            uint64_t r54 = (uint64_t)(x56 - ((uint64_t)2ULL)); bool o55 = r54 > x56;
            if (o55) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 201, 55);
            uint64_t t57 = r54;
            if ((uintptr_t)t57 >= (uintptr_t)(t52)) gm_trap_index((uintptr_t)t57, t52, gm_srcvksed7nkdegg, 201, 53);
            uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)t51) + (uintptr_t)t57 * 1));
            uint8_t t59 = ((t58 == ((uint8_t)46ULL)));
            gm_l13 = t59;
        } else {
            gm_l13 = ((uint8_t)0);
        }
        uint8_t t60 = gm_l13;
        gm_l11 = t60;
    }
    uint8_t t61 = gm_l11;
    if (t61) {
        memset(&(*(gm_tc70a9dbbmgkg *)gm_out), 0, sizeof (*(gm_tc70a9dbbmgkg *)gm_out));
        goto gm_fdone;
    }
    uint64_t t62 = gm_l3;
    uint64_t x65 = t62;
    uint64_t r63 = (uint64_t)(x65 - ((uint64_t)1ULL)); bool o64 = r63 > x65;
    if (o64) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 202, 12);
    uint64_t t66 = r63;
    gm_l4 = t66;
    uint64_t t67 = gm_l4;
    gm_l5 = t67;
    {
        for (;;) {
            uint64_t t68 = gm_l5;
            uint8_t t69 = (t68 > ((uint64_t)0ULL));
            if (!t69) {
                goto gm_lb4;
            }
            {
                void * t70 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t72 = gm_l5;
                uint64_t x75 = t72;
                uint64_t r73 = (uint64_t)(x75 - ((uint64_t)1ULL)); bool o74 = r73 > x75;
                if (o74) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 205, 16);
                uint64_t t76 = r73;
                if ((uintptr_t)t76 >= (uintptr_t)(t71)) gm_trap_index((uintptr_t)t76, t71, gm_srcvksed7nkdegg, 205, 14);
                uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t70) + (uintptr_t)t76 * 1));
                gm_l6 = t77;
                uint8_t t78 = gm_l6;
                uint8_t t79 = gm_f_is_ident_cont_317fpdb(t78);
                if (t79) {
                    gm_l15 = ((uint8_t)1);
                } else {
                    uint8_t t80 = gm_l6;
                    uint8_t t81 = ((t80 == ((uint8_t)46ULL)));
                    gm_l15 = t81;
                }
                uint8_t t82 = gm_l15;
                if (t82) {
                    gm_l14 = ((uint8_t)1);
                } else {
                    uint8_t t83 = gm_l6;
                    uint8_t t84 = ((t83 == ((uint8_t)94ULL)));
                    gm_l14 = t84;
                }
                uint8_t t85 = gm_l14;
                if (t85) {
                    uint64_t t86 = gm_l5;
                    uint64_t x89 = t86;
                    uint64_t r87 = (uint64_t)(x89 - ((uint64_t)1ULL)); bool o88 = r87 > x89;
                    if (o88) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 207, 13);
                    uint64_t t90 = r87;
                    gm_l5 = t90;
                } else {
                    uint8_t t91 = gm_l6;
                    uint8_t t92 = ((t91 == ((uint8_t)41ULL)));
                    if (t92) {
                        gm_l16 = ((uint8_t)1);
                    } else {
                        uint8_t t93 = gm_l6;
                        uint8_t t94 = ((t93 == ((uint8_t)93ULL)));
                        gm_l16 = t94;
                    }
                    uint8_t t95 = gm_l16;
                    if (t95) {
                        uint8_t t96 = gm_l6;
                        uint8_t t97 = ((t96 == ((uint8_t)41ULL)));
                        if (t97) {
                            gm_l7 = ((uint8_t)40ULL);
                        } else {
                            gm_l7 = ((uint8_t)91ULL);
                        }
                        uint8_t t98 = gm_l6;
                        gm_l8 = t98;
                        gm_l9 = ((int64_t)0LL);
                        uint64_t t99 = gm_l5;
                        gm_l10 = t99;
                        {
                            for (;;) {
                                uint64_t t100 = gm_l10;
                                uint8_t t101 = (t100 > ((uint64_t)0ULL));
                                if (!t101) {
                                    goto gm_lb7;
                                }
                                {
                                    uint64_t t102 = gm_l10;
                                    uint64_t x105 = t102;
                                    uint64_t r103 = (uint64_t)(x105 - ((uint64_t)1ULL)); bool o104 = r103 > x105;
                                    if (o104) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 214, 17);
                                    uint64_t t106 = r103;
                                    gm_l10 = t106;
                                    void * t107 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t109 = gm_l10;
                                    if ((uintptr_t)t109 >= (uintptr_t)(t108)) gm_trap_index((uintptr_t)t109, t108, gm_srcvksed7nkdegg, 215, 20);
                                    uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)t107) + (uintptr_t)t109 * 1));
                                    uint8_t t111 = gm_l8;
                                    uint8_t t112 = ((t110 == t111));
                                    if (t112) {
                                        int64_t t113 = gm_l9;
                                        int64_t r114; bool o115 = __builtin_add_overflow(t113, ((int64_t)1LL), &r114);
                                        if (o115) gm_trap("integer overflow in `+`", gm_srcvksed7nkdegg, 216, 21);
                                        int64_t t116 = r114;
                                        gm_l9 = t116;
                                    } else {
                                        void * t117 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                        uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                        uint64_t t119 = gm_l10;
                                        if ((uintptr_t)t119 >= (uintptr_t)(t118)) gm_trap_index((uintptr_t)t119, t118, gm_srcvksed7nkdegg, 217, 27);
                                        uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)t117) + (uintptr_t)t119 * 1));
                                        uint8_t t121 = gm_l7;
                                        uint8_t t122 = ((t120 == t121));
                                        if (t122) {
                                            int64_t t123 = gm_l9;
                                            int64_t r124; bool o125 = __builtin_sub_overflow(t123, ((int64_t)1LL), &r124);
                                            if (o125) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 218, 21);
                                            int64_t t126 = r124;
                                            gm_l9 = t126;
                                            int64_t t127 = gm_l9;
                                            uint8_t t128 = ((t127 == ((int64_t)0LL)));
                                            if (t128) {
                                                goto gm_lb7;
                                            }
                                        }
                                    }
                                }
gm_lb9:;
                            }
                        }
gm_lb7:;
                        int64_t t129 = gm_l9;
                        uint8_t t130 = (!(t129 == ((int64_t)0LL)));
                        if (t130) {
                            memset(&(*(gm_tc70a9dbbmgkg *)gm_out), 0, sizeof (*(gm_tc70a9dbbmgkg *)gm_out));
                            goto gm_fdone;
                        }
                        uint64_t t131 = gm_l10;
                        gm_l5 = t131;
                    } else {
                        goto gm_lb4;
                    }
                }
            }
gm_lb6:;
        }
    }
gm_lb4:;
    {
        {
            uint64_t t132 = gm_l5;
            uint64_t t133 = gm_l4;
            uint8_t t134 = (t132 < t133);
            if (!t134) {
                goto gm_lb13;
            }
            uint64_t t135 = (uint64_t)((uint64_t)t133 - (uint64_t)((uint64_t)1ULL));
            uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t137 = (t135 < t136);
            if (!t137) {
                goto gm_lb13;
            }
            uint64_t t138 = (uint64_t)((uint64_t)t135 + (uint64_t)((uint64_t)1ULL));
            uint8_t t139 = (t138 >= t135);
            if (!t139) {
                goto gm_lb13;
            }
            for (;;) {
                uint64_t t140 = gm_l5;
                uint64_t t141 = gm_l4;
                uint8_t t142 = (t140 < t141);
                if (!t142) {
                    goto gm_lb10;
                }
                void * t143 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t145 = gm_l5;
                uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)t143) + (uintptr_t)t145 * 1));
                uint8_t t147 = ((t146 == ((uint8_t)46ULL)));
                if (!t147) {
                    goto gm_lb10;
                }
                {
                    uint64_t t148 = gm_l5;
                    uint64_t t149 = (uint64_t)((uint64_t)t148 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t149;
                }
gm_lb14:;
            }
        }
gm_lb13:;
        for (;;) {
            uint64_t t150 = gm_l5;
            uint64_t t151 = gm_l4;
            uint8_t t152 = (t150 < t151);
            if (!t152) {
                goto gm_lb10;
            }
            void * t153 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint64_t t155 = gm_l5;
            if ((uintptr_t)t155 >= (uintptr_t)(t154)) gm_trap_index((uintptr_t)t155, t154, gm_srcvksed7nkdegg, 229, 23);
            uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)t153) + (uintptr_t)t155 * 1));
            uint8_t t157 = ((t156 == ((uint8_t)46ULL)));
            if (!t157) {
                goto gm_lb10;
            }
            {
                uint64_t t158 = gm_l5;
                uint64_t r159; bool o160 = __builtin_add_overflow(t158, ((uint64_t)1ULL), &r159);
                if (o160) gm_trap("integer overflow in `+`", gm_srcvksed7nkdegg, 229, 37);
                uint64_t t161 = r159;
                gm_l5 = t161;
            }
gm_lb12:;
        }
    }
gm_lb10:;
    uint64_t t162 = gm_l5;
    uint64_t t163 = gm_l4;
    uint8_t t164 = (t162 < t163);
    if (t164) {
        uint64_t t165 = gm_l5;
        uint64_t t166 = gm_l4;
        gm_t2lqu8jsj511d t167;
        GM_ST(uint64_t, ((uint8_t *)&t167 + 0), t165);
        GM_ST(uint64_t, ((uint8_t *)&t167 + 8), t166);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tc70a9dbbmgkg *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tc70a9dbbmgkg *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tc70a9dbbmgkg *)gm_out) + 20, 0);
        GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&(*(gm_tc70a9dbbmgkg *)gm_out)), t167);
        ((uint8_t *)&(*(gm_tc70a9dbbmgkg *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    memset(&(*(gm_tc70a9dbbmgkg *)gm_out), 0, sizeof (*(gm_tc70a9dbbmgkg *)gm_out));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tc70a9dbbmgkg gm_f_member_context_p58kq5l_c(gm_b16_8 a0, uint64_t a1) { gm_tc70a9dbbmgkg gm_r; gm_f_member_context_p58kq5l(&gm_r, a0, a1); return gm_r; }
__attribute__((aligned(4))) void gm_f_members_8m2g0sl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_members_8m2g0sl F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* file */
    uint32_t gm_l2; /* lo */
    uint32_t gm_l3; /* hi */
    void * gm_l4; /* ix */
    gm_th2lqbo77pvsc gm_l5; /* found */
    gm_b16_8 gm_l6; /* t */
    gm_b16_8 gm_l7; /* inner */
    gm_b16_8 gm_l8; /* items */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    GM_STACK_CHECK(&F, 703u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l13;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    void * t16 = (void *)(((uint8_t *)t15) + 120);
    gm_l4 = t16;
    {
        void * t17 = gm_l4;
        uint32_t t18 = gm_l1;
        uint32_t t19 = gm_l2;
        uint32_t t20 = gm_l3;
        gm_f_members_at_do67lp0((void *)&gm_l5, t17, t18, t19, t20);
    }
    {
        {
            uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
            if (t21) {
                goto gm_lb2;
            }
            gm_l13 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l13 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 181, 8);
    }
gm_lb1:;
    uint8_t t22 = gm_l13;
    if (t22) {
        void * t23 = gm_l0;
        void * t24 = GM_LD(void *, ((uint8_t *)t23));
        uint32_t t25 = gm_l1;
        gm_b16_8 t26 = gm_f_source_text_7ru912k(t24, t25);
        gm_l6 = t26;
        {
            {
                uint32_t t27 = gm_l2;
                uint64_t t28 = (uint64_t)t27;
                uint32_t t29 = gm_l3;
                uint64_t t30 = (uint64_t)t29;
                uint8_t t31 = (t28 <= t30);
                if (!t31) {
                    goto gm_lb5;
                }
                uint32_t t32 = gm_l3;
                uint64_t t33 = (uint64_t)t32;
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t35 = (t33 <= t34);
                if (!t35) {
                    goto gm_lb5;
                }
                gm_b16_8 t36 = gm_l6;
                uint32_t t37 = gm_l2;
                uint64_t t38 = (uint64_t)t37;
                uint8_t t39 = gm_f_is_char_boundary_h62fhaa(t36, t38);
                if (!t39) {
                    goto gm_lb5;
                }
                gm_b16_8 t40 = gm_l6;
                uint32_t t41 = gm_l3;
                uint64_t t42 = (uint64_t)t41;
                uint8_t t43 = gm_f_is_char_boundary_h62fhaa(t40, t42);
                if (!t43) {
                    goto gm_lb5;
                }
                void * t44 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint32_t t46 = gm_l2;
                uint32_t t47 = gm_l3;
                uint64_t t48 = (uintptr_t)t46;
                uint64_t t49 = (uintptr_t)t47;
                if (t48 > t49 || t49 > (uintptr_t)t45) gm_trap_slice(t48, t49, t45, gm_srcvksed7nkdegg, 185, 22);
                uint64_t t50 = ((uintptr_t)t47) - (uintptr_t)t46;
                gm_b16_8 t51;
                GM_ST(void *, (uint8_t *)&t51, (void *)(((uint8_t *)t44 + (uintptr_t)t46 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(t50));
                gm_l7 = t51;
                {
                    {
                        gm_b16_8 t52 = gm_l7;
                        gm_b16_8 t53;
                        GM_ST(void *, (uint8_t *)&t53, (void *)(gm_smooaouqmm8dj));
                        GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(1));
                        uint8_t t54 = gm_f_starts_with_6vvt01e(t52, t53);
                        if (!t54) {
                            goto gm_lb7;
                        }
                        gm_b16_8 t55 = gm_l7;
                        gm_b16_8 t56;
                        GM_ST(void *, (uint8_t *)&t56, (void *)(gm_s1asl1e1tvb0k));
                        GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(1));
                        uint8_t t57 = gm_f_ends_with_biriu5l(t55, t56);
                        if (!t57) {
                            goto gm_lb7;
                        }
                        void * t58 = gm_l4;
                        uint32_t t59 = gm_l1;
                        uint32_t t60 = gm_l2;
                        uint32_t r61; bool o62 = __builtin_add_overflow(t60, ((uint32_t)1ULL), &r61);
                        if (o62) gm_trap("integer overflow in `+`", gm_srcvksed7nkdegg, 186, 94);
                        uint32_t t63 = r61;
                        uint32_t t64 = gm_l3;
                        uint32_t x67 = t64;
                        uint32_t r65 = (uint32_t)(x67 - ((uint32_t)1ULL)); bool o66 = r65 > x67;
                        if (o66) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 186, 102);
                        uint32_t t68 = r65;
                        gm_f_members_at_do67lp0((void *)&gm_l5, t58, t59, t63, t68);
                        goto gm_lb6;
                    }
gm_lb7:;
                }
gm_lb6:;
                goto gm_lb4;
            }
gm_lb5:;
        }
gm_lb4:;
    }
    uint8_t t69 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
    if (t69) {
        gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        gm_l8 = t70;
    } else {
        memset(&(*(gm_tqetrgo0q24b5 *)gm_out), 0, sizeof (*(gm_tqetrgo0q24b5 *)gm_out));
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t71;
        gm_f_list_0202sdh_4((void *)&t71, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t71;
    }
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
    gm_l10 = t72;
    {
        for (;;) {
            uint64_t t73 = gm_l11;
            uint64_t t74 = gm_l10;
            uint8_t t75 = (t73 < t74);
            if (!t75) {
                goto gm_lb8;
            }
            {
                {
                    {
                        uint64_t t76 = gm_l11;
                        gm_l12 = t76;
                        {
                            void * t77 = (void *)((uint8_t *)&F.l9);
                            void * t78 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t80 = gm_l12;
                            void * t81 = (void *)(((uint8_t *)t78) + (uintptr_t)t80 * 64);
                            gm_th2lqbo77pvsc t82;
                            memset(&t82, 0, sizeof t82);
                            gm_t8vuock3jnv59 t83;
                            gm_f_item_json_ml3fbup((void *)&t83, (void *)NULL, cx, NULL, t81, &t82);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t84 = gm_f_push_0pgacsj_4((void *)NULL, cx, NULL, t77, &t83);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 191, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t85 = gm_l11;
            uint64_t t86 = (uint64_t)((uint64_t)t85 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t86;
        }
    }
gm_lb8:;
    {
        gm_trqfvmjtt4sij t87 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l9));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out) + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out) + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out) + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out)), t87);
        ((uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out))[40] = 1;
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
__attribute__((aligned(4))) void gm_f_names_ms1jmv4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_names_ms1jmv4 F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* file */
    uint32_t gm_l2; /* off */
    void * gm_l3; /* ix */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    void * gm_l10; /* l */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    void * gm_l14; /* it */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* i */
    void * gm_l18; /* it */
    GM_STACK_CHECK(&F, 1025u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    void * t19 = (void *)(((uint8_t *)t18) + 120);
    gm_l3 = t19;
    {
        gm_ti1pf1a08scv7 t20;
        gm_f_hash_map_cuh4fs9((void *)&t20, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t20;
    }
    {
        gm_trqfvmjtt4sij t21;
        gm_f_list_0202sdh_4((void *)&t21, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t21;
    }
    {
        void * t22 = gm_l3;
        uint32_t t23 = gm_l1;
        uint32_t t24 = gm_l2;
        gm_f_locals_at_2n5h0d6((void *)&F.l6, (void *)NULL, cx, NULL, t22, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    gm_closure t26 = ((gm_closure){GM_PTR_TAG(gm_f_fn_m52tq8c), NULL, cx});
    gm_f_stable_sort_by_qutfkbd(t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = ((uint64_t)0ULL);
    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
    gm_l7 = t27;
    {
        for (;;) {
            uint64_t t28 = gm_l8;
            uint64_t t29 = gm_l7;
            uint8_t t30 = (t28 < t29);
            if (!t30) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t31 = gm_l8;
                        gm_l9 = t31;
                        void * t32 = GM_LD(void *, ((uint8_t *)&F.l6));
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                        uint64_t t34 = gm_l9;
                        void * t35 = (void *)(((uint8_t *)t32) + (uintptr_t)t34 * 88);
                        gm_l10 = t35;
                        void * t36 = (void *)((uint8_t *)&F.l4);
                        void * t37 = gm_l10;
                        gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)t37));
                        uint8_t t39 = gm_f_contains_57n7jqd(t36, t38);
                        uint8_t t40 = (uint8_t)!t39;
                        if (t40) {
                            void * t41 = (void *)((uint8_t *)&F.l4);
                            void * t42 = gm_l10;
                            gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)t42));
                            gm_b0_1 t44 = gm_f_put_5c6qgui((void *)NULL, cx, NULL, t41, t43, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t45 = (void *)((uint8_t *)&F.l5);
                                void * t46 = gm_l10;
                                void * t47 = (void *)((uint8_t *)t46);
                                gm_b16_8 t48;
                                GM_ST(void *, (uint8_t *)&t48, (void *)(gm_sicgmpca63jln));
                                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(1));
                                gm_th2lqbo77pvsc t49;
                                GM_ST(uint8_t, (uint8_t *)&t49 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t49 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t49 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t49), t48);
                                ((uint8_t *)&t49)[16] = 1;
                                gm_t8vuock3jnv59 t50;
                                gm_f_item_json_ml3fbup((void *)&t50, (void *)NULL, cx, NULL, t47, &t49);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t51 = gm_f_push_0pgacsj_4((void *)NULL, cx, NULL, t45, &t50);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 153, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t52 = gm_l8;
            uint64_t t53 = (uint64_t)((uint64_t)t52 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t53;
        }
    }
gm_lb1:;
    gm_l12 = ((uint64_t)0ULL);
    void * t54 = gm_l3;
    uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t54) + 352) + 8));
    gm_l11 = t55;
    {
        for (;;) {
            uint64_t t56 = gm_l12;
            uint64_t t57 = gm_l11;
            uint8_t t58 = (t56 < t57);
            if (!t58) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t59 = gm_l12;
                        gm_l13 = t59;
                        void * t60 = gm_l3;
                        void * t61 = GM_LD(void *, (((uint8_t *)t60) + 352));
                        uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t60) + 352) + 8));
                        uint64_t t63 = gm_l13;
                        if ((uintptr_t)t63 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t63, t62, gm_srcvksed7nkdegg, 161, 16);
                        void * t64 = (void *)(((uint8_t *)t61) + (uintptr_t)t63 * 64);
                        gm_l14 = t64;
                        void * t65 = (void *)((uint8_t *)&F.l4);
                        void * t66 = gm_l14;
                        gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)t66));
                        uint8_t t68 = gm_f_contains_57n7jqd(t65, t67);
                        uint8_t t69 = (uint8_t)!t68;
                        if (t69) {
                            void * t70 = (void *)((uint8_t *)&F.l4);
                            void * t71 = gm_l14;
                            gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)t71));
                            gm_b0_1 t73 = gm_f_put_5c6qgui((void *)NULL, cx, NULL, t70, t72, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t74 = (void *)((uint8_t *)&F.l5);
                                void * t75 = gm_l14;
                                gm_b16_8 t76;
                                GM_ST(void *, (uint8_t *)&t76, (void *)(gm_svubtddeidu1d));
                                GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(1));
                                gm_th2lqbo77pvsc t77;
                                GM_ST(uint8_t, (uint8_t *)&t77 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t77 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t77 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t77), t76);
                                ((uint8_t *)&t77)[16] = 1;
                                gm_t8vuock3jnv59 t78;
                                gm_f_item_json_ml3fbup((void *)&t78, (void *)NULL, cx, NULL, t75, &t77);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t79 = gm_f_push_0pgacsj_4((void *)NULL, cx, NULL, t74, &t78);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 160, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t80 = gm_l12;
            uint64_t t81 = (uint64_t)((uint64_t)t80 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t81;
        }
    }
gm_lb6:;
    gm_l16 = ((uint64_t)0ULL);
    void * t82 = gm_l3;
    uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)t82) + 368) + 8));
    gm_l15 = t83;
    {
        for (;;) {
            uint64_t t84 = gm_l16;
            uint64_t t85 = gm_l15;
            uint8_t t86 = (t84 < t85);
            if (!t86) {
                goto gm_lb11;
            }
            {
                {
                    {
                        uint64_t t87 = gm_l16;
                        gm_l17 = t87;
                        void * t88 = gm_l3;
                        void * t89 = GM_LD(void *, (((uint8_t *)t88) + 368));
                        uint64_t t90 = GM_LD(uint64_t, ((((uint8_t *)t88) + 368) + 8));
                        uint64_t t91 = gm_l17;
                        if ((uintptr_t)t91 >= (uintptr_t)(t90)) gm_trap_index((uintptr_t)t91, t90, gm_srcvksed7nkdegg, 168, 16);
                        void * t92 = (void *)(((uint8_t *)t89) + (uintptr_t)t91 * 64);
                        gm_l18 = t92;
                        void * t93 = (void *)((uint8_t *)&F.l4);
                        void * t94 = gm_l18;
                        gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)t94));
                        uint8_t t96 = gm_f_contains_57n7jqd(t93, t95);
                        uint8_t t97 = (uint8_t)!t96;
                        if (t97) {
                            void * t98 = (void *)((uint8_t *)&F.l4);
                            void * t99 = gm_l18;
                            gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)t99));
                            gm_b0_1 t101 = gm_f_put_5c6qgui((void *)NULL, cx, NULL, t98, t100, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t102 = (void *)((uint8_t *)&F.l5);
                                void * t103 = gm_l18;
                                gm_b16_8 t104;
                                GM_ST(void *, (uint8_t *)&t104, (void *)(gm_s2dssfe3261t2));
                                GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(1));
                                gm_th2lqbo77pvsc t105;
                                GM_ST(uint8_t, (uint8_t *)&t105 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t105 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t105 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t105), t104);
                                ((uint8_t *)&t105)[16] = 1;
                                gm_t8vuock3jnv59 t106;
                                gm_f_item_json_ml3fbup((void *)&t106, (void *)NULL, cx, NULL, t103, &t105);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t107 = gm_f_push_0pgacsj_4((void *)NULL, cx, NULL, t102, &t106);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 167, 5);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t108 = gm_l16;
            uint64_t t109 = (uint64_t)((uint64_t)t108 + (uint64_t)((uint64_t)1ULL));
            gm_l16 = t109;
        }
    }
gm_lb11:;
    {
        memmove(gm_out, ((uint8_t *)&F.l5), 40);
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
extern __attribute__((aligned(4))) uint32_t gm_f_offset_at_73sli4j(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
inline __attribute__((aligned(4))) void gm_f_references_pd7nt1t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint8_t a3) {
    struct gm_fr_references_pd7nt1t F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* file */
    uint32_t gm_l2; /* off */
    uint8_t gm_l3; /* include_declaration */
    gm_tl874t2atnlh3 gm_l4; /* def */
    gm_t8vuock3jnv59 gm_l7; /* l */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_tl874t2atnlh3 gm_l10; /* s */
    gm_t8vuock3jnv59 gm_l11; /* l */
    GM_STACK_CHECK(&F, 547u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_toceffb697p0u gm_l12;
    gm_t3ph3kbiqt1ah gm_l13;
    gm_t3ph3kbiqt1ah gm_l14;
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    void * t15 = (void *)(((uint8_t *)t14) + 120);
    uint32_t t16 = gm_l1;
    uint32_t t17 = gm_l2;
    gm_toceffb697p0u t18 = gm_f_definition_at_9jj9uuu(t15, t16, t17);
    gm_l12 = t18;
    uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l12))[12] != 0);
    if (t19) {
        gm_tl874t2atnlh3 t20 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l12));
        gm_l4 = t20;
    } else {
        gm_b16_8 t21 = gm_f_empty_slice_dheabhi_4();
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
        gm_f_array_k32ana3((void *)&(*(gm_t8vuock3jnv59 *)gm_out), (void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    {
        void * t23 = gm_l0;
        void * t24 = GM_LD(void *, ((uint8_t *)t23));
        void * t25 = (void *)(((uint8_t *)t24) + 120);
        gm_tl874t2atnlh3 t26 = gm_l4;
        gm_f_uses_of_nalefva((void *)&F.l5, (void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t27;
        gm_f_list_0202sdh_4((void *)&t27, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t27;
    }
    {
        {
            uint8_t t28 = gm_l3;
            if (!t28) {
                goto gm_lb2;
            }
            uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
            uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
            uint8_t t31 = (t29 > t30);
            if (!t31) {
                goto gm_lb2;
            }
            {
                {
                    {
                        void * t32 = gm_l0;
                        gm_tl874t2atnlh3 t33 = gm_l4;
                        gm_f_location_i7gnofg((void *)&gm_l13, (void *)NULL, cx, NULL, t32, t33);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l13))[24] != 0);
                    if (!t34) {
                        goto gm_lb4;
                    }
                    {
                        memmove(((uint8_t *)&gm_l7), ((uint8_t *)&gm_l13), 24);
                    }
                    {
                        void * t35 = (void *)((uint8_t *)&F.l6);
                        gm_b0_1 t36 = gm_f_push_0pgacsj_4((void *)NULL, cx, NULL, t35, &(*(gm_t8vuock3jnv59 *)((uint8_t *)&gm_l7)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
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
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    gm_l8 = t37;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t38 = gm_l9;
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb5;
            }
            {
                void * t41 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t43 = gm_l9;
                {
                    {
                        gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t41) + (uintptr_t)t43 * 12));
                        gm_l10 = t44;
                        {
                            {
                                {
                                    void * t45 = gm_l0;
                                    gm_tl874t2atnlh3 t46 = gm_l10;
                                    gm_f_location_i7gnofg((void *)&gm_l14, (void *)NULL, cx, NULL, t45, t46);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l14))[24] != 0);
                                if (!t47) {
                                    goto gm_lb11;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l11), ((uint8_t *)&gm_l14), 24);
                                }
                                {
                                    void * t48 = (void *)((uint8_t *)&F.l6);
                                    gm_b0_1 t49 = gm_f_push_0pgacsj_4((void *)NULL, cx, NULL, t48, &(*(gm_t8vuock3jnv59 *)((uint8_t *)&gm_l11)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb10;
                            }
gm_lb11:;
                        }
gm_lb10:;
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 69, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t50 = gm_l9;
            uint64_t t51 = (uint64_t)((uint64_t)t50 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t51;
        }
    }
gm_lb5:;
    {
        gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
        gm_f_array_k32ana3((void *)&(*(gm_t8vuock3jnv59 *)gm_out), (void *)NULL, cx, NULL, t53);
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
__attribute__((aligned(4))) void gm_f_signature_help_16c2a8f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_signature_help_16c2a8f F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* file */
    uint32_t gm_l2; /* off */
    gm_b16_8 gm_l3; /* t */
    uint64_t gm_l5; /* active */
    gm_b16_8 gm_l7; /* code */
    gm_b16_8 gm_l10; /* name */
    uint64_t gm_l11; /* s */
    uint64_t gm_l12; /* before_end */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_b16_8 gm_l16; /* p */
    gm_b16_8 gm_l17; /* n */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    gm_b16_8 gm_l21; /* first */
    uint64_t gm_l22; /* k */
    gm_b16_8 gm_l23; /* label */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    gm_b16_8 gm_l27; /* p */
    gm_b16_8 gm_l30; /* d */
    gm_tq47bkpmd2b9a gm_l33; /* <temporary array> */
    GM_STACK_CHECK(&F, 2875u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9nnki79sf2e1 gm_l34;
    gm_teijtv56moffm gm_l35;
    gm_tec7dnv8fjfj8 gm_l36;
    uint64_t gm_l37;
    gm_tf5srh4mp4b3i gm_l38;
    uint8_t gm_l39;
    uint8_t gm_l40;
    uint8_t gm_l41;
    gm_tf5srh4mp4b3i gm_l42;
    {
        void * t31 = gm_l0;
        void * t32 = GM_LD(void *, ((uint8_t *)t31));
        uint32_t t33 = gm_l1;
        gm_b16_8 t34 = gm_f_source_text_7ru912k(t32, t33);
        gm_l3 = t34;
        gm_b16_8 t35 = gm_l3;
        uint32_t t36 = gm_l2;
        uint64_t t37 = (uint64_t)t36;
        gm_f_call_context_r6lbirq((void *)&gm_l34, (void *)NULL, cx, NULL, t35, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l34))[40] != 0);
        if (t38) {
            memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l34), 40);
        } else {
            memmove(gm_out, ((uint8_t *)gm_cro0h2panct), 24);
            goto gm_fdone;
        }
        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
        gm_l5 = t39;
        void * t40 = gm_l0;
        void * t41 = GM_LD(void *, ((uint8_t *)t40));
        void * t42 = (void *)(((uint8_t *)t41) + 120);
        uint32_t t43 = gm_l1;
        uint64_t t44 = GM_LD(uint64_t, ((uint8_t *)&F.l4));
        uint64_t x47 = t44;
        uint64_t r45 = (uint64_t)(x47 - ((uint64_t)1ULL)); bool o46 = r45 > x47;
        if (o46) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 338, 37);
        uint64_t t48 = r45;
        if (!((uint64_t)(t48) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvksed7nkdegg, 338, 36);
        uint32_t t49 = (uint32_t)t48;
        gm_f_hover_at_19okc4g((void *)&gm_l35, t42, t43, t49);
        uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l35))[56] != 0);
        if (t50) {
            memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l35), 56);
        } else {
            memmove(gm_out, ((uint8_t *)gm_cro0h2panct), 24);
            goto gm_fdone;
        }
        gm_b16_8 t51 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 16));
        gm_l7 = t51;
        gm_b16_8 t52 = gm_l7;
        gm_f_split_signature_3r31d7h((void *)&gm_l36, (void *)NULL, cx, NULL, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l36))[56] != 0);
        if (t53) {
            memmove(((uint8_t *)&F.l8), ((uint8_t *)&gm_l36), 56);
        } else {
            memmove(gm_out, ((uint8_t *)gm_cro0h2panct), 24);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&F.l9), ((uint8_t *)&F.l8), 40);
        gm_b16_8 t54;
        GM_ST(void *, (uint8_t *)&t54, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(0));
        gm_l10 = t54;
        gm_b16_8 t55 = gm_l7;
        gm_b16_8 t56;
        GM_ST(void *, (uint8_t *)&t56, (void *)(gm_s2urait735ofq));
        GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(4));
        uint8_t t57 = gm_f_contains_gkki4kq(t55, t56);
        if (t57) {
            void * t58 = GM_LD(void *, ((uint8_t *)&gm_l7));
            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            gm_b16_8 t60 = gm_l7;
            gm_b16_8 t61;
            GM_ST(void *, (uint8_t *)&t61, (void *)(gm_s1b629p19p3qq));
            GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(3));
            gm_tf5srh4mp4b3i t62 = gm_f_find_nab29co(t60, t61);
            gm_l38 = t62;
            uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l38))[8] != 0);
            if (t63) {
                uint64_t t64 = GM_LD(uint64_t, ((uint8_t *)&gm_l38));
                gm_l37 = t64;
            } else {
                gm_l37 = ((uint64_t)0ULL);
            }
            uint64_t t65 = gm_l37;
            uint64_t t66 = (uintptr_t)((uint64_t)0ULL);
            uint64_t t67 = (uintptr_t)t65;
            if (t66 > t67 || t67 > (uintptr_t)t59) gm_trap_slice(t66, t67, t59, gm_srcvksed7nkdegg, 344, 16);
            uint64_t t68 = ((uintptr_t)t65) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t69;
            GM_ST(void *, (uint8_t *)&t69, (void *)(((uint8_t *)t58 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(t68));
            gm_l10 = t69;
        } else {
            uint64_t t70 = GM_LD(uint64_t, ((uint8_t *)&F.l4));
            gm_l11 = t70;
            {
                for (;;) {
                    uint64_t t71 = gm_l11;
                    uint8_t t72 = (t71 > ((uint64_t)0ULL));
                    if (!t72) {
                        goto gm_lb1;
                    }
                    void * t73 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t75 = gm_l11;
                    uint64_t x78 = t75;
                    uint64_t r76 = (uint64_t)(x78 - ((uint64_t)1ULL)); bool o77 = r76 > x78;
                    if (o77) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 348, 28);
                    uint64_t t79 = r76;
                    if ((uintptr_t)t79 >= (uintptr_t)(t74)) gm_trap_index((uintptr_t)t79, t74, gm_srcvksed7nkdegg, 348, 26);
                    uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)t73) + (uintptr_t)t79 * 1));
                    uint8_t t81 = (t80 >= ((uint8_t)128ULL));
                    if (t81) {
                        gm_l39 = ((uint8_t)1);
                    } else {
                        void * t82 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t84 = gm_l11;
                        uint64_t x87 = t84;
                        uint64_t r85 = (uint64_t)(x87 - ((uint64_t)1ULL)); bool o86 = r85 > x87;
                        if (o86) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 348, 69);
                        uint64_t t88 = r85;
                        if ((uintptr_t)t88 >= (uintptr_t)(t83)) gm_trap_index((uintptr_t)t88, t83, gm_srcvksed7nkdegg, 348, 67);
                        uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)t82) + (uintptr_t)t88 * 1));
                        uint8_t t90 = gm_f_is_ident_cont_317fpdb(t89);
                        gm_l39 = t90;
                    }
                    uint8_t t91 = gm_l39;
                    if (!t91) {
                        goto gm_lb1;
                    }
                    {
                        uint64_t t92 = gm_l11;
                        uint64_t x95 = t92;
                        uint64_t r93 = (uint64_t)(x95 - ((uint64_t)1ULL)); bool o94 = r93 > x95;
                        if (o94) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 348, 80);
                        uint64_t t96 = r93;
                        gm_l11 = t96;
                    }
gm_lb3:;
                }
            }
gm_lb1:;
            void * t97 = GM_LD(void *, ((uint8_t *)&gm_l3));
            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint64_t t99 = gm_l11;
            uint64_t t100 = GM_LD(uint64_t, ((uint8_t *)&F.l4));
            uint64_t t101 = (uintptr_t)t99;
            uint64_t t102 = (uintptr_t)t100;
            if (t101 > t102 || t102 > (uintptr_t)t98) gm_trap_slice(t101, t102, t98, gm_srcvksed7nkdegg, 349, 16);
            uint64_t t103 = ((uintptr_t)t100) - (uintptr_t)t99;
            gm_b16_8 t104;
            GM_ST(void *, (uint8_t *)&t104, (void *)(((uint8_t *)t97 + (uintptr_t)t99 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(t103));
            gm_l10 = t104;
        }
    }
    {
        uint64_t t105 = GM_LD(uint64_t, ((uint8_t *)&F.l4));
        gm_l12 = t105;
        {
            for (;;) {
                uint64_t t106 = gm_l12;
                uint8_t t107 = (t106 > ((uint64_t)0ULL));
                if (!t107) {
                    goto gm_lb4;
                }
                void * t108 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t110 = gm_l12;
                uint64_t x113 = t110;
                uint64_t r111 = (uint64_t)(x113 - ((uint64_t)1ULL)); bool o112 = r111 > x113;
                if (o112) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 353, 33);
                uint64_t t114 = r111;
                if ((uintptr_t)t114 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t114, t109, gm_srcvksed7nkdegg, 353, 31);
                uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)t108) + (uintptr_t)t114 * 1));
                uint8_t t116 = (t115 >= ((uint8_t)128ULL));
                if (t116) {
                    gm_l40 = ((uint8_t)1);
                } else {
                    void * t117 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t119 = gm_l12;
                    uint64_t x122 = t119;
                    uint64_t r120 = (uint64_t)(x122 - ((uint64_t)1ULL)); bool o121 = r120 > x122;
                    if (o121) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 353, 83);
                    uint64_t t123 = r120;
                    if ((uintptr_t)t123 >= (uintptr_t)(t118)) gm_trap_index((uintptr_t)t123, t118, gm_srcvksed7nkdegg, 353, 81);
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)t117) + (uintptr_t)t123 * 1));
                    uint8_t t125 = gm_f_is_ident_cont_317fpdb(t124);
                    gm_l40 = t125;
                }
                uint8_t t126 = gm_l40;
                if (!t126) {
                    goto gm_lb4;
                }
                {
                    uint64_t t127 = gm_l12;
                    uint64_t x130 = t127;
                    uint64_t r128 = (uint64_t)(x130 - ((uint64_t)1ULL)); bool o129 = r128 > x130;
                    if (o129) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 353, 103);
                    uint64_t t131 = r128;
                    gm_l12 = t131;
                }
gm_lb6:;
            }
        }
gm_lb4:;
        {
            {
                uint64_t t132 = gm_l12;
                uint8_t t133 = (t132 > ((uint64_t)0ULL));
                if (!t133) {
                    goto gm_lb8;
                }
                void * t134 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t136 = gm_l12;
                uint64_t x139 = t136;
                uint64_t r137 = (uint64_t)(x139 - ((uint64_t)1ULL)); bool o138 = r137 > x139;
                if (o138) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 354, 29);
                uint64_t t140 = r137;
                if ((uintptr_t)t140 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t140, t135, gm_srcvksed7nkdegg, 354, 27);
                uint8_t t141 = GM_LD(uint8_t, (((uint8_t *)t134) + (uintptr_t)t140 * 1));
                uint8_t t142 = ((t141 == ((uint8_t)46ULL)));
                if (!t142) {
                    goto gm_lb8;
                }
                {
                    gm_trqfvmjtt4sij t143;
                    gm_f_list_epvducg((void *)&t143, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l13 = t143;
                }
                gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                gm_l14 = t144;
                gm_l15 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t145 = gm_l15;
                        uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint8_t t147 = (t145 < t146);
                        if (!t147) {
                            goto gm_lb9;
                        }
                        {
                            void * t148 = GM_LD(void *, ((uint8_t *)&gm_l14));
                            uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                            uint64_t t150 = gm_l15;
                            {
                                {
                                    gm_b16_8 t151 = GM_LD(gm_b16_8, (((uint8_t *)t148) + (uintptr_t)t150 * 16));
                                    gm_l16 = t151;
                                    gm_b16_8 t152 = gm_l16;
                                    gm_b16_8 t153;
                                    GM_ST(void *, (uint8_t *)&t153, (void *)(gm_s7b8bvi5kqaqt));
                                    GM_ST(uintptr_t, (uint8_t *)&t153 + 8, (uintptr_t)(6));
                                    uint8_t t154 = gm_f_ends_with_biriu5l(t152, t153);
                                    if (t154) {
                                        gm_l41 = ((uint8_t)1);
                                    } else {
                                        gm_b16_8 t155 = gm_l16;
                                        gm_b16_8 t156;
                                        GM_ST(void *, (uint8_t *)&t156, (void *)(gm_s677r76pa1oks));
                                        GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(6));
                                        uint8_t t157 = gm_f_starts_with_6vvt01e(t155, t156);
                                        gm_l41 = t157;
                                    }
                                    uint8_t t158 = gm_l41;
                                    uint8_t t159 = (uint8_t)!t158;
                                    if (t159) {
                                        void * t160 = (void *)((uint8_t *)&F.l13);
                                        gm_b16_8 t161 = gm_l16;
                                        gm_b0_1 t162 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t160, t161);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb12;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 356, 9);
                            }
gm_lb12:;
                        }
gm_lb11:;
                        uint64_t t163 = gm_l15;
                        uint64_t t164 = (uint64_t)((uint64_t)t163 + (uint64_t)((uint64_t)1ULL));
                        gm_l15 = t164;
                    }
                }
gm_lb9:;
                {
                    memmove(((uint8_t *)&F.l9), ((uint8_t *)&F.l13), 40);
                }
                uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                uint8_t t166 = (t165 > ((uint64_t)0ULL));
                if (t166) {
                    void * t167 = (void *)((uint8_t *)&F.l9);
                    gm_b16_8 t168 = gm_f_remove_qvip58u(t167, ((uint64_t)0ULL));
                }
                goto gm_lb7;
            }
gm_lb8:;
        }
gm_lb7:;
    }
    {
        {
            {
                uint8_t t169 = (uint8_t)(((((uint8_t *)&F.l4) + 16))[16] != 0);
                if (!t169) {
                    goto gm_lb15;
                }
                gm_b16_8 t170 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 16));
                gm_l17 = t170;
                gm_l19 = ((uint64_t)0ULL);
                uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                gm_l18 = t171;
                {
                    for (;;) {
                        uint64_t t172 = gm_l19;
                        uint64_t t173 = gm_l18;
                        uint8_t t174 = (t172 < t173);
                        if (!t174) {
                            goto gm_lb16;
                        }
                        {
                            {
                                {
                                    uint64_t t175 = gm_l19;
                                    gm_l20 = t175;
                                    void * t176 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t177 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    uint64_t t178 = gm_l20;
                                    if ((uintptr_t)t178 >= (uintptr_t)(t177)) gm_trap_index((uintptr_t)t178, t177, gm_srcvksed7nkdegg, 364, 22);
                                    gm_b16_8 t179 = GM_LD(gm_b16_8, (((uint8_t *)t176) + (uintptr_t)t178 * 16));
                                    gm_l21 = t179;
                                    {
                                        {
                                            gm_b16_8 t180 = gm_l21;
                                            gm_tf5srh4mp4b3i t181 = gm_f_index_of_hdeg351(t180, ((uint8_t)58ULL));
                                            gm_l42 = t181;
                                            uint8_t t182 = (uint8_t)((((uint8_t *)&gm_l42))[8] != 0);
                                            if (!t182) {
                                                goto gm_lb22;
                                            }
                                            uint64_t t183 = GM_LD(uint64_t, ((uint8_t *)&gm_l42));
                                            gm_l22 = t183;
                                            void * t184 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                            uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                            uint64_t t186 = gm_l22;
                                            uint64_t t187 = (uintptr_t)((uint64_t)0ULL);
                                            uint64_t t188 = (uintptr_t)t186;
                                            if (t187 > t188 || t188 > (uintptr_t)t185) gm_trap_slice(t187, t188, t185, gm_srcvksed7nkdegg, 365, 51);
                                            uint64_t t189 = ((uintptr_t)t186) - (uintptr_t)((uint64_t)0ULL);
                                            gm_b16_8 t190;
                                            GM_ST(void *, (uint8_t *)&t190, (void *)(((uint8_t *)t184 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                            GM_ST(uintptr_t, (uint8_t *)&t190 + 8, (uintptr_t)(t189));
                                            gm_l21 = t190;
                                            goto gm_lb21;
                                        }
gm_lb22:;
                                    }
gm_lb21:;
                                    gm_b16_8 t191 = gm_l21;
                                    gm_b16_8 t192 = gm_f_trim_fdrfe6i(t191);
                                    gm_b16_8 t193 = gm_l17;
                                    uint8_t t194 = (gm_eq0iqiubfm7e(((uint8_t *)&t192), ((uint8_t *)&t193)));
                                    if (t194) {
                                        uint64_t t195 = gm_l20;
                                        gm_l5 = t195;
                                        goto gm_lb16;
                                    }
                                    goto gm_lb19;
                                }
gm_lb20:;
                                gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 363, 9);
                            }
gm_lb19:;
                        }
gm_lb18:;
                        uint64_t t196 = gm_l19;
                        uint64_t t197 = (uint64_t)((uint64_t)t196 + (uint64_t)((uint64_t)1ULL));
                        gm_l19 = t197;
                    }
                }
gm_lb16:;
                goto gm_lb14;
            }
gm_lb15:;
        }
gm_lb14:;
        gm_b16_8 t198 = gm_l10;
        gm_b16_8 t199 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&t199));
        gm_b16_8 t201;
        GM_ST(void *, (uint8_t *)&t201, (void *)(gm_sg5gdnrith2i6));
        GM_ST(uintptr_t, (uint8_t *)&t201 + 8, (uintptr_t)(2));
        gm_b16_8 t202 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t200, t201);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t203 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 40));
        gm_tfeab279c16rr t204;
        GM_ST(gm_b16_8, ((uint8_t *)&t204 + 0), t198);
        GM_ST(gm_b16_8, ((uint8_t *)&t204 + 16), t202);
        GM_ST(gm_b16_8, ((uint8_t *)&t204 + 32), t203);
        gm_b16_8 t205 = gm_f_format_9ug250p((void *)NULL, cx, NULL, &t204);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l23 = t205;
    }
    {
        gm_trqfvmjtt4sij t206;
        gm_f_list_0202sdh_4((void *)&t206, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l24 = t206;
        gm_b16_8 t207 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_l25 = t207;
        gm_l26 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t208 = gm_l26;
                uint64_t t209 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                uint8_t t210 = (t208 < t209);
                if (!t210) {
                    goto gm_lb23;
                }
                {
                    void * t211 = GM_LD(void *, ((uint8_t *)&gm_l25));
                    uint64_t t212 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    uint64_t t213 = gm_l26;
                    {
                        {
                            gm_b16_8 t214 = GM_LD(gm_b16_8, (((uint8_t *)t211) + (uintptr_t)t213 * 16));
                            gm_l27 = t214;
                            {
                                gm_tin97tt4ud0s1 t215;
                                gm_f_obj_aoa7fl7((void *)&t215, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l28 = t215;
                            }
                            {
                                void * t216 = (void *)((uint8_t *)&F.l28);
                                gm_b16_8 t217;
                                GM_ST(void *, (uint8_t *)&t217, (void *)(gm_su137hja0ebcd));
                                GM_ST(uintptr_t, (uint8_t *)&t217 + 8, (uintptr_t)(5));
                                gm_b16_8 t218 = gm_l27;
                                gm_t8vuock3jnv59 t219;
                                gm_f_text_ls49dp6((void *)&t219, t218);
                                gm_b0_1 t220 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t216, t217, &t219);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t221 = (void *)((uint8_t *)&F.l24);
                                void * t222 = (void *)((uint8_t *)&F.l28);
                                gm_t8vuock3jnv59 t223;
                                gm_f_value_pkuqal3((void *)&t223, t222);
                                gm_b0_1 t224 = gm_f_push_0pgacsj_4((void *)NULL, cx, NULL, t221, &t223);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb26;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 374, 5);
                    }
gm_lb26:;
                }
gm_lb25:;
                uint64_t t225 = gm_l26;
                uint64_t t226 = (uint64_t)((uint64_t)t225 + (uint64_t)((uint64_t)1ULL));
                gm_l26 = t226;
            }
        }
gm_lb23:;
        gm_tin97tt4ud0s1 t227;
        gm_f_obj_aoa7fl7((void *)&t227, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l29 = t227;
        void * t228 = (void *)((uint8_t *)&F.l29);
        gm_b16_8 t229;
        GM_ST(void *, (uint8_t *)&t229, (void *)(gm_su137hja0ebcd));
        GM_ST(uintptr_t, (uint8_t *)&t229 + 8, (uintptr_t)(5));
        gm_b16_8 t230 = gm_l23;
        gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)&t230));
        gm_t8vuock3jnv59 t232;
        gm_f_text_ls49dp6((void *)&t232, t231);
        gm_b0_1 t233 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t228, t229, &t232);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t234 = (void *)((uint8_t *)&F.l29);
        gm_b16_8 t235;
        GM_ST(void *, (uint8_t *)&t235, (void *)(gm_sd6a57g2jmtks));
        GM_ST(uintptr_t, (uint8_t *)&t235 + 8, (uintptr_t)(10));
        gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
        gm_b16_8 t237 = GM_LD(gm_b16_8, ((uint8_t *)&t236));
        gm_t8vuock3jnv59 t238;
        gm_f_array_k32ana3((void *)&t238, (void *)NULL, cx, NULL, t237);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t239 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t234, t235, &t238);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t240 = (uint8_t)((((((uint8_t *)&F.l6) + 16) + 16))[16] != 0);
                if (!t240) {
                    goto gm_lb29;
                }
                gm_b16_8 t241 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l6) + 16) + 16));
                gm_l30 = t241;
                {
                    gm_tin97tt4ud0s1 t242;
                    gm_f_obj_aoa7fl7((void *)&t242, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l31 = t242;
                }
                {
                    void * t243 = (void *)((uint8_t *)&F.l31);
                    gm_b16_8 t244;
                    GM_ST(void *, (uint8_t *)&t244, (void *)(gm_s7j2u3ofu66j8));
                    GM_ST(uintptr_t, (uint8_t *)&t244 + 8, (uintptr_t)(4));
                    gm_b16_8 t245;
                    GM_ST(void *, (uint8_t *)&t245, (void *)(gm_sm06nsg0msdgd));
                    GM_ST(uintptr_t, (uint8_t *)&t245 + 8, (uintptr_t)(8));
                    gm_t8vuock3jnv59 t246;
                    gm_f_text_ls49dp6((void *)&t246, t245);
                    gm_b0_1 t247 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t243, t244, &t246);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t248 = (void *)((uint8_t *)&F.l31);
                    gm_b16_8 t249;
                    GM_ST(void *, (uint8_t *)&t249, (void *)(gm_s5qkai093c1q0));
                    GM_ST(uintptr_t, (uint8_t *)&t249 + 8, (uintptr_t)(5));
                    gm_b16_8 t250 = gm_l30;
                    gm_b16_8 t251 = gm_f_dupe_g9iqpvn((void *)NULL, cx, NULL, t250, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kfdtaoae0ak)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t252 = GM_LD(gm_b16_8, ((uint8_t *)&t251));
                    gm_t8vuock3jnv59 t253;
                    gm_f_text_ls49dp6((void *)&t253, t252);
                    gm_b0_1 t254 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t248, t249, &t253);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t255 = (void *)((uint8_t *)&F.l29);
                    gm_b16_8 t256;
                    GM_ST(void *, (uint8_t *)&t256, (void *)(gm_s7unnudd0kkri));
                    GM_ST(uintptr_t, (uint8_t *)&t256 + 8, (uintptr_t)(13));
                    void * t257 = (void *)((uint8_t *)&F.l31);
                    gm_t8vuock3jnv59 t258;
                    gm_f_value_pkuqal3((void *)&t258, t257);
                    gm_b0_1 t259 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t255, t256, &t258);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb28;
            }
gm_lb29:;
        }
gm_lb28:;
    }
    {
        gm_tin97tt4ud0s1 t260;
        gm_f_obj_aoa7fl7((void *)&t260, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l32 = t260;
        void * t261 = (void *)((uint8_t *)&F.l32);
        gm_b16_8 t262;
        GM_ST(void *, (uint8_t *)&t262, (void *)(gm_s22mk3qhbqci2));
        GM_ST(uintptr_t, (uint8_t *)&t262 + 8, (uintptr_t)(10));
        void * t263 = (void *)((uint8_t *)&F.l29);
        gm_t8vuock3jnv59 t264;
        gm_f_value_pkuqal3((void *)&t264, t263);
        gm_tq47bkpmd2b9a t265;
        GM_ST(gm_t8vuock3jnv59, ((uint8_t *)&t265 + 0), t264);
        gm_l33 = t265;
        void * t266 = (void *)((uint8_t *)&gm_l33);
        uint64_t t267 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t268;
        GM_ST(void *, (uint8_t *)&t268, (void *)(((uint8_t *)t266 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t268 + 8, (uintptr_t)(t267));
        gm_t8vuock3jnv59 t269;
        gm_f_array_k32ana3((void *)&t269, (void *)NULL, cx, NULL, t268);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t270 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t261, t262, &t269);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t271 = (void *)((uint8_t *)&F.l32);
        gm_b16_8 t272;
        GM_ST(void *, (uint8_t *)&t272, (void *)(gm_si1j2hanh22ll));
        GM_ST(uintptr_t, (uint8_t *)&t272 + 8, (uintptr_t)(15));
        gm_t8vuock3jnv59 t273;
        gm_f_int_95caidg((void *)&t273, (void *)NULL, cx, NULL, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t274 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t271, t272, &t273);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t275 = (void *)((uint8_t *)&F.l32);
        gm_b16_8 t276;
        GM_ST(void *, (uint8_t *)&t276, (void *)(gm_schvua5hkahp9));
        GM_ST(uintptr_t, (uint8_t *)&t276 + 8, (uintptr_t)(15));
        uint64_t t277 = gm_l5;
        if (!((uint64_t)(t277) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcvksed7nkdegg, 391, 34);
        int64_t t278 = (int64_t)t277;
        gm_t8vuock3jnv59 t279;
        gm_f_int_95caidg((void *)&t279, (void *)NULL, cx, NULL, t278);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t280 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t275, t276, &t279);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t281 = (void *)((uint8_t *)&F.l32);
        gm_f_value_pkuqal3((void *)&(*(gm_t8vuock3jnv59 *)gm_out), t281);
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
__attribute__((aligned(4))) void gm_f_split_signature_3r31d7h(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_split_signature_3r31d7h F;
    gm_b16_8 gm_l0; /* sig */
    uint64_t gm_l1; /* at */
    uint64_t gm_l2; /* start */
    int64_t gm_l3; /* depth */
    uint64_t gm_l4; /* cur_start */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint8_t gm_l9; /* c */
    gm_b16_8 gm_l10; /* last */
    GM_STACK_CHECK(&F, 781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_b16_8 t9 = gm_l0;
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sum9vj65rg4jb));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(3));
    gm_tf5srh4mp4b3i t11 = gm_f_find_nab29co(t9, t10);
    gm_l11 = t11;
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
    if (t12) {
        uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
        gm_l1 = t13;
    } else {
        memset(&(*(gm_tec7dnv8fjfj8 *)gm_out), 0, sizeof (*(gm_tec7dnv8fjfj8 *)gm_out));
        goto gm_fdone;
    }
    uint64_t t14 = gm_l1;
    uint64_t r15; bool o16 = __builtin_add_overflow(t14, ((uint64_t)3ULL), &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srcvksed7nkdegg, 309, 14);
    uint64_t t17 = r15;
    gm_l2 = t17;
    gm_l3 = ((int64_t)0LL);
    uint64_t t18 = gm_l2;
    gm_l4 = t18;
    {
        gm_trqfvmjtt4sij t19;
        gm_f_list_epvducg((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t19;
    }
    uint64_t t20 = gm_l2;
    gm_l7 = t20;
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l6 = t21;
    {
        for (;;) {
            uint64_t t22 = gm_l7;
            uint64_t t23 = gm_l6;
            uint8_t t24 = (t22 < t23);
            if (!t24) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t25 = gm_l7;
                        gm_l8 = t25;
                        void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t28 = gm_l8;
                        uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)t28 * 1));
                        gm_l9 = t29;
                        uint8_t t30 = gm_l9;
                        uint8_t t31 = ((t30 == ((uint8_t)40ULL)));
                        if (t31) {
                            gm_l13 = ((uint8_t)1);
                        } else {
                            uint8_t t32 = gm_l9;
                            uint8_t t33 = ((t32 == ((uint8_t)91ULL)));
                            gm_l13 = t33;
                        }
                        uint8_t t34 = gm_l13;
                        if (t34) {
                            gm_l12 = ((uint8_t)1);
                        } else {
                            uint8_t t35 = gm_l9;
                            uint8_t t36 = ((t35 == ((uint8_t)123ULL)));
                            gm_l12 = t36;
                        }
                        uint8_t t37 = gm_l12;
                        if (t37) {
                            int64_t t38 = gm_l3;
                            int64_t r39; bool o40 = __builtin_add_overflow(t38, ((int64_t)1LL), &r39);
                            if (o40) gm_trap("integer overflow in `+`", gm_srcvksed7nkdegg, 316, 13);
                            int64_t t41 = r39;
                            gm_l3 = t41;
                        } else {
                            uint8_t t42 = gm_l9;
                            uint8_t t43 = ((t42 == ((uint8_t)41ULL)));
                            if (t43) {
                                gm_l15 = ((uint8_t)1);
                            } else {
                                uint8_t t44 = gm_l9;
                                uint8_t t45 = ((t44 == ((uint8_t)93ULL)));
                                gm_l15 = t45;
                            }
                            uint8_t t46 = gm_l15;
                            if (t46) {
                                gm_l14 = ((uint8_t)1);
                            } else {
                                uint8_t t47 = gm_l9;
                                uint8_t t48 = ((t47 == ((uint8_t)125ULL)));
                                gm_l14 = t48;
                            }
                            uint8_t t49 = gm_l14;
                            if (t49) {
                                int64_t t50 = gm_l3;
                                uint8_t t51 = ((t50 == ((int64_t)0LL)));
                                if (t51) {
                                    void * t52 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t54 = gm_l4;
                                    uint64_t t55 = gm_l8;
                                    uint64_t t56 = (uintptr_t)t54;
                                    uint64_t t57 = (uintptr_t)t55;
                                    if (t56 > t57 || t57 > (uintptr_t)t53) gm_trap_slice(t56, t57, t53, gm_srcvksed7nkdegg, 319, 34);
                                    uint64_t t58 = ((uintptr_t)t55) - (uintptr_t)t54;
                                    gm_b16_8 t59;
                                    GM_ST(void *, (uint8_t *)&t59, (void *)(((uint8_t *)t52 + (uintptr_t)t54 * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(t58));
                                    gm_b16_8 t60 = gm_f_trim_fdrfe6i(t59);
                                    gm_l10 = t60;
                                    uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                    uint8_t t62 = (t61 > ((uint64_t)0ULL));
                                    if (t62) {
                                        void * t63 = (void *)((uint8_t *)&F.l5);
                                        gm_b16_8 t64 = gm_l10;
                                        gm_b0_1 t65 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t63, t64);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    {
                                        void * t66 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                        uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                        uint64_t t68 = gm_l8;
                                        uint64_t r69; bool o70 = __builtin_add_overflow(t68, ((uint64_t)1ULL), &r69);
                                        if (o70) gm_trap("integer overflow in `+`", gm_srcvksed7nkdegg, 321, 65);
                                        uint64_t t71 = r69;
                                        uint64_t t72 = (uintptr_t)t71;
                                        uint64_t t73 = (uintptr_t)t67;
                                        if (t72 > t73 || t73 > (uintptr_t)t67) gm_trap_slice(t72, t73, t67, gm_srcvksed7nkdegg, 321, 61);
                                        uint64_t t74 = ((uintptr_t)t67) - (uintptr_t)t71;
                                        gm_b16_8 t75;
                                        GM_ST(void *, (uint8_t *)&t75, (void *)(((uint8_t *)t66 + (uintptr_t)t71 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(t74));
                                        gm_trqfvmjtt4sij t76 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
                                        gm_t6igi6646q59o t77;
                                        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t77 + 0), t76);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t77 + 40), t75);
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tec7dnv8fjfj8 *)gm_out) + 57, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tec7dnv8fjfj8 *)gm_out) + 58, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tec7dnv8fjfj8 *)gm_out) + 60, 0);
                                        GM_ST(gm_t6igi6646q59o, ((uint8_t *)&(*(gm_tec7dnv8fjfj8 *)gm_out)), t77);
                                        ((uint8_t *)&(*(gm_tec7dnv8fjfj8 *)gm_out))[56] = 1;
                                        goto gm_fdone;
                                    }
                                }
                                int64_t t78 = gm_l3;
                                int64_t r79; bool o80 = __builtin_sub_overflow(t78, ((int64_t)1LL), &r79);
                                if (o80) gm_trap("integer overflow in `-`", gm_srcvksed7nkdegg, 323, 13);
                                int64_t t81 = r79;
                                gm_l3 = t81;
                            } else {
                                {
                                    {
                                        uint8_t t82 = gm_l9;
                                        uint8_t t83 = ((t82 == ((uint8_t)44ULL)));
                                        if (!t83) {
                                            goto gm_lb7;
                                        }
                                        int64_t t84 = gm_l3;
                                        uint8_t t85 = ((t84 == ((int64_t)0LL)));
                                        if (!t85) {
                                            goto gm_lb7;
                                        }
                                        void * t86 = (void *)((uint8_t *)&F.l5);
                                        void * t87 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                        uint64_t t89 = gm_l4;
                                        uint64_t t90 = gm_l8;
                                        uint64_t t91 = (uintptr_t)t89;
                                        uint64_t t92 = (uintptr_t)t90;
                                        if (t91 > t92 || t92 > (uintptr_t)t88) gm_trap_slice(t91, t92, t88, gm_srcvksed7nkdegg, 325, 34);
                                        uint64_t t93 = ((uintptr_t)t90) - (uintptr_t)t89;
                                        gm_b16_8 t94;
                                        GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t87 + (uintptr_t)t89 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                                        gm_b16_8 t95 = gm_f_trim_fdrfe6i(t94);
                                        gm_b0_1 t96 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t86, t95);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint64_t t97 = gm_l8;
                                        uint64_t r98; bool o99 = __builtin_add_overflow(t97, ((uint64_t)1ULL), &r98);
                                        if (o99) gm_trap("integer overflow in `+`", gm_srcvksed7nkdegg, 326, 25);
                                        uint64_t t100 = r98;
                                        gm_l4 = t100;
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                }
gm_lb6:;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 313, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t101 = gm_l7;
            uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t102;
        }
    }
gm_lb1:;
    {
        memset(&(*(gm_tec7dnv8fjfj8 *)gm_out), 0, sizeof (*(gm_tec7dnv8fjfj8 *)gm_out));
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
__attribute__((aligned(4))) void gm_f_symbol_json_b065ihj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_symbol_json_b065ihj F;
    void * gm_l0; /* cx */
    void * gm_l1; /* s */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 740u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_0202sdh_4((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    gm_l4 = ((uint64_t)0ULL);
    void * t8 = gm_l1;
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 64) + 8));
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
                        void * t14 = (void *)((uint8_t *)&F.l2);
                        void * t15 = gm_l0;
                        void * t16 = gm_l1;
                        void * t17 = GM_LD(void *, (((uint8_t *)t16) + 64));
                        uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t16) + 64) + 8));
                        uint64_t t19 = gm_l5;
                        if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srcvksed7nkdegg, 111, 65);
                        void * t20 = (void *)(((uint8_t *)t17) + (uintptr_t)t19 * 80);
                        gm_t8vuock3jnv59 t21;
                        gm_f_symbol_json_b065ihj((void *)&t21, (void *)NULL, cx, NULL, t15, t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t22 = gm_f_push_0pgacsj_4((void *)NULL, cx, NULL, t14, &t21);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 111, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t23 = gm_l4;
            uint64_t t24 = (uint64_t)((uint64_t)t23 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t24;
        }
    }
gm_lb1:;
    {
        gm_tin97tt4ud0s1 t25;
        gm_f_obj_aoa7fl7((void *)&t25, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t25;
    }
    {
        void * t26 = (void *)((uint8_t *)&F.l6);
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sius9pki5u4e3));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(4));
        void * t28 = gm_l1;
        gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)t28));
        gm_t8vuock3jnv59 t30;
        gm_f_text_ls49dp6((void *)&t30, t29);
        gm_b0_1 t31 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t26, t27, &t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t32 = (void *)((uint8_t *)&F.l6);
        gm_b16_8 t33;
        GM_ST(void *, (uint8_t *)&t33, (void *)(gm_sb6smklmjl60o));
        GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(6));
        void * t34 = gm_l1;
        gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t34) + 24));
        gm_t8vuock3jnv59 t36;
        gm_f_text_ls49dp6((void *)&t36, t35);
        gm_b0_1 t37 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t32, t33, &t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t38 = (void *)((uint8_t *)&F.l6);
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_s7j2u3ofu66j8));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(4));
        void * t40 = gm_l1;
        gm_t9qkh0rsooc8d t41 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t40) + 16));
        int64_t t42 = gm_f_symbol_kind_g6njvq1(t41);
        gm_t8vuock3jnv59 t43;
        gm_f_int_95caidg((void *)&t43, (void *)NULL, cx, NULL, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t44 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t38, t39, &t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t45 = (void *)((uint8_t *)&F.l6);
        gm_b16_8 t46;
        GM_ST(void *, (uint8_t *)&t46, (void *)(gm_sl4ns6hobicht));
        GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(5));
        void * t47 = gm_l0;
        void * t48 = GM_LD(void *, ((uint8_t *)t47));
        void * t49 = gm_l1;
        gm_tl874t2atnlh3 t50 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t49) + 40));
        void * t51 = gm_l0;
        gm_t9qkh0rsooc8d t52 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t51) + 8));
        gm_t8vuock3jnv59 t53;
        gm_f_range_demc0bt((void *)&t53, (void *)NULL, cx, NULL, t48, t50, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t54 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t45, t46, &t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t55 = (void *)((uint8_t *)&F.l6);
        gm_b16_8 t56;
        GM_ST(void *, (uint8_t *)&t56, (void *)(gm_sttp5u65omp7t));
        GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(14));
        void * t57 = gm_l0;
        void * t58 = GM_LD(void *, ((uint8_t *)t57));
        void * t59 = gm_l1;
        gm_tl874t2atnlh3 t60 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t59) + 52));
        void * t61 = gm_l0;
        gm_t9qkh0rsooc8d t62 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t61) + 8));
        gm_t8vuock3jnv59 t63;
        gm_f_range_demc0bt((void *)&t63, (void *)NULL, cx, NULL, t58, t60, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t64 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t55, t56, &t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t65 = (void *)((uint8_t *)&F.l6);
        gm_b16_8 t66;
        GM_ST(void *, (uint8_t *)&t66, (void *)(gm_srdnkonbfvqdq));
        GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(8));
        gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
        gm_t8vuock3jnv59 t69;
        gm_f_array_k32ana3((void *)&t69, (void *)NULL, cx, NULL, t68);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t70 = gm_f_put_91stqpj((void *)NULL, cx, NULL, t65, t66, &t69);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t71 = (void *)((uint8_t *)&F.l6);
        gm_f_value_pkuqal3((void *)&(*(gm_t8vuock3jnv59 *)gm_out), t71);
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
inline __attribute__((aligned(4))) int64_t gm_f_symbol_kind_g6njvq1(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_symbol_kind_g6njvq1 F;
    gm_t9qkh0rsooc8d gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t gm_l1;
    {
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)0ULL));
            if (!t27) {
                goto gm_lb2;
            }
            gm_l1 = ((int64_t)2LL);
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
                    if (!t29) {
                        goto gm_lb5;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t31 = (uint8_t)(t30 == ((uint8_t)13ULL));
                    if (!t31) {
                        goto gm_lb6;
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                goto gm_lb3;
            }
gm_lb4:;
            gm_l1 = ((int64_t)12LL);
            goto gm_lb1;
        }
gm_lb3:;
        {
            {
                {
                    uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)2ULL));
                    if (!t33) {
                        goto gm_lb9;
                    }
                    goto gm_lb8;
                }
gm_lb9:;
                {
                    uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t35 = (uint8_t)(t34 == ((uint8_t)12ULL));
                    if (!t35) {
                        goto gm_lb10;
                    }
                    goto gm_lb8;
                }
gm_lb10:;
                goto gm_lb7;
            }
gm_lb8:;
            gm_l1 = ((int64_t)6LL);
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)3ULL));
            if (!t37) {
                goto gm_lb11;
            }
            gm_l1 = ((int64_t)23LL);
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)4ULL));
            if (!t39) {
                goto gm_lb12;
            }
            gm_l1 = ((int64_t)10LL);
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)5ULL));
            if (!t41) {
                goto gm_lb13;
            }
            gm_l1 = ((int64_t)11LL);
            goto gm_lb1;
        }
gm_lb13:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)6ULL));
            if (!t43) {
                goto gm_lb14;
            }
            gm_l1 = ((int64_t)19LL);
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)7ULL));
            if (!t45) {
                goto gm_lb15;
            }
            gm_l1 = ((int64_t)14LL);
            goto gm_lb1;
        }
gm_lb15:;
        {
            {
                {
                    uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t47 = (uint8_t)(t46 == ((uint8_t)8ULL));
                    if (!t47) {
                        goto gm_lb18;
                    }
                    goto gm_lb17;
                }
gm_lb18:;
                {
                    uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t49 = (uint8_t)(t48 == ((uint8_t)9ULL));
                    if (!t49) {
                        goto gm_lb19;
                    }
                    goto gm_lb17;
                }
gm_lb19:;
                goto gm_lb16;
            }
gm_lb17:;
            gm_l1 = ((int64_t)13LL);
            goto gm_lb1;
        }
gm_lb16:;
        {
            uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)10ULL));
            if (!t51) {
                goto gm_lb20;
            }
            gm_l1 = ((int64_t)8LL);
            goto gm_lb1;
        }
gm_lb20:;
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)11ULL));
            if (!t53) {
                goto gm_lb21;
            }
            gm_l1 = ((int64_t)22LL);
            goto gm_lb1;
        }
gm_lb21:;
        {
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)14ULL));
            if (!t55) {
                goto gm_lb22;
            }
            gm_l1 = ((int64_t)5LL);
            goto gm_lb1;
        }
gm_lb22:;
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)15ULL));
            if (!t57) {
                goto gm_lb23;
            }
            gm_l1 = ((int64_t)26LL);
            goto gm_lb1;
        }
gm_lb23:;
        {
            uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)16ULL));
            if (!t59) {
                goto gm_lb24;
            }
            gm_l1 = ((int64_t)13LL);
            goto gm_lb1;
        }
gm_lb24:;
        gm_trap("no match arm matched the scrutinee", gm_srcvksed7nkdegg, 75, 42);
    }
gm_lb1:;
    int64_t t60 = gm_l1;
    F.ret = t60;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
