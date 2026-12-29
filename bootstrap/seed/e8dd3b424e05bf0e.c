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
typedef struct gm_cs2rc1d61u3qan { uint64_t f0; uint64_t f1; int32_t f2; _Bool f3; } gm_cs2rc1d61u3qan;
typedef struct gm_csc7lc6jlkqkuq { uint64_t f0; uint64_t f1; } gm_csc7lc6jlkqkuq;
typedef struct gm_cseqep6akjq2jh { uint64_t f0; int32_t f1; } gm_cseqep6akjq2jh;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { uint64_t f0; int32_t f1; uint8_t pe[4]; } gm_t43v1gep754th;
typedef struct { uint32_t a[40]; } gm_t602t587brq3n;
typedef struct { uint64_t f0; uint64_t f1; int32_t f2; uint8_t f3; uint8_t pe[3]; } gm_t88486mk7vrvo;
typedef struct { uint8_t a[1100]; } gm_t91rshbm1iu79;
typedef struct { uint32_t a[37]; } gm_tss0v68n9gqca;
_Static_assert(sizeof(gm_cs2rc1d61u3qan) == 24 && _Alignof(gm_cs2rc1d61u3qan) == 8 && offsetof(gm_cs2rc1d61u3qan, f0) == 0 && offsetof(gm_cs2rc1d61u3qan, f1) == 8 && offsetof(gm_cs2rc1d61u3qan, f2) == 16 && offsetof(gm_cs2rc1d61u3qan, f3) == 20, "layout of `SciDigits`");
_Static_assert(sizeof(gm_csc7lc6jlkqkuq) == 16 && _Alignof(gm_csc7lc6jlkqkuq) == 8 && offsetof(gm_csc7lc6jlkqkuq, f0) == 0 && offsetof(gm_csc7lc6jlkqkuq, f1) == 8, "layout of `Mark`");
_Static_assert(sizeof(gm_cseqep6akjq2jh) == 16 && _Alignof(gm_cseqep6akjq2jh) == 8 && offsetof(gm_cseqep6akjq2jh, f0) == 0 && offsetof(gm_cseqep6akjq2jh, f1) == 8, "layout of `Parts`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t43v1gep754th) == 16 && _Alignof(gm_t43v1gep754th) == 8 && offsetof(gm_t43v1gep754th, f0) == 0 && offsetof(gm_t43v1gep754th, f1) == 8, "layout of `(n: usize, exp: i32)`");
_Static_assert(sizeof(gm_t602t587brq3n) == 160 && _Alignof(gm_t602t587brq3n) == 4 && offsetof(gm_t602t587brq3n, a) == 0, "layout of `[40]u32`");
_Static_assert(sizeof(gm_t88486mk7vrvo) == 24 && _Alignof(gm_t88486mk7vrvo) == 8 && offsetof(gm_t88486mk7vrvo, f0) == 0 && offsetof(gm_t88486mk7vrvo, f1) == 8 && offsetof(gm_t88486mk7vrvo, f2) == 16 && offsetof(gm_t88486mk7vrvo, f3) == 20, "layout of `SciDigits`");
_Static_assert(sizeof(gm_t91rshbm1iu79) == 1100 && _Alignof(gm_t91rshbm1iu79) == 1 && offsetof(gm_t91rshbm1iu79, a) == 0, "layout of `[1100]u8`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
_Static_assert(sizeof(gm_tss0v68n9gqca) == 148 && _Alignof(gm_tss0v68n9gqca) == 4 && offsetof(gm_tss0v68n9gqca, a) == 0, "layout of `[37]u32`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
struct gm_fr_copy_from_f7j6p05 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_decompose_c1606vm {
    gm_frame h;
    gm_t43v1gep754th ret;
};
struct gm_fr_digit_at_gkhhkiq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_expand_7rpkqt1 {
    gm_frame h;
    gm_t602t587brq3n l5; /* limbs */
    gm_tss0v68n9gqca l24; /* limbs */
    gm_t2lqu8jsj511d ret;
};
struct gm_fr_fixed_buf_len_gor7a4d {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fixed_rppim5r {
    gm_frame h;
    gm_t91rshbm1iu79 l4; /* d */
    gm_b16_8 ret;
};
struct gm_fr_put_u64_ant0p2p {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_round_digits_4thelh5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_sci_buf_len_tedn1r4 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_sci_digit_sqvlt0a {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_sci_digits_0sasrt8 {
    gm_frame h;
    gm_t88486mk7vrvo ret;
};
struct gm_fr_sci_oikoiqs {
    gm_frame h;
    gm_t91rshbm1iu79 l4; /* d */
    gm_b16_8 ret;
};
struct gm_fr_special_meo3u57 {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_write_sci_28iudoo {
    gm_frame h;
    gm_b16_8 ret;
};
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_cseqep6akjq2jh gm_f_decompose_c1606vm(double a0);
inline __attribute__((aligned(4))) uint8_t gm_f_digit_at_gkhhkiq(gm_b16_8 a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_csc7lc6jlkqkuq gm_f_expand_7rpkqt1(uint64_t a0, int32_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_fixed_buf_len_gor7a4d(uint32_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_fixed_rppim5r(double a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint64_t gm_f_put_u64_ant0p2p(uint64_t a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) uint8_t gm_f_round_digits_4thelh5(gm_b16_8 a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint64_t gm_f_sci_buf_len_tedn1r4(uint32_t a0);
__attribute__((aligned(4))) uint8_t gm_f_sci_digit_sqvlt0a(const void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) uint8_t gm_f_sci_digit_sqvlt0a_c(gm_cs2rc1d61u3qan a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_sci_digits_0sasrt8(void *gm_out, double a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_cs2rc1d61u3qan gm_f_sci_digits_0sasrt8_c(double a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_sci_oikoiqs(double a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_special_meo3u57(void *gm_out, double a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_special_meo3u57_c(double a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_write_sci_28iudoo(uint8_t a0, const void * a1, gm_b16_8 a2, uint64_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_write_sci_28iudoo_c(uint8_t a0, gm_cs2rc1d61u3qan a1, gm_b16_8 a2, uint64_t a3, gm_b16_8 a4);
extern const uint8_t gm_sa954a25u62up[46];
extern const uint8_t gm_segch6a5dme9u[5];
extern const uint8_t gm_sfa86erpod86s[4];
extern const uint8_t gm_sns75reqq32d2[4];
extern const uint8_t gm_sqofr58g480ri[39];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcomg9rbqk7eqo[];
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
inline __attribute__((aligned(4))) uint8_t gm_f_digit_at_gkhhkiq(gm_b16_8 a0, uint64_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_digit_at_gkhhkiq F;
    gm_b16_8 gm_l0; /* d */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l2;
    uint64_t t3 = gm_l1;
    uint8_t t4 = (t2 < t3);
    if (t4) {
        void * t5 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t7 = gm_l2;
        if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srcomg9rbqk7eqo, 198, 23);
        uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t5) + (uintptr_t)t7 * 1));
        F.ret = t8;
        goto gm_fret;
    }
    F.ret = ((uint8_t)0ULL);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fixed_buf_len_gor7a4d(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fixed_buf_len_gor7a4d F;
    uint32_t gm_l0; /* decimals */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    uint64_t r4; bool o5 = __builtin_add_overflow(t3, ((uint64_t)312ULL), &r4);
    if (o5) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 213, 52);
    uint64_t t6 = r4;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_sci_buf_len_tedn1r4(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sci_buf_len_tedn1r4 F;
    uint32_t gm_l0; /* digits */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    uint64_t r4; bool o5 = __builtin_add_overflow(t3, ((uint64_t)8ULL), &r4);
    if (o5) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 217, 48);
    uint64_t t6 = r4;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_cseqep6akjq2jh gm_f_decompose_c1606vm(double a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_decompose_c1606vm F;
    double gm_l0; /* x */
    uint64_t gm_l1; /* bits */
    uint64_t gm_l2; /* be */
    uint64_t gm_l3; /* frac */
    GM_STACK_CHECK_SHALLOW(&F, 209u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    double t2 = gm_l0;
    uint64_t t3;
    memset(&t3, 0, sizeof t3); memcpy(&t3, ((uint8_t *)&t2), sizeof t3 < 8 ? sizeof t3 : 8);
    gm_l1 = t3;
    uint64_t t4 = gm_l1;
    unsigned __int128 n5 = (unsigned __int128)((uint64_t)52ULL);
    if (n5 >= 64) gm_trap_shift((uint64_t)n5, "u64", gm_srcomg9rbqk7eqo, 151, 12);
    uint64_t t6 = (uint64_t)(t4 >> (int)n5);
    uint64_t t7 = (uint64_t)(t6 & ((uint64_t)2047ULL));
    gm_l2 = t7;
    uint64_t t8 = gm_l1;
    uint64_t t9 = (uint64_t)(t8 & ((uint64_t)4503599627370495ULL));
    gm_l3 = t9;
    uint64_t t10 = gm_l2;
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        uint64_t t12 = gm_l3;
        gm_t43v1gep754th t13;
        GM_ST(uint32_t, (uint8_t *)&t13 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t13 + 0), t12);
        GM_ST(int32_t, ((uint8_t *)&t13 + 8), ((int32_t)-1074LL));
        F.ret = t13;
        goto gm_fret;
    }
    uint64_t t14 = gm_l3;
    unsigned __int128 n15 = (unsigned __int128)((uint64_t)52ULL);
    if (n15 >= 64) gm_trap_shift((uint64_t)n15, "u64", gm_srcomg9rbqk7eqo, 154, 22);
    uint64_t r16 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n15);
    bool o17 = (uint64_t)(r16 >> (int)n15) != ((uint64_t)1ULL);
    if (o17) gm_trap("integer overflow in `<<`", gm_srcomg9rbqk7eqo, 154, 22);
    uint64_t t18 = r16;
    uint64_t t19 = (uint64_t)(t14 | t18);
    uint64_t t20 = gm_l2;
    int32_t t21 = (int32_t)t20;
    int32_t r22; bool o23 = __builtin_sub_overflow(t21, ((int32_t)1075LL), &r22);
    if (o23) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 154, 35);
    int32_t t24 = r22;
    gm_t43v1gep754th t25;
    GM_ST(uint32_t, (uint8_t *)&t25 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t25 + 0), t19);
    GM_ST(int32_t, ((uint8_t *)&t25 + 8), t24);
    F.ret = t25;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseqep6akjq2jh, F.ret);
gm_fprop:
    return GM_CONV(gm_cseqep6akjq2jh, F.ret);
}
extern __attribute__((aligned(4))) uint8_t gm_f_digit_at_gkhhkiq(gm_b16_8 a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_csc7lc6jlkqkuq gm_f_expand_7rpkqt1(uint64_t a0, int32_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_expand_7rpkqt1 F;
    uint64_t gm_l0; /* m0 */
    int32_t gm_l1; /* e0 */
    gm_b16_8 gm_l2; /* d */
    uint64_t gm_l3; /* m */
    int32_t gm_l4; /* e */
    uint64_t gm_l6; /* q */
    uint32_t gm_l7; /* s */
    uint64_t gm_l8; /* w0 */
    uint64_t gm_l9; /* w1 */
    uint64_t gm_l10; /* top */
    uint64_t gm_l11; /* count */
    uint64_t gm_l12; /* rem */
    uint64_t gm_l13; /* i */
    uint64_t gm_l14; /* cur */
    uint64_t gm_l15; /* k */
    uint64_t gm_l16; /* i */
    uint64_t gm_l17; /* j */
    uint8_t gm_l18; /* c */
    uint32_t gm_l19; /* k */
    uint64_t gm_l20; /* point */
    uint64_t gm_l21; /* n */
    uint64_t gm_l22; /* q */
    uint32_t gm_l23; /* s */
    uint64_t gm_l25; /* frac */
    uint64_t gm_l26; /* lowest */
    uint64_t gm_l27; /* carry */
    uint64_t gm_l28; /* i */
    uint64_t gm_l29; /* cur */
    uint64_t gm_l30; /* window */
    uint8_t gm_l31; /* any */
    GM_STACK_CHECK_SHALLOW(&F, 1992u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l32;
    {
        uint64_t t29 = gm_l0;
        gm_l3 = t29;
        int32_t t30 = gm_l1;
        gm_l4 = t30;
        uint64_t t31 = gm_l3;
        uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
        if (t32) {
            gm_t2lqu8jsj511d t33;
            GM_ST(uint64_t, ((uint8_t *)&t33 + 0), ((uint64_t)0ULL));
            GM_ST(uint64_t, ((uint8_t *)&t33 + 8), ((uint64_t)0ULL));
            F.ret = t33;
            goto gm_fret;
        }
        {
            for (;;) {
                int32_t t34 = gm_l4;
                uint8_t t35 = (t34 < ((int32_t)0LL));
                if (!t35) {
                    goto gm_lb1;
                }
                uint64_t t36 = gm_l3;
                if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 56, 21);
                uint64_t t37 = (uint64_t)(t36 % ((uint64_t)2ULL));
                uint8_t t38 = ((t37 == ((uint64_t)0ULL)));
                if (!t38) {
                    goto gm_lb1;
                }
                {
                    uint64_t t39 = gm_l3;
                    if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 57, 9);
                    uint64_t t40 = (uint64_t)(t39 / ((uint64_t)2ULL));
                    gm_l3 = t40;
                    int32_t t41 = gm_l4;
                    int32_t r42; bool o43 = __builtin_add_overflow(t41, ((int32_t)1LL), &r42);
                    if (o43) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 58, 9);
                    int32_t t44 = r42;
                    gm_l4 = t44;
                }
gm_lb3:;
            }
        }
gm_lb1:;
        int32_t t45 = gm_l4;
        uint8_t t46 = (t45 >= ((int32_t)0LL));
        if (t46) {
            gm_t602t587brq3n t47;
            for (size_t i48 = 0; i48 < 40; i48++) GM_ST(uint32_t, (uint8_t *)&t47 + i48 * 4, ((uint32_t)0ULL));
            F.l5 = t47;
            int32_t t49 = gm_l4;
            if (((int32_t)32LL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 63, 15);
            if (t49 == ((int32_t)-2147483648LL) && ((int32_t)32LL) == (int32_t)-1) gm_trap("integer overflow in `/`", gm_srcomg9rbqk7eqo, 63, 15);
            int32_t t50 = (int32_t)(t49 / ((int32_t)32LL));
            if (!((int64_t)(t50) >= 0)) gm_trap("integer conversion out of range", gm_srcomg9rbqk7eqo, 63, 14);
            uint64_t t51 = (uint64_t)t50;
            gm_l6 = t51;
            int32_t t52 = gm_l4;
            if (((int32_t)32LL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 64, 15);
            if (t52 == ((int32_t)-2147483648LL) && ((int32_t)32LL) == (int32_t)-1) gm_trap("integer overflow in `%`", gm_srcomg9rbqk7eqo, 64, 15);
            int32_t t53 = (int32_t)(t52 % ((int32_t)32LL));
            if (!((int64_t)(t53) >= 0 && (int64_t)(t53) <= 4294967295LL)) gm_trap("integer conversion out of range", gm_srcomg9rbqk7eqo, 64, 14);
            uint32_t t54 = (uint32_t)t53;
            gm_l7 = t54;
            uint64_t t55 = gm_l3;
            uint64_t t56 = (uint64_t)(t55 & ((uint64_t)4294967295ULL));
            uint32_t t57 = gm_l7;
            unsigned __int128 n58 = (unsigned __int128)t57;
            if (n58 >= 64) gm_trap_shift((uint64_t)n58, "u64", gm_srcomg9rbqk7eqo, 65, 15);
            uint64_t r59 = (uint64_t)((uint64_t)t56 << (int)n58);
            bool o60 = (uint64_t)(r59 >> (int)n58) != t56;
            if (o60) gm_trap("integer overflow in `<<`", gm_srcomg9rbqk7eqo, 65, 15);
            uint64_t t61 = r59;
            gm_l8 = t61;
            uint64_t t62 = gm_l6;
            if ((uintptr_t)t62 >= (uintptr_t)(((uint64_t)40ULL))) gm_trap_index((uintptr_t)t62, ((uint64_t)40ULL), gm_srcomg9rbqk7eqo, 66, 9);
            uint64_t t63 = gm_l8;
            uint64_t t64 = (uint64_t)(t63 & ((uint64_t)4294967295ULL));
            uint32_t t65 = (uint32_t)t64;
            GM_ST(uint32_t, (((uint8_t *)&F.l5) + (uintptr_t)t62 * 4), t65);
            uint64_t t66 = gm_l3;
            unsigned __int128 n67 = (unsigned __int128)((uint64_t)32ULL);
            if (n67 >= 64) gm_trap_shift((uint64_t)n67, "u64", gm_srcomg9rbqk7eqo, 67, 17);
            uint64_t t68 = (uint64_t)(t66 >> (int)n67);
            uint32_t t69 = gm_l7;
            unsigned __int128 n70 = (unsigned __int128)t69;
            if (n70 >= 64) gm_trap_shift((uint64_t)n70, "u64", gm_srcomg9rbqk7eqo, 67, 16);
            uint64_t r71 = (uint64_t)((uint64_t)t68 << (int)n70);
            bool o72 = (uint64_t)(r71 >> (int)n70) != t68;
            if (o72) gm_trap("integer overflow in `<<`", gm_srcomg9rbqk7eqo, 67, 16);
            uint64_t t73 = r71;
            uint64_t t74 = gm_l8;
            unsigned __int128 n75 = (unsigned __int128)((uint64_t)32ULL);
            if (n75 >= 64) gm_trap_shift((uint64_t)n75, "u64", gm_srcomg9rbqk7eqo, 67, 35);
            uint64_t t76 = (uint64_t)(t74 >> (int)n75);
            uint64_t r77; bool o78 = __builtin_add_overflow(t73, t76, &r77);
            if (o78) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 67, 15);
            uint64_t t79 = r77;
            gm_l9 = t79;
            uint64_t t80 = gm_l6;
            uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)1ULL), &r81);
            if (o82) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 68, 15);
            uint64_t t83 = r81;
            if ((uintptr_t)t83 >= (uintptr_t)(((uint64_t)40ULL))) gm_trap_index((uintptr_t)t83, ((uint64_t)40ULL), gm_srcomg9rbqk7eqo, 68, 9);
            uint64_t t84 = gm_l9;
            uint64_t t85 = (uint64_t)(t84 & ((uint64_t)4294967295ULL));
            uint32_t t86 = (uint32_t)t85;
            GM_ST(uint32_t, (((uint8_t *)&F.l5) + (uintptr_t)t83 * 4), t86);
            uint64_t t87 = gm_l6;
            uint64_t r88; bool o89 = __builtin_add_overflow(t87, ((uint64_t)2ULL), &r88);
            if (o89) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 69, 15);
            uint64_t t90 = r88;
            if ((uintptr_t)t90 >= (uintptr_t)(((uint64_t)40ULL))) gm_trap_index((uintptr_t)t90, ((uint64_t)40ULL), gm_srcomg9rbqk7eqo, 69, 9);
            uint64_t t91 = gm_l9;
            unsigned __int128 n92 = (unsigned __int128)((uint64_t)32ULL);
            if (n92 >= 64) gm_trap_shift((uint64_t)n92, "u64", gm_srcomg9rbqk7eqo, 69, 25);
            uint64_t t93 = (uint64_t)(t91 >> (int)n92);
            uint32_t t94 = (uint32_t)t93;
            GM_ST(uint32_t, (((uint8_t *)&F.l5) + (uintptr_t)t90 * 4), t94);
            uint64_t t95 = gm_l6;
            uint64_t r96; bool o97 = __builtin_add_overflow(t95, ((uint64_t)3ULL), &r96);
            if (o97) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 70, 16);
            uint64_t t98 = r96;
            gm_l10 = t98;
            gm_l11 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t99 = gm_l10;
                    uint8_t t100 = (t99 > ((uint64_t)0ULL));
                    if (!t100) {
                        goto gm_lb4;
                    }
                    {
                        gm_l12 = ((uint64_t)0ULL);
                        uint64_t t101 = gm_l10;
                        gm_l13 = t101;
                        {
                            for (;;) {
                                uint64_t t102 = gm_l13;
                                uint8_t t103 = (t102 > ((uint64_t)0ULL));
                                if (!t103) {
                                    goto gm_lb7;
                                }
                                {
                                    uint64_t t104 = gm_l13;
                                    uint64_t x107 = t104;
                                    uint64_t r105 = (uint64_t)(x107 - ((uint64_t)1ULL)); bool o106 = r105 > x107;
                                    if (o106) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 76, 17);
                                    uint64_t t108 = r105;
                                    gm_l13 = t108;
                                    uint64_t t109 = gm_l12;
                                    unsigned __int128 n110 = (unsigned __int128)((uint64_t)32ULL);
                                    if (n110 >= 64) gm_trap_shift((uint64_t)n110, "u64", gm_srcomg9rbqk7eqo, 77, 25);
                                    uint64_t r111 = (uint64_t)((uint64_t)t109 << (int)n110);
                                    bool o112 = (uint64_t)(r111 >> (int)n110) != t109;
                                    if (o112) gm_trap("integer overflow in `<<`", gm_srcomg9rbqk7eqo, 77, 25);
                                    uint64_t t113 = r111;
                                    uint64_t t114 = gm_l13;
                                    if ((uintptr_t)t114 >= (uintptr_t)(((uint64_t)40ULL))) gm_trap_index((uintptr_t)t114, ((uint64_t)40ULL), gm_srcomg9rbqk7eqo, 77, 42);
                                    uint32_t t115 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + (uintptr_t)t114 * 4));
                                    uint64_t t116 = (uint64_t)t115;
                                    uint64_t t117 = (uint64_t)(t113 | t116);
                                    gm_l14 = t117;
                                    uint64_t t118 = gm_l13;
                                    if ((uintptr_t)t118 >= (uintptr_t)(((uint64_t)40ULL))) gm_trap_index((uintptr_t)t118, ((uint64_t)40ULL), gm_srcomg9rbqk7eqo, 78, 17);
                                    uint64_t t119 = gm_l14;
                                    if (((uint64_t)1000000000ULL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 78, 29);
                                    uint64_t t120 = (uint64_t)(t119 / ((uint64_t)1000000000ULL));
                                    if (!((uint64_t)(t120) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcomg9rbqk7eqo, 78, 28);
                                    uint32_t t121 = (uint32_t)t120;
                                    GM_ST(uint32_t, (((uint8_t *)&F.l5) + (uintptr_t)t118 * 4), t121);
                                    uint64_t t122 = gm_l14;
                                    if (((uint64_t)1000000000ULL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 79, 23);
                                    uint64_t t123 = (uint64_t)(t122 % ((uint64_t)1000000000ULL));
                                    gm_l12 = t123;
                                }
gm_lb9:;
                            }
                        }
gm_lb7:;
                        {
                            for (;;) {
                                uint64_t t124 = gm_l10;
                                uint8_t t125 = (t124 > ((uint64_t)0ULL));
                                if (!t125) {
                                    goto gm_lb10;
                                }
                                uint64_t t126 = gm_l10;
                                uint64_t x129 = t126;
                                uint64_t r127 = (uint64_t)(x129 - ((uint64_t)1ULL)); bool o128 = r127 > x129;
                                if (o128) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 81, 37);
                                uint64_t t130 = r127;
                                if ((uintptr_t)t130 >= (uintptr_t)(((uint64_t)40ULL))) gm_trap_index((uintptr_t)t130, ((uint64_t)40ULL), gm_srcomg9rbqk7eqo, 81, 31);
                                uint32_t t131 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + (uintptr_t)t130 * 4));
                                uint8_t t132 = ((t131 == ((uint32_t)0ULL)));
                                if (!t132) {
                                    goto gm_lb10;
                                }
                                {
                                    uint64_t t133 = gm_l10;
                                    uint64_t x136 = t133;
                                    uint64_t r134 = (uint64_t)(x136 - ((uint64_t)1ULL)); bool o135 = r134 > x136;
                                    if (o135) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 81, 53);
                                    uint64_t t137 = r134;
                                    gm_l10 = t137;
                                }
gm_lb12:;
                            }
                        }
gm_lb10:;
                        gm_l15 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t138 = gm_l15;
                                uint8_t t139 = (t138 < ((uint64_t)9ULL));
                                if (!t139) {
                                    goto gm_lb13;
                                }
                                uint64_t t140 = gm_l10;
                                uint8_t t141 = (t140 > ((uint64_t)0ULL));
                                if (t141) {
                                    gm_l32 = ((uint8_t)1);
                                } else {
                                    uint64_t t142 = gm_l12;
                                    uint8_t t143 = (!(t142 == ((uint64_t)0ULL)));
                                    gm_l32 = t143;
                                }
                                uint8_t t144 = gm_l32;
                                if (!t144) {
                                    goto gm_lb13;
                                }
                                {
                                    void * t145 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t147 = gm_l11;
                                    if ((uintptr_t)t147 >= (uintptr_t)(t146)) gm_trap_index((uintptr_t)t147, t146, gm_srcomg9rbqk7eqo, 85, 17);
                                    uint64_t t148 = gm_l12;
                                    if (((uint64_t)10ULL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 85, 29);
                                    uint64_t t149 = (uint64_t)(t148 % ((uint64_t)10ULL));
                                    if (!((uint64_t)(t149) <= 255ULL)) gm_trap("integer conversion out of range", gm_srcomg9rbqk7eqo, 85, 28);
                                    uint8_t t150 = (uint8_t)t149;
                                    GM_ST(uint8_t, (((uint8_t *)t145) + (uintptr_t)t147 * 1), t150);
                                    uint64_t t151 = gm_l12;
                                    if (((uint64_t)10ULL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 86, 17);
                                    uint64_t t152 = (uint64_t)(t151 / ((uint64_t)10ULL));
                                    gm_l12 = t152;
                                    uint64_t t153 = gm_l11;
                                    uint64_t r154; bool o155 = __builtin_add_overflow(t153, ((uint64_t)1ULL), &r154);
                                    if (o155) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 87, 17);
                                    uint64_t t156 = r154;
                                    gm_l11 = t156;
                                    uint64_t t157 = gm_l15;
                                    uint64_t r158; bool o159 = __builtin_add_overflow(t157, ((uint64_t)1ULL), &r158);
                                    if (o159) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 88, 17);
                                    uint64_t t160 = r158;
                                    gm_l15 = t160;
                                }
gm_lb15:;
                            }
                        }
gm_lb13:;
                    }
gm_lb6:;
                }
            }
gm_lb4:;
            gm_l16 = ((uint64_t)0ULL);
            uint64_t t161 = gm_l11;
            gm_l17 = t161;
            {
                for (;;) {
                    uint64_t t162 = gm_l16;
                    uint64_t r163; bool o164 = __builtin_add_overflow(t162, ((uint64_t)1ULL), &r163);
                    if (o164) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 93, 15);
                    uint64_t t165 = r163;
                    uint64_t t166 = gm_l17;
                    uint8_t t167 = (t165 < t166);
                    if (!t167) {
                        goto gm_lb16;
                    }
                    {
                        uint64_t t168 = gm_l17;
                        uint64_t x171 = t168;
                        uint64_t r169 = (uint64_t)(x171 - ((uint64_t)1ULL)); bool o170 = r169 > x171;
                        if (o170) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 94, 13);
                        uint64_t t172 = r169;
                        gm_l17 = t172;
                        void * t173 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t175 = gm_l16;
                        if ((uintptr_t)t175 >= (uintptr_t)(t174)) gm_trap_index((uintptr_t)t175, t174, gm_srcomg9rbqk7eqo, 95, 18);
                        uint8_t t176 = GM_LD(uint8_t, (((uint8_t *)t173) + (uintptr_t)t175 * 1));
                        gm_l18 = t176;
                        void * t177 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t179 = gm_l16;
                        if ((uintptr_t)t179 >= (uintptr_t)(t178)) gm_trap_index((uintptr_t)t179, t178, gm_srcomg9rbqk7eqo, 96, 13);
                        void * t180 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t182 = gm_l17;
                        if ((uintptr_t)t182 >= (uintptr_t)(t181)) gm_trap_index((uintptr_t)t182, t181, gm_srcomg9rbqk7eqo, 96, 20);
                        uint8_t t183 = GM_LD(uint8_t, (((uint8_t *)t180) + (uintptr_t)t182 * 1));
                        GM_ST(uint8_t, (((uint8_t *)t177) + (uintptr_t)t179 * 1), t183);
                        void * t184 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t186 = gm_l17;
                        if ((uintptr_t)t186 >= (uintptr_t)(t185)) gm_trap_index((uintptr_t)t186, t185, gm_srcomg9rbqk7eqo, 97, 13);
                        uint8_t t187 = gm_l18;
                        GM_ST(uint8_t, (((uint8_t *)t184) + (uintptr_t)t186 * 1), t187);
                        uint64_t t188 = gm_l16;
                        uint64_t r189; bool o190 = __builtin_add_overflow(t188, ((uint64_t)1ULL), &r189);
                        if (o190) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 98, 13);
                        uint64_t t191 = r189;
                        gm_l16 = t191;
                    }
gm_lb18:;
                }
            }
gm_lb16:;
            uint64_t t192 = gm_l11;
            uint64_t t193 = gm_l11;
            gm_t2lqu8jsj511d t194;
            GM_ST(uint64_t, ((uint8_t *)&t194 + 0), t192);
            GM_ST(uint64_t, ((uint8_t *)&t194 + 8), t193);
            F.ret = t194;
            goto gm_fret;
        }
    }
    {
        int32_t t195 = gm_l4;
        int32_t r196; bool o197 = __builtin_sub_overflow(((int32_t)0LL), t195, &r196);
        if (o197) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 103, 11);
        int32_t t198 = r196;
        if (!((int64_t)(t198) >= 0 && (int64_t)(t198) <= 4294967295LL)) gm_trap("integer conversion out of range", gm_srcomg9rbqk7eqo, 103, 10);
        uint32_t t199 = (uint32_t)t198;
        gm_l19 = t199;
        gm_l20 = ((uint64_t)0ULL);
        uint32_t t200 = gm_l19;
        uint8_t t201 = (t200 < ((uint32_t)64ULL));
        if (t201) {
            uint64_t t202 = gm_l3;
            uint32_t t203 = gm_l19;
            unsigned __int128 n204 = (unsigned __int128)t203;
            if (n204 >= 64) gm_trap_shift((uint64_t)n204, "u64", gm_srcomg9rbqk7eqo, 105, 33);
            uint64_t t205 = (uint64_t)(t202 >> (int)n204);
            gm_b16_8 t206 = gm_l2;
            uint64_t t207 = gm_f_put_u64_ant0p2p(t205, t206, ((uint64_t)0ULL));
            gm_l20 = t207;
        }
        uint64_t t208 = gm_l20;
        gm_l21 = t208;
        uint32_t t209 = gm_l19;
        if (((uint32_t)32ULL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 109, 11);
        uint32_t t210 = (uint32_t)(t209 / ((uint32_t)32ULL));
        uint64_t t211 = (uint64_t)t210;
        gm_l22 = t211;
        uint32_t t212 = gm_l19;
        if (((uint32_t)32ULL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 110, 10);
        uint32_t t213 = (uint32_t)(t212 % ((uint32_t)32ULL));
        gm_l23 = t213;
        gm_tss0v68n9gqca t214;
        for (size_t i215 = 0; i215 < 37; i215++) GM_ST(uint32_t, (uint8_t *)&t214 + i215 * 4, ((uint32_t)0ULL));
        F.l24 = t214;
        uint32_t t216 = gm_l19;
        uint8_t t217 = (t216 >= ((uint32_t)64ULL));
        if (t217) {
            uint64_t t218 = gm_l3;
            gm_l25 = t218;
        } else {
            uint64_t t219 = gm_l3;
            uint32_t t220 = gm_l19;
            unsigned __int128 n221 = (unsigned __int128)t220;
            if (n221 >= 64) gm_trap_shift((uint64_t)n221, "u64", gm_srcomg9rbqk7eqo, 112, 40);
            uint64_t r222 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n221);
            bool o223 = (uint64_t)(r222 >> (int)n221) != ((uint64_t)1ULL);
            if (o223) gm_trap("integer overflow in `<<`", gm_srcomg9rbqk7eqo, 112, 40);
            uint64_t t224 = r222;
            uint64_t x227 = t224;
            uint64_t r225 = (uint64_t)(x227 - ((uint64_t)1ULL)); bool o226 = r225 > x227;
            if (o226) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 112, 39);
            uint64_t t228 = r225;
            uint64_t t229 = (uint64_t)(t219 & t228);
            gm_l25 = t229;
        }
        uint64_t t230 = gm_l25;
        uint64_t t231 = (uint64_t)(t230 & ((uint64_t)4294967295ULL));
        uint32_t t232 = (uint32_t)t231;
        GM_ST(uint32_t, (((uint8_t *)&F.l24) + (uintptr_t)((uint64_t)0ULL) * 4), t232);
        uint64_t t233 = gm_l25;
        unsigned __int128 n234 = (unsigned __int128)((uint64_t)32ULL);
        if (n234 >= 64) gm_trap_shift((uint64_t)n234, "u64", gm_srcomg9rbqk7eqo, 114, 17);
        uint64_t t235 = (uint64_t)(t233 >> (int)n234);
        uint32_t t236 = (uint32_t)t235;
        GM_ST(uint32_t, (((uint8_t *)&F.l24) + (uintptr_t)((uint64_t)1ULL) * 4), t236);
        gm_l26 = ((uint64_t)0ULL);
        {
            for (;;) {
                if (!((uint8_t)1)) {
                    goto gm_lb19;
                }
                {
                    gm_l27 = ((uint64_t)0ULL);
                    uint64_t t237 = gm_l26;
                    gm_l28 = t237;
                    {
                        for (;;) {
                            uint64_t t238 = gm_l28;
                            uint64_t t239 = gm_l22;
                            uint8_t t240 = (t238 <= t239);
                            if (!t240) {
                                goto gm_lb22;
                            }
                            {
                                uint64_t t241 = gm_l28;
                                if ((uintptr_t)t241 >= (uintptr_t)(((uint64_t)37ULL))) gm_trap_index((uintptr_t)t241, ((uint64_t)37ULL), gm_srcomg9rbqk7eqo, 120, 24);
                                uint32_t t242 = GM_LD(uint32_t, (((uint8_t *)&F.l24) + (uintptr_t)t241 * 4));
                                uint64_t t243 = (uint64_t)t242;
                                uint64_t r244; bool o245 = __builtin_mul_overflow(t243, ((uint64_t)10ULL), &r244);
                                if (o245) gm_trap("integer overflow in `*`", gm_srcomg9rbqk7eqo, 120, 20);
                                uint64_t t246 = r244;
                                uint64_t t247 = gm_l27;
                                uint64_t r248; bool o249 = __builtin_add_overflow(t246, t247, &r248);
                                if (o249) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 120, 20);
                                uint64_t t250 = r248;
                                gm_l29 = t250;
                                uint64_t t251 = gm_l28;
                                if ((uintptr_t)t251 >= (uintptr_t)(((uint64_t)37ULL))) gm_trap_index((uintptr_t)t251, ((uint64_t)37ULL), gm_srcomg9rbqk7eqo, 121, 13);
                                uint64_t t252 = gm_l29;
                                uint64_t t253 = (uint64_t)(t252 & ((uint64_t)4294967295ULL));
                                uint32_t t254 = (uint32_t)t253;
                                GM_ST(uint32_t, (((uint8_t *)&F.l24) + (uintptr_t)t251 * 4), t254);
                                uint64_t t255 = gm_l29;
                                unsigned __int128 n256 = (unsigned __int128)((uint64_t)32ULL);
                                if (n256 >= 64) gm_trap_shift((uint64_t)n256, "u64", gm_srcomg9rbqk7eqo, 122, 21);
                                uint64_t t257 = (uint64_t)(t255 >> (int)n256);
                                gm_l27 = t257;
                                uint64_t t258 = gm_l28;
                                uint64_t r259; bool o260 = __builtin_add_overflow(t258, ((uint64_t)1ULL), &r259);
                                if (o260) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 123, 13);
                                uint64_t t261 = r259;
                                gm_l28 = t261;
                            }
gm_lb24:;
                        }
                    }
gm_lb22:;
                    uint64_t t262 = gm_l22;
                    uint64_t r263; bool o264 = __builtin_add_overflow(t262, ((uint64_t)1ULL), &r263);
                    if (o264) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 125, 15);
                    uint64_t t265 = r263;
                    if ((uintptr_t)t265 >= (uintptr_t)(((uint64_t)37ULL))) gm_trap_index((uintptr_t)t265, ((uint64_t)37ULL), gm_srcomg9rbqk7eqo, 125, 9);
                    uint64_t t266 = gm_l27;
                    if (!((uint64_t)(t266) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcomg9rbqk7eqo, 125, 24);
                    uint32_t t267 = (uint32_t)t266;
                    GM_ST(uint32_t, (((uint8_t *)&F.l24) + (uintptr_t)t265 * 4), t267);
                    uint64_t t268 = gm_l22;
                    if ((uintptr_t)t268 >= (uintptr_t)(((uint64_t)37ULL))) gm_trap_index((uintptr_t)t268, ((uint64_t)37ULL), gm_srcomg9rbqk7eqo, 126, 23);
                    uint32_t t269 = GM_LD(uint32_t, (((uint8_t *)&F.l24) + (uintptr_t)t268 * 4));
                    uint64_t t270 = (uint64_t)t269;
                    uint64_t t271 = gm_l22;
                    uint64_t r272; bool o273 = __builtin_add_overflow(t271, ((uint64_t)1ULL), &r272);
                    if (o273) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 126, 46);
                    uint64_t t274 = r272;
                    if ((uintptr_t)t274 >= (uintptr_t)(((uint64_t)37ULL))) gm_trap_index((uintptr_t)t274, ((uint64_t)37ULL), gm_srcomg9rbqk7eqo, 126, 40);
                    uint32_t t275 = GM_LD(uint32_t, (((uint8_t *)&F.l24) + (uintptr_t)t274 * 4));
                    uint64_t t276 = (uint64_t)t275;
                    unsigned __int128 n277 = (unsigned __int128)((uint64_t)32ULL);
                    if (n277 >= 64) gm_trap_shift((uint64_t)n277, "u64", gm_srcomg9rbqk7eqo, 126, 36);
                    uint64_t r278 = (uint64_t)((uint64_t)t276 << (int)n277);
                    bool o279 = (uint64_t)(r278 >> (int)n277) != t276;
                    if (o279) gm_trap("integer overflow in `<<`", gm_srcomg9rbqk7eqo, 126, 36);
                    uint64_t t280 = r278;
                    uint64_t t281 = (uint64_t)(t270 | t280);
                    gm_l30 = t281;
                    void * t282 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t283 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t284 = gm_l21;
                    if ((uintptr_t)t284 >= (uintptr_t)(t283)) gm_trap_index((uintptr_t)t284, t283, gm_srcomg9rbqk7eqo, 127, 9);
                    uint64_t t285 = gm_l30;
                    uint32_t t286 = gm_l23;
                    unsigned __int128 n287 = (unsigned __int128)t286;
                    if (n287 >= 64) gm_trap_shift((uint64_t)n287, "u64", gm_srcomg9rbqk7eqo, 127, 17);
                    uint64_t t288 = (uint64_t)(t285 >> (int)n287);
                    uint8_t t289 = (uint8_t)t288;
                    GM_ST(uint8_t, (((uint8_t *)t282) + (uintptr_t)t284 * 1), t289);
                    uint64_t t290 = gm_l21;
                    uint64_t r291; bool o292 = __builtin_add_overflow(t290, ((uint64_t)1ULL), &r291);
                    if (o292) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 128, 9);
                    uint64_t t293 = r291;
                    gm_l21 = t293;
                    uint64_t t294 = gm_l22;
                    if ((uintptr_t)t294 >= (uintptr_t)(((uint64_t)37ULL))) gm_trap_index((uintptr_t)t294, ((uint64_t)37ULL), gm_srcomg9rbqk7eqo, 129, 9);
                    uint64_t t295 = gm_l22;
                    if ((uintptr_t)t295 >= (uintptr_t)(((uint64_t)37ULL))) gm_trap_index((uintptr_t)t295, ((uint64_t)37ULL), gm_srcomg9rbqk7eqo, 129, 20);
                    uint32_t t296 = GM_LD(uint32_t, (((uint8_t *)&F.l24) + (uintptr_t)t295 * 4));
                    uint32_t t297 = gm_l23;
                    unsigned __int128 n298 = (unsigned __int128)t297;
                    if (n298 >= 32) gm_trap_shift((uint64_t)n298, "u32", gm_srcomg9rbqk7eqo, 129, 33);
                    uint32_t r299 = (uint32_t)((uint32_t)((uint32_t)1ULL) << (int)n298);
                    bool o300 = (uint32_t)(r299 >> (int)n298) != ((uint32_t)1ULL);
                    if (o300) gm_trap("integer overflow in `<<`", gm_srcomg9rbqk7eqo, 129, 33);
                    uint32_t t301 = r299;
                    uint32_t x304 = t301;
                    uint32_t r302 = (uint32_t)(x304 - ((uint32_t)1ULL)); bool o303 = r302 > x304;
                    if (o303) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 129, 32);
                    uint32_t t305 = r302;
                    uint32_t t306 = (uint32_t)(t296 & t305);
                    GM_ST(uint32_t, (((uint8_t *)&F.l24) + (uintptr_t)t294 * 4), t306);
                    uint64_t t307 = gm_l22;
                    uint64_t r308; bool o309 = __builtin_add_overflow(t307, ((uint64_t)1ULL), &r308);
                    if (o309) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 130, 15);
                    uint64_t t310 = r308;
                    if ((uintptr_t)t310 >= (uintptr_t)(((uint64_t)37ULL))) gm_trap_index((uintptr_t)t310, ((uint64_t)37ULL), gm_srcomg9rbqk7eqo, 130, 9);
                    GM_ST(uint32_t, (((uint8_t *)&F.l24) + (uintptr_t)t310 * 4), ((uint32_t)0ULL));
                    gm_l31 = ((uint8_t)0);
                    uint64_t t311 = gm_l26;
                    gm_l28 = t311;
                    {
                        for (;;) {
                            uint64_t t312 = gm_l28;
                            uint64_t t313 = gm_l22;
                            uint8_t t314 = (t312 <= t313);
                            if (!t314) {
                                goto gm_lb25;
                            }
                            {
                                uint64_t t315 = gm_l28;
                                if ((uintptr_t)t315 >= (uintptr_t)(((uint64_t)37ULL))) gm_trap_index((uintptr_t)t315, ((uint64_t)37ULL), gm_srcomg9rbqk7eqo, 135, 16);
                                uint32_t t316 = GM_LD(uint32_t, (((uint8_t *)&F.l24) + (uintptr_t)t315 * 4));
                                uint8_t t317 = (!(t316 == ((uint32_t)0ULL)));
                                if (t317) {
                                    gm_l31 = ((uint8_t)1);
                                    goto gm_lb25;
                                }
                                uint64_t t318 = gm_l28;
                                uint64_t r319; bool o320 = __builtin_add_overflow(t318, ((uint64_t)1ULL), &r319);
                                if (o320) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 139, 13);
                                uint64_t t321 = r319;
                                gm_l28 = t321;
                            }
gm_lb27:;
                        }
                    }
gm_lb25:;
                    uint8_t t322 = gm_l31;
                    uint8_t t323 = (uint8_t)!t322;
                    if (t323) {
                        goto gm_lb19;
                    }
                    uint64_t t324 = gm_l21;
                    uint64_t t325 = gm_l20;
                    uint64_t x328 = t324;
                    uint64_t r326 = (uint64_t)(x328 - t325); bool o327 = r326 > x328;
                    if (o327) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 143, 19);
                    uint64_t t329 = r326;
                    if (((uint64_t)32ULL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 143, 18);
                    uint64_t t330 = (uint64_t)(t329 / ((uint64_t)32ULL));
                    gm_l26 = t330;
                }
gm_lb21:;
            }
        }
gm_lb19:;
    }
    {
        uint64_t t331 = gm_l21;
        uint64_t t332 = gm_l20;
        gm_t2lqu8jsj511d t333;
        GM_ST(uint64_t, ((uint8_t *)&t333 + 0), t331);
        GM_ST(uint64_t, ((uint8_t *)&t333 + 8), t332);
        F.ret = t333;
        goto gm_fret;
    }
gm_fret:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
gm_fprop:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
}
extern __attribute__((aligned(4))) uint64_t gm_f_fixed_buf_len_gor7a4d(uint32_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_fixed_rppim5r(double a0, uint32_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fixed_rppim5r F;
    double gm_l0; /* x */
    uint32_t gm_l1; /* decimals */
    gm_b16_8 gm_l2; /* buf */
    gm_b16_8 gm_l3; /* sp */
    gm_t43v1gep754th gm_l5; /* parts */
    gm_t2lqu8jsj511d gm_l6; /* ex */
    uint64_t gm_l7; /* n */
    uint64_t gm_l8; /* point */
    uint64_t gm_l9; /* places */
    uint8_t gm_l10; /* carry */
    uint8_t gm_l11; /* neg */
    uint64_t gm_l12; /* int_digits */
    uint64_t gm_l13; /* total */
    uint64_t gm_l14; /* out */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* i */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 2254u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l21;
    uint64_t gm_l22;
    {
        {
            double t16 = gm_l0;
            gm_b16_8 t17 = gm_l2;
            gm_f_special_meo3u57((void *)&gm_l21, t16, t17);
            uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
            if (!t18) {
                goto gm_lb2;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
            gm_l3 = t19;
            gm_b16_8 t20 = gm_l3;
            F.ret = t20;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_t91rshbm1iu79 t21;
    for (size_t i22 = 0; i22 < 1100; i22++) GM_ST(uint8_t, (uint8_t *)&t21 + i22 * 1, ((uint8_t)0ULL));
    F.l4 = t21;
    double t23 = gm_l0;
    gm_t43v1gep754th t24 = GM_CONV(gm_t43v1gep754th, gm_f_decompose_c1606vm(t23));
    gm_l5 = t24;
    uint64_t t25 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    int32_t t26 = GM_LD(int32_t, (((uint8_t *)&gm_l5) + 8));
    void * t27 = (void *)((uint8_t *)&F.l4);
    uint64_t t28 = ((uintptr_t)((uint64_t)1100ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t29;
    GM_ST(void *, (uint8_t *)&t29, (void *)(((uint8_t *)t27 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(t28));
    gm_t2lqu8jsj511d t30 = GM_CONV(gm_t2lqu8jsj511d, gm_f_expand_7rpkqt1(t25, t26, t29));
    gm_l6 = t30;
    uint64_t t31 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
    gm_l7 = t31;
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    gm_l8 = t32;
    uint32_t t33 = gm_l1;
    uint64_t t34 = (uint64_t)t33;
    gm_l9 = t34;
    void * t35 = (void *)((uint8_t *)&F.l4);
    uint64_t t36 = ((uintptr_t)((uint64_t)1100ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t35 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
    uint64_t t38 = gm_l7;
    uint64_t t39 = gm_l8;
    uint64_t t40 = gm_l9;
    uint64_t r41; bool o42 = __builtin_add_overflow(t39, t40, &r41);
    if (o42) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 239, 37);
    uint64_t t43 = r41;
    uint8_t t44 = gm_f_round_digits_4thelh5(t37, t38, t43);
    gm_l10 = t44;
    double t45 = gm_l0;
    uint8_t t46 = (uint8_t)(__builtin_signbit(t45) != 0);
    gm_l11 = t46;
    uint8_t t47 = gm_l10;
    if (t47) {
        uint64_t t48 = gm_l8;
        uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
        if (o50) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 241, 31);
        uint64_t t51 = r49;
        gm_l12 = t51;
    } else {
        uint64_t t52 = gm_l8;
        uint8_t t53 = ((t52 == ((uint64_t)0ULL)));
        if (t53) {
            gm_l22 = ((uint64_t)1ULL);
        } else {
            uint64_t t54 = gm_l8;
            gm_l22 = t54;
        }
        uint64_t t55 = gm_l22;
        gm_l12 = t55;
    }
    uint64_t t56 = gm_l12;
    gm_l13 = t56;
    uint8_t t57 = gm_l11;
    if (t57) {
        uint64_t t58 = gm_l13;
        uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
        if (o60) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 243, 14);
        uint64_t t61 = r59;
        gm_l13 = t61;
    }
    uint64_t t62 = gm_l9;
    uint8_t t63 = (t62 > ((uint64_t)0ULL));
    if (t63) {
        uint64_t t64 = gm_l13;
        uint64_t t65 = gm_l9;
        uint64_t r66; bool o67 = __builtin_add_overflow(t65, ((uint64_t)1ULL), &r66);
        if (o67) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 244, 30);
        uint64_t t68 = r66;
        uint64_t r69; bool o70 = __builtin_add_overflow(t64, t68, &r69);
        if (o70) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 244, 21);
        uint64_t t71 = r69;
        gm_l13 = t71;
    }
    uint64_t t72 = gm_l13;
    uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t74 = (t72 > t73);
    if (t74) {
        gm_b16_8 t75;
        GM_ST(void *, (uint8_t *)&t75, (void *)(gm_sa954a25u62up));
        GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(45));
        gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t75)), GM_LD(uintptr_t, ((uint8_t *)&t75) + 8), gm_srcomg9rbqk7eqo, 245, 26);
    }
    gm_l14 = ((uint64_t)0ULL);
    uint8_t t76 = gm_l11;
    if (t76) {
        void * t77 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t79 = gm_l14;
        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcomg9rbqk7eqo, 248, 9);
        GM_ST(uint8_t, (((uint8_t *)t77) + (uintptr_t)t79 * 1), ((uint8_t)45ULL));
        uint64_t t80 = gm_l14;
        uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)1ULL), &r81);
        if (o82) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 249, 9);
        uint64_t t83 = r81;
        gm_l14 = t83;
    }
    uint8_t t84 = gm_l10;
    if (t84) {
        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t87 = gm_l14;
        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcomg9rbqk7eqo, 252, 9);
        GM_ST(uint8_t, (((uint8_t *)t85) + (uintptr_t)t87 * 1), ((uint8_t)49ULL));
        uint64_t t88 = gm_l14;
        uint64_t r89; bool o90 = __builtin_add_overflow(t88, ((uint64_t)1ULL), &r89);
        if (o90) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 253, 9);
        uint64_t t91 = r89;
        gm_l14 = t91;
    }
    {
        {
            uint64_t t92 = gm_l8;
            uint8_t t93 = ((t92 == ((uint64_t)0ULL)));
            if (!t93) {
                goto gm_lb4;
            }
            uint8_t t94 = gm_l10;
            uint8_t t95 = (uint8_t)!t94;
            if (!t95) {
                goto gm_lb4;
            }
            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint64_t t98 = gm_l14;
            if ((uintptr_t)t98 >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)t98, t97, gm_srcomg9rbqk7eqo, 256, 9);
            GM_ST(uint8_t, (((uint8_t *)t96) + (uintptr_t)t98 * 1), ((uint8_t)48ULL));
            uint64_t t99 = gm_l14;
            uint64_t r100; bool o101 = __builtin_add_overflow(t99, ((uint64_t)1ULL), &r100);
            if (o101) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 257, 9);
            uint64_t t102 = r100;
            gm_l14 = t102;
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    gm_l16 = ((uint64_t)0ULL);
    uint64_t t103 = gm_l8;
    gm_l15 = t103;
    {
        for (;;) {
            uint64_t t104 = gm_l16;
            uint64_t t105 = gm_l15;
            uint8_t t106 = (t104 < t105);
            if (!t106) {
                goto gm_lb5;
            }
            {
                {
                    {
                        uint64_t t107 = gm_l16;
                        gm_l17 = t107;
                        void * t108 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t110 = gm_l14;
                        if ((uintptr_t)t110 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t110, t109, gm_srcomg9rbqk7eqo, 260, 9);
                        uint64_t t111 = gm_l17;
                        if ((uintptr_t)t111 >= (uintptr_t)(((uint64_t)1100ULL))) gm_trap_index((uintptr_t)t111, ((uint64_t)1100ULL), gm_srcomg9rbqk7eqo, 260, 26);
                        uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + (uintptr_t)t111 * 1));
                        uint8_t r113; bool o114 = __builtin_add_overflow(((uint8_t)48ULL), t112, &r113);
                        if (o114) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 260, 20);
                        uint8_t t115 = r113;
                        GM_ST(uint8_t, (((uint8_t *)t108) + (uintptr_t)t110 * 1), t115);
                        uint64_t t116 = gm_l14;
                        uint64_t r117; bool o118 = __builtin_add_overflow(t116, ((uint64_t)1ULL), &r117);
                        if (o118) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 261, 9);
                        uint64_t t119 = r117;
                        gm_l14 = t119;
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srcomg9rbqk7eqo, 259, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t120 = gm_l16;
            uint64_t t121 = (uint64_t)((uint64_t)t120 + (uint64_t)((uint64_t)1ULL));
            gm_l16 = t121;
        }
    }
gm_lb5:;
    uint64_t t122 = gm_l9;
    uint8_t t123 = (t122 > ((uint64_t)0ULL));
    if (t123) {
        void * t124 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t125 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t126 = gm_l14;
        if ((uintptr_t)t126 >= (uintptr_t)(t125)) gm_trap_index((uintptr_t)t126, t125, gm_srcomg9rbqk7eqo, 264, 9);
        GM_ST(uint8_t, (((uint8_t *)t124) + (uintptr_t)t126 * 1), ((uint8_t)46ULL));
        uint64_t t127 = gm_l14;
        uint64_t r128; bool o129 = __builtin_add_overflow(t127, ((uint64_t)1ULL), &r128);
        if (o129) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 265, 9);
        uint64_t t130 = r128;
        gm_l14 = t130;
        gm_l19 = ((uint64_t)0ULL);
        uint64_t t131 = gm_l9;
        gm_l18 = t131;
        {
            for (;;) {
                uint64_t t132 = gm_l19;
                uint64_t t133 = gm_l18;
                uint8_t t134 = (t132 < t133);
                if (!t134) {
                    goto gm_lb10;
                }
                {
                    {
                        {
                            uint64_t t135 = gm_l19;
                            gm_l20 = t135;
                            void * t136 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t138 = gm_l14;
                            if ((uintptr_t)t138 >= (uintptr_t)(t137)) gm_trap_index((uintptr_t)t138, t137, gm_srcomg9rbqk7eqo, 267, 13);
                            void * t139 = (void *)((uint8_t *)&F.l4);
                            uint64_t t140 = ((uintptr_t)((uint64_t)1100ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t141;
                            GM_ST(void *, (uint8_t *)&t141, (void *)(((uint8_t *)t139 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t141 + 8, (uintptr_t)(t140));
                            gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&t141));
                            uint64_t t143 = gm_l7;
                            uint64_t t144 = gm_l8;
                            uint64_t t145 = gm_l20;
                            uint64_t r146; bool o147 = __builtin_add_overflow(t144, t145, &r146);
                            if (o147) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 267, 49);
                            uint64_t t148 = r146;
                            uint8_t t149 = gm_f_digit_at_gkhhkiq(t142, t143, t148);
                            uint8_t r150; bool o151 = __builtin_add_overflow(((uint8_t)48ULL), t149, &r150);
                            if (o151) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 267, 24);
                            uint8_t t152 = r150;
                            GM_ST(uint8_t, (((uint8_t *)t136) + (uintptr_t)t138 * 1), t152);
                            uint64_t t153 = gm_l14;
                            uint64_t r154; bool o155 = __builtin_add_overflow(t153, ((uint64_t)1ULL), &r154);
                            if (o155) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 268, 13);
                            uint64_t t156 = r154;
                            gm_l14 = t156;
                            goto gm_lb13;
                        }
gm_lb14:;
                        gm_trap("no match arm matched the scrutinee", gm_srcomg9rbqk7eqo, 266, 9);
                    }
gm_lb13:;
                }
gm_lb12:;
                uint64_t t157 = gm_l19;
                uint64_t t158 = (uint64_t)((uint64_t)t157 + (uint64_t)((uint64_t)1ULL));
                gm_l19 = t158;
            }
        }
gm_lb10:;
    }
    void * t159 = GM_LD(void *, ((uint8_t *)&gm_l2));
    uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t161 = gm_l14;
    uint64_t t162 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t163 = (uintptr_t)t161;
    if (t162 > t163 || t163 > (uintptr_t)t160) gm_trap_slice(t162, t163, t160, gm_srcomg9rbqk7eqo, 271, 5);
    uint64_t t164 = ((uintptr_t)t161) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t165;
    GM_ST(void *, (uint8_t *)&t165, (void *)(((uint8_t *)t159 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t165 + 8, (uintptr_t)(t164));
    gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)&t165));
    F.ret = t166;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint64_t gm_f_put_u64_ant0p2p(uint64_t a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_put_u64_ant0p2p F;
    uint64_t gm_l0; /* v */
    gm_b16_8 gm_l1; /* d */
    uint64_t gm_l2; /* at */
    uint64_t gm_l3; /* n */
    uint64_t gm_l4; /* t */
    uint64_t gm_l5; /* i */
    uint64_t gm_l6; /* j */
    uint8_t gm_l7; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 423u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t8 = gm_l0;
    gm_l4 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l4;
            uint8_t t10 = (!(t9 == ((uint64_t)0ULL)));
            if (!t10) {
                goto gm_lb1;
            }
            {
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t13 = gm_l2;
                uint64_t t14 = gm_l3;
                uint64_t r15; bool o16 = __builtin_add_overflow(t13, t14, &r15);
                if (o16) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 33, 11);
                uint64_t t17 = r15;
                if ((uintptr_t)t17 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t17, t12, gm_srcomg9rbqk7eqo, 33, 9);
                uint64_t t18 = gm_l4;
                if (((uint64_t)10ULL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 33, 22);
                uint64_t t19 = (uint64_t)(t18 % ((uint64_t)10ULL));
                if (!((uint64_t)(t19) <= 255ULL)) gm_trap("integer conversion out of range", gm_srcomg9rbqk7eqo, 33, 21);
                uint8_t t20 = (uint8_t)t19;
                GM_ST(uint8_t, (((uint8_t *)t11) + (uintptr_t)t17 * 1), t20);
                uint64_t t21 = gm_l4;
                if (((uint64_t)10ULL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 34, 9);
                uint64_t t22 = (uint64_t)(t21 / ((uint64_t)10ULL));
                gm_l4 = t22;
                uint64_t t23 = gm_l3;
                uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
                if (o25) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 35, 9);
                uint64_t t26 = r24;
                gm_l3 = t26;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t27 = gm_l3;
    gm_l6 = t27;
    {
        for (;;) {
            uint64_t t28 = gm_l5;
            uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)1ULL), &r29);
            if (o30) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 39, 11);
            uint64_t t31 = r29;
            uint64_t t32 = gm_l6;
            uint8_t t33 = (t31 < t32);
            if (!t33) {
                goto gm_lb4;
            }
            {
                uint64_t t34 = gm_l6;
                uint64_t x37 = t34;
                uint64_t r35 = (uint64_t)(x37 - ((uint64_t)1ULL)); bool o36 = r35 > x37;
                if (o36) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 40, 9);
                uint64_t t38 = r35;
                gm_l6 = t38;
                void * t39 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t41 = gm_l2;
                uint64_t t42 = gm_l5;
                uint64_t r43; bool o44 = __builtin_add_overflow(t41, t42, &r43);
                if (o44) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 41, 16);
                uint64_t t45 = r43;
                if ((uintptr_t)t45 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t45, t40, gm_srcomg9rbqk7eqo, 41, 14);
                uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)t39) + (uintptr_t)t45 * 1));
                gm_l7 = t46;
                void * t47 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t49 = gm_l2;
                uint64_t t50 = gm_l5;
                uint64_t r51; bool o52 = __builtin_add_overflow(t49, t50, &r51);
                if (o52) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 42, 11);
                uint64_t t53 = r51;
                if ((uintptr_t)t53 >= (uintptr_t)(t48)) gm_trap_index((uintptr_t)t53, t48, gm_srcomg9rbqk7eqo, 42, 9);
                void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t56 = gm_l2;
                uint64_t t57 = gm_l6;
                uint64_t r58; bool o59 = __builtin_add_overflow(t56, t57, &r58);
                if (o59) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 42, 23);
                uint64_t t60 = r58;
                if ((uintptr_t)t60 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t60, t55, gm_srcomg9rbqk7eqo, 42, 21);
                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)t54) + (uintptr_t)t60 * 1));
                GM_ST(uint8_t, (((uint8_t *)t47) + (uintptr_t)t53 * 1), t61);
                void * t62 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t64 = gm_l2;
                uint64_t t65 = gm_l6;
                uint64_t r66; bool o67 = __builtin_add_overflow(t64, t65, &r66);
                if (o67) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 43, 11);
                uint64_t t68 = r66;
                if ((uintptr_t)t68 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t68, t63, gm_srcomg9rbqk7eqo, 43, 9);
                uint8_t t69 = gm_l7;
                GM_ST(uint8_t, (((uint8_t *)t62) + (uintptr_t)t68 * 1), t69);
                uint64_t t70 = gm_l5;
                uint64_t r71; bool o72 = __builtin_add_overflow(t70, ((uint64_t)1ULL), &r71);
                if (o72) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 44, 9);
                uint64_t t73 = r71;
                gm_l5 = t73;
            }
gm_lb6:;
        }
    }
gm_lb4:;
    uint64_t t74 = gm_l3;
    F.ret = t74;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_round_digits_4thelh5(gm_b16_8 a0, uint64_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_round_digits_4thelh5 F;
    gm_b16_8 gm_l0; /* d */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* keep */
    uint8_t gm_l3; /* up */
    uint8_t gm_l4; /* next */
    uint8_t gm_l5; /* rest */
    uint64_t gm_l6; /* i */
    uint64_t gm_l7; /* i */
    void * gm_l8; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 362u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t8 = gm_l2;
    uint64_t t9 = gm_l1;
    uint8_t t10 = (t8 >= t9);
    if (t10) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_l3 = ((uint8_t)0);
    void * t11 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t13 = gm_l2;
    if ((uintptr_t)t13 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t13, t12, gm_srcomg9rbqk7eqo, 163, 13);
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t11) + (uintptr_t)t13 * 1));
    gm_l4 = t14;
    uint8_t t15 = gm_l4;
    uint8_t t16 = (t15 > ((uint8_t)5ULL));
    if (t16) {
        gm_l3 = ((uint8_t)1);
    } else {
        uint8_t t17 = gm_l4;
        uint8_t t18 = ((t17 == ((uint8_t)5ULL)));
        if (t18) {
            gm_l5 = ((uint8_t)0);
            uint64_t t19 = gm_l2;
            uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
            if (o21) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 168, 14);
            uint64_t t22 = r20;
            gm_l6 = t22;
            {
                for (;;) {
                    uint64_t t23 = gm_l6;
                    uint64_t t24 = gm_l1;
                    uint8_t t25 = (t23 < t24);
                    if (!t25) {
                        goto gm_lb1;
                    }
                    {
                        void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t28 = gm_l6;
                        if ((uintptr_t)t28 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t28, t27, gm_srcomg9rbqk7eqo, 170, 16);
                        uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)t28 * 1));
                        uint8_t t30 = (!(t29 == ((uint8_t)0ULL)));
                        if (t30) {
                            gm_l5 = ((uint8_t)1);
                            goto gm_lb1;
                        }
                        uint64_t t31 = gm_l6;
                        uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
                        if (o33) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 174, 13);
                        uint64_t t34 = r32;
                        gm_l6 = t34;
                    }
gm_lb3:;
                }
            }
gm_lb1:;
            uint8_t t35 = gm_l5;
            if (t35) {
                gm_l3 = ((uint8_t)1);
            } else {
                uint64_t t36 = gm_l2;
                uint8_t t37 = (t36 > ((uint64_t)0ULL));
                if (t37) {
                    void * t38 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t40 = gm_l2;
                    uint64_t x43 = t40;
                    uint64_t r41 = (uint64_t)(x43 - ((uint64_t)1ULL)); bool o42 = r41 > x43;
                    if (o42) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 179, 20);
                    uint64_t t44 = r41;
                    if ((uintptr_t)t44 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t44, t39, gm_srcomg9rbqk7eqo, 179, 18);
                    uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)t38) + (uintptr_t)t44 * 1));
                    if (((uint8_t)2ULL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 179, 18);
                    uint8_t t46 = (uint8_t)(t45 % ((uint8_t)2ULL));
                    uint8_t t47 = ((t46 == ((uint8_t)1ULL)));
                    gm_l3 = t47;
                }
            }
        }
    }
    uint8_t t48 = gm_l3;
    uint8_t t49 = (uint8_t)!t48;
    if (t49) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint64_t t50 = gm_l2;
    gm_l7 = t50;
    {
        for (;;) {
            uint64_t t51 = gm_l7;
            uint8_t t52 = (t51 > ((uint64_t)0ULL));
            if (!t52) {
                goto gm_lb4;
            }
            {
                uint64_t t53 = gm_l7;
                uint64_t x56 = t53;
                uint64_t r54 = (uint64_t)(x56 - ((uint64_t)1ULL)); bool o55 = r54 > x56;
                if (o55) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 185, 9);
                uint64_t t57 = r54;
                gm_l7 = t57;
                void * t58 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t60 = gm_l7;
                if ((uintptr_t)t60 >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)t60, t59, gm_srcomg9rbqk7eqo, 186, 12);
                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)t58) + (uintptr_t)t60 * 1));
                uint8_t t62 = ((t61 == ((uint8_t)9ULL)));
                if (t62) {
                    void * t63 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t65 = gm_l7;
                    if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_srcomg9rbqk7eqo, 187, 13);
                    GM_ST(uint8_t, (((uint8_t *)t63) + (uintptr_t)t65 * 1), ((uint8_t)0ULL));
                } else {
                    void * t66 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t68 = gm_l7;
                    if ((uintptr_t)t68 >= (uintptr_t)(t67)) gm_trap_index((uintptr_t)t68, t67, gm_srcomg9rbqk7eqo, 189, 13);
                    void * t69 = (void *)(((uint8_t *)t66) + (uintptr_t)t68 * 1);
                    gm_l8 = t69;
                    void * t70 = gm_l8;
                    void * t71 = gm_l8;
                    uint8_t t72 = GM_LD(uint8_t, ((uint8_t *)t71));
                    uint8_t r73; bool o74 = __builtin_add_overflow(t72, ((uint8_t)1ULL), &r73);
                    if (o74) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 189, 13);
                    uint8_t t75 = r73;
                    GM_ST(uint8_t, ((uint8_t *)t70), t75);
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
            }
gm_lb6:;
        }
    }
gm_lb4:;
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint64_t gm_f_sci_buf_len_tedn1r4(uint32_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_sci_digit_sqvlt0a(const void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sci_digit_sqvlt0a F;
    gm_t88486mk7vrvo gm_l0; /* sd */
    gm_b16_8 gm_l1; /* d */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 143u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l3;
    uint8_t t2 = GM_LD(uint8_t, (((uint8_t *)a0) + 20));
    if (t2) {
        uint64_t t3 = gm_l2;
        uint8_t t4 = ((t3 == ((uint64_t)0ULL)));
        if (t4) {
            gm_l3 = ((uint8_t)1ULL);
        } else {
            gm_l3 = ((uint8_t)0ULL);
        }
        uint8_t t5 = gm_l3;
        F.ret = t5;
        goto gm_fret;
    }
    void * t6 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t8 = GM_LD(uint64_t, ((uint8_t *)a0));
    uint64_t t9 = (uintptr_t)t8;
    uint64_t t10 = (uintptr_t)t7;
    if (t9 > t10 || t10 > (uintptr_t)t7) gm_trap_slice(t9, t10, t7, gm_srcomg9rbqk7eqo, 301, 14);
    uint64_t t11 = ((uintptr_t)t7) - (uintptr_t)t8;
    gm_b16_8 t12;
    GM_ST(void *, (uint8_t *)&t12, (void *)(((uint8_t *)t6 + (uintptr_t)t8 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(t11));
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)a0) + 8));
    uint64_t t14 = gm_l2;
    uint8_t t15 = gm_f_digit_at_gkhhkiq(t12, t13, t14);
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_sci_digit_sqvlt0a_c(gm_cs2rc1d61u3qan a0, gm_b16_8 a1, uint64_t a2) { return gm_f_sci_digit_sqvlt0a(&a0, a1, a2); }
inline __attribute__((aligned(4))) void gm_f_sci_digits_0sasrt8(void *gm_out, double a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sci_digits_0sasrt8 F;
    double gm_l0; /* x */
    uint64_t gm_l1; /* sig */
    gm_b16_8 gm_l2; /* d */
    gm_t43v1gep754th gm_l3; /* parts */
    gm_t2lqu8jsj511d gm_l4; /* ex */
    gm_t88486mk7vrvo gm_l5; /* r */
    GM_STACK_CHECK_SHALLOW(&F, 361u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    double t5 = gm_l0;
    gm_t43v1gep754th t6 = GM_CONV(gm_t43v1gep754th, gm_f_decompose_c1606vm(t5));
    gm_l3 = t6;
    uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
    int32_t t8 = GM_LD(int32_t, (((uint8_t *)&gm_l3) + 8));
    gm_b16_8 t9 = gm_l2;
    gm_t2lqu8jsj511d t10 = GM_CONV(gm_t2lqu8jsj511d, gm_f_expand_7rpkqt1(t7, t8, t9));
    gm_l4 = t10;
    {
        GM_ST(uint8_t, (uint8_t *)&gm_l5 + 21, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l5 + 22, 0);
        GM_ST(uint64_t, ((uint8_t *)&gm_l5 + 0), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&gm_l5 + 8), ((uint64_t)0ULL));
        GM_ST(int32_t, ((uint8_t *)&gm_l5 + 16), ((int32_t)0LL));
        GM_ST(uint8_t, ((uint8_t *)&gm_l5 + 20), ((uint8_t)0));
    }
    uint64_t t11 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
    uint8_t t12 = ((t11 == ((uint64_t)0ULL)));
    if (t12) {
        memmove(gm_out, ((uint8_t *)&gm_l5), 24);
        goto gm_fdone;
    }
    {
        for (;;) {
            void * t13 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
            if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcomg9rbqk7eqo, 290, 11);
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)t15 * 1));
            uint8_t t17 = ((t16 == ((uint8_t)0ULL)));
            if (!t17) {
                goto gm_lb1;
            }
            {
                uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
                if (o20) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 290, 29);
                uint64_t t21 = r19;
                GM_ST(uint64_t, ((uint8_t *)&gm_l5), t21);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t22 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
    uint64_t t23 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    uint64_t x26 = t22;
    uint64_t r24 = (uint64_t)(x26 - t23); bool o25 = r24 > x26;
    if (o25) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 291, 15);
    uint64_t t27 = r24;
    GM_ST(uint64_t, (((uint8_t *)&gm_l5) + 8), t27);
    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    if (!((uint64_t)(t28) <= 2147483647ULL)) gm_trap("integer conversion out of range", gm_srcomg9rbqk7eqo, 292, 13);
    int32_t t29 = (int32_t)t28;
    int32_t r30; bool o31 = __builtin_sub_overflow(t29, ((int32_t)1LL), &r30);
    if (o31) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 292, 13);
    int32_t t32 = r30;
    uint64_t t33 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    if (!((uint64_t)(t33) <= 2147483647ULL)) gm_trap("integer conversion out of range", gm_srcomg9rbqk7eqo, 292, 36);
    int32_t t34 = (int32_t)t33;
    int32_t r35; bool o36 = __builtin_sub_overflow(t32, t34, &r35);
    if (o36) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 292, 13);
    int32_t t37 = r35;
    GM_ST(int32_t, (((uint8_t *)&gm_l5) + 16), t37);
    void * t38 = GM_LD(void *, ((uint8_t *)&gm_l2));
    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t40 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    uint64_t t41 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
    uint64_t t42 = (uintptr_t)t40;
    uint64_t t43 = (uintptr_t)t41;
    if (t42 > t43 || t43 > (uintptr_t)t39) gm_trap_slice(t42, t43, t39, gm_srcomg9rbqk7eqo, 293, 28);
    uint64_t t44 = ((uintptr_t)t41) - (uintptr_t)t40;
    gm_b16_8 t45;
    GM_ST(void *, (uint8_t *)&t45, (void *)(((uint8_t *)t38 + (uintptr_t)t40 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(t44));
    uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t47 = gm_l1;
    uint8_t t48 = gm_f_round_digits_4thelh5(t45, t46, t47);
    GM_ST(uint8_t, (((uint8_t *)&gm_l5) + 20), t48);
    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 20));
    if (t49) {
        int32_t t50 = GM_LD(int32_t, (((uint8_t *)&gm_l5) + 16));
        int32_t r51; bool o52 = __builtin_add_overflow(t50, ((int32_t)1LL), &r51);
        if (o52) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 294, 18);
        int32_t t53 = r51;
        GM_ST(int32_t, (((uint8_t *)&gm_l5) + 16), t53);
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l5), 24);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_cs2rc1d61u3qan gm_f_sci_digits_0sasrt8_c(double a0, uint64_t a1, gm_b16_8 a2) { gm_t88486mk7vrvo gm_r; gm_f_sci_digits_0sasrt8(&gm_r, a0, a1, a2); return GM_CONV(gm_cs2rc1d61u3qan, gm_r); }
inline __attribute__((aligned(4))) gm_b16_8 gm_f_sci_oikoiqs(double a0, uint32_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sci_oikoiqs F;
    double gm_l0; /* x */
    uint32_t gm_l1; /* digits */
    gm_b16_8 gm_l2; /* buf */
    gm_b16_8 gm_l3; /* sp */
    uint64_t gm_l5; /* places */
    gm_t88486mk7vrvo gm_l6; /* sd */
    GM_STACK_CHECK_SHALLOW(&F, 1454u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l7;
    {
        {
            double t4 = gm_l0;
            gm_b16_8 t5 = gm_l2;
            gm_f_special_meo3u57((void *)&gm_l7, t4, t5);
            uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
            gm_l3 = t7;
            gm_b16_8 t8 = gm_l3;
            F.ret = t8;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_t91rshbm1iu79 t9;
        for (size_t i10 = 0; i10 < 1100; i10++) GM_ST(uint8_t, (uint8_t *)&t9 + i10 * 1, ((uint8_t)0ULL));
        F.l4 = t9;
    }
    uint32_t t11 = gm_l1;
    uint64_t t12 = (uint64_t)t11;
    gm_l5 = t12;
    {
        double t13 = gm_l0;
        uint64_t t14 = gm_l5;
        uint64_t r15; bool o16 = __builtin_add_overflow(t14, ((uint64_t)1ULL), &r15);
        if (o16) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 313, 25);
        uint64_t t17 = r15;
        void * t18 = (void *)((uint8_t *)&F.l4);
        uint64_t t19 = ((uintptr_t)((uint64_t)1100ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t20;
        GM_ST(void *, (uint8_t *)&t20, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(t19));
        gm_f_sci_digits_0sasrt8((void *)&gm_l6, t13, t17, t20);
    }
    {
        double t21 = gm_l0;
        uint8_t t22 = (uint8_t)(__builtin_signbit(t21) != 0);
        void * t23 = (void *)((uint8_t *)&F.l4);
        uint64_t t24 = ((uintptr_t)((uint64_t)1100ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t25;
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t23 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
        uint64_t t27 = gm_l5;
        gm_b16_8 t28 = gm_l2;
        gm_b16_8 t29 = gm_f_write_sci_28iudoo(t22, &(*(gm_t88486mk7vrvo *)((uint8_t *)&gm_l6)), t26, t27, t28);
        F.ret = t29;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_special_meo3u57(void *gm_out, double a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_special_meo3u57 F;
    double gm_l0; /* x */
    gm_b16_8 gm_l1; /* buf */
    gm_b16_8 gm_l2; /* text */
    GM_STACK_CHECK_SHALLOW(&F, 365u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l3;
    gm_b16_8 gm_l4;
    double t2 = gm_l0;
    uint8_t t3 = (uint8_t)__builtin_isnan(t2);
    if (t3) {
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sfa86erpod86s));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
        gm_l2 = t4;
    } else {
        double t5 = gm_l0;
        uint8_t t6 = (uint8_t)__builtin_isinf(t5);
        if (t6) {
            double t7 = gm_l0;
            uint8_t t8 = (uint8_t)(__builtin_signbit(t7) != 0);
            if (t8) {
                gm_b16_8 t9;
                GM_ST(void *, (uint8_t *)&t9, (void *)(gm_segch6a5dme9u));
                GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(4));
                gm_l4 = t9;
            } else {
                gm_b16_8 t10;
                GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sns75reqq32d2));
                GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(3));
                gm_l4 = t10;
            }
            gm_b16_8 t11 = gm_l4;
            gm_l3 = t11;
        } else {
            gm_b16_8 t12;
            GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(0));
            gm_l3 = t12;
        }
        gm_b16_8 t13 = gm_l3;
        gm_l2 = t13;
    }
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t15 = ((t14 == ((uint64_t)0ULL)));
    if (t15) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t18 = (t16 > t17);
    if (t18) {
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sa954a25u62up));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(45));
        gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t19)), GM_LD(uintptr_t, ((uint8_t *)&t19) + 8), gm_srcomg9rbqk7eqo, 206, 29);
    }
    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
    gm_b16_8 t25 = gm_l2;
    gm_f_copy_from_f7j6p05(t24, t25);
    void * t26 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t29 = ((uintptr_t)t28) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t30;
    GM_ST(void *, (uint8_t *)&t30, (void *)(((uint8_t *)t26 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(t29));
    gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t31);
    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_special_meo3u57_c(double a0, gm_b16_8 a1) { gm_th2lqbo77pvsc gm_r; gm_f_special_meo3u57(&gm_r, a0, a1); return gm_r; }
__attribute__((aligned(4))) gm_b16_8 gm_f_write_sci_28iudoo(uint8_t a0, const void * a1, gm_b16_8 a2, uint64_t a3, gm_b16_8 a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_sci_28iudoo F;
    uint8_t gm_l0; /* neg */
    gm_t88486mk7vrvo gm_l1; /* sd */
    gm_b16_8 gm_l2; /* d */
    uint64_t gm_l3; /* places */
    gm_b16_8 gm_l4; /* buf */
    uint32_t gm_l5; /* ae */
    uint64_t gm_l6; /* exp_digits */
    uint64_t gm_l7; /* total */
    uint64_t gm_l8; /* out */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    uint64_t gm_l12; /* k */
    uint32_t gm_l13; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 859u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    int32_t gm_l14;
    uint8_t gm_l15;
    int32_t t10 = GM_LD(int32_t, (((uint8_t *)a1) + 16));
    uint8_t t11 = (t10 < ((int32_t)0LL));
    if (t11) {
        int32_t t12 = GM_LD(int32_t, (((uint8_t *)a1) + 16));
        int32_t r13; bool o14 = __builtin_sub_overflow(((int32_t)0LL), t12, &r13);
        if (o14) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 319, 29);
        int32_t t15 = r13;
        gm_l14 = t15;
    } else {
        int32_t t16 = GM_LD(int32_t, (((uint8_t *)a1) + 16));
        gm_l14 = t16;
    }
    int32_t t17 = gm_l14;
    if (!((int64_t)(t17) >= 0 && (int64_t)(t17) <= 4294967295LL)) gm_trap("integer conversion out of range", gm_srcomg9rbqk7eqo, 319, 11);
    uint32_t t18 = (uint32_t)t17;
    gm_l5 = t18;
    uint32_t t19 = gm_l5;
    uint8_t t20 = (t19 >= ((uint32_t)100ULL));
    if (t20) {
        gm_l6 = ((uint64_t)3ULL);
    } else {
        gm_l6 = ((uint64_t)2ULL);
    }
    uint64_t r21; bool o22 = __builtin_add_overflow(((uint64_t)1ULL), ((uint64_t)2ULL), &r21);
    if (o22) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 321, 14);
    uint64_t t23 = r21;
    uint64_t t24 = gm_l6;
    uint64_t r25; bool o26 = __builtin_add_overflow(t23, t24, &r25);
    if (o26) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 321, 14);
    uint64_t t27 = r25;
    gm_l7 = t27;
    uint8_t t28 = gm_l0;
    if (t28) {
        uint64_t t29 = gm_l7;
        uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
        if (o31) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 322, 14);
        uint64_t t32 = r30;
        gm_l7 = t32;
    }
    uint64_t t33 = gm_l3;
    uint8_t t34 = (t33 > ((uint64_t)0ULL));
    if (t34) {
        uint64_t t35 = gm_l7;
        uint64_t t36 = gm_l3;
        uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
        if (o38) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 323, 30);
        uint64_t t39 = r37;
        uint64_t r40; bool o41 = __builtin_add_overflow(t35, t39, &r40);
        if (o41) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 323, 21);
        uint64_t t42 = r40;
        gm_l7 = t42;
    }
    uint64_t t43 = gm_l7;
    uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint8_t t45 = (t43 > t44);
    if (t45) {
        gm_b16_8 t46;
        GM_ST(void *, (uint8_t *)&t46, (void *)(gm_sa954a25u62up));
        GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(45));
        gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t46)), GM_LD(uintptr_t, ((uint8_t *)&t46) + 8), gm_srcomg9rbqk7eqo, 324, 26);
    }
    gm_l8 = ((uint64_t)0ULL);
    uint8_t t47 = gm_l0;
    if (t47) {
        void * t48 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t50 = gm_l8;
        if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srcomg9rbqk7eqo, 327, 9);
        GM_ST(uint8_t, (((uint8_t *)t48) + (uintptr_t)t50 * 1), ((uint8_t)45ULL));
        uint64_t t51 = gm_l8;
        uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
        if (o53) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 328, 9);
        uint64_t t54 = r52;
        gm_l8 = t54;
    }
    void * t55 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint64_t t57 = gm_l8;
    if ((uintptr_t)t57 >= (uintptr_t)(t56)) gm_trap_index((uintptr_t)t57, t56, gm_srcomg9rbqk7eqo, 330, 5);
    gm_b16_8 t58 = gm_l2;
    uint8_t t59 = gm_f_sci_digit_sqvlt0a(&(*(gm_t88486mk7vrvo *)((uint8_t *)a1)), t58, ((uint64_t)0ULL));
    uint8_t r60; bool o61 = __builtin_add_overflow(((uint8_t)48ULL), t59, &r60);
    if (o61) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 330, 16);
    uint8_t t62 = r60;
    GM_ST(uint8_t, (((uint8_t *)t55) + (uintptr_t)t57 * 1), t62);
    uint64_t t63 = gm_l8;
    uint64_t r64; bool o65 = __builtin_add_overflow(t63, ((uint64_t)1ULL), &r64);
    if (o65) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 331, 5);
    uint64_t t66 = r64;
    gm_l8 = t66;
    uint64_t t67 = gm_l3;
    uint8_t t68 = (t67 > ((uint64_t)0ULL));
    if (t68) {
        void * t69 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t71 = gm_l8;
        if ((uintptr_t)t71 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t71, t70, gm_srcomg9rbqk7eqo, 333, 9);
        GM_ST(uint8_t, (((uint8_t *)t69) + (uintptr_t)t71 * 1), ((uint8_t)46ULL));
        uint64_t t72 = gm_l8;
        uint64_t r73; bool o74 = __builtin_add_overflow(t72, ((uint64_t)1ULL), &r73);
        if (o74) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 334, 9);
        uint64_t t75 = r73;
        gm_l8 = t75;
        gm_l10 = ((uint64_t)1ULL);
        uint64_t t76 = gm_l3;
        uint64_t r77; bool o78 = __builtin_add_overflow(t76, ((uint64_t)1ULL), &r77);
        if (o78) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 335, 21);
        uint64_t t79 = r77;
        gm_l9 = t79;
        {
            for (;;) {
                uint64_t t80 = gm_l10;
                uint64_t t81 = gm_l9;
                uint8_t t82 = (t80 < t81);
                if (!t82) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t83 = gm_l10;
                            gm_l11 = t83;
                            void * t84 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t86 = gm_l8;
                            if ((uintptr_t)t86 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t86, t85, gm_srcomg9rbqk7eqo, 336, 13);
                            gm_b16_8 t87 = gm_l2;
                            uint64_t t88 = gm_l11;
                            uint8_t t89 = gm_f_sci_digit_sqvlt0a(&(*(gm_t88486mk7vrvo *)((uint8_t *)a1)), t87, t88);
                            uint8_t r90; bool o91 = __builtin_add_overflow(((uint8_t)48ULL), t89, &r90);
                            if (o91) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 336, 24);
                            uint8_t t92 = r90;
                            GM_ST(uint8_t, (((uint8_t *)t84) + (uintptr_t)t86 * 1), t92);
                            uint64_t t93 = gm_l8;
                            uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
                            if (o95) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 337, 13);
                            uint64_t t96 = r94;
                            gm_l8 = t96;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcomg9rbqk7eqo, 335, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t97 = gm_l10;
                uint64_t t98 = (uint64_t)((uint64_t)t97 + (uint64_t)((uint64_t)1ULL));
                gm_l10 = t98;
            }
        }
gm_lb1:;
    }
    void * t99 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint64_t t101 = gm_l8;
    if ((uintptr_t)t101 >= (uintptr_t)(t100)) gm_trap_index((uintptr_t)t101, t100, gm_srcomg9rbqk7eqo, 340, 5);
    GM_ST(uint8_t, (((uint8_t *)t99) + (uintptr_t)t101 * 1), ((uint8_t)101ULL));
    void * t102 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint64_t t104 = gm_l8;
    uint64_t r105; bool o106 = __builtin_add_overflow(t104, ((uint64_t)1ULL), &r105);
    if (o106) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 341, 9);
    uint64_t t107 = r105;
    if ((uintptr_t)t107 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t107, t103, gm_srcomg9rbqk7eqo, 341, 5);
    int32_t t108 = GM_LD(int32_t, (((uint8_t *)a1) + 16));
    uint8_t t109 = (t108 < ((int32_t)0LL));
    if (t109) {
        gm_l15 = ((uint8_t)45ULL);
    } else {
        gm_l15 = ((uint8_t)43ULL);
    }
    uint8_t t110 = gm_l15;
    GM_ST(uint8_t, (((uint8_t *)t102) + (uintptr_t)t107 * 1), t110);
    uint64_t t111 = gm_l8;
    uint64_t r112; bool o113 = __builtin_add_overflow(t111, ((uint64_t)2ULL), &r112);
    if (o113) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 342, 5);
    uint64_t t114 = r112;
    gm_l8 = t114;
    uint64_t t115 = gm_l6;
    gm_l12 = t115;
    uint32_t t116 = gm_l5;
    gm_l13 = t116;
    {
        for (;;) {
            uint64_t t117 = gm_l12;
            uint8_t t118 = (t117 > ((uint64_t)0ULL));
            if (!t118) {
                goto gm_lb6;
            }
            {
                uint64_t t119 = gm_l12;
                uint64_t x122 = t119;
                uint64_t r120 = (uint64_t)(x122 - ((uint64_t)1ULL)); bool o121 = r120 > x122;
                if (o121) gm_trap("integer overflow in `-`", gm_srcomg9rbqk7eqo, 346, 9);
                uint64_t t123 = r120;
                gm_l12 = t123;
                void * t124 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t125 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t126 = gm_l8;
                uint64_t t127 = gm_l12;
                uint64_t r128; bool o129 = __builtin_add_overflow(t126, t127, &r128);
                if (o129) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 347, 13);
                uint64_t t130 = r128;
                if ((uintptr_t)t130 >= (uintptr_t)(t125)) gm_trap_index((uintptr_t)t130, t125, gm_srcomg9rbqk7eqo, 347, 9);
                uint32_t t131 = gm_l13;
                if (((uint32_t)10ULL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 347, 31);
                uint32_t t132 = (uint32_t)(t131 % ((uint32_t)10ULL));
                if (!((uint64_t)(t132) <= 255ULL)) gm_trap("integer conversion out of range", gm_srcomg9rbqk7eqo, 347, 30);
                uint8_t t133 = (uint8_t)t132;
                uint8_t r134; bool o135 = __builtin_add_overflow(((uint8_t)48ULL), t133, &r134);
                if (o135) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 347, 24);
                uint8_t t136 = r134;
                GM_ST(uint8_t, (((uint8_t *)t124) + (uintptr_t)t130 * 1), t136);
                uint32_t t137 = gm_l13;
                if (((uint32_t)10ULL) == 0) gm_trap("division by zero", gm_srcomg9rbqk7eqo, 348, 9);
                uint32_t t138 = (uint32_t)(t137 / ((uint32_t)10ULL));
                gm_l13 = t138;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    uint64_t t139 = gm_l8;
    uint64_t t140 = gm_l6;
    uint64_t r141; bool o142 = __builtin_add_overflow(t139, t140, &r141);
    if (o142) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 350, 5);
    uint64_t t143 = r141;
    gm_l8 = t143;
    void * t144 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint64_t t146 = gm_l8;
    uint64_t t147 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t148 = (uintptr_t)t146;
    if (t147 > t148 || t148 > (uintptr_t)t145) gm_trap_slice(t147, t148, t145, gm_srcomg9rbqk7eqo, 351, 5);
    uint64_t t149 = ((uintptr_t)t146) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t150;
    GM_ST(void *, (uint8_t *)&t150, (void *)(((uint8_t *)t144 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t150 + 8, (uintptr_t)(t149));
    gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&t150));
    F.ret = t151;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_write_sci_28iudoo_c(uint8_t a0, gm_cs2rc1d61u3qan a1, gm_b16_8 a2, uint64_t a3, gm_b16_8 a4) { return gm_f_write_sci_28iudoo(a0, &a1, a2, a3, a4); }
