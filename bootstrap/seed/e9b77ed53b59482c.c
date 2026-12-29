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
typedef struct { const void *f0; uint8_t f1[8]; } gm_cpr60jghihe_t;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kq7al2b46o7_t;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { unsigned __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_t9p38b040grms;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9p38b040grms) == 32 && _Alignof(gm_t9p38b040grms) == 16 && offsetof(gm_t9p38b040grms, f0) == 0 && offsetof(gm_t9p38b040grms, f1) == 16, "layout of `?u128`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { uint32_t f0; uint32_t f1; gm_t88rcucg1b7uk f2; } gm_tov4mtrfp5e7v;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_tl874t2atnlh3 f0; gm_t88rcucg1b7uk f1; } gm_trlabqsjjp0ds;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(u8, u32)`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_tcmkompbl09il f0; uint8_t f1; uint8_t pe[7]; } gm_t57euh612ligr;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; uint64_t f3; void * f4; gm_tkn42u7na3t81 f5; uint64_t f6; void * f7; gm_t9qkh0rsooc8d f8; uint8_t p9[7]; void * f9; } gm_tjcptv9sagfq8;
typedef struct { uint64_t f0; gm_tov4mtrfp5e7v f1; uint8_t pe[4]; } gm_tji1ull97ruec;
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_tkaapcii86udk f0; uint64_t f1; } gm_to6glrduves6o;
_Static_assert(sizeof(gm_tov4mtrfp5e7v) == 12 && _Alignof(gm_tov4mtrfp5e7v) == 4 && offsetof(gm_tov4mtrfp5e7v, f0) == 0 && offsetof(gm_tov4mtrfp5e7v, f1) == 4 && offsetof(gm_tov4mtrfp5e7v, f2) == 8, "layout of `BitField`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
_Static_assert(sizeof(gm_trlabqsjjp0ds) == 16 && _Alignof(gm_trlabqsjjp0ds) == 4 && offsetof(gm_trlabqsjjp0ds, f0) == 0 && offsetof(gm_trlabqsjjp0ds, f1) == 12, "layout of `(Span, Ty)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t57euh612ligr) == 32 && _Alignof(gm_t57euh612ligr) == 8 && offsetof(gm_t57euh612ligr, f0) == 0 && offsetof(gm_t57euh612ligr, f1) == 24, "layout of `?BitsLayout`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { unsigned __int128 v0; double v1; uint8_t v2; void * v3; gm_tkaapcii86udk v4; gm_to6glrduves6o v5; void * v6; void * v7; void * v8; gm_ttggq7ng4kp3p v9; uint32_t v10; gm_ttggq7ng4kp3p v11; gm_ttggq7ng4kp3p v12; } f1; } gm_t6evimt84lndq;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tjcptv9sagfq8) == 88 && _Alignof(gm_tjcptv9sagfq8) == 8 && offsetof(gm_tjcptv9sagfq8, f0) == 0 && offsetof(gm_tjcptv9sagfq8, f1) == 16 && offsetof(gm_tjcptv9sagfq8, f2) == 28 && offsetof(gm_tjcptv9sagfq8, f3) == 32 && offsetof(gm_tjcptv9sagfq8, f4) == 40 && offsetof(gm_tjcptv9sagfq8, f5) == 48 && offsetof(gm_tjcptv9sagfq8, f6) == 56 && offsetof(gm_tjcptv9sagfq8, f7) == 64 && offsetof(gm_tjcptv9sagfq8, f8) == 72 && offsetof(gm_tjcptv9sagfq8, f9) == 80, "layout of `ConstDef`");
_Static_assert(sizeof(gm_tji1ull97ruec) == 24 && _Alignof(gm_tji1ull97ruec) == 8 && offsetof(gm_tji1ull97ruec, f0) == 0 && offsetof(gm_tji1ull97ruec, f1) == 8, "layout of `(usize, BitField)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_to6glrduves6o) == 32 && _Alignof(gm_to6glrduves6o) == 8 && offsetof(gm_to6glrduves6o, f0) == 0 && offsetof(gm_to6glrduves6o, f1) == 24, "layout of `(start: Place, len: u64)`");
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
typedef struct { void * f0; uint8_t p1[8]; gm_t6evimt84lndq f1; } gm_t2i13nq5toap9;
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_t6evimt84lndq) == 48 && _Alignof(gm_t6evimt84lndq) == 16 && offsetof(gm_t6evimt84lndq, f0) == 0 && offsetof(gm_t6evimt84lndq, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
typedef struct { uint64_t f0; uint8_t p1[8]; gm_t6evimt84lndq f1; } gm_thf8as07kj3uj;
typedef struct { gm_t6evimt84lndq f0; uint8_t f1; uint8_t pe[15]; } gm_tjoi8o798ne9k;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbil905j7kv47 f2; } gm_tn8h8p6g79tcs;
typedef struct { gm_tbil905j7kv47 f0; uint8_t f1; uint8_t pe[7]; } gm_tttf9il9dihkp;
_Static_assert(sizeof(gm_t2i13nq5toap9) == 64 && _Alignof(gm_t2i13nq5toap9) == 16 && offsetof(gm_t2i13nq5toap9, f0) == 0 && offsetof(gm_t2i13nq5toap9, f1) == 16, "layout of `(frame: ^Frame, value: Value)`");
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
typedef struct { void * f0; uint32_t f1; uint8_t p2[4]; gm_tjoi8o798ne9k f2; } gm_ta160mkacvukc;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_tjoi8o798ne9k f1; } gm_tbnj1edh31eaa;
_Static_assert(sizeof(gm_thf8as07kj3uj) == 64 && _Alignof(gm_thf8as07kj3uj) == 16 && offsetof(gm_thf8as07kj3uj, f0) == 0 && offsetof(gm_thf8as07kj3uj, f1) == 16, "layout of `(usize, Value)`");
_Static_assert(sizeof(gm_tjoi8o798ne9k) == 64 && _Alignof(gm_tjoi8o798ne9k) == 16 && offsetof(gm_tjoi8o798ne9k, f0) == 0 && offsetof(gm_tjoi8o798ne9k, f1) == 48, "layout of `?Value`");
_Static_assert(sizeof(gm_tn8h8p6g79tcs) == 72 && _Alignof(gm_tn8h8p6g79tcs) == 8 && offsetof(gm_tn8h8p6g79tcs, f0) == 0 && offsetof(gm_tn8h8p6g79tcs, f1) == 16 && offsetof(gm_tn8h8p6g79tcs, f2) == 24, "layout of `VariantDef`");
typedef struct { uint64_t f0; gm_tn8h8p6g79tcs f1; } gm_tr07c0cocqm1g;
_Static_assert(sizeof(gm_tttf9il9dihkp) == 56 && _Alignof(gm_tttf9il9dihkp) == 8 && offsetof(gm_tttf9il9dihkp, f0) == 0 && offsetof(gm_tttf9il9dihkp, f1) == 48, "layout of `?Int`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_ta160mkacvukc v0; gm_tbl8il92l97ut v1; gm_t2i13nq5toap9 v2; gm_tbnj1edh31eaa v3; void * v4; gm_tbgd14esf0jvi v5; } f1; } gm_t39uai1ajk3qv;
_Static_assert(sizeof(gm_ta160mkacvukc) == 80 && _Alignof(gm_ta160mkacvukc) == 16 && offsetof(gm_ta160mkacvukc, f0) == 0 && offsetof(gm_ta160mkacvukc, f1) == 8 && offsetof(gm_ta160mkacvukc, f2) == 16, "layout of `(frame: ^Frame, label: u32, value: ?Value)`");
_Static_assert(sizeof(gm_tbnj1edh31eaa) == 80 && _Alignof(gm_tbnj1edh31eaa) == 16 && offsetof(gm_tbnj1edh31eaa, f0) == 0 && offsetof(gm_tbnj1edh31eaa, f1) == 16, "layout of `(with_id: u32, value: ?Value)`");
_Static_assert(sizeof(gm_tr07c0cocqm1g) == 80 && _Alignof(gm_tr07c0cocqm1g) == 8 && offsetof(gm_tr07c0cocqm1g, f0) == 0 && offsetof(gm_tr07c0cocqm1g, f1) == 8, "layout of `(usize, VariantDef)`");
_Static_assert(sizeof(gm_t39uai1ajk3qv) == 96 && _Alignof(gm_t39uai1ajk3qv) == 16 && offsetof(gm_t39uai1ajk3qv, f0) == 0 && offsetof(gm_t39uai1ajk3qv, f1) == 16, "layout of `Flow`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; void * v1; } f1; } gm_t7g11k265ojef;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; } f1; } gm_t9j082e6qvnjj;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; uint8_t v1; } f1; } gm_tsg40glpvq01o;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; gm_t6evimt84lndq v1; } f1; } gm_ttk92ufj2f6eh;
_Static_assert(sizeof(gm_t7g11k265ojef) == 112 && _Alignof(gm_t7g11k265ojef) == 16 && offsetof(gm_t7g11k265ojef, f0) == 0 && offsetof(gm_t7g11k265ojef, f1) == 16, "layout of `Flow!^Cell`");
_Static_assert(sizeof(gm_t9j082e6qvnjj) == 112 && _Alignof(gm_t9j082e6qvnjj) == 16 && offsetof(gm_t9j082e6qvnjj, f0) == 0 && offsetof(gm_t9j082e6qvnjj, f1) == 16, "layout of `Flow!()`");
_Static_assert(sizeof(gm_tsg40glpvq01o) == 112 && _Alignof(gm_tsg40glpvq01o) == 16 && offsetof(gm_tsg40glpvq01o, f0) == 0 && offsetof(gm_tsg40glpvq01o, f1) == 16, "layout of `Flow!bool`");
_Static_assert(sizeof(gm_ttk92ufj2f6eh) == 112 && _Alignof(gm_ttk92ufj2f6eh) == 16 && offsetof(gm_ttk92ufj2f6eh, f0) == 0 && offsetof(gm_ttk92ufj2f6eh, f1) == 16, "layout of `Flow!Value`");
struct gm_fr_big_float_jmiufgl {
    gm_frame h;
    gm_tbil905j7kv47 l1; /* i */
    double ret;
};
struct gm_fr_big_of_1cq0qao {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_bits128_jigkui4 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    unsigned __int128 ret;
};
struct gm_fr_bits_of_hithcdi {
    gm_frame h;
    gm_t6evimt84lndq l1; /* v */
    gm_tbil905j7kv47 l6; /* tag */
    gm_t9p38b040grms ret;
};
struct gm_fr_cmp_i1knrgu {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    int32_t ret;
};
struct gm_fr_compare_uncu8t8 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    int32_t ret;
};
struct gm_fr_const_cell_p4adg2s {
    gm_frame h;
    gm_tjcptv9sagfq8 l5; /* c */
    gm_t7g11k265ojef ret;
};
struct gm_fr_const_id_2mlh0og {
    gm_frame h;
    gm_t9805qtonbsag ret;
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
struct gm_fr_display_covn4i2 {
    gm_frame h;
    gm_t6evimt84lndq l1; /* v */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dheabhi_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_equal_hinsj77 {
    gm_frame h;
    gm_t6evimt84lndq l1; /* a */
    gm_t6evimt84lndq l2; /* b */
    gm_tsg40glpvq01o ret;
};
struct gm_fr_field_tys_foan32f {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* out */
    gm_tpautr4br7h3l l10; /* def */
    gm_trqfvmjtt4sij l11; /* out */
    gm_t0mglksrkfa5e l14; /* f */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_find_8gjlcrm {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_72aakis {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_nk9vjph {
    gm_frame h;
    gm_t6evimt84lndq ret;
};
struct gm_fr_fn_s3ukede {
    gm_frame h;
    gm_t6evimt84lndq ret;
};
struct gm_fr_format_9u3jvus {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_g0ibdjv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_q8f0n70 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_from_i128_1n0s49q {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_from_int_ofjuoqh {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* i */
    gm_t5sshbe29di0m ret;
};
struct gm_fr_from_u128_gl5fk0t {
    gm_frame h;
    gm_tbil905j7kv47 ret;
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
struct gm_fr_get_pk8ncss {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_hash_byte_words_gtg9hm1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hash_value_j2e3sqh {
    gm_frame h;
    void * l0; /* m */
    gm_t6evimt84lndq l1; /* v */
    gm_to6glrduves6o l19; /* sl */
    void * l25; /* a */
    gm_t6evimt84lndq l29; /* x */
    gm_t6evimt84lndq l35; /* x */
    gm_tpautr4br7h3l l37; /* def */
    gm_t6evimt84lndq l44; /* x */
    gm_t9j082e6qvnjj ret;
};
struct gm_fr_hash_word_r89fvfg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_key_eq_g427kh8 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_qa443hf {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_less_d82rkss {
    gm_frame h;
    gm_t6evimt84lndq l1; /* a */
    gm_t6evimt84lndq l2; /* b */
    gm_tbil905j7kv47 l11; /* ti */
    gm_tbil905j7kv47 l12; /* tj */
    gm_t6evimt84lndq l25; /* p */
    gm_t6evimt84lndq l26; /* q */
    gm_tsg40glpvq01o ret;
};
struct gm_fr_list_0202sdh_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_payload_ty_mu1ii1k {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_push_0pgacsj_2 {
    gm_frame h;
    gm_t6evimt84lndq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ddqa9t6_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_same_place_1r7qrqk {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_to_decimal_8bshn5b {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_to_f64_4avhrht {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    double ret;
};
struct gm_fr_u8_elems_akjlvj2 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* out */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_unsupported_2seq49l {
    gm_frame h;
    gm_t39uai1ajk3qv ret;
};
struct gm_fr_value_of_bits_03s554h {
    gm_frame h;
    gm_tpautr4br7h3l l6; /* def */
    gm_trqfvmjtt4sij l8; /* elems */
    gm_tn8h8p6g79tcs l22; /* v */
    gm_tjoi8o798ne9k ret;
};
struct gm_fr_variant_tag_4pbamin {
    gm_frame h;
    gm_tttf9il9dihkp ret;
};
struct gm_fr_wrap_bt8r149 {
    gm_frame h;
    unsigned __int128 ret;
};
struct gm_fr_write_decimal_ke367ab {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq1r633cskta(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0);
__attribute__((aligned(4))) void gm_f_bits_layout_u6kkccp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_bits_layout_u6kkccp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_bits_of_hithcdi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_bits_of_hithcdi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1);
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_const_cell_p4adg2s(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_const_cell_p4adg2s_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_id_2mlh0og(void * a0, gm_cseahvg8v7p0vs a1, gm_csguankko4lmhd a2);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
__attribute__((aligned(4))) void gm_f_display_covn4i2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_display_covn4i2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
__attribute__((aligned(4))) void gm_f_equal_hinsj77(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_equal_hinsj77_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint32_t gm_f_field_bits_2ktfm1k(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_field_bits_2ktfm1k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_field_tys_foan32f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_field_tys_foan32f_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_8gjlcrm(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_72aakis(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) void gm_f_fn_nk9vjph(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_fn_s3ukede(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9u3jvus(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9u3jvus_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_c97t5s6(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_c97t5s6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g0ibdjv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g0ibdjv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q8f0n70(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q8f0n70_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
__attribute__((aligned(4))) void gm_f_from_i128_h0hht4t(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
__attribute__((aligned(4))) void gm_f_from_i128_h0hht4t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_pk8ncss(void * a0, gm_trlabqsjjp0ds a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_hash_byte_words_gtg9hm1(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_hash_value_j2e3sqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_hash_value_j2e3sqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) void gm_f_hash_word_r89fvfg(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_ttovhfee8mf28 gm_f_int_info_2r9qb5n(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) __int128 gm_f_int_value_6hmh8tj(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_signed_integer_s66djm7(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_g427kh8(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_qa443hf(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_less_d82rkss(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_less_d82rkss_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_load_nf7o5kl(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_4n5ua3o(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_mask_gbhl4hp(uint32_t a0);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_new_lcff781(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_lcff781_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, const void * a1);
__attribute__((aligned(4))) void gm_f_no_address_pa23074(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_no_address_pa23074_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_offset_nkn711s(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_offset_nkn711s_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint64_t gm_f_pack_ieee_sssgvfm(void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint64_t gm_f_pack_ieee_sssgvfm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_payload_ty_mu1ii1k(void * a0, gm_csguankko4lmhd a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) uint8_t gm_f_same_place_1r7qrqk(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_same_place_1r7qrqk_c(gm_tkaapcii86udk a0, gm_tkaapcii86udk a1);
__attribute__((aligned(4))) void gm_f_scalar_binary_bvc65kt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, const void * a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) void gm_f_scalar_binary_bvc65kt_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, const void * a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) void gm_f_struct_fields_chqu3it(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_trap_jftbss6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_trap_jftbss6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_u8_elems_akjlvj2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_closure a3);
__attribute__((aligned(4))) void gm_f_u8_elems_akjlvj2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_closure a3);
inline __attribute__((aligned(4))) void gm_f_unsupported_2seq49l(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_value_of_bits_03s554h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_value_of_bits_03s554h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_variant_tag_4pbamin(void *gm_out, void * a0, gm_csguankko4lmhd a1, uint32_t a2);
__attribute__((aligned(4))) gm_tttf9il9dihkp gm_f_variant_tag_4pbamin_c(void * a0, gm_csguankko4lmhd a1, uint32_t a2);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_wrap_bt8r149(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) unsigned __int128 gm_f_wrap_u128_tai5qlf(const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
inline uint64_t gm_hash1r633cskta(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash9m6mvtmgde(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashff85ac10o3(const uint8_t *v, uint64_t h);
extern const gm_cpr60jghihe_t gm_cpr60jghihe[1] __attribute__((aligned(8)));
extern const gm_kq7al2b46o7_t gm_kq7al2b46o7[1] __attribute__((aligned(8)));
extern const uint8_t gm_s3o2km4i906va[32];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s8afn1h3asffl[32];
extern const uint8_t gm_s9ofbo8c28rrv[16];
extern const uint8_t gm_sdrg69bmlm0tm[30];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_shq9t6lutffbf[4];
extern const char gm_src08qu1nakvept[];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcoov8ipalkii5[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srfcp96u5v1ui[37];
extern const uint8_t gm_srtm6s969i45s[22];
extern const gm_tmpl gm_tpldrlq7uo0cbrm;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplui184heavke2;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq1r633cskta(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqff85ac10o3(a + 0, b + 0)) return false;
    if (!gm_eq9m6mvtmgde(a + 12, b + 12)) return false;
    return true;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b) {
    return (a[0] != 0) == (b[0] != 0);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint16_t, a) == GM_LD(uint16_t, b);
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq929lennfd3(a + 0, b + 0)) return false;
    if (!gm_eq9oqmmiu8qc(a + 2, b + 2)) return false;
    return true;
}
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_big_float_jmiufgl F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5sshbe29di0m t2;
    gm_f_from_int_ofjuoqh((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3 = gm_f_to_f64_4avhrht((void *)NULL, cx, NULL, &t2);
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
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_big_float_jmiufgl F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5sshbe29di0m t2;
    gm_f_from_int_ofjuoqh_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3 = gm_f_to_f64_4avhrht_sso7d0d((void *)NULL, cx, NULL, &t2);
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
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_big_of_1cq0qao F;
    void * gm_l0; /* m */
    unsigned __int128 gm_l1; /* bits */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_ttovhfee8mf28 gm_l3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    gm_ttovhfee8mf28 t4 = gm_f_int_info_2r9qb5n(t2, GM_CONV(gm_csguankko4lmhd, t3));
    gm_l3 = t4;
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
    if (t5) {
        void * t6 = gm_l0;
        unsigned __int128 t7 = gm_l1;
        gm_t88rcucg1b7uk t8 = gm_l2;
        __int128 t9 = gm_f_int_value_6hmh8tj(t6, t7, GM_CONV(gm_csguankko4lmhd, t8));
        gm_f_from_i128_1n0s49q((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    unsigned __int128 t10 = gm_l1;
    gm_f_from_u128_gl5fk0t((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t10);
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
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_big_of_1cq0qao F;
    void * gm_l0; /* m */
    unsigned __int128 gm_l1; /* bits */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_ttovhfee8mf28 gm_l3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    gm_ttovhfee8mf28 t4 = gm_f_int_info_2r9qb5n(t2, GM_CONV(gm_csguankko4lmhd, t3));
    gm_l3 = t4;
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
    if (t5) {
        void * t6 = gm_l0;
        unsigned __int128 t7 = gm_l1;
        gm_t88rcucg1b7uk t8 = gm_l2;
        __int128 t9 = gm_f_int_value_6hmh8tj(t6, t7, GM_CONV(gm_csguankko4lmhd, t8));
        gm_f_from_i128_1n0s49q_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    unsigned __int128 t10 = gm_l1;
    gm_f_from_u128_gl5fk0t_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t10);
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
inline __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cmp_i1knrgu F;
    GM_STACK_CHECK_SHALLOW(&F, 12u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t t2 = gm_f_compare_uncu8t8(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_compare_uncu8t8 F;
    int32_t gm_l2; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t gm_l3;
    int32_t gm_l4;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (!(t2 == t3));
    if (t4) {
        uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)a0));
        if (t5) {
            gm_l3 = ((int32_t)-1LL);
        } else {
            gm_l3 = ((int32_t)1LL);
        }
        int32_t t6 = gm_l3;
        F.ret = t6;
        goto gm_fret;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
    int32_t t11 = gm_f_mag_cmp_4n5ua3o(t8, t10);
    gm_l2 = t11;
    uint8_t t12 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t12) {
        int32_t t13 = gm_l2;
        if (t13 == ((int32_t)-2147483648LL)) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 174, 22);
        int32_t t14 = (int32_t)((uint32_t)0 - (uint32_t)t13);
        gm_l4 = t14;
    } else {
        int32_t t15 = gm_l2;
        gm_l4 = t15;
    }
    int32_t t16 = gm_l4;
    F.ret = t16;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_id_2mlh0og(void * a0, gm_cseahvg8v7p0vs a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_const_id_2mlh0og F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 2320);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l2;
    gm_trlabqsjjp0ds t6;
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t6 + 12), t5);
    gm_t9805qtonbsag t7 = gm_f_get_pk8ncss(t3, t6);
    F.ret = t7;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dheabhi_2 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_rcd2jln F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)4ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_srcf5u59b6eh8ac, 97, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_8gjlcrm(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_8gjlcrm F;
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
    uint64_t t11 = gm_f_key_hash_qa443hf(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_72aakis(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_72aakis(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_72aakis F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 20);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_g427kh8(t60, t61);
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
inline __attribute__((aligned(4))) void gm_f_fn_nk9vjph(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_fn_nk9vjph F;
    uint64_t gm_l0; /* k */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_hash_value_j2e3sqh *)((&F.h)->up))->l0));
    uint64_t t3 = gm_l0;
    gm_tkaapcii86udk t4;
    gm_f_offset_nkn711s((void *)&t4, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&((struct gm_fr_hash_value_j2e3sqh *)((&F.h)->up))->l19)), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_load_nf7o5kl((void *)&(*(gm_t6evimt84lndq *)gm_out), t2, &t4);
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
inline __attribute__((aligned(4))) void gm_f_fn_s3ukede(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_fn_s3ukede F;
    uint64_t gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_hash_value_j2e3sqh *)((&F.h)->up))->l25));
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint64_t t5 = gm_l0;
    uint64_t t6 = (uint64_t)t5;
    if ((uintptr_t)t6 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t6, t4, gm_src08qu1nakvept, 166, 67);
    memmove(gm_out, (((uint8_t *)t3) + (uintptr_t)t6 * 48), 48);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g0ibdjv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_g0ibdjv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shq9t6lutffbf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldrlq7uo0cbrm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g0ibdjv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_g0ibdjv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shq9t6lutffbf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldrlq7uo0cbrm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q8f0n70(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_q8f0n70 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3o2km4i906va));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(31));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplui184heavke2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q8f0n70_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_q8f0n70 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3o2km4i906va));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(31));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplui184heavke2), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0) {
    struct gm_fr_from_i128_1n0s49q F;
    __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_i128_h0hht4t((void *)&t3, (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0) {
    struct gm_fr_from_i128_1n0s49q F;
    __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_i128_h0hht4t_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_int_ofjuoqh F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l0));
    gm_tbil905j7kv47 t3;
    gm_f_one_08qg1op((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_int_ofjuoqh F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l0));
    gm_tbil905j7kv47 t3;
    gm_f_one_08qg1op_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_gl5fk0t F;
    unsigned __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    unsigned __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u128_pgnduj3((void *)&t3, (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_gl5fk0t F;
    unsigned __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    unsigned __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u128_pgnduj3_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_pk8ncss(void * a0, gm_trlabqsjjp0ds a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_pk8ncss F;
    void * gm_l0; /* m */
    gm_trlabqsjjp0ds gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 157u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_8gjlcrm(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_t9805qtonbsag t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 20) + 16));
    gm_t9805qtonbsag t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[4] = 1;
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
inline __attribute__((aligned(4))) void gm_f_hash_word_r89fvfg(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_hash_word_r89fvfg F;
    void * gm_l0; /* h */
    uint64_t gm_l1; /* x */
    unsigned __int128 gm_l2; /* p */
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
    if (n12 >= 128) gm_trap_shift((uint64_t)n12, "u128", gm_src08qu1nakvept, 14, 25);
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
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_g427kh8(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_g427kh8 F;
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
    gm_trlabqsjjp0ds t12 = GM_LD(gm_trlabqsjjp0ds, ((uint8_t *)t11));
    void * t13 = gm_l1;
    gm_trlabqsjjp0ds t14 = GM_LD(gm_trlabqsjjp0ds, ((uint8_t *)t13));
    uint8_t t15 = (gm_eq1r633cskta(((uint8_t *)&t12), ((uint8_t *)&t14)));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_qa443hf(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_qa443hf F;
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
    gm_trlabqsjjp0ds t12 = GM_LD(gm_trlabqsjjp0ds, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash1r633cskta(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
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
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_2();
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
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_2();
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
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nof7vfj F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rcd2jln();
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
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nof7vfj F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rcd2jln();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_push_k3l9nic F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j4iu2lk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t88rcucg1b7uk t15 = gm_l1;
    GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_push_k3l9nic F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j4iu2lk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t88rcucg1b7uk t15 = gm_l1;
    GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j4iu2lk F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j4iu2lk F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_decimal_8bshn5b F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_write_decimal_ke367ab((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)), t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t5 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t6 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_decimal_8bshn5b F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_write_decimal_ke367ab_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)), t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t5 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t6 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t5);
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
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_f64_4avhrht F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_pack_ieee_sssgvfm((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)a0)), ((uint32_t)53ULL), ((uint32_t)11ULL), ((int64_t)1023LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3;
    memset(&t3, 0, sizeof t3); memcpy(&t3, ((uint8_t *)&t2), sizeof t3 < 8 ? sizeof t3 : 8);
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
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_f64_4avhrht F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_pack_ieee_sssgvfm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)a0)), ((uint32_t)53ULL), ((uint32_t)11ULL), ((int64_t)1023LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3;
    memset(&t3, 0, sizeof t3); memcpy(&t3, ((uint8_t *)&t2), sizeof t3 < 8 ? sizeof t3 : 8);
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
inline __attribute__((aligned(4))) void gm_f_unsupported_2seq49l(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_unsupported_2seq49l F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    gm_l2 = a2;
    gm_tl874t2atnlh3 t2 = gm_l1;
    gm_b16_8 t3 = gm_l2;
    gm_tbgd14esf0jvi t4;
    GM_ST(uint32_t, (uint8_t *)&t4 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t4 + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&t4 + 16), t3);
    memset(&(*(gm_t39uai1ajk3qv *)gm_out), 0, sizeof (*(gm_t39uai1ajk3qv *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t39uai1ajk3qv *)gm_out) + 0), ((uint8_t)5ULL));
    GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&(*(gm_t39uai1ajk3qv *)gm_out) + 16), t4);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) unsigned __int128 gm_f_wrap_bt8r149(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_wrap_bt8r149 F;
    void * gm_l0; /* m */
    unsigned __int128 gm_l1; /* bits */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 140u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    gm_ttovhfee8mf28 gm_l3;
    unsigned __int128 t2 = gm_l1;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_ttovhfee8mf28 t5 = gm_f_int_info_2r9qb5n(t3, GM_CONV(gm_csguankko4lmhd, t4));
    gm_l3 = t5;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
    unsigned __int128 t7 = gm_f_mask_gbhl4hp(t6);
    unsigned __int128 t8 = (unsigned __int128)(t2 & t7);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1) {
    struct gm_fr_write_decimal_ke367ab F;
    void * gm_l1; /* out */
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    void * t2 = gm_l1;
    gm_b0_1 t3 = gm_f_write_oagjfvs((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)), t2, ((uint32_t)10ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1) {
    struct gm_fr_write_decimal_ke367ab F;
    void * gm_l1; /* out */
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    void * t2 = gm_l1;
    gm_b0_1 t3 = gm_f_write_oagjfvs_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)), t2, ((uint32_t)10ULL));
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
inline uint64_t gm_hash1r633cskta(const uint8_t *v, uint64_t h) {
    h = gm_hashff85ac10o3(v + 0, h);
    h = gm_hash9m6mvtmgde(v + 12, h);
    return h;
}
inline uint64_t gm_hash9m6mvtmgde(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    return h;
}
inline uint64_t gm_hashff85ac10o3(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 4));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 8));
    return h;
}
extern __attribute__((aligned(4))) double gm_f_big_float_jmiufgl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) double gm_f_big_float_jmiufgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_bits_of_hithcdi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_bits_of_hithcdi F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint8_t gm_l3; /* b */
    unsigned __int128 gm_l4; /* raw */
    uint32_t gm_l5; /* index */
    void * gm_l7; /* a */
    gm_tcmkompbl09il gm_l8; /* bl */
    gm_b16_8 gm_l9; /* fields */
    unsigned __int128 gm_l10; /* r */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    gm_tov4mtrfp5e7v gm_l14; /* f */
    unsigned __int128 gm_l15; /* x */
    GM_STACK_CHECK(&F, 1061u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t9p38b040grms gm_l16;
    gm_t9p38b040grms gm_l17;
    gm_tttf9il9dihkp gm_l18;
    gm_t57euh612ligr gm_l19;
    gm_th2lqbo77pvsc gm_l20;
    gm_tji1ull97ruec gm_l21;
    gm_t9p38b040grms gm_l22;
    {
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)2ULL));
            if (!t14) {
                goto gm_lb2;
            }
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
            gm_l3 = t15;
            uint8_t t16 = gm_l3;
            if (t16) {
                GM_ST(uint8_t, (uint8_t *)&gm_l17 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l17 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l17 + 20, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l17), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
                ((uint8_t *)&gm_l17)[16] = 1;
            } else {
                GM_ST(uint8_t, (uint8_t *)&gm_l17 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l17 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l17 + 20, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l17), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                ((uint8_t *)&gm_l17)[16] = 1;
            }
            memmove(((uint8_t *)&gm_l16), ((uint8_t *)&gm_l17), 32);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
            if (!t18) {
                goto gm_lb3;
            }
            unsigned __int128 t19 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
            gm_l4 = t19;
            unsigned __int128 t20 = gm_l4;
            void * t21 = gm_l0;
            void * t22 = GM_LD(void *, ((uint8_t *)t21));
            gm_t88rcucg1b7uk t23 = gm_l2;
            uint32_t t24 = gm_f_field_bits_2ktfm1k((void *)NULL, cx, NULL, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            unsigned __int128 t25 = gm_f_mask_gbhl4hp(t24);
            unsigned __int128 t26 = (unsigned __int128)(t20 & t25);
            GM_ST(uint8_t, (uint8_t *)&gm_l16 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l16 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l16 + 20, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l16 + 24, 0);
            GM_ST(unsigned __int128, ((uint8_t *)&gm_l16), t26);
            ((uint8_t *)&gm_l16)[16] = 1;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)10ULL));
            if (!t28) {
                goto gm_lb4;
            }
            uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
            gm_l5 = t29;
            {
                void * t30 = gm_l0;
                gm_t88rcucg1b7uk t31 = gm_l2;
                uint32_t t32 = gm_l5;
                gm_f_variant_tag_4pbamin((void *)&gm_l18, t30, GM_CONV(gm_csguankko4lmhd, t31), t32);
            }
            uint8_t t33 = (uint8_t)((((uint8_t *)&gm_l18))[48] != 0);
            if (t33) {
                memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l18), 48);
            } else {
                memset(&(*(gm_t9p38b040grms *)gm_out), 0, sizeof (*(gm_t9p38b040grms *)gm_out));
                goto gm_fdone;
            }
            {
                unsigned __int128 t34 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l6)));
                void * t35 = gm_l0;
                void * t36 = GM_LD(void *, ((uint8_t *)t35));
                gm_t88rcucg1b7uk t37 = gm_l2;
                uint32_t t38 = gm_f_field_bits_2ktfm1k((void *)NULL, cx, NULL, t36, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                unsigned __int128 t39 = gm_f_mask_gbhl4hp(t38);
                unsigned __int128 t40 = (unsigned __int128)(t34 & t39);
                GM_ST(uint8_t, (uint8_t *)&gm_l16 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l16 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l16 + 20, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 24, 0);
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l16), t40);
                ((uint8_t *)&gm_l16)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)3ULL));
            if (!t42) {
                goto gm_lb5;
            }
            void * t43 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
            gm_l7 = t43;
            {
                void * t44 = gm_l0;
                void * t45 = GM_LD(void *, ((uint8_t *)t44));
                gm_t88rcucg1b7uk t46 = gm_l2;
                gm_f_bits_layout_u6kkccp((void *)&gm_l19, (void *)NULL, cx, NULL, t45, t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l19))[24] != 0);
            if (t47) {
                memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l19), 24);
            } else {
                memset(&(*(gm_t9p38b040grms *)gm_out), 0, sizeof (*(gm_t9p38b040grms *)gm_out));
                goto gm_fdone;
            }
            {
                void * t48 = gm_l0;
                void * t49 = GM_LD(void *, ((uint8_t *)t48));
                gm_t88rcucg1b7uk t50 = gm_l2;
                gm_f_struct_fields_chqu3it((void *)&gm_l20, t49, GM_CONV(gm_csguankko4lmhd, t50));
            }
            uint8_t t51 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
            if (t51) {
                gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                gm_l9 = t52;
            } else {
                memset(&(*(gm_t9p38b040grms *)gm_out), 0, sizeof (*(gm_t9p38b040grms *)gm_out));
                goto gm_fdone;
            }
            gm_l10 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
            gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
            gm_l11 = t53;
            gm_l12 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t54 = gm_l12;
                    uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t56 = (t54 < t55);
                    if (!t56) {
                        goto gm_lb6;
                    }
                    {
                        uint64_t t57 = gm_l12;
                        void * t58 = GM_LD(void *, ((uint8_t *)&gm_l11));
                        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint64_t t60 = gm_l12;
                        gm_tov4mtrfp5e7v t61 = GM_LD(gm_tov4mtrfp5e7v, (((uint8_t *)t58) + (uintptr_t)t60 * 12));
                        GM_ST(uint32_t, (uint8_t *)&gm_l21 + 20, 0);
                        GM_ST(uint64_t, ((uint8_t *)&gm_l21 + 0), t57);
                        GM_ST(gm_tov4mtrfp5e7v, ((uint8_t *)&gm_l21 + 8), t61);
                        {
                            {
                                uint64_t t62 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                                gm_l13 = t62;
                                gm_tov4mtrfp5e7v t63 = GM_LD(gm_tov4mtrfp5e7v, (((uint8_t *)&gm_l21) + 8));
                                gm_l14 = t63;
                                void * t64 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint64_t t66 = gm_l13;
                                if ((uintptr_t)t66 >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)t66, t65, gm_src08qu1nakvept, 56, 16);
                                gm_b16_8 t67 = GM_LD(gm_b16_8, (((uint8_t *)t64) + (uintptr_t)t66 * 40));
                                gm_b16_8 t68;
                                GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sfdbfrv46lihd));
                                GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(1));
                                uint8_t t69 = (gm_eq0iqiubfm7e(((uint8_t *)&t67), ((uint8_t *)&t68)));
                                if (t69) {
                                    goto gm_lb8;
                                }
                                {
                                    void * t70 = gm_l0;
                                    void * t71 = gm_l7;
                                    void * t72 = GM_LD(void *, ((uint8_t *)t71));
                                    uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)t71) + 8));
                                    uint64_t t74 = gm_l13;
                                    if ((uintptr_t)t74 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t74, t73, gm_src08qu1nakvept, 57, 28);
                                    gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l14) + 8));
                                    gm_t6evimt84lndq t76 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t72) + (uintptr_t)t74 * 48));
                                    gm_f_bits_of_hithcdi((void *)&gm_l22, (void *)NULL, cx, NULL, t70, &t76, t75);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t77 = (uint8_t)((((uint8_t *)&gm_l22))[16] != 0);
                                if (t77) {
                                    unsigned __int128 t78 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l22));
                                    gm_l15 = t78;
                                } else {
                                    memset(&(*(gm_t9p38b040grms *)gm_out), 0, sizeof (*(gm_t9p38b040grms *)gm_out));
                                    goto gm_fdone;
                                }
                                unsigned __int128 t79 = gm_l10;
                                unsigned __int128 t80 = gm_l15;
                                uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)&gm_l14) + 4));
                                unsigned __int128 t82 = gm_f_mask_gbhl4hp(t81);
                                unsigned __int128 t83 = (unsigned __int128)(t80 & t82);
                                uint32_t t84 = GM_LD(uint32_t, ((uint8_t *)&gm_l14));
                                unsigned __int128 t85 = (unsigned __int128)t84;
                                unsigned __int128 n86 = (unsigned __int128)t85;
                                if (n86 >= 128) gm_trap_shift((uint64_t)n86, "u128", gm_src08qu1nakvept, 58, 18);
                                unsigned __int128 r87 = (unsigned __int128)((unsigned __int128)t83 << (int)n86);
                                bool o88 = (unsigned __int128)(r87 >> (int)n86) != t83;
                                if (o88) gm_trap("integer overflow in `<<`", gm_src08qu1nakvept, 58, 18);
                                unsigned __int128 t89 = r87;
                                unsigned __int128 t90 = (unsigned __int128)(t79 | t89);
                                gm_l10 = t90;
                                goto gm_lb9;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 55, 9);
                        }
gm_lb9:;
                    }
gm_lb8:;
                    uint64_t t91 = gm_l12;
                    uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
                    gm_l12 = t92;
                }
            }
gm_lb6:;
            {
                unsigned __int128 t93 = gm_l10;
                GM_ST(uint8_t, (uint8_t *)&gm_l16 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l16 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l16 + 20, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 24, 0);
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l16), t93);
                ((uint8_t *)&gm_l16)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            memset(&gm_l16, 0, sizeof gm_l16);
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 44, 69);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l16), 32);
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
__attribute__((aligned(4))) void gm_f_bits_of_hithcdi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_bits_of_hithcdi F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint8_t gm_l3; /* b */
    unsigned __int128 gm_l4; /* raw */
    uint32_t gm_l5; /* index */
    void * gm_l7; /* a */
    gm_tcmkompbl09il gm_l8; /* bl */
    gm_b16_8 gm_l9; /* fields */
    unsigned __int128 gm_l10; /* r */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    gm_tov4mtrfp5e7v gm_l14; /* f */
    unsigned __int128 gm_l15; /* x */
    GM_STACK_CHECK(&F, 1061u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t9p38b040grms gm_l16;
    gm_t9p38b040grms gm_l17;
    gm_tttf9il9dihkp gm_l18;
    gm_t57euh612ligr gm_l19;
    gm_th2lqbo77pvsc gm_l20;
    gm_tji1ull97ruec gm_l21;
    gm_t9p38b040grms gm_l22;
    {
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)2ULL));
            if (!t14) {
                goto gm_lb2;
            }
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
            gm_l3 = t15;
            uint8_t t16 = gm_l3;
            if (t16) {
                GM_ST(uint8_t, (uint8_t *)&gm_l17 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l17 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l17 + 20, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l17), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
                ((uint8_t *)&gm_l17)[16] = 1;
            } else {
                GM_ST(uint8_t, (uint8_t *)&gm_l17 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l17 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l17 + 20, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l17), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                ((uint8_t *)&gm_l17)[16] = 1;
            }
            memmove(((uint8_t *)&gm_l16), ((uint8_t *)&gm_l17), 32);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
            if (!t18) {
                goto gm_lb3;
            }
            unsigned __int128 t19 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
            gm_l4 = t19;
            unsigned __int128 t20 = gm_l4;
            void * t21 = gm_l0;
            void * t22 = GM_LD(void *, ((uint8_t *)t21));
            gm_t88rcucg1b7uk t23 = gm_l2;
            uint32_t t24 = gm_f_field_bits_2ktfm1k_sso7d0d((void *)NULL, cx, NULL, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            unsigned __int128 t25 = gm_f_mask_gbhl4hp(t24);
            unsigned __int128 t26 = (unsigned __int128)(t20 & t25);
            GM_ST(uint8_t, (uint8_t *)&gm_l16 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l16 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l16 + 20, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l16 + 24, 0);
            GM_ST(unsigned __int128, ((uint8_t *)&gm_l16), t26);
            ((uint8_t *)&gm_l16)[16] = 1;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)10ULL));
            if (!t28) {
                goto gm_lb4;
            }
            uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
            gm_l5 = t29;
            {
                void * t30 = gm_l0;
                gm_t88rcucg1b7uk t31 = gm_l2;
                uint32_t t32 = gm_l5;
                gm_f_variant_tag_4pbamin((void *)&gm_l18, t30, GM_CONV(gm_csguankko4lmhd, t31), t32);
            }
            uint8_t t33 = (uint8_t)((((uint8_t *)&gm_l18))[48] != 0);
            if (t33) {
                memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l18), 48);
            } else {
                memset(&(*(gm_t9p38b040grms *)gm_out), 0, sizeof (*(gm_t9p38b040grms *)gm_out));
                goto gm_fdone;
            }
            {
                unsigned __int128 t34 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l6)));
                void * t35 = gm_l0;
                void * t36 = GM_LD(void *, ((uint8_t *)t35));
                gm_t88rcucg1b7uk t37 = gm_l2;
                uint32_t t38 = gm_f_field_bits_2ktfm1k_sso7d0d((void *)NULL, cx, NULL, t36, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                unsigned __int128 t39 = gm_f_mask_gbhl4hp(t38);
                unsigned __int128 t40 = (unsigned __int128)(t34 & t39);
                GM_ST(uint8_t, (uint8_t *)&gm_l16 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l16 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l16 + 20, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 24, 0);
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l16), t40);
                ((uint8_t *)&gm_l16)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)3ULL));
            if (!t42) {
                goto gm_lb5;
            }
            void * t43 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
            gm_l7 = t43;
            {
                void * t44 = gm_l0;
                void * t45 = GM_LD(void *, ((uint8_t *)t44));
                gm_t88rcucg1b7uk t46 = gm_l2;
                gm_f_bits_layout_u6kkccp_sso7d0d((void *)&gm_l19, (void *)NULL, cx, NULL, t45, t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l19))[24] != 0);
            if (t47) {
                memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l19), 24);
            } else {
                memset(&(*(gm_t9p38b040grms *)gm_out), 0, sizeof (*(gm_t9p38b040grms *)gm_out));
                goto gm_fdone;
            }
            {
                void * t48 = gm_l0;
                void * t49 = GM_LD(void *, ((uint8_t *)t48));
                gm_t88rcucg1b7uk t50 = gm_l2;
                gm_f_struct_fields_chqu3it((void *)&gm_l20, t49, GM_CONV(gm_csguankko4lmhd, t50));
            }
            uint8_t t51 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
            if (t51) {
                gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                gm_l9 = t52;
            } else {
                memset(&(*(gm_t9p38b040grms *)gm_out), 0, sizeof (*(gm_t9p38b040grms *)gm_out));
                goto gm_fdone;
            }
            gm_l10 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
            gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
            gm_l11 = t53;
            gm_l12 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t54 = gm_l12;
                    uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t56 = (t54 < t55);
                    if (!t56) {
                        goto gm_lb6;
                    }
                    {
                        uint64_t t57 = gm_l12;
                        void * t58 = GM_LD(void *, ((uint8_t *)&gm_l11));
                        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint64_t t60 = gm_l12;
                        gm_tov4mtrfp5e7v t61 = GM_LD(gm_tov4mtrfp5e7v, (((uint8_t *)t58) + (uintptr_t)t60 * 12));
                        GM_ST(uint32_t, (uint8_t *)&gm_l21 + 20, 0);
                        GM_ST(uint64_t, ((uint8_t *)&gm_l21 + 0), t57);
                        GM_ST(gm_tov4mtrfp5e7v, ((uint8_t *)&gm_l21 + 8), t61);
                        {
                            {
                                uint64_t t62 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                                gm_l13 = t62;
                                gm_tov4mtrfp5e7v t63 = GM_LD(gm_tov4mtrfp5e7v, (((uint8_t *)&gm_l21) + 8));
                                gm_l14 = t63;
                                void * t64 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint64_t t66 = gm_l13;
                                if ((uintptr_t)t66 >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)t66, t65, gm_src08qu1nakvept, 56, 16);
                                gm_b16_8 t67 = GM_LD(gm_b16_8, (((uint8_t *)t64) + (uintptr_t)t66 * 40));
                                gm_b16_8 t68;
                                GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sfdbfrv46lihd));
                                GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(1));
                                uint8_t t69 = (gm_eq0iqiubfm7e(((uint8_t *)&t67), ((uint8_t *)&t68)));
                                if (t69) {
                                    goto gm_lb8;
                                }
                                {
                                    void * t70 = gm_l0;
                                    void * t71 = gm_l7;
                                    void * t72 = GM_LD(void *, ((uint8_t *)t71));
                                    uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)t71) + 8));
                                    uint64_t t74 = gm_l13;
                                    if ((uintptr_t)t74 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t74, t73, gm_src08qu1nakvept, 57, 28);
                                    gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l14) + 8));
                                    gm_t6evimt84lndq t76 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t72) + (uintptr_t)t74 * 48));
                                    gm_f_bits_of_hithcdi_sso7d0d((void *)&gm_l22, (void *)NULL, cx, NULL, t70, &t76, t75);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t77 = (uint8_t)((((uint8_t *)&gm_l22))[16] != 0);
                                if (t77) {
                                    unsigned __int128 t78 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l22));
                                    gm_l15 = t78;
                                } else {
                                    memset(&(*(gm_t9p38b040grms *)gm_out), 0, sizeof (*(gm_t9p38b040grms *)gm_out));
                                    goto gm_fdone;
                                }
                                unsigned __int128 t79 = gm_l10;
                                unsigned __int128 t80 = gm_l15;
                                uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)&gm_l14) + 4));
                                unsigned __int128 t82 = gm_f_mask_gbhl4hp(t81);
                                unsigned __int128 t83 = (unsigned __int128)(t80 & t82);
                                uint32_t t84 = GM_LD(uint32_t, ((uint8_t *)&gm_l14));
                                unsigned __int128 t85 = (unsigned __int128)t84;
                                unsigned __int128 n86 = (unsigned __int128)t85;
                                if (n86 >= 128) gm_trap_shift((uint64_t)n86, "u128", gm_src08qu1nakvept, 58, 18);
                                unsigned __int128 r87 = (unsigned __int128)((unsigned __int128)t83 << (int)n86);
                                bool o88 = (unsigned __int128)(r87 >> (int)n86) != t83;
                                if (o88) gm_trap("integer overflow in `<<`", gm_src08qu1nakvept, 58, 18);
                                unsigned __int128 t89 = r87;
                                unsigned __int128 t90 = (unsigned __int128)(t79 | t89);
                                gm_l10 = t90;
                                goto gm_lb9;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 55, 9);
                        }
gm_lb9:;
                    }
gm_lb8:;
                    uint64_t t91 = gm_l12;
                    uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
                    gm_l12 = t92;
                }
            }
gm_lb6:;
            {
                unsigned __int128 t93 = gm_l10;
                GM_ST(uint8_t, (uint8_t *)&gm_l16 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l16 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l16 + 20, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 24, 0);
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l16), t93);
                ((uint8_t *)&gm_l16)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            memset(&gm_l16, 0, sizeof gm_l16);
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 44, 69);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l16), 32);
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
inline __attribute__((aligned(4))) void gm_f_const_cell_p4adg2s(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_const_cell_p4adg2s F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_tl874t2atnlh3 gm_l3; /* use_span */
    uint32_t gm_l4; /* id */
    GM_STACK_CHECK(&F, 796u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9805qtonbsag gm_l6;
    gm_t7g11k265ojef gm_l7;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    gm_tl874t2atnlh3 t9 = gm_l1;
    gm_t88rcucg1b7uk t10 = gm_l2;
    gm_t9805qtonbsag t11 = gm_f_const_id_2mlh0og(t8, GM_CONV(gm_cseahvg8v7p0vs, t9), GM_CONV(gm_csguankko4lmhd, t10));
    gm_l6 = t11;
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
    if (t12) {
        uint32_t t13 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
        gm_l4 = t13;
    } else {
        void * t14 = gm_l0;
        gm_tl874t2atnlh3 t15 = gm_l3;
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(gm_sdrg69bmlm0tm));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(29));
        gm_t39uai1ajk3qv t17;
        gm_f_unsupported_2seq49l((void *)&t17, t14, GM_CONV(gm_cseahvg8v7p0vs, t15), t16);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t7g11k265ojef *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t7g11k265ojef *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t7g11k265ojef *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t7g11k265ojef *)gm_out) + 8, 0);
        ((uint8_t *)&(*(gm_t7g11k265ojef *)gm_out))[0] = 1;
        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t7g11k265ojef *)gm_out) + 16), t17);
        goto gm_fdone;
    }
    {
        void * t18 = gm_l0;
        void * t19 = GM_LD(void *, ((uint8_t *)t18));
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 2280));
        uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 2280) + 8));
        uint32_t t22 = gm_l4;
        if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_src08qu1nakvept, 389, 10);
        memmove(((uint8_t *)&F.l5), (((uint8_t *)t20) + (uintptr_t)t22 * 88), 88);
    }
    {
        {
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 72) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)2ULL));
            if (!t24) {
                goto gm_lb2;
            }
            uint8_t t25 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 80)) != 0);
            if (!t25) gm_trap("unwrap of null", gm_src08qu1nakvept, 391, 18);
            void * t26 = GM_LD(void *, (((uint8_t *)&F.l5) + 80));
            memset(&gm_l7, 0, sizeof gm_l7);
            ((uint8_t *)&gm_l7)[0] = 0;
            GM_ST(void *, ((uint8_t *)&gm_l7 + 16), t26);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 72) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)1ULL));
            if (!t28) {
                goto gm_lb3;
            }
            {
                void * t29 = gm_l0;
                gm_tl874t2atnlh3 t30 = gm_l3;
                gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                gm_tnpifv20irnph t32;
                GM_ST(gm_b16_8, ((uint8_t *)&t32 + 0), t31);
                gm_b16_8 t33 = gm_f_format_q8f0n70((void *)NULL, cx, NULL, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
                gm_t39uai1ajk3qv t35;
                gm_f_trap_jftbss6((void *)&t35, (void *)NULL, cx, NULL, t29, t30, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l7 + 8, 0);
                ((uint8_t *)&gm_l7)[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l7 + 16), t35);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 72) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
            if (!t37) {
                goto gm_lb4;
            }
            {
                void * t38 = gm_l0;
                gm_tl874t2atnlh3 t39 = gm_l3;
                gm_b16_8 t40;
                GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sdrg69bmlm0tm));
                GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(29));
                gm_t39uai1ajk3qv t41;
                gm_f_unsupported_2seq49l((void *)&t41, t38, GM_CONV(gm_cseahvg8v7p0vs, t39), t40);
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l7 + 8, 0);
                ((uint8_t *)&gm_l7)[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l7 + 16), t41);
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            {
                gm_t39uai1ajk3qv t42;
                memset(&t42, 0, sizeof t42);
                GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)6ULL));
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l7 + 8, 0);
                ((uint8_t *)&gm_l7)[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l7 + 16), t42);
            }
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 390, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l7), 112);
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
inline __attribute__((aligned(4))) void gm_f_const_cell_p4adg2s_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_const_cell_p4adg2s F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_tl874t2atnlh3 gm_l3; /* use_span */
    uint32_t gm_l4; /* id */
    GM_STACK_CHECK(&F, 796u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9805qtonbsag gm_l6;
    gm_t7g11k265ojef gm_l7;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    gm_tl874t2atnlh3 t9 = gm_l1;
    gm_t88rcucg1b7uk t10 = gm_l2;
    gm_t9805qtonbsag t11 = gm_f_const_id_2mlh0og(t8, GM_CONV(gm_cseahvg8v7p0vs, t9), GM_CONV(gm_csguankko4lmhd, t10));
    gm_l6 = t11;
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
    if (t12) {
        uint32_t t13 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
        gm_l4 = t13;
    } else {
        void * t14 = gm_l0;
        gm_tl874t2atnlh3 t15 = gm_l3;
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(gm_sdrg69bmlm0tm));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(29));
        gm_t39uai1ajk3qv t17;
        gm_f_unsupported_2seq49l((void *)&t17, t14, GM_CONV(gm_cseahvg8v7p0vs, t15), t16);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t7g11k265ojef *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t7g11k265ojef *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t7g11k265ojef *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t7g11k265ojef *)gm_out) + 8, 0);
        ((uint8_t *)&(*(gm_t7g11k265ojef *)gm_out))[0] = 1;
        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t7g11k265ojef *)gm_out) + 16), t17);
        goto gm_fdone;
    }
    {
        void * t18 = gm_l0;
        void * t19 = GM_LD(void *, ((uint8_t *)t18));
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 2280));
        uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 2280) + 8));
        uint32_t t22 = gm_l4;
        if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_src08qu1nakvept, 389, 10);
        memmove(((uint8_t *)&F.l5), (((uint8_t *)t20) + (uintptr_t)t22 * 88), 88);
    }
    {
        {
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 72) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)2ULL));
            if (!t24) {
                goto gm_lb2;
            }
            uint8_t t25 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 80)) != 0);
            if (!t25) gm_trap("unwrap of null", gm_src08qu1nakvept, 391, 18);
            void * t26 = GM_LD(void *, (((uint8_t *)&F.l5) + 80));
            memset(&gm_l7, 0, sizeof gm_l7);
            ((uint8_t *)&gm_l7)[0] = 0;
            GM_ST(void *, ((uint8_t *)&gm_l7 + 16), t26);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 72) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)1ULL));
            if (!t28) {
                goto gm_lb3;
            }
            {
                void * t29 = gm_l0;
                gm_tl874t2atnlh3 t30 = gm_l3;
                gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                gm_tnpifv20irnph t32;
                GM_ST(gm_b16_8, ((uint8_t *)&t32 + 0), t31);
                gm_b16_8 t33 = gm_f_format_q8f0n70_sso7d0d((void *)NULL, cx, NULL, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
                gm_t39uai1ajk3qv t35;
                gm_f_trap_jftbss6_sso7d0d((void *)&t35, (void *)NULL, cx, NULL, t29, t30, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l7 + 8, 0);
                ((uint8_t *)&gm_l7)[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l7 + 16), t35);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 72) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
            if (!t37) {
                goto gm_lb4;
            }
            {
                void * t38 = gm_l0;
                gm_tl874t2atnlh3 t39 = gm_l3;
                gm_b16_8 t40;
                GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sdrg69bmlm0tm));
                GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(29));
                gm_t39uai1ajk3qv t41;
                gm_f_unsupported_2seq49l((void *)&t41, t38, GM_CONV(gm_cseahvg8v7p0vs, t39), t40);
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l7 + 8, 0);
                ((uint8_t *)&gm_l7)[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l7 + 16), t41);
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            {
                gm_t39uai1ajk3qv t42;
                memset(&t42, 0, sizeof t42);
                GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)6ULL));
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l7 + 8, 0);
                ((uint8_t *)&gm_l7)[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l7 + 16), t42);
            }
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 390, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l7), 112);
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
inline __attribute__((aligned(4))) void gm_f_display_covn4i2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_display_covn4i2 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l2; /* t */
    unsigned __int128 gm_l3; /* bits */
    uint8_t gm_l4; /* b */
    uint32_t gm_l5; /* index */
    uint32_t gm_l6; /* id */
    gm_b16_8 gm_l7; /* variants */
    GM_STACK_CHECK(&F, 432u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l8;
    {
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)0ULL));
            if (!t12) {
                goto gm_lb2;
            }
            unsigned __int128 t13 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
            gm_l3 = t13;
            void * t14 = gm_l0;
            void * t15 = GM_LD(void *, ((uint8_t *)t14));
            void * t16 = (void *)(((uint8_t *)t15) + 8);
            gm_t88rcucg1b7uk t17 = gm_l2;
            uint8_t t18 = gm_f_is_integer_8d4f9ek(t16, GM_CONV(gm_csguankko4lmhd, t17));
            if (t18) {
                void * t19 = gm_l0;
                unsigned __int128 t20 = gm_l3;
                gm_t88rcucg1b7uk t21 = gm_l2;
                gm_tbil905j7kv47 t22;
                gm_f_big_of_1cq0qao((void *)&t22, (void *)NULL, cx, NULL, t19, t20, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t23 = gm_f_to_decimal_8bshn5b((void *)NULL, cx, NULL, &t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t23);
                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)2ULL));
            if (!t25) {
                goto gm_lb3;
            }
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
            gm_l4 = t26;
            uint8_t t27 = gm_l4;
            gm_t9qkh0rsooc8d t28;
            GM_ST(uint8_t, ((uint8_t *)&t28 + 0), t27);
            gm_b16_8 t29 = gm_f_format_9u3jvus((void *)NULL, cx, NULL, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t29);
            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
            goto gm_fdone;
        }
gm_lb3:;
        {
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)10ULL));
            if (!t31) {
                goto gm_lb4;
            }
            uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
            gm_l5 = t32;
            uint8_t t33 = (uint8_t)(GM_LD(void *, ((((uint8_t *)&F.l1) + 16) + 8)) != 0);
            if (t33) {
                goto gm_lb4;
            }
            {
                {
                    void * t34 = gm_l0;
                    void * t35 = GM_LD(void *, ((uint8_t *)t34));
                    void * t36 = (void *)(((uint8_t *)t35) + 8);
                    gm_t88rcucg1b7uk t37 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l8, t36, GM_CONV(gm_csguankko4lmhd, t37));
                    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)17ULL));
                    if (!t39) {
                        goto gm_lb6;
                    }
                    uint32_t t40 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
                    gm_l6 = t40;
                    {
                        {
                            void * t41 = gm_l0;
                            void * t42 = GM_LD(void *, ((uint8_t *)t41));
                            void * t43 = GM_LD(void *, (((uint8_t *)t42) + 1200));
                            uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 1200) + 8));
                            uint32_t t45 = gm_l6;
                            if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_src08qu1nakvept, 373, 35);
                            uint8_t t46 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 208) + 24) + 0));
                            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)1ULL));
                            if (!t47) {
                                goto gm_lb8;
                            }
                            gm_b16_8 t48 = GM_LD(gm_b16_8, ((((((uint8_t *)t43) + (uintptr_t)t45 * 208) + 24) + 8) + 8));
                            gm_l7 = t48;
                            void * t49 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint32_t t51 = gm_l5;
                            if ((uintptr_t)t51 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t51, t50, gm_src08qu1nakvept, 374, 38);
                            gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)t49) + (uintptr_t)t51 * 72));
                            gm_tnpifv20irnph t53;
                            GM_ST(gm_b16_8, ((uint8_t *)&t53 + 0), t52);
                            gm_b16_8 t54 = gm_f_format_g0ibdjv((void *)NULL, cx, NULL, t53);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t54);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
gm_lb8:;
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                    }
gm_lb7:;
                }
gm_lb6:;
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
            }
gm_lb5:;
        }
gm_lb4:;
        {
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 368, 5);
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
inline __attribute__((aligned(4))) void gm_f_display_covn4i2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_display_covn4i2 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l2; /* t */
    unsigned __int128 gm_l3; /* bits */
    uint8_t gm_l4; /* b */
    uint32_t gm_l5; /* index */
    uint32_t gm_l6; /* id */
    gm_b16_8 gm_l7; /* variants */
    GM_STACK_CHECK(&F, 432u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l8;
    {
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)0ULL));
            if (!t12) {
                goto gm_lb2;
            }
            unsigned __int128 t13 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
            gm_l3 = t13;
            void * t14 = gm_l0;
            void * t15 = GM_LD(void *, ((uint8_t *)t14));
            void * t16 = (void *)(((uint8_t *)t15) + 8);
            gm_t88rcucg1b7uk t17 = gm_l2;
            uint8_t t18 = gm_f_is_integer_8d4f9ek(t16, GM_CONV(gm_csguankko4lmhd, t17));
            if (t18) {
                void * t19 = gm_l0;
                unsigned __int128 t20 = gm_l3;
                gm_t88rcucg1b7uk t21 = gm_l2;
                gm_tbil905j7kv47 t22;
                gm_f_big_of_1cq0qao_sso7d0d((void *)&t22, (void *)NULL, cx, NULL, t19, t20, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t23 = gm_f_to_decimal_8bshn5b_sso7d0d((void *)NULL, cx, NULL, &t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t23);
                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)2ULL));
            if (!t25) {
                goto gm_lb3;
            }
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
            gm_l4 = t26;
            uint8_t t27 = gm_l4;
            gm_t9qkh0rsooc8d t28;
            GM_ST(uint8_t, ((uint8_t *)&t28 + 0), t27);
            gm_b16_8 t29 = gm_f_format_9u3jvus_sso7d0d((void *)NULL, cx, NULL, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t29);
            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
            goto gm_fdone;
        }
gm_lb3:;
        {
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)10ULL));
            if (!t31) {
                goto gm_lb4;
            }
            uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
            gm_l5 = t32;
            uint8_t t33 = (uint8_t)(GM_LD(void *, ((((uint8_t *)&F.l1) + 16) + 8)) != 0);
            if (t33) {
                goto gm_lb4;
            }
            {
                {
                    void * t34 = gm_l0;
                    void * t35 = GM_LD(void *, ((uint8_t *)t34));
                    void * t36 = (void *)(((uint8_t *)t35) + 8);
                    gm_t88rcucg1b7uk t37 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l8, t36, GM_CONV(gm_csguankko4lmhd, t37));
                    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)17ULL));
                    if (!t39) {
                        goto gm_lb6;
                    }
                    uint32_t t40 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
                    gm_l6 = t40;
                    {
                        {
                            void * t41 = gm_l0;
                            void * t42 = GM_LD(void *, ((uint8_t *)t41));
                            void * t43 = GM_LD(void *, (((uint8_t *)t42) + 1200));
                            uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 1200) + 8));
                            uint32_t t45 = gm_l6;
                            if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_src08qu1nakvept, 373, 35);
                            uint8_t t46 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 208) + 24) + 0));
                            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)1ULL));
                            if (!t47) {
                                goto gm_lb8;
                            }
                            gm_b16_8 t48 = GM_LD(gm_b16_8, ((((((uint8_t *)t43) + (uintptr_t)t45 * 208) + 24) + 8) + 8));
                            gm_l7 = t48;
                            void * t49 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint32_t t51 = gm_l5;
                            if ((uintptr_t)t51 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t51, t50, gm_src08qu1nakvept, 374, 38);
                            gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)t49) + (uintptr_t)t51 * 72));
                            gm_tnpifv20irnph t53;
                            GM_ST(gm_b16_8, ((uint8_t *)&t53 + 0), t52);
                            gm_b16_8 t54 = gm_f_format_g0ibdjv_sso7d0d((void *)NULL, cx, NULL, t53);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t54);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
gm_lb8:;
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                    }
gm_lb7:;
                }
gm_lb6:;
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
            }
gm_lb5:;
        }
gm_lb4:;
        {
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 368, 5);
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
__attribute__((aligned(4))) void gm_f_equal_hinsj77(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_equal_hinsj77 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    unsigned __int128 gm_l6; /* x */
    unsigned __int128 gm_l7; /* y */
    double gm_l8; /* x */
    double gm_l9; /* y */
    uint8_t gm_l10; /* x */
    uint8_t gm_l11; /* y */
    uint32_t gm_l12; /* f */
    uint32_t gm_l13; /* g */
    void * gm_l14; /* x */
    void * gm_l15; /* y */
    gm_t88rcucg1b7uk gm_l16; /* inner */
    void * gm_l17; /* x */
    void * gm_l18; /* y */
    gm_t88rcucg1b7uk gm_l19; /* ok */
    void * gm_l20; /* x */
    void * gm_l21; /* y */
    gm_t88rcucg1b7uk gm_l22; /* err */
    uint32_t gm_l23; /* index */
    void * gm_l24; /* pa */
    uint32_t gm_l25; /* index_b */
    void * gm_l26; /* pb */
    void * gm_l27; /* x */
    void * gm_l28; /* y */
    gm_t88rcucg1b7uk gm_l29; /* pt */
    void * gm_l30; /* x */
    void * gm_l31; /* y */
    gm_b16_8 gm_l32; /* elems */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* i */
    gm_to6glrduves6o gm_l36; /* x */
    gm_to6glrduves6o gm_l37; /* y */
    gm_t88rcucg1b7uk gm_l38; /* et */
    uint64_t gm_l39; /* <tmp> */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* i */
    gm_tkaapcii86udk gm_l42; /* x */
    gm_tkaapcii86udk gm_l43; /* y */
    GM_STACK_CHECK(&F, 5824u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tsg40glpvq01o gm_l44;
    gm_tsg40glpvq01o gm_l45;
    gm_tsg40glpvq01o gm_l46;
    gm_tsg40glpvq01o gm_l47;
    gm_tsg40glpvq01o gm_l48;
    gm_tsg40glpvq01o gm_l49;
    gm_tsg40glpvq01o gm_l50;
    gm_tlehlk3mrhb8h gm_l51;
    gm_tsg40glpvq01o gm_l52;
    gm_tsg40glpvq01o gm_l53;
    gm_tlehlk3mrhb8h gm_l54;
    gm_tsg40glpvq01o gm_l55;
    gm_tsg40glpvq01o gm_l56;
    gm_tlehlk3mrhb8h gm_l57;
    gm_tsg40glpvq01o gm_l58;
    gm_tkn42u7na3t81 gm_l59;
    gm_tsg40glpvq01o gm_l60;
    gm_th2lqbo77pvsc gm_l61;
    gm_tsg40glpvq01o gm_l62;
    gm_tsg40glpvq01o gm_l63;
    gm_tsg40glpvq01o gm_l64;
    gm_tlehlk3mrhb8h gm_l65;
    gm_tsg40glpvq01o gm_l66;
    gm_tsg40glpvq01o gm_l67;
    {
        void * t61 = gm_l0;
        void * t62 = GM_LD(void *, ((uint8_t *)t61));
        void * t63 = (void *)(((uint8_t *)t62) + 8);
        gm_l5 = t63;
        {
            {
                {
                    uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t65 = (uint8_t)(t64 == ((uint8_t)0ULL));
                    if (!t65) {
                        goto gm_lb2;
                    }
                    unsigned __int128 t66 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
                    gm_l6 = t66;
                    {
                        {
                            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)0ULL));
                            if (!t68) {
                                goto gm_lb4;
                            }
                            unsigned __int128 t69 = GM_LD(unsigned __int128, (((uint8_t *)&F.l2) + 16));
                            gm_l7 = t69;
                            unsigned __int128 t70 = gm_l6;
                            unsigned __int128 t71 = gm_l7;
                            uint8_t t72 = ((t70 == t71));
                            memset(&gm_l45, 0, sizeof gm_l45);
                            ((uint8_t *)&gm_l45)[0] = 0;
                            GM_ST(uint8_t, ((uint8_t *)&gm_l45 + 16), t72);
                            goto gm_lb3;
                        }
gm_lb4:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l45 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb3:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l45), 112);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)1ULL));
                    if (!t74) {
                        goto gm_lb5;
                    }
                    double t75 = GM_LD(double, (((uint8_t *)&F.l1) + 16));
                    gm_l8 = t75;
                    {
                        {
                            uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t77 = (uint8_t)(t76 == ((uint8_t)1ULL));
                            if (!t77) {
                                goto gm_lb7;
                            }
                            double t78 = GM_LD(double, (((uint8_t *)&F.l2) + 16));
                            gm_l9 = t78;
                            double t79 = gm_l8;
                            double t80 = gm_l9;
                            uint8_t t81 = ((t79 == t80));
                            memset(&gm_l46, 0, sizeof gm_l46);
                            ((uint8_t *)&gm_l46)[0] = 0;
                            GM_ST(uint8_t, ((uint8_t *)&gm_l46 + 16), t81);
                            goto gm_lb6;
                        }
gm_lb7:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l46 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb6:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l46), 112);
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t83 = (uint8_t)(t82 == ((uint8_t)2ULL));
                    if (!t83) {
                        goto gm_lb8;
                    }
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
                    gm_l10 = t84;
                    {
                        {
                            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t86 = (uint8_t)(t85 == ((uint8_t)2ULL));
                            if (!t86) {
                                goto gm_lb10;
                            }
                            uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 16));
                            gm_l11 = t87;
                            uint8_t t88 = gm_l10;
                            uint8_t t89 = gm_l11;
                            uint8_t t90 = ((t88 == t89));
                            memset(&gm_l47, 0, sizeof gm_l47);
                            ((uint8_t *)&gm_l47)[0] = 0;
                            GM_ST(uint8_t, ((uint8_t *)&gm_l47 + 16), t90);
                            goto gm_lb9;
                        }
gm_lb10:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l47 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb9:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l47), 112);
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t92 = (uint8_t)(t91 == ((uint8_t)6ULL));
                    if (!t92) {
                        goto gm_lb11;
                    }
                    {
                        gm_t6evimt84lndq t93 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l2));
                        uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&t93) + 0));
                        uint8_t t95 = (uint8_t)((t94 == ((uint8_t)6ULL)));
                        gm_t6evimt84lndq t96;
                        memset(&t96, 0, sizeof t96);
                        GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)6ULL));
                        memset(&gm_l44, 0, sizeof gm_l44);
                        ((uint8_t *)&gm_l44)[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&gm_l44 + 16), t95);
                    }
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t98 = (uint8_t)(t97 == ((uint8_t)11ULL));
                    if (!t98) {
                        goto gm_lb12;
                    }
                    uint32_t t99 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l12 = t99;
                    {
                        {
                            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)11ULL));
                            if (!t101) {
                                goto gm_lb14;
                            }
                            uint32_t t102 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
                            gm_l13 = t102;
                            uint32_t t103 = gm_l12;
                            uint32_t t104 = gm_l13;
                            uint8_t t105 = ((t103 == t104));
                            memset(&gm_l48, 0, sizeof gm_l48);
                            ((uint8_t *)&gm_l48)[0] = 0;
                            GM_ST(uint8_t, ((uint8_t *)&gm_l48 + 16), t105);
                            goto gm_lb13;
                        }
gm_lb14:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l48 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb13:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l48), 112);
                    goto gm_lb1;
                }
gm_lb12:;
                {
                    uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t107 = (uint8_t)(t106 == ((uint8_t)7ULL));
                    if (!t107) {
                        goto gm_lb15;
                    }
                    void * t108 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l14 = t108;
                    {
                        {
                            uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)7ULL));
                            if (!t110) {
                                goto gm_lb17;
                            }
                            void * t111 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                            gm_l15 = t111;
                            {
                                {
                                    {
                                        void * t112 = gm_l5;
                                        gm_t88rcucg1b7uk t113 = gm_l3;
                                        gm_f_kind_jcnt4hm((void *)&gm_l51, t112, GM_CONV(gm_csguankko4lmhd, t113));
                                    }
                                    uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                                    uint8_t t115 = (uint8_t)(t114 == ((uint8_t)13ULL));
                                    if (!t115) {
                                        goto gm_lb19;
                                    }
                                    gm_t88rcucg1b7uk t116 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l51) + 8));
                                    gm_l16 = t116;
                                    {
                                        void * t117 = gm_l0;
                                        void * t118 = gm_l14;
                                        void * t119 = gm_l15;
                                        gm_t88rcucg1b7uk t120 = gm_l16;
                                        gm_tl874t2atnlh3 t121 = gm_l4;
                                        gm_t6evimt84lndq t122 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t118));
                                        gm_t6evimt84lndq t123 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t119));
                                        gm_f_equal_hinsj77((void *)&gm_l50, (void *)NULL, cx, NULL, t117, &t122, &t123, t120, t121);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb18;
                                }
gm_lb19:;
                                {
                                    void * t124 = gm_l0;
                                    gm_tl874t2atnlh3 t125 = gm_l4;
                                    gm_b16_8 t126;
                                    GM_ST(void *, (uint8_t *)&t126, (void *)(gm_s9ofbo8c28rrv));
                                    GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(15));
                                    gm_t39uai1ajk3qv t127;
                                    gm_f_unsupported_2seq49l((void *)&t127, t124, GM_CONV(gm_cseahvg8v7p0vs, t125), t126);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t127);
                                    goto gm_fdone;
                                }
                                gm_l50 = GM_ZERO(gm_tsg40glpvq01o);
                            }
gm_lb18:;
                            memmove(((uint8_t *)&gm_l49), ((uint8_t *)&gm_l50), 112);
                            goto gm_lb16;
                        }
gm_lb17:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l49 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb16:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l49), 112);
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t129 = (uint8_t)(t128 == ((uint8_t)8ULL));
                    if (!t129) {
                        goto gm_lb20;
                    }
                    void * t130 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l17 = t130;
                    {
                        {
                            uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t132 = (uint8_t)(t131 == ((uint8_t)8ULL));
                            if (!t132) {
                                goto gm_lb22;
                            }
                            void * t133 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                            gm_l18 = t133;
                            {
                                {
                                    {
                                        void * t134 = gm_l5;
                                        gm_t88rcucg1b7uk t135 = gm_l3;
                                        gm_f_kind_jcnt4hm((void *)&gm_l54, t134, GM_CONV(gm_csguankko4lmhd, t135));
                                    }
                                    uint8_t t136 = GM_LD(uint8_t, (((uint8_t *)&gm_l54) + 0));
                                    uint8_t t137 = (uint8_t)(t136 == ((uint8_t)14ULL));
                                    if (!t137) {
                                        goto gm_lb24;
                                    }
                                    gm_t88rcucg1b7uk t138 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l54) + 8) + 4));
                                    gm_l19 = t138;
                                    {
                                        void * t139 = gm_l0;
                                        void * t140 = gm_l17;
                                        void * t141 = gm_l18;
                                        gm_t88rcucg1b7uk t142 = gm_l19;
                                        gm_tl874t2atnlh3 t143 = gm_l4;
                                        gm_t6evimt84lndq t144 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t140));
                                        gm_t6evimt84lndq t145 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t141));
                                        gm_f_equal_hinsj77((void *)&gm_l53, (void *)NULL, cx, NULL, t139, &t144, &t145, t142, t143);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb23;
                                }
gm_lb24:;
                                {
                                    void * t146 = gm_l0;
                                    gm_tl874t2atnlh3 t147 = gm_l4;
                                    gm_b16_8 t148;
                                    GM_ST(void *, (uint8_t *)&t148, (void *)(gm_s9ofbo8c28rrv));
                                    GM_ST(uintptr_t, (uint8_t *)&t148 + 8, (uintptr_t)(15));
                                    gm_t39uai1ajk3qv t149;
                                    gm_f_unsupported_2seq49l((void *)&t149, t146, GM_CONV(gm_cseahvg8v7p0vs, t147), t148);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t149);
                                    goto gm_fdone;
                                }
                                gm_l53 = GM_ZERO(gm_tsg40glpvq01o);
                            }
gm_lb23:;
                            memmove(((uint8_t *)&gm_l52), ((uint8_t *)&gm_l53), 112);
                            goto gm_lb21;
                        }
gm_lb22:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l52 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb21:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l52), 112);
                    goto gm_lb1;
                }
gm_lb20:;
                {
                    uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t151 = (uint8_t)(t150 == ((uint8_t)9ULL));
                    if (!t151) {
                        goto gm_lb25;
                    }
                    void * t152 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l20 = t152;
                    {
                        {
                            uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t154 = (uint8_t)(t153 == ((uint8_t)9ULL));
                            if (!t154) {
                                goto gm_lb27;
                            }
                            void * t155 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                            gm_l21 = t155;
                            {
                                {
                                    {
                                        void * t156 = gm_l5;
                                        gm_t88rcucg1b7uk t157 = gm_l3;
                                        gm_f_kind_jcnt4hm((void *)&gm_l57, t156, GM_CONV(gm_csguankko4lmhd, t157));
                                    }
                                    uint8_t t158 = GM_LD(uint8_t, (((uint8_t *)&gm_l57) + 0));
                                    uint8_t t159 = (uint8_t)(t158 == ((uint8_t)14ULL));
                                    if (!t159) {
                                        goto gm_lb29;
                                    }
                                    gm_t88rcucg1b7uk t160 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l57) + 8));
                                    gm_l22 = t160;
                                    {
                                        void * t161 = gm_l0;
                                        void * t162 = gm_l20;
                                        void * t163 = gm_l21;
                                        gm_t88rcucg1b7uk t164 = gm_l22;
                                        gm_tl874t2atnlh3 t165 = gm_l4;
                                        gm_t6evimt84lndq t166 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t162));
                                        gm_t6evimt84lndq t167 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t163));
                                        gm_f_equal_hinsj77((void *)&gm_l56, (void *)NULL, cx, NULL, t161, &t166, &t167, t164, t165);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb28;
                                }
gm_lb29:;
                                {
                                    void * t168 = gm_l0;
                                    gm_tl874t2atnlh3 t169 = gm_l4;
                                    gm_b16_8 t170;
                                    GM_ST(void *, (uint8_t *)&t170, (void *)(gm_s9ofbo8c28rrv));
                                    GM_ST(uintptr_t, (uint8_t *)&t170 + 8, (uintptr_t)(15));
                                    gm_t39uai1ajk3qv t171;
                                    gm_f_unsupported_2seq49l((void *)&t171, t168, GM_CONV(gm_cseahvg8v7p0vs, t169), t170);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t171);
                                    goto gm_fdone;
                                }
                                gm_l56 = GM_ZERO(gm_tsg40glpvq01o);
                            }
gm_lb28:;
                            memmove(((uint8_t *)&gm_l55), ((uint8_t *)&gm_l56), 112);
                            goto gm_lb26;
                        }
gm_lb27:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l55 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb26:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l55), 112);
                    goto gm_lb1;
                }
gm_lb25:;
            }
            {
                {
                    uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t173 = (uint8_t)(t172 == ((uint8_t)10ULL));
                    if (!t173) {
                        goto gm_lb30;
                    }
                    uint32_t t174 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l23 = t174;
                    void * t175 = GM_LD(void *, ((((uint8_t *)&F.l1) + 16) + 8));
                    gm_l24 = t175;
                    {
                        {
                            uint8_t t176 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t177 = (uint8_t)(t176 == ((uint8_t)10ULL));
                            if (!t177) {
                                goto gm_lb32;
                            }
                            uint32_t t178 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
                            gm_l25 = t178;
                            void * t179 = GM_LD(void *, ((((uint8_t *)&F.l2) + 16) + 8));
                            gm_l26 = t179;
                            uint32_t t180 = gm_l23;
                            uint32_t t181 = gm_l25;
                            uint8_t t182 = (!(t180 == t181));
                            if (t182) {
                                memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                                goto gm_fdone;
                            }
                            uint8_t t183 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l24)) != 0);
                            if (t183) {
                                void * t184 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                gm_l27 = t184;
                            } else {
                                memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)1));
                                goto gm_fdone;
                            }
                            uint8_t t185 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l26)) != 0);
                            if (t185) {
                                void * t186 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                gm_l28 = t186;
                            } else {
                                memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)1));
                                goto gm_fdone;
                            }
                            void * t187 = gm_l0;
                            gm_t88rcucg1b7uk t188 = gm_l3;
                            uint32_t t189 = gm_l23;
                            gm_tkn42u7na3t81 t190 = gm_f_payload_ty_mu1ii1k(t187, GM_CONV(gm_csguankko4lmhd, t188), t189);
                            gm_l59 = t190;
                            uint8_t t191 = (uint8_t)((((uint8_t *)&gm_l59))[4] != 0);
                            if (t191) {
                                gm_t88rcucg1b7uk t192 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l59));
                                gm_l29 = t192;
                            } else {
                                void * t193 = gm_l0;
                                gm_tl874t2atnlh3 t194 = gm_l4;
                                gm_b16_8 t195;
                                GM_ST(void *, (uint8_t *)&t195, (void *)(gm_s9ofbo8c28rrv));
                                GM_ST(uintptr_t, (uint8_t *)&t195 + 8, (uintptr_t)(15));
                                gm_t39uai1ajk3qv t196;
                                gm_f_unsupported_2seq49l((void *)&t196, t193, GM_CONV(gm_cseahvg8v7p0vs, t194), t195);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t196);
                                goto gm_fdone;
                            }
                            {
                                void * t197 = gm_l0;
                                void * t198 = gm_l27;
                                void * t199 = gm_l28;
                                gm_t88rcucg1b7uk t200 = gm_l29;
                                gm_tl874t2atnlh3 t201 = gm_l4;
                                gm_t6evimt84lndq t202 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t198));
                                gm_t6evimt84lndq t203 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t199));
                                gm_f_equal_hinsj77((void *)&gm_l58, (void *)NULL, cx, NULL, t197, &t202, &t203, t200, t201);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb31;
                        }
gm_lb32:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l58 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb31:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l58), 112);
                    goto gm_lb1;
                }
gm_lb30:;
            }
            {
                {
                    uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t205 = (uint8_t)(t204 == ((uint8_t)3ULL));
                    if (!t205) {
                        goto gm_lb33;
                    }
                    void * t206 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l30 = t206;
                    {
                        {
                            uint8_t t207 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t208 = (uint8_t)(t207 == ((uint8_t)3ULL));
                            if (!t208) {
                                goto gm_lb35;
                            }
                            void * t209 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                            gm_l31 = t209;
                            void * t210 = gm_l30;
                            uint64_t t211 = GM_LD(uint64_t, (((uint8_t *)t210) + 8));
                            void * t212 = gm_l31;
                            uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)t212) + 8));
                            uint8_t t214 = (!(t211 == t213));
                            if (t214) {
                                memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                                goto gm_fdone;
                            }
                            {
                                void * t215 = gm_l0;
                                gm_t88rcucg1b7uk t216 = gm_l3;
                                void * t217 = gm_l30;
                                uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)t217) + 8));
                                gm_f_field_tys_foan32f((void *)&gm_l61, (void *)NULL, cx, NULL, t215, t216, t218);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t219 = (uint8_t)((((uint8_t *)&gm_l61))[16] != 0);
                            if (t219) {
                                gm_b16_8 t220 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l61));
                                gm_l32 = t220;
                            } else {
                                void * t221 = gm_l0;
                                gm_tl874t2atnlh3 t222 = gm_l4;
                                gm_b16_8 t223;
                                GM_ST(void *, (uint8_t *)&t223, (void *)(gm_s9ofbo8c28rrv));
                                GM_ST(uintptr_t, (uint8_t *)&t223 + 8, (uintptr_t)(15));
                                gm_t39uai1ajk3qv t224;
                                gm_f_unsupported_2seq49l((void *)&t224, t221, GM_CONV(gm_cseahvg8v7p0vs, t222), t223);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t224);
                                goto gm_fdone;
                            }
                            gm_l34 = ((uint64_t)0ULL);
                            void * t225 = gm_l30;
                            uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)t225) + 8));
                            gm_l33 = t226;
                            {
                                {
                                    uint64_t t227 = gm_l34;
                                    uint64_t t228 = gm_l33;
                                    uint8_t t229 = (t227 < t228);
                                    if (!t229) {
                                        goto gm_lb55;
                                    }
                                    uint64_t t230 = (uint64_t)((uint64_t)t228 - (uint64_t)((uint64_t)1ULL));
                                    uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                    uint8_t t232 = (t230 < t231);
                                    if (!t232) {
                                        goto gm_lb55;
                                    }
                                    for (;;) {
                                        uint64_t t233 = gm_l34;
                                        uint64_t t234 = gm_l33;
                                        uint8_t t235 = (t233 < t234);
                                        if (!t235) {
                                            goto gm_lb36;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t236 = gm_l34;
                                                    gm_l35 = t236;
                                                    {
                                                        void * t237 = gm_l0;
                                                        void * t238 = gm_l30;
                                                        void * t239 = GM_LD(void *, ((uint8_t *)t238));
                                                        uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)t238) + 8));
                                                        uint64_t t241 = gm_l35;
                                                        if ((uintptr_t)t241 >= (uintptr_t)(t240)) gm_trap_index((uintptr_t)t241, t240, gm_src08qu1nakvept, 268, 36);
                                                        void * t242 = gm_l31;
                                                        void * t243 = GM_LD(void *, ((uint8_t *)t242));
                                                        uint64_t t244 = GM_LD(uint64_t, (((uint8_t *)t242) + 8));
                                                        uint64_t t245 = gm_l35;
                                                        if ((uintptr_t)t245 >= (uintptr_t)(t244)) gm_trap_index((uintptr_t)t245, t244, gm_src08qu1nakvept, 268, 48);
                                                        void * t246 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                                        uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                                        uint64_t t248 = gm_l35;
                                                        gm_t88rcucg1b7uk t249 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t246) + (uintptr_t)t248 * 4));
                                                        gm_tl874t2atnlh3 t250 = gm_l4;
                                                        gm_t6evimt84lndq t251 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t239) + (uintptr_t)t241 * 48));
                                                        gm_t6evimt84lndq t252 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t243) + (uintptr_t)t245 * 48));
                                                        gm_f_equal_hinsj77((void *)&gm_l62, (void *)NULL, cx, NULL, t237, &t251, &t252, t249, t250);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t253 = (uint8_t)!((((uint8_t *)&gm_l62))[0] != 0);
                                                    if (t253) {
                                                    } else {
                                                        gm_t39uai1ajk3qv t254 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l62) + 16));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t254);
                                                        goto gm_fdone;
                                                    }
                                                    uint8_t t255 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 16));
                                                    uint8_t t256 = (uint8_t)!t255;
                                                    if (t256) {
                                                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                                                        goto gm_fdone;
                                                    }
                                                    goto gm_lb57;
                                                }
gm_lb58:;
                                                gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 267, 13);
                                            }
gm_lb57:;
                                        }
gm_lb56:;
                                        uint64_t t257 = gm_l34;
                                        uint64_t t258 = (uint64_t)((uint64_t)t257 + (uint64_t)((uint64_t)1ULL));
                                        gm_l34 = t258;
                                    }
                                }
gm_lb55:;
                                for (;;) {
                                    uint64_t t259 = gm_l34;
                                    uint64_t t260 = gm_l33;
                                    uint8_t t261 = (t259 < t260);
                                    if (!t261) {
                                        goto gm_lb36;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t262 = gm_l34;
                                                gm_l35 = t262;
                                                {
                                                    void * t263 = gm_l0;
                                                    void * t264 = gm_l30;
                                                    void * t265 = GM_LD(void *, ((uint8_t *)t264));
                                                    uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)t264) + 8));
                                                    uint64_t t267 = gm_l35;
                                                    if ((uintptr_t)t267 >= (uintptr_t)(t266)) gm_trap_index((uintptr_t)t267, t266, gm_src08qu1nakvept, 268, 36);
                                                    void * t268 = gm_l31;
                                                    void * t269 = GM_LD(void *, ((uint8_t *)t268));
                                                    uint64_t t270 = GM_LD(uint64_t, (((uint8_t *)t268) + 8));
                                                    uint64_t t271 = gm_l35;
                                                    if ((uintptr_t)t271 >= (uintptr_t)(t270)) gm_trap_index((uintptr_t)t271, t270, gm_src08qu1nakvept, 268, 48);
                                                    void * t272 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                                    uint64_t t273 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                                    uint64_t t274 = gm_l35;
                                                    if ((uintptr_t)t274 >= (uintptr_t)(t273)) gm_trap_index((uintptr_t)t274, t273, gm_src08qu1nakvept, 268, 60);
                                                    gm_t88rcucg1b7uk t275 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t272) + (uintptr_t)t274 * 4));
                                                    gm_tl874t2atnlh3 t276 = gm_l4;
                                                    gm_t6evimt84lndq t277 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t265) + (uintptr_t)t267 * 48));
                                                    gm_t6evimt84lndq t278 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t269) + (uintptr_t)t271 * 48));
                                                    gm_f_equal_hinsj77((void *)&gm_l62, (void *)NULL, cx, NULL, t263, &t277, &t278, t275, t276);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                uint8_t t279 = (uint8_t)!((((uint8_t *)&gm_l62))[0] != 0);
                                                if (t279) {
                                                } else {
                                                    gm_t39uai1ajk3qv t280 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l62) + 16));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t280);
                                                    goto gm_fdone;
                                                }
                                                uint8_t t281 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 16));
                                                uint8_t t282 = (uint8_t)!t281;
                                                if (t282) {
                                                    memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb39;
                                            }
gm_lb40:;
                                            gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 267, 13);
                                        }
gm_lb39:;
                                    }
gm_lb38:;
                                    uint64_t t283 = gm_l34;
                                    uint64_t t284 = (uint64_t)((uint64_t)t283 + (uint64_t)((uint64_t)1ULL));
                                    gm_l34 = t284;
                                }
                            }
gm_lb36:;
                            {
                                memset(&gm_l60, 0, sizeof gm_l60);
                                ((uint8_t *)&gm_l60)[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&gm_l60 + 16), ((uint8_t)1));
                            }
                            goto gm_lb34;
                        }
gm_lb35:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l60 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb34:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l60), 112);
                    goto gm_lb1;
                }
gm_lb33:;
            }
            {
                {
                    uint8_t t285 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t286 = (uint8_t)(t285 == ((uint8_t)5ULL));
                    if (!t286) {
                        goto gm_lb41;
                    }
                    {
                        memmove(((uint8_t *)&gm_l36), (((uint8_t *)&F.l1) + 16), 32);
                    }
                    {
                        {
                            uint8_t t287 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t288 = (uint8_t)(t287 == ((uint8_t)5ULL));
                            if (!t288) {
                                goto gm_lb43;
                            }
                            {
                                memmove(((uint8_t *)&gm_l37), (((uint8_t *)&F.l2) + 16), 32);
                            }
                            {
                                {
                                    {
                                        void * t289 = gm_l5;
                                        gm_t88rcucg1b7uk t290 = gm_l3;
                                        gm_f_kind_jcnt4hm((void *)&gm_l65, t289, GM_CONV(gm_csguankko4lmhd, t290));
                                    }
                                    uint8_t t291 = GM_LD(uint8_t, (((uint8_t *)&gm_l65) + 0));
                                    uint8_t t292 = (uint8_t)(t291 == ((uint8_t)10ULL));
                                    if (!t292) {
                                        goto gm_lb45;
                                    }
                                    gm_t88rcucg1b7uk t293 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l65) + 8) + 4));
                                    gm_l38 = t293;
                                    uint64_t t294 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 24));
                                    uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 24));
                                    uint8_t t296 = (!(t294 == t295));
                                    if (t296) {
                                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                                        goto gm_fdone;
                                    }
                                    gm_l40 = ((uint64_t)0ULL);
                                    uint64_t t297 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 24));
                                    gm_l39 = t297;
                                    {
                                        for (;;) {
                                            uint64_t t298 = gm_l40;
                                            uint64_t t299 = gm_l39;
                                            uint8_t t300 = (t298 < t299);
                                            if (!t300) {
                                                goto gm_lb46;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t301 = gm_l40;
                                                        gm_l41 = t301;
                                                        {
                                                            void * t302 = gm_l0;
                                                            void * t303 = gm_l0;
                                                            uint64_t t304 = gm_l41;
                                                            gm_tkaapcii86udk t305;
                                                            gm_f_offset_nkn711s((void *)&t305, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&gm_l36)), t304);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_t6evimt84lndq t306;
                                                            gm_f_load_nf7o5kl((void *)&t306, t303, &t305);
                                                            void * t307 = gm_l0;
                                                            uint64_t t308 = gm_l41;
                                                            gm_tkaapcii86udk t309;
                                                            gm_f_offset_nkn711s((void *)&t309, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&gm_l37)), t308);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_t6evimt84lndq t310;
                                                            gm_f_load_nf7o5kl((void *)&t310, t307, &t309);
                                                            gm_t88rcucg1b7uk t311 = gm_l38;
                                                            gm_tl874t2atnlh3 t312 = gm_l4;
                                                            gm_f_equal_hinsj77((void *)&gm_l66, (void *)NULL, cx, NULL, t302, &t306, &t310, t311, t312);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t313 = (uint8_t)!((((uint8_t *)&gm_l66))[0] != 0);
                                                        if (t313) {
                                                        } else {
                                                            gm_t39uai1ajk3qv t314 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l66) + 16));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t314);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t315 = GM_LD(uint8_t, (((uint8_t *)&gm_l66) + 16));
                                                        uint8_t t316 = (uint8_t)!t315;
                                                        if (t316) {
                                                            memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                                            GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb49;
                                                    }
gm_lb50:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 276, 13);
                                                }
gm_lb49:;
                                            }
gm_lb48:;
                                            uint64_t t317 = gm_l40;
                                            uint64_t t318 = (uint64_t)((uint64_t)t317 + (uint64_t)((uint64_t)1ULL));
                                            gm_l40 = t318;
                                        }
                                    }
gm_lb46:;
                                    {
                                        memset(&gm_l64, 0, sizeof gm_l64);
                                        ((uint8_t *)&gm_l64)[0] = 0;
                                        GM_ST(uint8_t, ((uint8_t *)&gm_l64 + 16), ((uint8_t)1));
                                    }
                                    goto gm_lb44;
                                }
gm_lb45:;
                                {
                                    void * t319 = gm_l0;
                                    gm_tl874t2atnlh3 t320 = gm_l4;
                                    gm_b16_8 t321;
                                    GM_ST(void *, (uint8_t *)&t321, (void *)(gm_s9ofbo8c28rrv));
                                    GM_ST(uintptr_t, (uint8_t *)&t321 + 8, (uintptr_t)(15));
                                    gm_t39uai1ajk3qv t322;
                                    gm_f_unsupported_2seq49l((void *)&t322, t319, GM_CONV(gm_cseahvg8v7p0vs, t320), t321);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t322);
                                    goto gm_fdone;
                                }
                                gm_l64 = GM_ZERO(gm_tsg40glpvq01o);
                            }
gm_lb44:;
                            {
                                memmove(((uint8_t *)&gm_l63), ((uint8_t *)&gm_l64), 112);
                            }
                            goto gm_lb42;
                        }
gm_lb43:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l63 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb42:;
                    {
                        memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l63), 112);
                    }
                    goto gm_lb1;
                }
gm_lb41:;
            }
            {
                {
                    uint8_t t323 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t324 = (uint8_t)(t323 == ((uint8_t)4ULL));
                    if (!t324) {
                        goto gm_lb51;
                    }
                    {
                        memmove(((uint8_t *)&gm_l42), (((uint8_t *)&F.l1) + 16), 24);
                    }
                    {
                        {
                            uint8_t t325 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t326 = (uint8_t)(t325 == ((uint8_t)4ULL));
                            if (!t326) {
                                goto gm_lb53;
                            }
                            {
                                memmove(((uint8_t *)&gm_l43), (((uint8_t *)&F.l2) + 16), 24);
                            }
                            {
                                uint8_t t327 = gm_f_same_place_1r7qrqk(&(*(gm_tkaapcii86udk *)((uint8_t *)&gm_l42)), &(*(gm_tkaapcii86udk *)((uint8_t *)&gm_l43)));
                                memset(&gm_l67, 0, sizeof gm_l67);
                                ((uint8_t *)&gm_l67)[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&gm_l67 + 16), t327);
                            }
                            goto gm_lb52;
                        }
gm_lb53:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l67 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb52:;
                    {
                        memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l67), 112);
                    }
                    goto gm_lb1;
                }
gm_lb51:;
                {
                    {
                        void * t328 = gm_l0;
                        gm_tl874t2atnlh3 t329 = gm_l4;
                        gm_b16_8 t330;
                        GM_ST(void *, (uint8_t *)&t330, (void *)(gm_s8afn1h3asffl));
                        GM_ST(uintptr_t, (uint8_t *)&t330 + 8, (uintptr_t)(31));
                        gm_t39uai1ajk3qv t331;
                        gm_f_unsupported_2seq49l((void *)&t331, t328, GM_CONV(gm_cseahvg8v7p0vs, t329), t330);
                        GM_ST(uint8_t, (uint8_t *)&gm_l44 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l44 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l44 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l44 + 8, 0);
                        ((uint8_t *)&gm_l44)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l44 + 16), t331);
                    }
                    goto gm_lb1;
                }
gm_lb54:;
                gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 222, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l44), 112);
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
__attribute__((aligned(4))) void gm_f_equal_hinsj77_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_equal_hinsj77 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    unsigned __int128 gm_l6; /* x */
    unsigned __int128 gm_l7; /* y */
    double gm_l8; /* x */
    double gm_l9; /* y */
    uint8_t gm_l10; /* x */
    uint8_t gm_l11; /* y */
    uint32_t gm_l12; /* f */
    uint32_t gm_l13; /* g */
    void * gm_l14; /* x */
    void * gm_l15; /* y */
    gm_t88rcucg1b7uk gm_l16; /* inner */
    void * gm_l17; /* x */
    void * gm_l18; /* y */
    gm_t88rcucg1b7uk gm_l19; /* ok */
    void * gm_l20; /* x */
    void * gm_l21; /* y */
    gm_t88rcucg1b7uk gm_l22; /* err */
    uint32_t gm_l23; /* index */
    void * gm_l24; /* pa */
    uint32_t gm_l25; /* index_b */
    void * gm_l26; /* pb */
    void * gm_l27; /* x */
    void * gm_l28; /* y */
    gm_t88rcucg1b7uk gm_l29; /* pt */
    void * gm_l30; /* x */
    void * gm_l31; /* y */
    gm_b16_8 gm_l32; /* elems */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* i */
    gm_to6glrduves6o gm_l36; /* x */
    gm_to6glrduves6o gm_l37; /* y */
    gm_t88rcucg1b7uk gm_l38; /* et */
    uint64_t gm_l39; /* <tmp> */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* i */
    gm_tkaapcii86udk gm_l42; /* x */
    gm_tkaapcii86udk gm_l43; /* y */
    GM_STACK_CHECK(&F, 5824u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tsg40glpvq01o gm_l44;
    gm_tsg40glpvq01o gm_l45;
    gm_tsg40glpvq01o gm_l46;
    gm_tsg40glpvq01o gm_l47;
    gm_tsg40glpvq01o gm_l48;
    gm_tsg40glpvq01o gm_l49;
    gm_tsg40glpvq01o gm_l50;
    gm_tlehlk3mrhb8h gm_l51;
    gm_tsg40glpvq01o gm_l52;
    gm_tsg40glpvq01o gm_l53;
    gm_tlehlk3mrhb8h gm_l54;
    gm_tsg40glpvq01o gm_l55;
    gm_tsg40glpvq01o gm_l56;
    gm_tlehlk3mrhb8h gm_l57;
    gm_tsg40glpvq01o gm_l58;
    gm_tkn42u7na3t81 gm_l59;
    gm_tsg40glpvq01o gm_l60;
    gm_th2lqbo77pvsc gm_l61;
    gm_tsg40glpvq01o gm_l62;
    gm_tsg40glpvq01o gm_l63;
    gm_tsg40glpvq01o gm_l64;
    gm_tlehlk3mrhb8h gm_l65;
    gm_tsg40glpvq01o gm_l66;
    gm_tsg40glpvq01o gm_l67;
    {
        void * t61 = gm_l0;
        void * t62 = GM_LD(void *, ((uint8_t *)t61));
        void * t63 = (void *)(((uint8_t *)t62) + 8);
        gm_l5 = t63;
        {
            {
                {
                    uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t65 = (uint8_t)(t64 == ((uint8_t)0ULL));
                    if (!t65) {
                        goto gm_lb2;
                    }
                    unsigned __int128 t66 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
                    gm_l6 = t66;
                    {
                        {
                            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)0ULL));
                            if (!t68) {
                                goto gm_lb4;
                            }
                            unsigned __int128 t69 = GM_LD(unsigned __int128, (((uint8_t *)&F.l2) + 16));
                            gm_l7 = t69;
                            unsigned __int128 t70 = gm_l6;
                            unsigned __int128 t71 = gm_l7;
                            uint8_t t72 = ((t70 == t71));
                            memset(&gm_l45, 0, sizeof gm_l45);
                            ((uint8_t *)&gm_l45)[0] = 0;
                            GM_ST(uint8_t, ((uint8_t *)&gm_l45 + 16), t72);
                            goto gm_lb3;
                        }
gm_lb4:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l45 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb3:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l45), 112);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)1ULL));
                    if (!t74) {
                        goto gm_lb5;
                    }
                    double t75 = GM_LD(double, (((uint8_t *)&F.l1) + 16));
                    gm_l8 = t75;
                    {
                        {
                            uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t77 = (uint8_t)(t76 == ((uint8_t)1ULL));
                            if (!t77) {
                                goto gm_lb7;
                            }
                            double t78 = GM_LD(double, (((uint8_t *)&F.l2) + 16));
                            gm_l9 = t78;
                            double t79 = gm_l8;
                            double t80 = gm_l9;
                            uint8_t t81 = ((t79 == t80));
                            memset(&gm_l46, 0, sizeof gm_l46);
                            ((uint8_t *)&gm_l46)[0] = 0;
                            GM_ST(uint8_t, ((uint8_t *)&gm_l46 + 16), t81);
                            goto gm_lb6;
                        }
gm_lb7:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l46 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb6:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l46), 112);
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t83 = (uint8_t)(t82 == ((uint8_t)2ULL));
                    if (!t83) {
                        goto gm_lb8;
                    }
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
                    gm_l10 = t84;
                    {
                        {
                            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t86 = (uint8_t)(t85 == ((uint8_t)2ULL));
                            if (!t86) {
                                goto gm_lb10;
                            }
                            uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 16));
                            gm_l11 = t87;
                            uint8_t t88 = gm_l10;
                            uint8_t t89 = gm_l11;
                            uint8_t t90 = ((t88 == t89));
                            memset(&gm_l47, 0, sizeof gm_l47);
                            ((uint8_t *)&gm_l47)[0] = 0;
                            GM_ST(uint8_t, ((uint8_t *)&gm_l47 + 16), t90);
                            goto gm_lb9;
                        }
gm_lb10:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l47 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb9:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l47), 112);
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t92 = (uint8_t)(t91 == ((uint8_t)6ULL));
                    if (!t92) {
                        goto gm_lb11;
                    }
                    {
                        gm_t6evimt84lndq t93 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l2));
                        uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&t93) + 0));
                        uint8_t t95 = (uint8_t)((t94 == ((uint8_t)6ULL)));
                        gm_t6evimt84lndq t96;
                        memset(&t96, 0, sizeof t96);
                        GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)6ULL));
                        memset(&gm_l44, 0, sizeof gm_l44);
                        ((uint8_t *)&gm_l44)[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&gm_l44 + 16), t95);
                    }
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t98 = (uint8_t)(t97 == ((uint8_t)11ULL));
                    if (!t98) {
                        goto gm_lb12;
                    }
                    uint32_t t99 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l12 = t99;
                    {
                        {
                            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)11ULL));
                            if (!t101) {
                                goto gm_lb14;
                            }
                            uint32_t t102 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
                            gm_l13 = t102;
                            uint32_t t103 = gm_l12;
                            uint32_t t104 = gm_l13;
                            uint8_t t105 = ((t103 == t104));
                            memset(&gm_l48, 0, sizeof gm_l48);
                            ((uint8_t *)&gm_l48)[0] = 0;
                            GM_ST(uint8_t, ((uint8_t *)&gm_l48 + 16), t105);
                            goto gm_lb13;
                        }
gm_lb14:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l48 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb13:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l48), 112);
                    goto gm_lb1;
                }
gm_lb12:;
                {
                    uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t107 = (uint8_t)(t106 == ((uint8_t)7ULL));
                    if (!t107) {
                        goto gm_lb15;
                    }
                    void * t108 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l14 = t108;
                    {
                        {
                            uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)7ULL));
                            if (!t110) {
                                goto gm_lb17;
                            }
                            void * t111 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                            gm_l15 = t111;
                            {
                                {
                                    {
                                        void * t112 = gm_l5;
                                        gm_t88rcucg1b7uk t113 = gm_l3;
                                        gm_f_kind_jcnt4hm((void *)&gm_l51, t112, GM_CONV(gm_csguankko4lmhd, t113));
                                    }
                                    uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                                    uint8_t t115 = (uint8_t)(t114 == ((uint8_t)13ULL));
                                    if (!t115) {
                                        goto gm_lb19;
                                    }
                                    gm_t88rcucg1b7uk t116 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l51) + 8));
                                    gm_l16 = t116;
                                    {
                                        void * t117 = gm_l0;
                                        void * t118 = gm_l14;
                                        void * t119 = gm_l15;
                                        gm_t88rcucg1b7uk t120 = gm_l16;
                                        gm_tl874t2atnlh3 t121 = gm_l4;
                                        gm_t6evimt84lndq t122 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t118));
                                        gm_t6evimt84lndq t123 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t119));
                                        gm_f_equal_hinsj77_sso7d0d((void *)&gm_l50, (void *)NULL, cx, NULL, t117, &t122, &t123, t120, t121);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb18;
                                }
gm_lb19:;
                                {
                                    void * t124 = gm_l0;
                                    gm_tl874t2atnlh3 t125 = gm_l4;
                                    gm_b16_8 t126;
                                    GM_ST(void *, (uint8_t *)&t126, (void *)(gm_s9ofbo8c28rrv));
                                    GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(15));
                                    gm_t39uai1ajk3qv t127;
                                    gm_f_unsupported_2seq49l((void *)&t127, t124, GM_CONV(gm_cseahvg8v7p0vs, t125), t126);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t127);
                                    goto gm_fdone;
                                }
                                gm_l50 = GM_ZERO(gm_tsg40glpvq01o);
                            }
gm_lb18:;
                            memmove(((uint8_t *)&gm_l49), ((uint8_t *)&gm_l50), 112);
                            goto gm_lb16;
                        }
gm_lb17:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l49 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb16:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l49), 112);
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t129 = (uint8_t)(t128 == ((uint8_t)8ULL));
                    if (!t129) {
                        goto gm_lb20;
                    }
                    void * t130 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l17 = t130;
                    {
                        {
                            uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t132 = (uint8_t)(t131 == ((uint8_t)8ULL));
                            if (!t132) {
                                goto gm_lb22;
                            }
                            void * t133 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                            gm_l18 = t133;
                            {
                                {
                                    {
                                        void * t134 = gm_l5;
                                        gm_t88rcucg1b7uk t135 = gm_l3;
                                        gm_f_kind_jcnt4hm((void *)&gm_l54, t134, GM_CONV(gm_csguankko4lmhd, t135));
                                    }
                                    uint8_t t136 = GM_LD(uint8_t, (((uint8_t *)&gm_l54) + 0));
                                    uint8_t t137 = (uint8_t)(t136 == ((uint8_t)14ULL));
                                    if (!t137) {
                                        goto gm_lb24;
                                    }
                                    gm_t88rcucg1b7uk t138 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l54) + 8) + 4));
                                    gm_l19 = t138;
                                    {
                                        void * t139 = gm_l0;
                                        void * t140 = gm_l17;
                                        void * t141 = gm_l18;
                                        gm_t88rcucg1b7uk t142 = gm_l19;
                                        gm_tl874t2atnlh3 t143 = gm_l4;
                                        gm_t6evimt84lndq t144 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t140));
                                        gm_t6evimt84lndq t145 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t141));
                                        gm_f_equal_hinsj77_sso7d0d((void *)&gm_l53, (void *)NULL, cx, NULL, t139, &t144, &t145, t142, t143);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb23;
                                }
gm_lb24:;
                                {
                                    void * t146 = gm_l0;
                                    gm_tl874t2atnlh3 t147 = gm_l4;
                                    gm_b16_8 t148;
                                    GM_ST(void *, (uint8_t *)&t148, (void *)(gm_s9ofbo8c28rrv));
                                    GM_ST(uintptr_t, (uint8_t *)&t148 + 8, (uintptr_t)(15));
                                    gm_t39uai1ajk3qv t149;
                                    gm_f_unsupported_2seq49l((void *)&t149, t146, GM_CONV(gm_cseahvg8v7p0vs, t147), t148);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t149);
                                    goto gm_fdone;
                                }
                                gm_l53 = GM_ZERO(gm_tsg40glpvq01o);
                            }
gm_lb23:;
                            memmove(((uint8_t *)&gm_l52), ((uint8_t *)&gm_l53), 112);
                            goto gm_lb21;
                        }
gm_lb22:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l52 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb21:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l52), 112);
                    goto gm_lb1;
                }
gm_lb20:;
                {
                    uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t151 = (uint8_t)(t150 == ((uint8_t)9ULL));
                    if (!t151) {
                        goto gm_lb25;
                    }
                    void * t152 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l20 = t152;
                    {
                        {
                            uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t154 = (uint8_t)(t153 == ((uint8_t)9ULL));
                            if (!t154) {
                                goto gm_lb27;
                            }
                            void * t155 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                            gm_l21 = t155;
                            {
                                {
                                    {
                                        void * t156 = gm_l5;
                                        gm_t88rcucg1b7uk t157 = gm_l3;
                                        gm_f_kind_jcnt4hm((void *)&gm_l57, t156, GM_CONV(gm_csguankko4lmhd, t157));
                                    }
                                    uint8_t t158 = GM_LD(uint8_t, (((uint8_t *)&gm_l57) + 0));
                                    uint8_t t159 = (uint8_t)(t158 == ((uint8_t)14ULL));
                                    if (!t159) {
                                        goto gm_lb29;
                                    }
                                    gm_t88rcucg1b7uk t160 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l57) + 8));
                                    gm_l22 = t160;
                                    {
                                        void * t161 = gm_l0;
                                        void * t162 = gm_l20;
                                        void * t163 = gm_l21;
                                        gm_t88rcucg1b7uk t164 = gm_l22;
                                        gm_tl874t2atnlh3 t165 = gm_l4;
                                        gm_t6evimt84lndq t166 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t162));
                                        gm_t6evimt84lndq t167 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t163));
                                        gm_f_equal_hinsj77_sso7d0d((void *)&gm_l56, (void *)NULL, cx, NULL, t161, &t166, &t167, t164, t165);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb28;
                                }
gm_lb29:;
                                {
                                    void * t168 = gm_l0;
                                    gm_tl874t2atnlh3 t169 = gm_l4;
                                    gm_b16_8 t170;
                                    GM_ST(void *, (uint8_t *)&t170, (void *)(gm_s9ofbo8c28rrv));
                                    GM_ST(uintptr_t, (uint8_t *)&t170 + 8, (uintptr_t)(15));
                                    gm_t39uai1ajk3qv t171;
                                    gm_f_unsupported_2seq49l((void *)&t171, t168, GM_CONV(gm_cseahvg8v7p0vs, t169), t170);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t171);
                                    goto gm_fdone;
                                }
                                gm_l56 = GM_ZERO(gm_tsg40glpvq01o);
                            }
gm_lb28:;
                            memmove(((uint8_t *)&gm_l55), ((uint8_t *)&gm_l56), 112);
                            goto gm_lb26;
                        }
gm_lb27:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l55 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb26:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l55), 112);
                    goto gm_lb1;
                }
gm_lb25:;
            }
            {
                {
                    uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t173 = (uint8_t)(t172 == ((uint8_t)10ULL));
                    if (!t173) {
                        goto gm_lb30;
                    }
                    uint32_t t174 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l23 = t174;
                    void * t175 = GM_LD(void *, ((((uint8_t *)&F.l1) + 16) + 8));
                    gm_l24 = t175;
                    {
                        {
                            uint8_t t176 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t177 = (uint8_t)(t176 == ((uint8_t)10ULL));
                            if (!t177) {
                                goto gm_lb32;
                            }
                            uint32_t t178 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
                            gm_l25 = t178;
                            void * t179 = GM_LD(void *, ((((uint8_t *)&F.l2) + 16) + 8));
                            gm_l26 = t179;
                            uint32_t t180 = gm_l23;
                            uint32_t t181 = gm_l25;
                            uint8_t t182 = (!(t180 == t181));
                            if (t182) {
                                memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                                goto gm_fdone;
                            }
                            uint8_t t183 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l24)) != 0);
                            if (t183) {
                                void * t184 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                gm_l27 = t184;
                            } else {
                                memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)1));
                                goto gm_fdone;
                            }
                            uint8_t t185 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l26)) != 0);
                            if (t185) {
                                void * t186 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                gm_l28 = t186;
                            } else {
                                memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)1));
                                goto gm_fdone;
                            }
                            void * t187 = gm_l0;
                            gm_t88rcucg1b7uk t188 = gm_l3;
                            uint32_t t189 = gm_l23;
                            gm_tkn42u7na3t81 t190 = gm_f_payload_ty_mu1ii1k(t187, GM_CONV(gm_csguankko4lmhd, t188), t189);
                            gm_l59 = t190;
                            uint8_t t191 = (uint8_t)((((uint8_t *)&gm_l59))[4] != 0);
                            if (t191) {
                                gm_t88rcucg1b7uk t192 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l59));
                                gm_l29 = t192;
                            } else {
                                void * t193 = gm_l0;
                                gm_tl874t2atnlh3 t194 = gm_l4;
                                gm_b16_8 t195;
                                GM_ST(void *, (uint8_t *)&t195, (void *)(gm_s9ofbo8c28rrv));
                                GM_ST(uintptr_t, (uint8_t *)&t195 + 8, (uintptr_t)(15));
                                gm_t39uai1ajk3qv t196;
                                gm_f_unsupported_2seq49l((void *)&t196, t193, GM_CONV(gm_cseahvg8v7p0vs, t194), t195);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t196);
                                goto gm_fdone;
                            }
                            {
                                void * t197 = gm_l0;
                                void * t198 = gm_l27;
                                void * t199 = gm_l28;
                                gm_t88rcucg1b7uk t200 = gm_l29;
                                gm_tl874t2atnlh3 t201 = gm_l4;
                                gm_t6evimt84lndq t202 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t198));
                                gm_t6evimt84lndq t203 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t199));
                                gm_f_equal_hinsj77_sso7d0d((void *)&gm_l58, (void *)NULL, cx, NULL, t197, &t202, &t203, t200, t201);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb31;
                        }
gm_lb32:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l58 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb31:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l58), 112);
                    goto gm_lb1;
                }
gm_lb30:;
            }
            {
                {
                    uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t205 = (uint8_t)(t204 == ((uint8_t)3ULL));
                    if (!t205) {
                        goto gm_lb33;
                    }
                    void * t206 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l30 = t206;
                    {
                        {
                            uint8_t t207 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t208 = (uint8_t)(t207 == ((uint8_t)3ULL));
                            if (!t208) {
                                goto gm_lb35;
                            }
                            void * t209 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                            gm_l31 = t209;
                            void * t210 = gm_l30;
                            uint64_t t211 = GM_LD(uint64_t, (((uint8_t *)t210) + 8));
                            void * t212 = gm_l31;
                            uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)t212) + 8));
                            uint8_t t214 = (!(t211 == t213));
                            if (t214) {
                                memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                                goto gm_fdone;
                            }
                            {
                                void * t215 = gm_l0;
                                gm_t88rcucg1b7uk t216 = gm_l3;
                                void * t217 = gm_l30;
                                uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)t217) + 8));
                                gm_f_field_tys_foan32f_sso7d0d((void *)&gm_l61, (void *)NULL, cx, NULL, t215, t216, t218);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t219 = (uint8_t)((((uint8_t *)&gm_l61))[16] != 0);
                            if (t219) {
                                gm_b16_8 t220 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l61));
                                gm_l32 = t220;
                            } else {
                                void * t221 = gm_l0;
                                gm_tl874t2atnlh3 t222 = gm_l4;
                                gm_b16_8 t223;
                                GM_ST(void *, (uint8_t *)&t223, (void *)(gm_s9ofbo8c28rrv));
                                GM_ST(uintptr_t, (uint8_t *)&t223 + 8, (uintptr_t)(15));
                                gm_t39uai1ajk3qv t224;
                                gm_f_unsupported_2seq49l((void *)&t224, t221, GM_CONV(gm_cseahvg8v7p0vs, t222), t223);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t224);
                                goto gm_fdone;
                            }
                            gm_l34 = ((uint64_t)0ULL);
                            void * t225 = gm_l30;
                            uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)t225) + 8));
                            gm_l33 = t226;
                            {
                                {
                                    uint64_t t227 = gm_l34;
                                    uint64_t t228 = gm_l33;
                                    uint8_t t229 = (t227 < t228);
                                    if (!t229) {
                                        goto gm_lb55;
                                    }
                                    uint64_t t230 = (uint64_t)((uint64_t)t228 - (uint64_t)((uint64_t)1ULL));
                                    uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                    uint8_t t232 = (t230 < t231);
                                    if (!t232) {
                                        goto gm_lb55;
                                    }
                                    for (;;) {
                                        uint64_t t233 = gm_l34;
                                        uint64_t t234 = gm_l33;
                                        uint8_t t235 = (t233 < t234);
                                        if (!t235) {
                                            goto gm_lb36;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t236 = gm_l34;
                                                    gm_l35 = t236;
                                                    {
                                                        void * t237 = gm_l0;
                                                        void * t238 = gm_l30;
                                                        void * t239 = GM_LD(void *, ((uint8_t *)t238));
                                                        uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)t238) + 8));
                                                        uint64_t t241 = gm_l35;
                                                        if ((uintptr_t)t241 >= (uintptr_t)(t240)) gm_trap_index((uintptr_t)t241, t240, gm_src08qu1nakvept, 268, 36);
                                                        void * t242 = gm_l31;
                                                        void * t243 = GM_LD(void *, ((uint8_t *)t242));
                                                        uint64_t t244 = GM_LD(uint64_t, (((uint8_t *)t242) + 8));
                                                        uint64_t t245 = gm_l35;
                                                        if ((uintptr_t)t245 >= (uintptr_t)(t244)) gm_trap_index((uintptr_t)t245, t244, gm_src08qu1nakvept, 268, 48);
                                                        void * t246 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                                        uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                                        uint64_t t248 = gm_l35;
                                                        gm_t88rcucg1b7uk t249 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t246) + (uintptr_t)t248 * 4));
                                                        gm_tl874t2atnlh3 t250 = gm_l4;
                                                        gm_t6evimt84lndq t251 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t239) + (uintptr_t)t241 * 48));
                                                        gm_t6evimt84lndq t252 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t243) + (uintptr_t)t245 * 48));
                                                        gm_f_equal_hinsj77_sso7d0d((void *)&gm_l62, (void *)NULL, cx, NULL, t237, &t251, &t252, t249, t250);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t253 = (uint8_t)!((((uint8_t *)&gm_l62))[0] != 0);
                                                    if (t253) {
                                                    } else {
                                                        gm_t39uai1ajk3qv t254 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l62) + 16));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t254);
                                                        goto gm_fdone;
                                                    }
                                                    uint8_t t255 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 16));
                                                    uint8_t t256 = (uint8_t)!t255;
                                                    if (t256) {
                                                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                                                        goto gm_fdone;
                                                    }
                                                    goto gm_lb57;
                                                }
gm_lb58:;
                                                gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 267, 13);
                                            }
gm_lb57:;
                                        }
gm_lb56:;
                                        uint64_t t257 = gm_l34;
                                        uint64_t t258 = (uint64_t)((uint64_t)t257 + (uint64_t)((uint64_t)1ULL));
                                        gm_l34 = t258;
                                    }
                                }
gm_lb55:;
                                for (;;) {
                                    uint64_t t259 = gm_l34;
                                    uint64_t t260 = gm_l33;
                                    uint8_t t261 = (t259 < t260);
                                    if (!t261) {
                                        goto gm_lb36;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t262 = gm_l34;
                                                gm_l35 = t262;
                                                {
                                                    void * t263 = gm_l0;
                                                    void * t264 = gm_l30;
                                                    void * t265 = GM_LD(void *, ((uint8_t *)t264));
                                                    uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)t264) + 8));
                                                    uint64_t t267 = gm_l35;
                                                    if ((uintptr_t)t267 >= (uintptr_t)(t266)) gm_trap_index((uintptr_t)t267, t266, gm_src08qu1nakvept, 268, 36);
                                                    void * t268 = gm_l31;
                                                    void * t269 = GM_LD(void *, ((uint8_t *)t268));
                                                    uint64_t t270 = GM_LD(uint64_t, (((uint8_t *)t268) + 8));
                                                    uint64_t t271 = gm_l35;
                                                    if ((uintptr_t)t271 >= (uintptr_t)(t270)) gm_trap_index((uintptr_t)t271, t270, gm_src08qu1nakvept, 268, 48);
                                                    void * t272 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                                    uint64_t t273 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                                    uint64_t t274 = gm_l35;
                                                    if ((uintptr_t)t274 >= (uintptr_t)(t273)) gm_trap_index((uintptr_t)t274, t273, gm_src08qu1nakvept, 268, 60);
                                                    gm_t88rcucg1b7uk t275 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t272) + (uintptr_t)t274 * 4));
                                                    gm_tl874t2atnlh3 t276 = gm_l4;
                                                    gm_t6evimt84lndq t277 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t265) + (uintptr_t)t267 * 48));
                                                    gm_t6evimt84lndq t278 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t269) + (uintptr_t)t271 * 48));
                                                    gm_f_equal_hinsj77_sso7d0d((void *)&gm_l62, (void *)NULL, cx, NULL, t263, &t277, &t278, t275, t276);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                uint8_t t279 = (uint8_t)!((((uint8_t *)&gm_l62))[0] != 0);
                                                if (t279) {
                                                } else {
                                                    gm_t39uai1ajk3qv t280 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l62) + 16));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t280);
                                                    goto gm_fdone;
                                                }
                                                uint8_t t281 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 16));
                                                uint8_t t282 = (uint8_t)!t281;
                                                if (t282) {
                                                    memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb39;
                                            }
gm_lb40:;
                                            gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 267, 13);
                                        }
gm_lb39:;
                                    }
gm_lb38:;
                                    uint64_t t283 = gm_l34;
                                    uint64_t t284 = (uint64_t)((uint64_t)t283 + (uint64_t)((uint64_t)1ULL));
                                    gm_l34 = t284;
                                }
                            }
gm_lb36:;
                            {
                                memset(&gm_l60, 0, sizeof gm_l60);
                                ((uint8_t *)&gm_l60)[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&gm_l60 + 16), ((uint8_t)1));
                            }
                            goto gm_lb34;
                        }
gm_lb35:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l60 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb34:;
                    memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l60), 112);
                    goto gm_lb1;
                }
gm_lb33:;
            }
            {
                {
                    uint8_t t285 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t286 = (uint8_t)(t285 == ((uint8_t)5ULL));
                    if (!t286) {
                        goto gm_lb41;
                    }
                    {
                        memmove(((uint8_t *)&gm_l36), (((uint8_t *)&F.l1) + 16), 32);
                    }
                    {
                        {
                            uint8_t t287 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t288 = (uint8_t)(t287 == ((uint8_t)5ULL));
                            if (!t288) {
                                goto gm_lb43;
                            }
                            {
                                memmove(((uint8_t *)&gm_l37), (((uint8_t *)&F.l2) + 16), 32);
                            }
                            {
                                {
                                    {
                                        void * t289 = gm_l5;
                                        gm_t88rcucg1b7uk t290 = gm_l3;
                                        gm_f_kind_jcnt4hm((void *)&gm_l65, t289, GM_CONV(gm_csguankko4lmhd, t290));
                                    }
                                    uint8_t t291 = GM_LD(uint8_t, (((uint8_t *)&gm_l65) + 0));
                                    uint8_t t292 = (uint8_t)(t291 == ((uint8_t)10ULL));
                                    if (!t292) {
                                        goto gm_lb45;
                                    }
                                    gm_t88rcucg1b7uk t293 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l65) + 8) + 4));
                                    gm_l38 = t293;
                                    uint64_t t294 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 24));
                                    uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 24));
                                    uint8_t t296 = (!(t294 == t295));
                                    if (t296) {
                                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                                        goto gm_fdone;
                                    }
                                    gm_l40 = ((uint64_t)0ULL);
                                    uint64_t t297 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 24));
                                    gm_l39 = t297;
                                    {
                                        for (;;) {
                                            uint64_t t298 = gm_l40;
                                            uint64_t t299 = gm_l39;
                                            uint8_t t300 = (t298 < t299);
                                            if (!t300) {
                                                goto gm_lb46;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t301 = gm_l40;
                                                        gm_l41 = t301;
                                                        {
                                                            void * t302 = gm_l0;
                                                            void * t303 = gm_l0;
                                                            uint64_t t304 = gm_l41;
                                                            gm_tkaapcii86udk t305;
                                                            gm_f_offset_nkn711s_sso7d0d((void *)&t305, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&gm_l36)), t304);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_t6evimt84lndq t306;
                                                            gm_f_load_nf7o5kl((void *)&t306, t303, &t305);
                                                            void * t307 = gm_l0;
                                                            uint64_t t308 = gm_l41;
                                                            gm_tkaapcii86udk t309;
                                                            gm_f_offset_nkn711s_sso7d0d((void *)&t309, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&gm_l37)), t308);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_t6evimt84lndq t310;
                                                            gm_f_load_nf7o5kl((void *)&t310, t307, &t309);
                                                            gm_t88rcucg1b7uk t311 = gm_l38;
                                                            gm_tl874t2atnlh3 t312 = gm_l4;
                                                            gm_f_equal_hinsj77_sso7d0d((void *)&gm_l66, (void *)NULL, cx, NULL, t302, &t306, &t310, t311, t312);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t313 = (uint8_t)!((((uint8_t *)&gm_l66))[0] != 0);
                                                        if (t313) {
                                                        } else {
                                                            gm_t39uai1ajk3qv t314 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l66) + 16));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t314);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t315 = GM_LD(uint8_t, (((uint8_t *)&gm_l66) + 16));
                                                        uint8_t t316 = (uint8_t)!t315;
                                                        if (t316) {
                                                            memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                                                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                                                            GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb49;
                                                    }
gm_lb50:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 276, 13);
                                                }
gm_lb49:;
                                            }
gm_lb48:;
                                            uint64_t t317 = gm_l40;
                                            uint64_t t318 = (uint64_t)((uint64_t)t317 + (uint64_t)((uint64_t)1ULL));
                                            gm_l40 = t318;
                                        }
                                    }
gm_lb46:;
                                    {
                                        memset(&gm_l64, 0, sizeof gm_l64);
                                        ((uint8_t *)&gm_l64)[0] = 0;
                                        GM_ST(uint8_t, ((uint8_t *)&gm_l64 + 16), ((uint8_t)1));
                                    }
                                    goto gm_lb44;
                                }
gm_lb45:;
                                {
                                    void * t319 = gm_l0;
                                    gm_tl874t2atnlh3 t320 = gm_l4;
                                    gm_b16_8 t321;
                                    GM_ST(void *, (uint8_t *)&t321, (void *)(gm_s9ofbo8c28rrv));
                                    GM_ST(uintptr_t, (uint8_t *)&t321 + 8, (uintptr_t)(15));
                                    gm_t39uai1ajk3qv t322;
                                    gm_f_unsupported_2seq49l((void *)&t322, t319, GM_CONV(gm_cseahvg8v7p0vs, t320), t321);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t322);
                                    goto gm_fdone;
                                }
                                gm_l64 = GM_ZERO(gm_tsg40glpvq01o);
                            }
gm_lb44:;
                            {
                                memmove(((uint8_t *)&gm_l63), ((uint8_t *)&gm_l64), 112);
                            }
                            goto gm_lb42;
                        }
gm_lb43:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l63 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb42:;
                    {
                        memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l63), 112);
                    }
                    goto gm_lb1;
                }
gm_lb41:;
            }
            {
                {
                    uint8_t t323 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t324 = (uint8_t)(t323 == ((uint8_t)4ULL));
                    if (!t324) {
                        goto gm_lb51;
                    }
                    {
                        memmove(((uint8_t *)&gm_l42), (((uint8_t *)&F.l1) + 16), 24);
                    }
                    {
                        {
                            uint8_t t325 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t326 = (uint8_t)(t325 == ((uint8_t)4ULL));
                            if (!t326) {
                                goto gm_lb53;
                            }
                            {
                                memmove(((uint8_t *)&gm_l43), (((uint8_t *)&F.l2) + 16), 24);
                            }
                            {
                                uint8_t t327 = gm_f_same_place_1r7qrqk(&(*(gm_tkaapcii86udk *)((uint8_t *)&gm_l42)), &(*(gm_tkaapcii86udk *)((uint8_t *)&gm_l43)));
                                memset(&gm_l67, 0, sizeof gm_l67);
                                ((uint8_t *)&gm_l67)[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&gm_l67 + 16), t327);
                            }
                            goto gm_lb52;
                        }
gm_lb53:;
                        memset(&(*(gm_tsg40glpvq01o *)gm_out), 0, sizeof (*(gm_tsg40glpvq01o *)gm_out));
                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), ((uint8_t)0));
                        goto gm_fdone;
                        gm_l67 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb52:;
                    {
                        memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l67), 112);
                    }
                    goto gm_lb1;
                }
gm_lb51:;
                {
                    {
                        void * t328 = gm_l0;
                        gm_tl874t2atnlh3 t329 = gm_l4;
                        gm_b16_8 t330;
                        GM_ST(void *, (uint8_t *)&t330, (void *)(gm_s8afn1h3asffl));
                        GM_ST(uintptr_t, (uint8_t *)&t330 + 8, (uintptr_t)(31));
                        gm_t39uai1ajk3qv t331;
                        gm_f_unsupported_2seq49l((void *)&t331, t328, GM_CONV(gm_cseahvg8v7p0vs, t329), t330);
                        GM_ST(uint8_t, (uint8_t *)&gm_l44 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l44 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l44 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l44 + 8, 0);
                        ((uint8_t *)&gm_l44)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l44 + 16), t331);
                    }
                    goto gm_lb1;
                }
gm_lb54:;
                gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 222, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l44), 112);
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
__attribute__((aligned(4))) void gm_f_field_tys_foan32f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2) {
    struct gm_fr_field_tys_foan32f F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* n */
    void * gm_l3; /* tys */
    gm_b16_8 gm_l4; /* elems */
    gm_t88rcucg1b7uk gm_l5; /* elem */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* id */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    GM_STACK_CHECK(&F, 598u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l15;
    gm_tlehlk3mrhb8h gm_l16;
    gm_th2lqbo77pvsc gm_l17;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    void * t21 = (void *)(((uint8_t *)t20) + 8);
    gm_l3 = t21;
    {
        void * t22 = gm_l3;
        gm_t88rcucg1b7uk t23 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l16, t22, GM_CONV(gm_csguankko4lmhd, t23));
    }
    {
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)12ULL));
            if (!t25) {
                goto gm_lb2;
            }
            gm_b16_8 t26 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 8));
            gm_l4 = t26;
            gm_b16_8 t27 = gm_l4;
            GM_ST(uint8_t, (uint8_t *)&gm_l15 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l15 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l15 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l15), t27);
            ((uint8_t *)&gm_l15)[16] = 1;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)11ULL));
            if (!t29) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l16) + 8) + 8));
            gm_l5 = t30;
            {
                gm_trqfvmjtt4sij t31;
                gm_f_list_nof7vfj((void *)&t31, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l6 = t31;
            }
            gm_l8 = ((uint64_t)0ULL);
            uint64_t t32 = gm_l2;
            gm_l7 = t32;
            {
                for (;;) {
                    uint64_t t33 = gm_l8;
                    uint64_t t34 = gm_l7;
                    uint8_t t35 = (t33 < t34);
                    if (!t35) {
                        goto gm_lb4;
                    }
                    {
                        {
                            {
                                void * t36 = (void *)((uint8_t *)&F.l6);
                                gm_t88rcucg1b7uk t37 = gm_l5;
                                gm_b0_1 t38 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t36, t37);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 345, 13);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t39 = gm_l8;
                    uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
                    gm_l8 = t40;
                }
            }
gm_lb4:;
            {
                gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
                GM_ST(uint8_t, (uint8_t *)&gm_l15 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l15 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l15 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l15), t42);
                ((uint8_t *)&gm_l15)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)17ULL));
            if (!t44) {
                goto gm_lb9;
            }
            uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 8));
            gm_l9 = t45;
            {
                {
                    {
                        void * t46 = gm_l0;
                        void * t47 = GM_LD(void *, ((uint8_t *)t46));
                        void * t48 = GM_LD(void *, (((uint8_t *)t47) + 1200));
                        uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 1200) + 8));
                        uint32_t t50 = gm_l9;
                        if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_src08qu1nakvept, 349, 28);
                        uint8_t t51 = GM_LD(uint8_t, (((((uint8_t *)t48) + (uintptr_t)t50 * 208) + 24) + 0));
                        uint8_t t52 = (uint8_t)(t51 == ((uint8_t)0ULL));
                        if (!t52) {
                            goto gm_lb11;
                        }
                        memmove(((uint8_t *)&F.l10), (((((uint8_t *)t48) + (uintptr_t)t50 * 208) + 24) + 8), 48);
                    }
                    {
                        gm_trqfvmjtt4sij t53;
                        gm_f_list_nof7vfj((void *)&t53, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l11 = t53;
                    }
                    gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                    gm_l12 = t54;
                    gm_l13 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t55 = gm_l13;
                            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint8_t t57 = (t55 < t56);
                            if (!t57) {
                                goto gm_lb12;
                            }
                            {
                                void * t58 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                uint64_t t60 = gm_l13;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l14), (((uint8_t *)t58) + (uintptr_t)t60 * 40), 40);
                                        void * t61 = (void *)((uint8_t *)&F.l11);
                                        gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l14) + 16));
                                        gm_b0_1 t63 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t61, t62);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb15;
                                    }
gm_lb16:;
                                    gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 351, 13);
                                }
gm_lb15:;
                            }
gm_lb14:;
                            uint64_t t64 = gm_l13;
                            uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                            gm_l13 = t65;
                        }
                    }
gm_lb12:;
                    {
                        gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                        gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
                        GM_ST(uint8_t, (uint8_t *)&gm_l17 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l17 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l17 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l17), t67);
                        ((uint8_t *)&gm_l17)[16] = 1;
                    }
                    goto gm_lb10;
                }
gm_lb11:;
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
                gm_l17 = GM_ZERO(gm_th2lqbo77pvsc);
            }
gm_lb10:;
            memmove(((uint8_t *)&gm_l15), ((uint8_t *)&gm_l17), 24);
            goto gm_lb1;
        }
gm_lb9:;
        {
            memset(&gm_l15, 0, sizeof gm_l15);
            goto gm_lb1;
        }
gm_lb17:;
        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 341, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l15), 24);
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
__attribute__((aligned(4))) void gm_f_field_tys_foan32f_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2) {
    struct gm_fr_field_tys_foan32f F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* n */
    void * gm_l3; /* tys */
    gm_b16_8 gm_l4; /* elems */
    gm_t88rcucg1b7uk gm_l5; /* elem */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* id */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    GM_STACK_CHECK(&F, 598u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l15;
    gm_tlehlk3mrhb8h gm_l16;
    gm_th2lqbo77pvsc gm_l17;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    void * t21 = (void *)(((uint8_t *)t20) + 8);
    gm_l3 = t21;
    {
        void * t22 = gm_l3;
        gm_t88rcucg1b7uk t23 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l16, t22, GM_CONV(gm_csguankko4lmhd, t23));
    }
    {
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)12ULL));
            if (!t25) {
                goto gm_lb2;
            }
            gm_b16_8 t26 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 8));
            gm_l4 = t26;
            gm_b16_8 t27 = gm_l4;
            GM_ST(uint8_t, (uint8_t *)&gm_l15 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l15 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l15 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l15), t27);
            ((uint8_t *)&gm_l15)[16] = 1;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)11ULL));
            if (!t29) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l16) + 8) + 8));
            gm_l5 = t30;
            {
                gm_trqfvmjtt4sij t31;
                gm_f_list_nof7vfj_sso7d0d((void *)&t31, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l6 = t31;
            }
            gm_l8 = ((uint64_t)0ULL);
            uint64_t t32 = gm_l2;
            gm_l7 = t32;
            {
                for (;;) {
                    uint64_t t33 = gm_l8;
                    uint64_t t34 = gm_l7;
                    uint8_t t35 = (t33 < t34);
                    if (!t35) {
                        goto gm_lb4;
                    }
                    {
                        {
                            {
                                void * t36 = (void *)((uint8_t *)&F.l6);
                                gm_t88rcucg1b7uk t37 = gm_l5;
                                gm_b0_1 t38 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t36, t37);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 345, 13);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t39 = gm_l8;
                    uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
                    gm_l8 = t40;
                }
            }
gm_lb4:;
            {
                gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
                GM_ST(uint8_t, (uint8_t *)&gm_l15 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l15 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l15 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l15), t42);
                ((uint8_t *)&gm_l15)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)17ULL));
            if (!t44) {
                goto gm_lb9;
            }
            uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 8));
            gm_l9 = t45;
            {
                {
                    {
                        void * t46 = gm_l0;
                        void * t47 = GM_LD(void *, ((uint8_t *)t46));
                        void * t48 = GM_LD(void *, (((uint8_t *)t47) + 1200));
                        uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 1200) + 8));
                        uint32_t t50 = gm_l9;
                        if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_src08qu1nakvept, 349, 28);
                        uint8_t t51 = GM_LD(uint8_t, (((((uint8_t *)t48) + (uintptr_t)t50 * 208) + 24) + 0));
                        uint8_t t52 = (uint8_t)(t51 == ((uint8_t)0ULL));
                        if (!t52) {
                            goto gm_lb11;
                        }
                        memmove(((uint8_t *)&F.l10), (((((uint8_t *)t48) + (uintptr_t)t50 * 208) + 24) + 8), 48);
                    }
                    {
                        gm_trqfvmjtt4sij t53;
                        gm_f_list_nof7vfj_sso7d0d((void *)&t53, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l11 = t53;
                    }
                    gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                    gm_l12 = t54;
                    gm_l13 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t55 = gm_l13;
                            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint8_t t57 = (t55 < t56);
                            if (!t57) {
                                goto gm_lb12;
                            }
                            {
                                void * t58 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                uint64_t t60 = gm_l13;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l14), (((uint8_t *)t58) + (uintptr_t)t60 * 40), 40);
                                        void * t61 = (void *)((uint8_t *)&F.l11);
                                        gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l14) + 16));
                                        gm_b0_1 t63 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t61, t62);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb15;
                                    }
gm_lb16:;
                                    gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 351, 13);
                                }
gm_lb15:;
                            }
gm_lb14:;
                            uint64_t t64 = gm_l13;
                            uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                            gm_l13 = t65;
                        }
                    }
gm_lb12:;
                    {
                        gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                        gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
                        GM_ST(uint8_t, (uint8_t *)&gm_l17 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l17 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l17 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l17), t67);
                        ((uint8_t *)&gm_l17)[16] = 1;
                    }
                    goto gm_lb10;
                }
gm_lb11:;
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
                gm_l17 = GM_ZERO(gm_th2lqbo77pvsc);
            }
gm_lb10:;
            memmove(((uint8_t *)&gm_l15), ((uint8_t *)&gm_l17), 24);
            goto gm_lb1;
        }
gm_lb9:;
        {
            memset(&gm_l15, 0, sizeof gm_l15);
            goto gm_lb1;
        }
gm_lb17:;
        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 341, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l15), 24);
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
extern __attribute__((aligned(4))) void gm_f_fn_nk9vjph(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern __attribute__((aligned(4))) void gm_f_fn_s3ukede(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_byte_words_gtg9hm1(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_hash_byte_words_gtg9hm1 F;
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
                if (o21) gm_trap("integer overflow in `-`", gm_src08qu1nakvept, 23, 22);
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
                                        if (n50 >= 64) gm_trap_shift((uint64_t)n50, "u64", gm_src08qu1nakvept, 23, 51);
                                        uint64_t r51 = (uint64_t)((uint64_t)t46 << (int)n50);
                                        bool o52 = (uint64_t)(r51 >> (int)n50) != t46;
                                        if (o52) gm_trap("integer overflow in `<<`", gm_src08qu1nakvept, 23, 51);
                                        uint64_t t53 = r51;
                                        uint64_t t54 = (uint64_t)(t39 | t53);
                                        gm_l3 = t54;
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 23, 9);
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
                                    if (o67) gm_trap("integer overflow in `+`", gm_src08qu1nakvept, 23, 61);
                                    uint64_t t68 = r66;
                                    if ((uintptr_t)t68 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t68, t63, gm_src08qu1nakvept, 23, 55);
                                    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t62) + (uintptr_t)t68 * 1));
                                    uint64_t t70 = (uint64_t)t69;
                                    uint64_t t71 = gm_l6;
                                    uint64_t r72; bool o73 = __builtin_mul_overflow(t71, ((uint64_t)8ULL), &r72);
                                    if (o73) gm_trap("integer overflow in `*`", gm_src08qu1nakvept, 23, 76);
                                    uint64_t t74 = r72;
                                    uint64_t t75 = (uint64_t)t74;
                                    unsigned __int128 n76 = (unsigned __int128)t75;
                                    if (n76 >= 64) gm_trap_shift((uint64_t)n76, "u64", gm_src08qu1nakvept, 23, 51);
                                    uint64_t r77 = (uint64_t)((uint64_t)t70 << (int)n76);
                                    bool o78 = (uint64_t)(r77 >> (int)n76) != t70;
                                    if (o78) gm_trap("integer overflow in `<<`", gm_src08qu1nakvept, 23, 51);
                                    uint64_t t79 = r77;
                                    uint64_t t80 = (uint64_t)(t61 | t79);
                                    gm_l3 = t80;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 23, 9);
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
                gm_f_hash_word_r89fvfg(t83, t84);
                uint64_t t85 = gm_l2;
                uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)8ULL), &r86);
                if (o87) gm_trap("integer overflow in `+`", gm_src08qu1nakvept, 25, 9);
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
__attribute__((aligned(4))) void gm_f_hash_value_j2e3sqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_hash_value_j2e3sqh F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    void * gm_l3; /* h */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    unsigned __int128 gm_l6; /* raw */
    gm_ttovhfee8mf28 gm_l7; /* info */
    unsigned __int128 gm_l8; /* x */
    double gm_l9; /* f */
    double gm_l10; /* x */
    uint8_t gm_l11; /* b */
    gm_t88rcucg1b7uk gm_l12; /* inner */
    void * gm_l13; /* x */
    gm_t88rcucg1b7uk gm_l14; /* err */
    gm_t88rcucg1b7uk gm_l15; /* ok */
    void * gm_l16; /* x */
    void * gm_l17; /* x */
    gm_t88rcucg1b7uk gm_l18; /* et */
    gm_b16_8 gm_l20; /* bytes */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* k */
    gm_t88rcucg1b7uk gm_l24; /* et */
    gm_b16_8 gm_l26; /* bytes */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    gm_b16_8 gm_l30; /* elems */
    void * gm_l31; /* a */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* i */
    uint32_t gm_l36; /* id */
    gm_t88rcucg1b7uk gm_l38; /* bt */
    unsigned __int128 gm_l39; /* raw */
    void * gm_l40; /* a */
    gm_b16_8 gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* i */
    gm_b16_8 gm_l45; /* variants */
    uint32_t gm_l46; /* index */
    void * gm_l47; /* payload */
    gm_t88rcucg1b7uk gm_l48; /* pt */
    void * gm_l49; /* p */
    GM_STACK_CHECK(&F, 7411u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t9j082e6qvnjj gm_l50;
    gm_tlehlk3mrhb8h gm_l51;
    gm_t9j082e6qvnjj gm_l52;
    gm_t9j082e6qvnjj gm_l53;
    gm_t9j082e6qvnjj gm_l54;
    uint64_t gm_l55;
    gm_t9j082e6qvnjj gm_l56;
    gm_t9j082e6qvnjj gm_l57;
    gm_t9j082e6qvnjj gm_l58;
    gm_th2lqbo77pvsc gm_l59;
    gm_t9j082e6qvnjj gm_l60;
    gm_t9j082e6qvnjj gm_l61;
    gm_th2lqbo77pvsc gm_l62;
    gm_t9j082e6qvnjj gm_l63;
    gm_t9j082e6qvnjj gm_l64;
    gm_thf8as07kj3uj gm_l65;
    gm_t9j082e6qvnjj gm_l66;
    gm_t9j082e6qvnjj gm_l67;
    gm_t9p38b040grms gm_l68;
    gm_t9j082e6qvnjj gm_l69;
    gm_thf8as07kj3uj gm_l70;
    gm_t9j082e6qvnjj gm_l71;
    gm_t9j082e6qvnjj gm_l72;
    {
        void * t83 = F.l0;
        void * t84 = GM_LD(void *, ((uint8_t *)t83));
        void * t85 = (void *)(((uint8_t *)t84) + 8);
        gm_l5 = t85;
        void * t86 = gm_l5;
        gm_t88rcucg1b7uk t87 = gm_l2;
        gm_f_kind_jcnt4hm((void *)&gm_l51, t86, GM_CONV(gm_csguankko4lmhd, t87));
        {
            {
                {
                    {
                        {
                            uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t89 = (uint8_t)(t88 == ((uint8_t)0ULL));
                            if (!t89) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t91 = (uint8_t)(t90 == ((uint8_t)1ULL));
                            if (!t91) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t93 = (uint8_t)(t92 == ((uint8_t)2ULL));
                            if (!t93) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    {
                        {
                            uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t95 = (uint8_t)(t94 == ((uint8_t)0ULL));
                            if (!t95) {
                                goto gm_lb8;
                            }
                            unsigned __int128 t96 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
                            gm_l6 = t96;
                            void * t97 = F.l0;
                            gm_t88rcucg1b7uk t98 = gm_l2;
                            gm_ttovhfee8mf28 t99 = gm_f_int_info_2r9qb5n(t97, GM_CONV(gm_csguankko4lmhd, t98));
                            gm_l7 = t99;
                            unsigned __int128 t100 = gm_l6;
                            uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                            unsigned __int128 t102 = gm_f_mask_gbhl4hp(t101);
                            unsigned __int128 t103 = (unsigned __int128)(t100 & t102);
                            gm_l8 = t103;
                            {
                                {
                                    uint8_t t104 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                                    if (!t104) {
                                        goto gm_lb10;
                                    }
                                    uint32_t t105 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                                    uint8_t t106 = (t105 < ((uint32_t)128ULL));
                                    if (!t106) {
                                        goto gm_lb10;
                                    }
                                    unsigned __int128 t107 = gm_l8;
                                    uint32_t t108 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                                    uint32_t x111 = t108;
                                    uint32_t r109 = (uint32_t)(x111 - ((uint32_t)1ULL)); bool o110 = r109 > x111;
                                    if (o110) gm_trap("integer overflow in `-`", gm_src08qu1nakvept, 111, 63);
                                    uint32_t t112 = r109;
                                    unsigned __int128 t113 = (unsigned __int128)t112;
                                    unsigned __int128 n114 = (unsigned __int128)t113;
                                    if (n114 >= 128) gm_trap_shift((uint64_t)n114, "u128", gm_src08qu1nakvept, 111, 53);
                                    unsigned __int128 t115 = (unsigned __int128)(t107 >> (int)n114);
                                    unsigned __int128 t116 = (unsigned __int128)(t115 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
                                    uint8_t t117 = ((t116 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
                                    if (!t117) {
                                        goto gm_lb10;
                                    }
                                    unsigned __int128 t118 = gm_l8;
                                    uint32_t t119 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                                    unsigned __int128 t120 = gm_f_mask_gbhl4hp(t119);
                                    unsigned __int128 t121 = (unsigned __int128)~t120;
                                    unsigned __int128 t122 = (unsigned __int128)(t118 | t121);
                                    gm_l8 = t122;
                                    goto gm_lb9;
                                }
gm_lb10:;
                            }
gm_lb9:;
                            void * t123 = gm_l3;
                            unsigned __int128 t124 = gm_l8;
                            uint64_t t125 = (uint64_t)t124;
                            gm_f_hash_word_r89fvfg(t123, t125);
                            uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                            uint8_t t127 = (t126 > ((uint32_t)64ULL));
                            if (t127) {
                                void * t128 = gm_l3;
                                unsigned __int128 t129 = gm_l8;
                                unsigned __int128 n130 = (unsigned __int128)((uint64_t)64ULL);
                                if (n130 >= 128) gm_trap_shift((uint64_t)n130, "u128", gm_src08qu1nakvept, 113, 47);
                                unsigned __int128 t131 = (unsigned __int128)(t129 >> (int)n130);
                                uint64_t t132 = (uint64_t)t131;
                                gm_f_hash_word_r89fvfg(t128, t132);
                            }
                            memset(&gm_l52, 0, sizeof gm_l52);
                            ((uint8_t *)&gm_l52)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l52 + 16), GM_ZERO(gm_b0_1));
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            void * t133 = F.l0;
                            gm_tl874t2atnlh3 t134 = gm_l4;
                            gm_b16_8 t135;
                            GM_ST(void *, (uint8_t *)&t135, (void *)(gm_srtm6s969i45s));
                            GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(21));
                            gm_t39uai1ajk3qv t136;
                            gm_f_unsupported_2seq49l((void *)&t136, t133, GM_CONV(gm_cseahvg8v7p0vs, t134), t135);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t136);
                            goto gm_fdone;
                        }
                        gm_l52 = GM_ZERO(gm_t9j082e6qvnjj);
                    }
gm_lb7:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l52), 112);
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t138 = (uint8_t)(t137 == ((uint8_t)3ULL));
                    if (!t138) {
                        goto gm_lb11;
                    }
                    {
                        {
                            uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t140 = (uint8_t)(t139 == ((uint8_t)1ULL));
                            if (!t140) {
                                goto gm_lb13;
                            }
                            double t141 = GM_LD(double, (((uint8_t *)&F.l1) + 16));
                            gm_l9 = t141;
                            double t142 = gm_l9;
                            uint8_t t143 = ((t142 == ((double)0e0)));
                            if (t143) {
                                gm_l10 = ((double)0e0);
                            } else {
                                double t144 = gm_l9;
                                gm_l10 = t144;
                            }
                            void * t145 = gm_l3;
                            double t146 = gm_l10;
                            uint64_t t147;
                            memset(&t147, 0, sizeof t147); memcpy(&t147, ((uint8_t *)&t146), sizeof t147 < 8 ? sizeof t147 : 8);
                            gm_f_hash_word_r89fvfg(t145, t147);
                            memset(&gm_l53, 0, sizeof gm_l53);
                            ((uint8_t *)&gm_l53)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l53 + 16), GM_ZERO(gm_b0_1));
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            void * t148 = F.l0;
                            gm_tl874t2atnlh3 t149 = gm_l4;
                            gm_b16_8 t150;
                            GM_ST(void *, (uint8_t *)&t150, (void *)(gm_srtm6s969i45s));
                            GM_ST(uintptr_t, (uint8_t *)&t150 + 8, (uintptr_t)(21));
                            gm_t39uai1ajk3qv t151;
                            gm_f_unsupported_2seq49l((void *)&t151, t148, GM_CONV(gm_cseahvg8v7p0vs, t149), t150);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t151);
                            goto gm_fdone;
                        }
                        gm_l53 = GM_ZERO(gm_t9j082e6qvnjj);
                    }
gm_lb12:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l53), 112);
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t152 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t153 = (uint8_t)(t152 == ((uint8_t)4ULL));
                    if (!t153) {
                        goto gm_lb14;
                    }
                    {
                        {
                            uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t155 = (uint8_t)(t154 == ((uint8_t)2ULL));
                            if (!t155) {
                                goto gm_lb16;
                            }
                            uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
                            gm_l11 = t156;
                            void * t157 = gm_l3;
                            uint8_t t158 = gm_l11;
                            if (t158) {
                                gm_l55 = ((uint64_t)1ULL);
                            } else {
                                gm_l55 = ((uint64_t)0ULL);
                            }
                            uint64_t t159 = gm_l55;
                            gm_f_hash_word_r89fvfg(t157, t159);
                            memset(&gm_l54, 0, sizeof gm_l54);
                            ((uint8_t *)&gm_l54)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l54 + 16), GM_ZERO(gm_b0_1));
                            goto gm_lb15;
                        }
gm_lb16:;
                        {
                            void * t160 = F.l0;
                            gm_tl874t2atnlh3 t161 = gm_l4;
                            gm_b16_8 t162;
                            GM_ST(void *, (uint8_t *)&t162, (void *)(gm_srtm6s969i45s));
                            GM_ST(uintptr_t, (uint8_t *)&t162 + 8, (uintptr_t)(21));
                            gm_t39uai1ajk3qv t163;
                            gm_f_unsupported_2seq49l((void *)&t163, t160, GM_CONV(gm_cseahvg8v7p0vs, t161), t162);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t163);
                            goto gm_fdone;
                        }
                        gm_l54 = GM_ZERO(gm_t9j082e6qvnjj);
                    }
gm_lb15:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l54), 112);
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t165 = (uint8_t)(t164 == ((uint8_t)5ULL));
                    if (!t165) {
                        goto gm_lb17;
                    }
                    memset(&(*(gm_t9j082e6qvnjj *)gm_out), 0, sizeof (*(gm_t9j082e6qvnjj *)gm_out));
                    ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t167 = (uint8_t)(t166 == ((uint8_t)13ULL));
                    if (!t167) {
                        goto gm_lb18;
                    }
                    gm_t88rcucg1b7uk t168 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l51) + 8));
                    gm_l12 = t168;
                    void * t169 = F.l0;
                    void * t170 = GM_LD(void *, ((uint8_t *)t169));
                    gm_t88rcucg1b7uk t171 = gm_l12;
                    uint8_t t172 = gm_f_is_nullable_pointer_nkie06s(t170, GM_CONV(gm_csguankko4lmhd, t171));
                    if (t172) {
                        {
                            gm_t6evimt84lndq t173 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                            uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&t173) + 0));
                            uint8_t t175 = (uint8_t)((t174 == ((uint8_t)6ULL)));
                            gm_t6evimt84lndq t176;
                            memset(&t176, 0, sizeof t176);
                            GM_ST(uint8_t, ((uint8_t *)&t176 + 0), ((uint8_t)6ULL));
                            if (t175) {
                                void * t177 = gm_l3;
                                gm_f_hash_word_r89fvfg(t177, ((uint64_t)0ULL));
                                memset(&(*(gm_t9j082e6qvnjj *)gm_out), 0, sizeof (*(gm_t9j082e6qvnjj *)gm_out));
                                ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                        }
                        {
                            void * t178 = F.l0;
                            gm_tl874t2atnlh3 t179 = gm_l4;
                            gm_b16_8 t180 = GM_LD(gm_b16_8, ((uint8_t *)gm_cpr60jghihe));
                            gm_t39uai1ajk3qv t181;
                            gm_f_no_address_pa23074((void *)&t181, (void *)NULL, cx, NULL, t178, t179, t180);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t181);
                            goto gm_fdone;
                        }
                    }
                    {
                        {
                            uint8_t t182 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t183 = (uint8_t)(t182 == ((uint8_t)7ULL));
                            if (!t183) {
                                goto gm_lb20;
                            }
                            void * t184 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                            gm_l13 = t184;
                            void * t185 = gm_l3;
                            gm_f_hash_word_r89fvfg(t185, ((uint64_t)1ULL));
                            {
                                void * t186 = F.l0;
                                void * t187 = gm_l13;
                                gm_t88rcucg1b7uk t188 = gm_l12;
                                void * t189 = gm_l3;
                                gm_tl874t2atnlh3 t190 = gm_l4;
                                gm_t6evimt84lndq t191 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t187));
                                gm_f_hash_value_j2e3sqh((void *)&gm_l56, (void *)NULL, cx, NULL, t186, &t191, t188, t189, t190);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                        {
                            uint8_t t192 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t193 = (uint8_t)(t192 == ((uint8_t)6ULL));
                            if (!t193) {
                                goto gm_lb21;
                            }
                            void * t194 = gm_l3;
                            gm_f_hash_word_r89fvfg(t194, ((uint64_t)0ULL));
                            memset(&gm_l56, 0, sizeof gm_l56);
                            ((uint8_t *)&gm_l56)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l56 + 16), GM_ZERO(gm_b0_1));
                            goto gm_lb19;
                        }
gm_lb21:;
                        {
                            {
                                void * t195 = F.l0;
                                gm_tl874t2atnlh3 t196 = gm_l4;
                                gm_b16_8 t197;
                                GM_ST(void *, (uint8_t *)&t197, (void *)(gm_srtm6s969i45s));
                                GM_ST(uintptr_t, (uint8_t *)&t197 + 8, (uintptr_t)(21));
                                gm_t39uai1ajk3qv t198;
                                gm_f_unsupported_2seq49l((void *)&t198, t195, GM_CONV(gm_cseahvg8v7p0vs, t196), t197);
                                GM_ST(uint8_t, (uint8_t *)&gm_l56 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l56 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l56 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l56 + 8, 0);
                                ((uint8_t *)&gm_l56)[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l56 + 16), t198);
                            }
                            goto gm_lb19;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 133, 13);
                    }
gm_lb19:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l56), 112);
                    goto gm_lb1;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t200 = (uint8_t)(t199 == ((uint8_t)14ULL));
                    if (!t200) {
                        goto gm_lb23;
                    }
                    gm_t88rcucg1b7uk t201 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l51) + 8));
                    gm_l14 = t201;
                    gm_t88rcucg1b7uk t202 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l51) + 8) + 4));
                    gm_l15 = t202;
                    {
                        {
                            uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t204 = (uint8_t)(t203 == ((uint8_t)8ULL));
                            if (!t204) {
                                goto gm_lb25;
                            }
                            void * t205 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                            gm_l16 = t205;
                            void * t206 = gm_l3;
                            gm_f_hash_word_r89fvfg(t206, ((uint64_t)0ULL));
                            {
                                void * t207 = F.l0;
                                void * t208 = gm_l16;
                                gm_t88rcucg1b7uk t209 = gm_l15;
                                void * t210 = gm_l3;
                                gm_tl874t2atnlh3 t211 = gm_l4;
                                gm_t6evimt84lndq t212 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t208));
                                gm_f_hash_value_j2e3sqh((void *)&gm_l57, (void *)NULL, cx, NULL, t207, &t212, t209, t210, t211);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb24;
                        }
gm_lb25:;
                        {
                            uint8_t t213 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t214 = (uint8_t)(t213 == ((uint8_t)9ULL));
                            if (!t214) {
                                goto gm_lb26;
                            }
                            void * t215 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                            gm_l17 = t215;
                            void * t216 = gm_l3;
                            gm_f_hash_word_r89fvfg(t216, ((uint64_t)1ULL));
                            {
                                void * t217 = F.l0;
                                void * t218 = gm_l17;
                                gm_t88rcucg1b7uk t219 = gm_l14;
                                void * t220 = gm_l3;
                                gm_tl874t2atnlh3 t221 = gm_l4;
                                gm_t6evimt84lndq t222 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t218));
                                gm_f_hash_value_j2e3sqh((void *)&gm_l57, (void *)NULL, cx, NULL, t217, &t222, t219, t220, t221);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb24;
                        }
gm_lb26:;
                        {
                            {
                                void * t223 = F.l0;
                                gm_tl874t2atnlh3 t224 = gm_l4;
                                gm_b16_8 t225;
                                GM_ST(void *, (uint8_t *)&t225, (void *)(gm_srtm6s969i45s));
                                GM_ST(uintptr_t, (uint8_t *)&t225 + 8, (uintptr_t)(21));
                                gm_t39uai1ajk3qv t226;
                                gm_f_unsupported_2seq49l((void *)&t226, t223, GM_CONV(gm_cseahvg8v7p0vs, t224), t225);
                                GM_ST(uint8_t, (uint8_t *)&gm_l57 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l57 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l57 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l57 + 8, 0);
                                ((uint8_t *)&gm_l57)[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l57 + 16), t226);
                            }
                            goto gm_lb24;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 144, 29);
                    }
gm_lb24:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l57), 112);
                    goto gm_lb1;
                }
gm_lb23:;
                {
                    uint8_t t227 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t228 = (uint8_t)(t227 == ((uint8_t)10ULL));
                    if (!t228) {
                        goto gm_lb28;
                    }
                    gm_t88rcucg1b7uk t229 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l51) + 8) + 4));
                    gm_l18 = t229;
                    {
                        {
                            uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t231 = (uint8_t)(t230 == ((uint8_t)5ULL));
                            if (!t231) {
                                goto gm_lb30;
                            }
                            {
                                memmove(((uint8_t *)&F.l19), (((uint8_t *)&F.l1) + 16), 32);
                            }
                            void * t232 = gm_l3;
                            uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 24));
                            gm_f_hash_word_r89fvfg(t232, t233);
                            {
                                {
                                    {
                                        void * t234 = F.l0;
                                        gm_t88rcucg1b7uk t235 = gm_l18;
                                        uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 24));
                                        gm_closure t237 = ((gm_closure){(void *)gm_f_fn_nk9vjph, (void *)&F.h, cx});
                                        gm_f_u8_elems_akjlvj2((void *)&gm_l59, (void *)NULL, cx, NULL, t234, t235, t236, t237);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t238 = (uint8_t)((((uint8_t *)&gm_l59))[16] != 0);
                                    if (!t238) {
                                        goto gm_lb32;
                                    }
                                    gm_b16_8 t239 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l59));
                                    gm_l20 = t239;
                                    void * t240 = gm_l3;
                                    gm_b16_8 t241 = gm_l20;
                                    gm_b16_8 t242 = GM_LD(gm_b16_8, ((uint8_t *)&t241));
                                    gm_f_hash_byte_words_gtg9hm1(t240, t242);
                                    {
                                        memset(&(*(gm_t9j082e6qvnjj *)gm_out), 0, sizeof (*(gm_t9j082e6qvnjj *)gm_out));
                                        ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 0;
                                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), GM_ZERO(gm_b0_1));
                                        goto gm_fdone;
                                    }
                                }
gm_lb32:;
                            }
gm_lb31:;
                            gm_l22 = ((uint64_t)0ULL);
                            uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 24));
                            gm_l21 = t243;
                            {
                                for (;;) {
                                    uint64_t t245 = gm_l22;
                                    uint64_t t246 = gm_l21;
                                    uint8_t t247 = (t245 < t246);
                                    if (!t247) {
                                        goto gm_lb33;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t248 = gm_l22;
                                                gm_l23 = t248;
                                                {
                                                    void * t249 = F.l0;
                                                    void * t250 = F.l0;
                                                    uint64_t t251 = gm_l23;
                                                    gm_tkaapcii86udk t252;
                                                    gm_f_offset_nkn711s((void *)&t252, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l19)), t251);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll244;
                                                    }
                                                    gm_t6evimt84lndq t253;
                                                    gm_f_load_nf7o5kl((void *)&t253, t250, &t252);
                                                    gm_t88rcucg1b7uk t254 = gm_l18;
                                                    void * t255 = gm_l3;
                                                    gm_tl874t2atnlh3 t256 = gm_l4;
                                                    gm_f_hash_value_j2e3sqh((void *)&gm_l60, (void *)NULL, cx, NULL, t249, &t253, t254, t255, t256);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll244;
                                                    }
                                                }
                                                uint8_t t257 = (uint8_t)!((((uint8_t *)&gm_l60))[0] != 0);
                                                if (t257) {
                                                } else {
                                                    gm_t39uai1ajk3qv t258 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l60) + 16));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                                    ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t258);
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb36;
                                            }
gm_lb37:;
                                            gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 162, 13);
                                        }
gm_lb36:;
                                    }
gm_lb35:;
                                    uint64_t t259 = gm_l22;
                                    uint64_t t260 = (uint64_t)((uint64_t)t259 + (uint64_t)((uint64_t)1ULL));
                                    gm_l22 = t260;
                                }
                            }
                            goto gm_ls261;
gm_ll244:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb33; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb35; }
                            }
                            goto gm_lad;
gm_ls261:;
gm_lb33:;
                            {
                                memset(&gm_l58, 0, sizeof gm_l58);
                                ((uint8_t *)&gm_l58)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l58 + 16), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                        {
                            void * t262 = F.l0;
                            gm_tl874t2atnlh3 t263 = gm_l4;
                            gm_b16_8 t264;
                            GM_ST(void *, (uint8_t *)&t264, (void *)(gm_srtm6s969i45s));
                            GM_ST(uintptr_t, (uint8_t *)&t264 + 8, (uintptr_t)(21));
                            gm_t39uai1ajk3qv t265;
                            gm_f_unsupported_2seq49l((void *)&t265, t262, GM_CONV(gm_cseahvg8v7p0vs, t263), t264);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t265);
                            goto gm_fdone;
                        }
                        gm_l58 = GM_ZERO(gm_t9j082e6qvnjj);
                    }
gm_lb29:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l58), 112);
                    goto gm_lb1;
                }
gm_lb28:;
            }
            {
                {
                    uint8_t t266 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t267 = (uint8_t)(t266 == ((uint8_t)11ULL));
                    if (!t267) {
                        goto gm_lb38;
                    }
                    gm_t88rcucg1b7uk t268 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l51) + 8) + 8));
                    gm_l24 = t268;
                    {
                        {
                            uint8_t t269 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t270 = (uint8_t)(t269 == ((uint8_t)3ULL));
                            if (!t270) {
                                goto gm_lb40;
                            }
                            void * t271 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                            F.l25 = t271;
                            {
                                {
                                    {
                                        void * t272 = F.l0;
                                        gm_t88rcucg1b7uk t273 = gm_l24;
                                        void * t274 = F.l25;
                                        uint64_t t275 = GM_LD(uint64_t, (((uint8_t *)t274) + 8));
                                        uint64_t t276 = (uint64_t)t275;
                                        gm_closure t277 = ((gm_closure){(void *)gm_f_fn_s3ukede, (void *)&F.h, cx});
                                        gm_f_u8_elems_akjlvj2((void *)&gm_l62, (void *)NULL, cx, NULL, t272, t273, t276, t277);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t278 = (uint8_t)((((uint8_t *)&gm_l62))[16] != 0);
                                    if (!t278) {
                                        goto gm_lb42;
                                    }
                                    gm_b16_8 t279 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l62));
                                    gm_l26 = t279;
                                    void * t280 = gm_l3;
                                    gm_b16_8 t281 = gm_l26;
                                    gm_b16_8 t282 = GM_LD(gm_b16_8, ((uint8_t *)&t281));
                                    gm_f_hash_byte_words_gtg9hm1(t280, t282);
                                    {
                                        memset(&(*(gm_t9j082e6qvnjj *)gm_out), 0, sizeof (*(gm_t9j082e6qvnjj *)gm_out));
                                        ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 0;
                                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), GM_ZERO(gm_b0_1));
                                        goto gm_fdone;
                                    }
                                }
gm_lb42:;
                            }
gm_lb41:;
                            void * t283 = F.l25;
                            gm_b16_8 t284 = GM_LD(gm_b16_8, ((uint8_t *)t283));
                            gm_l27 = t284;
                            gm_l28 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t286 = gm_l28;
                                    uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                    uint8_t t288 = (t286 < t287);
                                    if (!t288) {
                                        goto gm_lb43;
                                    }
                                    {
                                        void * t289 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                        uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                        uint64_t t291 = gm_l28;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l29), (((uint8_t *)t289) + (uintptr_t)t291 * 48), 48);
                                                }
                                                {
                                                    void * t292 = F.l0;
                                                    gm_t88rcucg1b7uk t293 = gm_l24;
                                                    void * t294 = gm_l3;
                                                    gm_tl874t2atnlh3 t295 = gm_l4;
                                                    gm_t6evimt84lndq t296 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l29));
                                                    gm_f_hash_value_j2e3sqh((void *)&gm_l63, (void *)NULL, cx, NULL, t292, &t296, t293, t294, t295);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll285;
                                                    }
                                                }
                                                uint8_t t297 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                                                if (t297) {
                                                } else {
                                                    gm_t39uai1ajk3qv t298 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l63) + 16));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                                    ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t298);
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb46;
                                            }
gm_lb47:;
                                            gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 170, 13);
                                        }
gm_lb46:;
                                    }
gm_lb45:;
                                    uint64_t t299 = gm_l28;
                                    uint64_t t300 = (uint64_t)((uint64_t)t299 + (uint64_t)((uint64_t)1ULL));
                                    gm_l28 = t300;
                                }
                            }
                            goto gm_ls301;
gm_ll285:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb43; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb45; }
                            }
                            goto gm_lad;
gm_ls301:;
gm_lb43:;
                            memset(&gm_l61, 0, sizeof gm_l61);
                            ((uint8_t *)&gm_l61)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l61 + 16), GM_ZERO(gm_b0_1));
                            goto gm_lb39;
                        }
gm_lb40:;
                        {
                            void * t302 = F.l0;
                            gm_tl874t2atnlh3 t303 = gm_l4;
                            gm_b16_8 t304;
                            GM_ST(void *, (uint8_t *)&t304, (void *)(gm_srtm6s969i45s));
                            GM_ST(uintptr_t, (uint8_t *)&t304 + 8, (uintptr_t)(21));
                            gm_t39uai1ajk3qv t305;
                            gm_f_unsupported_2seq49l((void *)&t305, t302, GM_CONV(gm_cseahvg8v7p0vs, t303), t304);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t305);
                            goto gm_fdone;
                        }
                        gm_l61 = GM_ZERO(gm_t9j082e6qvnjj);
                    }
gm_lb39:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l61), 112);
                    goto gm_lb1;
                }
gm_lb38:;
            }
            {
                {
                    uint8_t t306 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t307 = (uint8_t)(t306 == ((uint8_t)12ULL));
                    if (!t307) {
                        goto gm_lb48;
                    }
                    gm_b16_8 t308 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 8));
                    gm_l30 = t308;
                    {
                        {
                            uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t310 = (uint8_t)(t309 == ((uint8_t)3ULL));
                            if (!t310) {
                                goto gm_lb50;
                            }
                            void * t311 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                            gm_l31 = t311;
                            void * t312 = gm_l31;
                            gm_b16_8 t313 = GM_LD(gm_b16_8, ((uint8_t *)t312));
                            gm_b16_8 t314 = GM_LD(gm_b16_8, ((uint8_t *)&t313));
                            gm_l32 = t314;
                            gm_l33 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t316 = gm_l33;
                                    uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                    uint8_t t318 = (t316 < t317);
                                    if (!t318) {
                                        goto gm_lb51;
                                    }
                                    {
                                        {
                                            uint64_t t319 = gm_l33;
                                            void * t320 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                            uint64_t t321 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                            uint64_t t322 = gm_l33;
                                            gm_t6evimt84lndq t323 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t320) + (uintptr_t)t322 * 48));
                                            GM_ST(uint64_t, (uint8_t *)&gm_l65 + 8, 0);
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l65 + 0), t319);
                                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l65 + 16), t323);
                                        }
                                        {
                                            {
                                                uint64_t t324 = GM_LD(uint64_t, ((uint8_t *)&gm_l65));
                                                gm_l34 = t324;
                                                {
                                                    memmove(((uint8_t *)&F.l35), (((uint8_t *)&gm_l65) + 16), 48);
                                                }
                                                {
                                                    void * t325 = F.l0;
                                                    void * t326 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                                    uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                                    uint64_t t328 = gm_l34;
                                                    if ((uintptr_t)t328 >= (uintptr_t)(t327)) gm_trap_index((uintptr_t)t328, t327, gm_src08qu1nakvept, 174, 66);
                                                    gm_t88rcucg1b7uk t329 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t326) + (uintptr_t)t328 * 4));
                                                    void * t330 = gm_l3;
                                                    gm_tl874t2atnlh3 t331 = gm_l4;
                                                    gm_t6evimt84lndq t332 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                                                    gm_f_hash_value_j2e3sqh((void *)&gm_l66, (void *)NULL, cx, NULL, t325, &t332, t329, t330, t331);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll315;
                                                    }
                                                }
                                                uint8_t t333 = (uint8_t)!((((uint8_t *)&gm_l66))[0] != 0);
                                                if (t333) {
                                                } else {
                                                    gm_t39uai1ajk3qv t334 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l66) + 16));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                                    ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t334);
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb54;
                                            }
gm_lb55:;
                                            gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 174, 13);
                                        }
gm_lb54:;
                                    }
gm_lb53:;
                                    uint64_t t335 = gm_l33;
                                    uint64_t t336 = (uint64_t)((uint64_t)t335 + (uint64_t)((uint64_t)1ULL));
                                    gm_l33 = t336;
                                }
                            }
                            goto gm_ls337;
gm_ll315:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb51; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb53; }
                            }
                            goto gm_lad;
gm_ls337:;
gm_lb51:;
                            memset(&gm_l64, 0, sizeof gm_l64);
                            ((uint8_t *)&gm_l64)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l64 + 16), GM_ZERO(gm_b0_1));
                            goto gm_lb49;
                        }
gm_lb50:;
                        {
                            void * t338 = F.l0;
                            gm_tl874t2atnlh3 t339 = gm_l4;
                            gm_b16_8 t340;
                            GM_ST(void *, (uint8_t *)&t340, (void *)(gm_srtm6s969i45s));
                            GM_ST(uintptr_t, (uint8_t *)&t340 + 8, (uintptr_t)(21));
                            gm_t39uai1ajk3qv t341;
                            gm_f_unsupported_2seq49l((void *)&t341, t338, GM_CONV(gm_cseahvg8v7p0vs, t339), t340);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t341);
                            goto gm_fdone;
                        }
                        gm_l64 = GM_ZERO(gm_t9j082e6qvnjj);
                    }
gm_lb49:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l64), 112);
                    goto gm_lb1;
                }
gm_lb48:;
            }
            {
                {
                    uint8_t t342 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t343 = (uint8_t)(t342 == ((uint8_t)17ULL));
                    if (!t343) {
                        goto gm_lb56;
                    }
                    uint32_t t344 = GM_LD(uint32_t, (((uint8_t *)&gm_l51) + 8));
                    gm_l36 = t344;
                    void * t345 = F.l0;
                    void * t346 = GM_LD(void *, ((uint8_t *)t345));
                    void * t347 = GM_LD(void *, (((uint8_t *)t346) + 1200));
                    uint64_t t348 = GM_LD(uint64_t, ((((uint8_t *)t346) + 1200) + 8));
                    uint32_t t349 = gm_l36;
                    if ((uintptr_t)t349 >= (uintptr_t)(t348)) gm_trap_index((uintptr_t)t349, t348, gm_src08qu1nakvept, 176, 30);
                    {
                        {
                            uint8_t t350 = GM_LD(uint8_t, (((((uint8_t *)t347) + (uintptr_t)t349 * 208) + 24) + 0));
                            uint8_t t351 = (uint8_t)(t350 == ((uint8_t)0ULL));
                            if (!t351) {
                                goto gm_lb58;
                            }
                            {
                                memmove(((uint8_t *)&F.l37), (((((uint8_t *)t347) + (uintptr_t)t349 * 208) + 24) + 8), 48);
                            }
                            {
                                {
                                    uint8_t t352 = (uint8_t)(((((uint8_t *)&F.l37) + 40))[4] != 0);
                                    if (!t352) {
                                        goto gm_lb60;
                                    }
                                    gm_t88rcucg1b7uk t353 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l37) + 40));
                                    gm_l38 = t353;
                                    {
                                        void * t354 = F.l0;
                                        gm_t88rcucg1b7uk t355 = gm_l2;
                                        gm_t6evimt84lndq t356 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                                        gm_f_bits_of_hithcdi((void *)&gm_l68, (void *)NULL, cx, NULL, t354, &t356, t355);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t357 = (uint8_t)((((uint8_t *)&gm_l68))[16] != 0);
                                    if (t357) {
                                        unsigned __int128 t358 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l68));
                                        gm_l39 = t358;
                                    } else {
                                        void * t359 = F.l0;
                                        gm_tl874t2atnlh3 t360 = gm_l4;
                                        gm_b16_8 t361;
                                        GM_ST(void *, (uint8_t *)&t361, (void *)(gm_srtm6s969i45s));
                                        GM_ST(uintptr_t, (uint8_t *)&t361 + 8, (uintptr_t)(21));
                                        gm_t39uai1ajk3qv t362;
                                        gm_f_unsupported_2seq49l((void *)&t362, t359, GM_CONV(gm_cseahvg8v7p0vs, t360), t361);
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                        ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t362);
                                        goto gm_fdone;
                                    }
                                    {
                                        void * t363 = F.l0;
                                        unsigned __int128 t364 = gm_l39;
                                        gm_t88rcucg1b7uk t365 = gm_l38;
                                        void * t366 = gm_l3;
                                        gm_tl874t2atnlh3 t367 = gm_l4;
                                        gm_t6evimt84lndq t368;
                                        GM_ST(uint8_t, (uint8_t *)&t368 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t368 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t368 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t368 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t368 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t368 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t368 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t368 + 16), t364);
                                        gm_f_hash_value_j2e3sqh((void *)&(*(gm_t9j082e6qvnjj *)gm_out), (void *)NULL, cx, NULL, t363, &t368, t365, t366, t367);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_fdone;
                                    }
                                }
gm_lb60:;
                            }
gm_lb59:;
                            {
                                {
                                    uint8_t t369 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                    uint8_t t370 = (uint8_t)(t369 == ((uint8_t)3ULL));
                                    if (!t370) {
                                        goto gm_lb62;
                                    }
                                    void * t371 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                                    gm_l40 = t371;
                                    void * t372 = gm_l40;
                                    gm_b16_8 t373 = GM_LD(gm_b16_8, ((uint8_t *)t372));
                                    gm_b16_8 t374 = GM_LD(gm_b16_8, ((uint8_t *)&t373));
                                    gm_l41 = t374;
                                    gm_l42 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t376 = gm_l42;
                                            uint64_t t377 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                            uint8_t t378 = (t376 < t377);
                                            if (!t378) {
                                                goto gm_lb63;
                                            }
                                            {
                                                {
                                                    uint64_t t379 = gm_l42;
                                                    void * t380 = GM_LD(void *, ((uint8_t *)&gm_l41));
                                                    uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                    uint64_t t382 = gm_l42;
                                                    gm_t6evimt84lndq t383 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t380) + (uintptr_t)t382 * 48));
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l70 + 8, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l70 + 0), t379);
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l70 + 16), t383);
                                                }
                                                {
                                                    {
                                                        uint64_t t384 = GM_LD(uint64_t, ((uint8_t *)&gm_l70));
                                                        gm_l43 = t384;
                                                        {
                                                            memmove(((uint8_t *)&F.l44), (((uint8_t *)&gm_l70) + 16), 48);
                                                        }
                                                        {
                                                            void * t385 = F.l0;
                                                            void * t386 = GM_LD(void *, ((uint8_t *)&F.l37));
                                                            uint64_t t387 = GM_LD(uint64_t, (((uint8_t *)&F.l37) + 8));
                                                            uint64_t t388 = gm_l43;
                                                            if ((uintptr_t)t388 >= (uintptr_t)(t387)) gm_trap_index((uintptr_t)t388, t387, gm_src08qu1nakvept, 184, 70);
                                                            gm_t88rcucg1b7uk t389 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t386) + (uintptr_t)t388 * 40) + 16));
                                                            void * t390 = gm_l3;
                                                            gm_tl874t2atnlh3 t391 = gm_l4;
                                                            gm_t6evimt84lndq t392 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l44));
                                                            gm_f_hash_value_j2e3sqh((void *)&gm_l71, (void *)NULL, cx, NULL, t385, &t392, t389, t390, t391);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll375;
                                                            }
                                                        }
                                                        uint8_t t393 = (uint8_t)!((((uint8_t *)&gm_l71))[0] != 0);
                                                        if (t393) {
                                                        } else {
                                                            gm_t39uai1ajk3qv t394 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l71) + 16));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t394);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb66;
                                                    }
gm_lb67:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 184, 17);
                                                }
gm_lb66:;
                                            }
gm_lb65:;
                                            uint64_t t395 = gm_l42;
                                            uint64_t t396 = (uint64_t)((uint64_t)t395 + (uint64_t)((uint64_t)1ULL));
                                            gm_l42 = t396;
                                        }
                                    }
                                    goto gm_ls397;
gm_ll375:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb63; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb65; }
                                    }
                                    goto gm_lad;
gm_ls397:;
gm_lb63:;
                                    memset(&gm_l69, 0, sizeof gm_l69);
                                    ((uint8_t *)&gm_l69)[0] = 0;
                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l69 + 16), GM_ZERO(gm_b0_1));
                                    goto gm_lb61;
                                }
gm_lb62:;
                                {
                                    void * t398 = F.l0;
                                    gm_tl874t2atnlh3 t399 = gm_l4;
                                    gm_b16_8 t400;
                                    GM_ST(void *, (uint8_t *)&t400, (void *)(gm_srtm6s969i45s));
                                    GM_ST(uintptr_t, (uint8_t *)&t400 + 8, (uintptr_t)(21));
                                    gm_t39uai1ajk3qv t401;
                                    gm_f_unsupported_2seq49l((void *)&t401, t398, GM_CONV(gm_cseahvg8v7p0vs, t399), t400);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t401);
                                    goto gm_fdone;
                                }
                                gm_l69 = GM_ZERO(gm_t9j082e6qvnjj);
                            }
gm_lb61:;
                            {
                                memmove(((uint8_t *)&gm_l67), ((uint8_t *)&gm_l69), 112);
                            }
                            goto gm_lb57;
                        }
gm_lb58:;
                        {
                            uint8_t t402 = GM_LD(uint8_t, (((((uint8_t *)t347) + (uintptr_t)t349 * 208) + 24) + 0));
                            uint8_t t403 = (uint8_t)(t402 == ((uint8_t)1ULL));
                            if (!t403) {
                                goto gm_lb68;
                            }
                            gm_b16_8 t404 = GM_LD(gm_b16_8, ((((((uint8_t *)t347) + (uintptr_t)t349 * 208) + 24) + 8) + 8));
                            gm_l45 = t404;
                            {
                                {
                                    uint8_t t405 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                    uint8_t t406 = (uint8_t)(t405 == ((uint8_t)10ULL));
                                    if (!t406) {
                                        goto gm_lb70;
                                    }
                                    uint32_t t407 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                                    gm_l46 = t407;
                                    void * t408 = GM_LD(void *, ((((uint8_t *)&F.l1) + 16) + 8));
                                    gm_l47 = t408;
                                    void * t409 = gm_l3;
                                    uint32_t t410 = gm_l46;
                                    uint64_t t411 = (uint64_t)t410;
                                    gm_f_hash_word_r89fvfg(t409, t411);
                                    {
                                        {
                                            void * t412 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                            uint64_t t413 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            uint32_t t414 = gm_l46;
                                            if ((uintptr_t)t414 >= (uintptr_t)(t413)) gm_trap_index((uintptr_t)t414, t413, gm_src08qu1nakvept, 189, 26);
                                            uint8_t t415 = (uint8_t)((((((uint8_t *)t412) + (uintptr_t)t414 * 72) + 16))[4] != 0);
                                            if (!t415) {
                                                goto gm_lb72;
                                            }
                                            gm_t88rcucg1b7uk t416 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t412) + (uintptr_t)t414 * 72) + 16));
                                            gm_l48 = t416;
                                            uint8_t t417 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l47)) != 0);
                                            if (t417) {
                                                void * t418 = GM_LD(void *, ((uint8_t *)&gm_l47));
                                                gm_l49 = t418;
                                            } else {
                                                void * t419 = F.l0;
                                                gm_tl874t2atnlh3 t420 = gm_l4;
                                                gm_b16_8 t421;
                                                GM_ST(void *, (uint8_t *)&t421, (void *)(gm_srtm6s969i45s));
                                                GM_ST(uintptr_t, (uint8_t *)&t421 + 8, (uintptr_t)(21));
                                                gm_t39uai1ajk3qv t422;
                                                gm_f_unsupported_2seq49l((void *)&t422, t419, GM_CONV(gm_cseahvg8v7p0vs, t420), t421);
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                                ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t422);
                                                goto gm_fdone;
                                            }
                                            {
                                                void * t423 = F.l0;
                                                void * t424 = gm_l49;
                                                gm_t88rcucg1b7uk t425 = gm_l48;
                                                void * t426 = gm_l3;
                                                gm_tl874t2atnlh3 t427 = gm_l4;
                                                gm_t6evimt84lndq t428 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t424));
                                                gm_f_hash_value_j2e3sqh((void *)&(*(gm_t9j082e6qvnjj *)gm_out), (void *)NULL, cx, NULL, t423, &t428, t425, t426, t427);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_fdone;
                                            }
                                        }
gm_lb72:;
                                    }
gm_lb71:;
                                    memset(&gm_l72, 0, sizeof gm_l72);
                                    ((uint8_t *)&gm_l72)[0] = 0;
                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l72 + 16), GM_ZERO(gm_b0_1));
                                    goto gm_lb69;
                                }
gm_lb70:;
                                {
                                    void * t429 = F.l0;
                                    gm_tl874t2atnlh3 t430 = gm_l4;
                                    gm_b16_8 t431;
                                    GM_ST(void *, (uint8_t *)&t431, (void *)(gm_srtm6s969i45s));
                                    GM_ST(uintptr_t, (uint8_t *)&t431 + 8, (uintptr_t)(21));
                                    gm_t39uai1ajk3qv t432;
                                    gm_f_unsupported_2seq49l((void *)&t432, t429, GM_CONV(gm_cseahvg8v7p0vs, t430), t431);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t432);
                                    goto gm_fdone;
                                }
                                gm_l72 = GM_ZERO(gm_t9j082e6qvnjj);
                            }
gm_lb69:;
                            memmove(((uint8_t *)&gm_l67), ((uint8_t *)&gm_l72), 112);
                            goto gm_lb57;
                        }
gm_lb68:;
                        {
                            {
                                void * t433 = F.l0;
                                gm_tl874t2atnlh3 t434 = gm_l4;
                                gm_b16_8 t435;
                                GM_ST(void *, (uint8_t *)&t435, (void *)(gm_srfcp96u5v1ui));
                                GM_ST(uintptr_t, (uint8_t *)&t435 + 8, (uintptr_t)(36));
                                gm_t39uai1ajk3qv t436;
                                gm_f_unsupported_2seq49l((void *)&t436, t433, GM_CONV(gm_cseahvg8v7p0vs, t434), t435);
                                GM_ST(uint8_t, (uint8_t *)&gm_l67 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l67 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l67 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l67 + 8, 0);
                                ((uint8_t *)&gm_l67)[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l67 + 16), t436);
                            }
                            goto gm_lb57;
                        }
gm_lb73:;
                        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 176, 24);
                    }
gm_lb57:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l67), 112);
                    goto gm_lb1;
                }
gm_lb56:;
            }
            {
                {
                    {
                        {
                            uint8_t t437 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t438 = (uint8_t)(t437 == ((uint8_t)8ULL));
                            if (!t438) {
                                goto gm_lb76;
                            }
                            goto gm_lb75;
                        }
gm_lb76:;
                        {
                            uint8_t t439 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t440 = (uint8_t)(t439 == ((uint8_t)9ULL));
                            if (!t440) {
                                goto gm_lb77;
                            }
                            goto gm_lb75;
                        }
gm_lb77:;
                        {
                            uint8_t t441 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t442 = (uint8_t)(t441 == ((uint8_t)7ULL));
                            if (!t442) {
                                goto gm_lb78;
                            }
                            goto gm_lb75;
                        }
gm_lb78:;
                        {
                            uint8_t t443 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t444 = (uint8_t)(t443 == ((uint8_t)16ULL));
                            if (!t444) {
                                goto gm_lb79;
                            }
                            goto gm_lb75;
                        }
gm_lb79:;
                        {
                            uint8_t t445 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t446 = (uint8_t)(t445 == ((uint8_t)15ULL));
                            if (!t446) {
                                goto gm_lb80;
                            }
                            goto gm_lb75;
                        }
gm_lb80:;
                        goto gm_lb74;
                    }
gm_lb75:;
                    {
                        void * t447 = F.l0;
                        gm_tl874t2atnlh3 t448 = gm_l4;
                        gm_b16_8 t449 = GM_LD(gm_b16_8, ((uint8_t *)gm_cpr60jghihe));
                        gm_t39uai1ajk3qv t450;
                        gm_f_no_address_pa23074((void *)&t450, (void *)NULL, cx, NULL, t447, t448, t449);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l50 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l50 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l50 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l50 + 8, 0);
                        ((uint8_t *)&gm_l50)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l50 + 16), t450);
                    }
                    goto gm_lb1;
                }
gm_lb74:;
                {
                    {
                        void * t451 = F.l0;
                        gm_tl874t2atnlh3 t452 = gm_l4;
                        gm_b16_8 t453;
                        GM_ST(void *, (uint8_t *)&t453, (void *)(gm_srfcp96u5v1ui));
                        GM_ST(uintptr_t, (uint8_t *)&t453 + 8, (uintptr_t)(36));
                        gm_t39uai1ajk3qv t454;
                        gm_f_unsupported_2seq49l((void *)&t454, t451, GM_CONV(gm_cseahvg8v7p0vs, t452), t453);
                        GM_ST(uint8_t, (uint8_t *)&gm_l50 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l50 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l50 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l50 + 8, 0);
                        ((uint8_t *)&gm_l50)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l50 + 16), t454);
                    }
                    goto gm_lb1;
                }
gm_lb81:;
                gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 105, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l50), 112);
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
__attribute__((aligned(4))) void gm_f_hash_value_j2e3sqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_hash_value_j2e3sqh F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    void * gm_l3; /* h */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    unsigned __int128 gm_l6; /* raw */
    gm_ttovhfee8mf28 gm_l7; /* info */
    unsigned __int128 gm_l8; /* x */
    double gm_l9; /* f */
    double gm_l10; /* x */
    uint8_t gm_l11; /* b */
    gm_t88rcucg1b7uk gm_l12; /* inner */
    void * gm_l13; /* x */
    gm_t88rcucg1b7uk gm_l14; /* err */
    gm_t88rcucg1b7uk gm_l15; /* ok */
    void * gm_l16; /* x */
    void * gm_l17; /* x */
    gm_t88rcucg1b7uk gm_l18; /* et */
    gm_b16_8 gm_l20; /* bytes */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* k */
    gm_t88rcucg1b7uk gm_l24; /* et */
    gm_b16_8 gm_l26; /* bytes */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    gm_b16_8 gm_l30; /* elems */
    void * gm_l31; /* a */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* i */
    uint32_t gm_l36; /* id */
    gm_t88rcucg1b7uk gm_l38; /* bt */
    unsigned __int128 gm_l39; /* raw */
    void * gm_l40; /* a */
    gm_b16_8 gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* i */
    gm_b16_8 gm_l45; /* variants */
    uint32_t gm_l46; /* index */
    void * gm_l47; /* payload */
    gm_t88rcucg1b7uk gm_l48; /* pt */
    void * gm_l49; /* p */
    GM_STACK_CHECK(&F, 7411u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t9j082e6qvnjj gm_l50;
    gm_tlehlk3mrhb8h gm_l51;
    gm_t9j082e6qvnjj gm_l52;
    gm_t9j082e6qvnjj gm_l53;
    gm_t9j082e6qvnjj gm_l54;
    uint64_t gm_l55;
    gm_t9j082e6qvnjj gm_l56;
    gm_t9j082e6qvnjj gm_l57;
    gm_t9j082e6qvnjj gm_l58;
    gm_th2lqbo77pvsc gm_l59;
    gm_t9j082e6qvnjj gm_l60;
    gm_t9j082e6qvnjj gm_l61;
    gm_th2lqbo77pvsc gm_l62;
    gm_t9j082e6qvnjj gm_l63;
    gm_t9j082e6qvnjj gm_l64;
    gm_thf8as07kj3uj gm_l65;
    gm_t9j082e6qvnjj gm_l66;
    gm_t9j082e6qvnjj gm_l67;
    gm_t9p38b040grms gm_l68;
    gm_t9j082e6qvnjj gm_l69;
    gm_thf8as07kj3uj gm_l70;
    gm_t9j082e6qvnjj gm_l71;
    gm_t9j082e6qvnjj gm_l72;
    {
        void * t83 = F.l0;
        void * t84 = GM_LD(void *, ((uint8_t *)t83));
        void * t85 = (void *)(((uint8_t *)t84) + 8);
        gm_l5 = t85;
        void * t86 = gm_l5;
        gm_t88rcucg1b7uk t87 = gm_l2;
        gm_f_kind_jcnt4hm((void *)&gm_l51, t86, GM_CONV(gm_csguankko4lmhd, t87));
        {
            {
                {
                    {
                        {
                            uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t89 = (uint8_t)(t88 == ((uint8_t)0ULL));
                            if (!t89) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t91 = (uint8_t)(t90 == ((uint8_t)1ULL));
                            if (!t91) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t93 = (uint8_t)(t92 == ((uint8_t)2ULL));
                            if (!t93) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    {
                        {
                            uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t95 = (uint8_t)(t94 == ((uint8_t)0ULL));
                            if (!t95) {
                                goto gm_lb8;
                            }
                            unsigned __int128 t96 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
                            gm_l6 = t96;
                            void * t97 = F.l0;
                            gm_t88rcucg1b7uk t98 = gm_l2;
                            gm_ttovhfee8mf28 t99 = gm_f_int_info_2r9qb5n(t97, GM_CONV(gm_csguankko4lmhd, t98));
                            gm_l7 = t99;
                            unsigned __int128 t100 = gm_l6;
                            uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                            unsigned __int128 t102 = gm_f_mask_gbhl4hp(t101);
                            unsigned __int128 t103 = (unsigned __int128)(t100 & t102);
                            gm_l8 = t103;
                            {
                                {
                                    uint8_t t104 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                                    if (!t104) {
                                        goto gm_lb10;
                                    }
                                    uint32_t t105 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                                    uint8_t t106 = (t105 < ((uint32_t)128ULL));
                                    if (!t106) {
                                        goto gm_lb10;
                                    }
                                    unsigned __int128 t107 = gm_l8;
                                    uint32_t t108 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                                    uint32_t x111 = t108;
                                    uint32_t r109 = (uint32_t)(x111 - ((uint32_t)1ULL)); bool o110 = r109 > x111;
                                    if (o110) gm_trap("integer overflow in `-`", gm_src08qu1nakvept, 111, 63);
                                    uint32_t t112 = r109;
                                    unsigned __int128 t113 = (unsigned __int128)t112;
                                    unsigned __int128 n114 = (unsigned __int128)t113;
                                    if (n114 >= 128) gm_trap_shift((uint64_t)n114, "u128", gm_src08qu1nakvept, 111, 53);
                                    unsigned __int128 t115 = (unsigned __int128)(t107 >> (int)n114);
                                    unsigned __int128 t116 = (unsigned __int128)(t115 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
                                    uint8_t t117 = ((t116 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
                                    if (!t117) {
                                        goto gm_lb10;
                                    }
                                    unsigned __int128 t118 = gm_l8;
                                    uint32_t t119 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                                    unsigned __int128 t120 = gm_f_mask_gbhl4hp(t119);
                                    unsigned __int128 t121 = (unsigned __int128)~t120;
                                    unsigned __int128 t122 = (unsigned __int128)(t118 | t121);
                                    gm_l8 = t122;
                                    goto gm_lb9;
                                }
gm_lb10:;
                            }
gm_lb9:;
                            void * t123 = gm_l3;
                            unsigned __int128 t124 = gm_l8;
                            uint64_t t125 = (uint64_t)t124;
                            gm_f_hash_word_r89fvfg(t123, t125);
                            uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                            uint8_t t127 = (t126 > ((uint32_t)64ULL));
                            if (t127) {
                                void * t128 = gm_l3;
                                unsigned __int128 t129 = gm_l8;
                                unsigned __int128 n130 = (unsigned __int128)((uint64_t)64ULL);
                                if (n130 >= 128) gm_trap_shift((uint64_t)n130, "u128", gm_src08qu1nakvept, 113, 47);
                                unsigned __int128 t131 = (unsigned __int128)(t129 >> (int)n130);
                                uint64_t t132 = (uint64_t)t131;
                                gm_f_hash_word_r89fvfg(t128, t132);
                            }
                            memset(&gm_l52, 0, sizeof gm_l52);
                            ((uint8_t *)&gm_l52)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l52 + 16), GM_ZERO(gm_b0_1));
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            void * t133 = F.l0;
                            gm_tl874t2atnlh3 t134 = gm_l4;
                            gm_b16_8 t135;
                            GM_ST(void *, (uint8_t *)&t135, (void *)(gm_srtm6s969i45s));
                            GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(21));
                            gm_t39uai1ajk3qv t136;
                            gm_f_unsupported_2seq49l((void *)&t136, t133, GM_CONV(gm_cseahvg8v7p0vs, t134), t135);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t136);
                            goto gm_fdone;
                        }
                        gm_l52 = GM_ZERO(gm_t9j082e6qvnjj);
                    }
gm_lb7:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l52), 112);
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t138 = (uint8_t)(t137 == ((uint8_t)3ULL));
                    if (!t138) {
                        goto gm_lb11;
                    }
                    {
                        {
                            uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t140 = (uint8_t)(t139 == ((uint8_t)1ULL));
                            if (!t140) {
                                goto gm_lb13;
                            }
                            double t141 = GM_LD(double, (((uint8_t *)&F.l1) + 16));
                            gm_l9 = t141;
                            double t142 = gm_l9;
                            uint8_t t143 = ((t142 == ((double)0e0)));
                            if (t143) {
                                gm_l10 = ((double)0e0);
                            } else {
                                double t144 = gm_l9;
                                gm_l10 = t144;
                            }
                            void * t145 = gm_l3;
                            double t146 = gm_l10;
                            uint64_t t147;
                            memset(&t147, 0, sizeof t147); memcpy(&t147, ((uint8_t *)&t146), sizeof t147 < 8 ? sizeof t147 : 8);
                            gm_f_hash_word_r89fvfg(t145, t147);
                            memset(&gm_l53, 0, sizeof gm_l53);
                            ((uint8_t *)&gm_l53)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l53 + 16), GM_ZERO(gm_b0_1));
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            void * t148 = F.l0;
                            gm_tl874t2atnlh3 t149 = gm_l4;
                            gm_b16_8 t150;
                            GM_ST(void *, (uint8_t *)&t150, (void *)(gm_srtm6s969i45s));
                            GM_ST(uintptr_t, (uint8_t *)&t150 + 8, (uintptr_t)(21));
                            gm_t39uai1ajk3qv t151;
                            gm_f_unsupported_2seq49l((void *)&t151, t148, GM_CONV(gm_cseahvg8v7p0vs, t149), t150);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t151);
                            goto gm_fdone;
                        }
                        gm_l53 = GM_ZERO(gm_t9j082e6qvnjj);
                    }
gm_lb12:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l53), 112);
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t152 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t153 = (uint8_t)(t152 == ((uint8_t)4ULL));
                    if (!t153) {
                        goto gm_lb14;
                    }
                    {
                        {
                            uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t155 = (uint8_t)(t154 == ((uint8_t)2ULL));
                            if (!t155) {
                                goto gm_lb16;
                            }
                            uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
                            gm_l11 = t156;
                            void * t157 = gm_l3;
                            uint8_t t158 = gm_l11;
                            if (t158) {
                                gm_l55 = ((uint64_t)1ULL);
                            } else {
                                gm_l55 = ((uint64_t)0ULL);
                            }
                            uint64_t t159 = gm_l55;
                            gm_f_hash_word_r89fvfg(t157, t159);
                            memset(&gm_l54, 0, sizeof gm_l54);
                            ((uint8_t *)&gm_l54)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l54 + 16), GM_ZERO(gm_b0_1));
                            goto gm_lb15;
                        }
gm_lb16:;
                        {
                            void * t160 = F.l0;
                            gm_tl874t2atnlh3 t161 = gm_l4;
                            gm_b16_8 t162;
                            GM_ST(void *, (uint8_t *)&t162, (void *)(gm_srtm6s969i45s));
                            GM_ST(uintptr_t, (uint8_t *)&t162 + 8, (uintptr_t)(21));
                            gm_t39uai1ajk3qv t163;
                            gm_f_unsupported_2seq49l((void *)&t163, t160, GM_CONV(gm_cseahvg8v7p0vs, t161), t162);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t163);
                            goto gm_fdone;
                        }
                        gm_l54 = GM_ZERO(gm_t9j082e6qvnjj);
                    }
gm_lb15:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l54), 112);
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t165 = (uint8_t)(t164 == ((uint8_t)5ULL));
                    if (!t165) {
                        goto gm_lb17;
                    }
                    memset(&(*(gm_t9j082e6qvnjj *)gm_out), 0, sizeof (*(gm_t9j082e6qvnjj *)gm_out));
                    ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t167 = (uint8_t)(t166 == ((uint8_t)13ULL));
                    if (!t167) {
                        goto gm_lb18;
                    }
                    gm_t88rcucg1b7uk t168 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l51) + 8));
                    gm_l12 = t168;
                    void * t169 = F.l0;
                    void * t170 = GM_LD(void *, ((uint8_t *)t169));
                    gm_t88rcucg1b7uk t171 = gm_l12;
                    uint8_t t172 = gm_f_is_nullable_pointer_nkie06s(t170, GM_CONV(gm_csguankko4lmhd, t171));
                    if (t172) {
                        {
                            gm_t6evimt84lndq t173 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                            uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&t173) + 0));
                            uint8_t t175 = (uint8_t)((t174 == ((uint8_t)6ULL)));
                            gm_t6evimt84lndq t176;
                            memset(&t176, 0, sizeof t176);
                            GM_ST(uint8_t, ((uint8_t *)&t176 + 0), ((uint8_t)6ULL));
                            if (t175) {
                                void * t177 = gm_l3;
                                gm_f_hash_word_r89fvfg(t177, ((uint64_t)0ULL));
                                memset(&(*(gm_t9j082e6qvnjj *)gm_out), 0, sizeof (*(gm_t9j082e6qvnjj *)gm_out));
                                ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                        }
                        {
                            void * t178 = F.l0;
                            gm_tl874t2atnlh3 t179 = gm_l4;
                            gm_b16_8 t180 = GM_LD(gm_b16_8, ((uint8_t *)gm_cpr60jghihe));
                            gm_t39uai1ajk3qv t181;
                            gm_f_no_address_pa23074_sso7d0d((void *)&t181, (void *)NULL, cx, NULL, t178, t179, t180);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t181);
                            goto gm_fdone;
                        }
                    }
                    {
                        {
                            uint8_t t182 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t183 = (uint8_t)(t182 == ((uint8_t)7ULL));
                            if (!t183) {
                                goto gm_lb20;
                            }
                            void * t184 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                            gm_l13 = t184;
                            void * t185 = gm_l3;
                            gm_f_hash_word_r89fvfg(t185, ((uint64_t)1ULL));
                            {
                                void * t186 = F.l0;
                                void * t187 = gm_l13;
                                gm_t88rcucg1b7uk t188 = gm_l12;
                                void * t189 = gm_l3;
                                gm_tl874t2atnlh3 t190 = gm_l4;
                                gm_t6evimt84lndq t191 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t187));
                                gm_f_hash_value_j2e3sqh_sso7d0d((void *)&gm_l56, (void *)NULL, cx, NULL, t186, &t191, t188, t189, t190);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                        {
                            uint8_t t192 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t193 = (uint8_t)(t192 == ((uint8_t)6ULL));
                            if (!t193) {
                                goto gm_lb21;
                            }
                            void * t194 = gm_l3;
                            gm_f_hash_word_r89fvfg(t194, ((uint64_t)0ULL));
                            memset(&gm_l56, 0, sizeof gm_l56);
                            ((uint8_t *)&gm_l56)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l56 + 16), GM_ZERO(gm_b0_1));
                            goto gm_lb19;
                        }
gm_lb21:;
                        {
                            {
                                void * t195 = F.l0;
                                gm_tl874t2atnlh3 t196 = gm_l4;
                                gm_b16_8 t197;
                                GM_ST(void *, (uint8_t *)&t197, (void *)(gm_srtm6s969i45s));
                                GM_ST(uintptr_t, (uint8_t *)&t197 + 8, (uintptr_t)(21));
                                gm_t39uai1ajk3qv t198;
                                gm_f_unsupported_2seq49l((void *)&t198, t195, GM_CONV(gm_cseahvg8v7p0vs, t196), t197);
                                GM_ST(uint8_t, (uint8_t *)&gm_l56 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l56 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l56 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l56 + 8, 0);
                                ((uint8_t *)&gm_l56)[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l56 + 16), t198);
                            }
                            goto gm_lb19;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 133, 13);
                    }
gm_lb19:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l56), 112);
                    goto gm_lb1;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t200 = (uint8_t)(t199 == ((uint8_t)14ULL));
                    if (!t200) {
                        goto gm_lb23;
                    }
                    gm_t88rcucg1b7uk t201 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l51) + 8));
                    gm_l14 = t201;
                    gm_t88rcucg1b7uk t202 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l51) + 8) + 4));
                    gm_l15 = t202;
                    {
                        {
                            uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t204 = (uint8_t)(t203 == ((uint8_t)8ULL));
                            if (!t204) {
                                goto gm_lb25;
                            }
                            void * t205 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                            gm_l16 = t205;
                            void * t206 = gm_l3;
                            gm_f_hash_word_r89fvfg(t206, ((uint64_t)0ULL));
                            {
                                void * t207 = F.l0;
                                void * t208 = gm_l16;
                                gm_t88rcucg1b7uk t209 = gm_l15;
                                void * t210 = gm_l3;
                                gm_tl874t2atnlh3 t211 = gm_l4;
                                gm_t6evimt84lndq t212 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t208));
                                gm_f_hash_value_j2e3sqh_sso7d0d((void *)&gm_l57, (void *)NULL, cx, NULL, t207, &t212, t209, t210, t211);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb24;
                        }
gm_lb25:;
                        {
                            uint8_t t213 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t214 = (uint8_t)(t213 == ((uint8_t)9ULL));
                            if (!t214) {
                                goto gm_lb26;
                            }
                            void * t215 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                            gm_l17 = t215;
                            void * t216 = gm_l3;
                            gm_f_hash_word_r89fvfg(t216, ((uint64_t)1ULL));
                            {
                                void * t217 = F.l0;
                                void * t218 = gm_l17;
                                gm_t88rcucg1b7uk t219 = gm_l14;
                                void * t220 = gm_l3;
                                gm_tl874t2atnlh3 t221 = gm_l4;
                                gm_t6evimt84lndq t222 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t218));
                                gm_f_hash_value_j2e3sqh_sso7d0d((void *)&gm_l57, (void *)NULL, cx, NULL, t217, &t222, t219, t220, t221);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb24;
                        }
gm_lb26:;
                        {
                            {
                                void * t223 = F.l0;
                                gm_tl874t2atnlh3 t224 = gm_l4;
                                gm_b16_8 t225;
                                GM_ST(void *, (uint8_t *)&t225, (void *)(gm_srtm6s969i45s));
                                GM_ST(uintptr_t, (uint8_t *)&t225 + 8, (uintptr_t)(21));
                                gm_t39uai1ajk3qv t226;
                                gm_f_unsupported_2seq49l((void *)&t226, t223, GM_CONV(gm_cseahvg8v7p0vs, t224), t225);
                                GM_ST(uint8_t, (uint8_t *)&gm_l57 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l57 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l57 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l57 + 8, 0);
                                ((uint8_t *)&gm_l57)[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l57 + 16), t226);
                            }
                            goto gm_lb24;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 144, 29);
                    }
gm_lb24:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l57), 112);
                    goto gm_lb1;
                }
gm_lb23:;
                {
                    uint8_t t227 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t228 = (uint8_t)(t227 == ((uint8_t)10ULL));
                    if (!t228) {
                        goto gm_lb28;
                    }
                    gm_t88rcucg1b7uk t229 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l51) + 8) + 4));
                    gm_l18 = t229;
                    {
                        {
                            uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t231 = (uint8_t)(t230 == ((uint8_t)5ULL));
                            if (!t231) {
                                goto gm_lb30;
                            }
                            {
                                memmove(((uint8_t *)&F.l19), (((uint8_t *)&F.l1) + 16), 32);
                            }
                            void * t232 = gm_l3;
                            uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 24));
                            gm_f_hash_word_r89fvfg(t232, t233);
                            {
                                {
                                    {
                                        void * t234 = F.l0;
                                        gm_t88rcucg1b7uk t235 = gm_l18;
                                        uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 24));
                                        gm_closure t237 = ((gm_closure){(void *)gm_f_fn_nk9vjph, (void *)&F.h, cx});
                                        gm_f_u8_elems_akjlvj2_sso7d0d((void *)&gm_l59, (void *)NULL, cx, NULL, t234, t235, t236, t237);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t238 = (uint8_t)((((uint8_t *)&gm_l59))[16] != 0);
                                    if (!t238) {
                                        goto gm_lb32;
                                    }
                                    gm_b16_8 t239 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l59));
                                    gm_l20 = t239;
                                    void * t240 = gm_l3;
                                    gm_b16_8 t241 = gm_l20;
                                    gm_b16_8 t242 = GM_LD(gm_b16_8, ((uint8_t *)&t241));
                                    gm_f_hash_byte_words_gtg9hm1(t240, t242);
                                    {
                                        memset(&(*(gm_t9j082e6qvnjj *)gm_out), 0, sizeof (*(gm_t9j082e6qvnjj *)gm_out));
                                        ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 0;
                                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), GM_ZERO(gm_b0_1));
                                        goto gm_fdone;
                                    }
                                }
gm_lb32:;
                            }
gm_lb31:;
                            gm_l22 = ((uint64_t)0ULL);
                            uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 24));
                            gm_l21 = t243;
                            {
                                for (;;) {
                                    uint64_t t245 = gm_l22;
                                    uint64_t t246 = gm_l21;
                                    uint8_t t247 = (t245 < t246);
                                    if (!t247) {
                                        goto gm_lb33;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t248 = gm_l22;
                                                gm_l23 = t248;
                                                {
                                                    void * t249 = F.l0;
                                                    void * t250 = F.l0;
                                                    uint64_t t251 = gm_l23;
                                                    gm_tkaapcii86udk t252;
                                                    gm_f_offset_nkn711s_sso7d0d((void *)&t252, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l19)), t251);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll244;
                                                    }
                                                    gm_t6evimt84lndq t253;
                                                    gm_f_load_nf7o5kl((void *)&t253, t250, &t252);
                                                    gm_t88rcucg1b7uk t254 = gm_l18;
                                                    void * t255 = gm_l3;
                                                    gm_tl874t2atnlh3 t256 = gm_l4;
                                                    gm_f_hash_value_j2e3sqh_sso7d0d((void *)&gm_l60, (void *)NULL, cx, NULL, t249, &t253, t254, t255, t256);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll244;
                                                    }
                                                }
                                                uint8_t t257 = (uint8_t)!((((uint8_t *)&gm_l60))[0] != 0);
                                                if (t257) {
                                                } else {
                                                    gm_t39uai1ajk3qv t258 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l60) + 16));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                                    ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t258);
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb36;
                                            }
gm_lb37:;
                                            gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 162, 13);
                                        }
gm_lb36:;
                                    }
gm_lb35:;
                                    uint64_t t259 = gm_l22;
                                    uint64_t t260 = (uint64_t)((uint64_t)t259 + (uint64_t)((uint64_t)1ULL));
                                    gm_l22 = t260;
                                }
                            }
                            goto gm_ls261;
gm_ll244:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb33; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb35; }
                            }
                            goto gm_lad;
gm_ls261:;
gm_lb33:;
                            {
                                memset(&gm_l58, 0, sizeof gm_l58);
                                ((uint8_t *)&gm_l58)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l58 + 16), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                        {
                            void * t262 = F.l0;
                            gm_tl874t2atnlh3 t263 = gm_l4;
                            gm_b16_8 t264;
                            GM_ST(void *, (uint8_t *)&t264, (void *)(gm_srtm6s969i45s));
                            GM_ST(uintptr_t, (uint8_t *)&t264 + 8, (uintptr_t)(21));
                            gm_t39uai1ajk3qv t265;
                            gm_f_unsupported_2seq49l((void *)&t265, t262, GM_CONV(gm_cseahvg8v7p0vs, t263), t264);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t265);
                            goto gm_fdone;
                        }
                        gm_l58 = GM_ZERO(gm_t9j082e6qvnjj);
                    }
gm_lb29:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l58), 112);
                    goto gm_lb1;
                }
gm_lb28:;
            }
            {
                {
                    uint8_t t266 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t267 = (uint8_t)(t266 == ((uint8_t)11ULL));
                    if (!t267) {
                        goto gm_lb38;
                    }
                    gm_t88rcucg1b7uk t268 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l51) + 8) + 8));
                    gm_l24 = t268;
                    {
                        {
                            uint8_t t269 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t270 = (uint8_t)(t269 == ((uint8_t)3ULL));
                            if (!t270) {
                                goto gm_lb40;
                            }
                            void * t271 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                            F.l25 = t271;
                            {
                                {
                                    {
                                        void * t272 = F.l0;
                                        gm_t88rcucg1b7uk t273 = gm_l24;
                                        void * t274 = F.l25;
                                        uint64_t t275 = GM_LD(uint64_t, (((uint8_t *)t274) + 8));
                                        uint64_t t276 = (uint64_t)t275;
                                        gm_closure t277 = ((gm_closure){(void *)gm_f_fn_s3ukede, (void *)&F.h, cx});
                                        gm_f_u8_elems_akjlvj2_sso7d0d((void *)&gm_l62, (void *)NULL, cx, NULL, t272, t273, t276, t277);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t278 = (uint8_t)((((uint8_t *)&gm_l62))[16] != 0);
                                    if (!t278) {
                                        goto gm_lb42;
                                    }
                                    gm_b16_8 t279 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l62));
                                    gm_l26 = t279;
                                    void * t280 = gm_l3;
                                    gm_b16_8 t281 = gm_l26;
                                    gm_b16_8 t282 = GM_LD(gm_b16_8, ((uint8_t *)&t281));
                                    gm_f_hash_byte_words_gtg9hm1(t280, t282);
                                    {
                                        memset(&(*(gm_t9j082e6qvnjj *)gm_out), 0, sizeof (*(gm_t9j082e6qvnjj *)gm_out));
                                        ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 0;
                                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), GM_ZERO(gm_b0_1));
                                        goto gm_fdone;
                                    }
                                }
gm_lb42:;
                            }
gm_lb41:;
                            void * t283 = F.l25;
                            gm_b16_8 t284 = GM_LD(gm_b16_8, ((uint8_t *)t283));
                            gm_l27 = t284;
                            gm_l28 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t286 = gm_l28;
                                    uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                    uint8_t t288 = (t286 < t287);
                                    if (!t288) {
                                        goto gm_lb43;
                                    }
                                    {
                                        void * t289 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                        uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                        uint64_t t291 = gm_l28;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l29), (((uint8_t *)t289) + (uintptr_t)t291 * 48), 48);
                                                }
                                                {
                                                    void * t292 = F.l0;
                                                    gm_t88rcucg1b7uk t293 = gm_l24;
                                                    void * t294 = gm_l3;
                                                    gm_tl874t2atnlh3 t295 = gm_l4;
                                                    gm_t6evimt84lndq t296 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l29));
                                                    gm_f_hash_value_j2e3sqh_sso7d0d((void *)&gm_l63, (void *)NULL, cx, NULL, t292, &t296, t293, t294, t295);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll285;
                                                    }
                                                }
                                                uint8_t t297 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                                                if (t297) {
                                                } else {
                                                    gm_t39uai1ajk3qv t298 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l63) + 16));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                                    ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t298);
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb46;
                                            }
gm_lb47:;
                                            gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 170, 13);
                                        }
gm_lb46:;
                                    }
gm_lb45:;
                                    uint64_t t299 = gm_l28;
                                    uint64_t t300 = (uint64_t)((uint64_t)t299 + (uint64_t)((uint64_t)1ULL));
                                    gm_l28 = t300;
                                }
                            }
                            goto gm_ls301;
gm_ll285:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb43; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb45; }
                            }
                            goto gm_lad;
gm_ls301:;
gm_lb43:;
                            memset(&gm_l61, 0, sizeof gm_l61);
                            ((uint8_t *)&gm_l61)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l61 + 16), GM_ZERO(gm_b0_1));
                            goto gm_lb39;
                        }
gm_lb40:;
                        {
                            void * t302 = F.l0;
                            gm_tl874t2atnlh3 t303 = gm_l4;
                            gm_b16_8 t304;
                            GM_ST(void *, (uint8_t *)&t304, (void *)(gm_srtm6s969i45s));
                            GM_ST(uintptr_t, (uint8_t *)&t304 + 8, (uintptr_t)(21));
                            gm_t39uai1ajk3qv t305;
                            gm_f_unsupported_2seq49l((void *)&t305, t302, GM_CONV(gm_cseahvg8v7p0vs, t303), t304);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t305);
                            goto gm_fdone;
                        }
                        gm_l61 = GM_ZERO(gm_t9j082e6qvnjj);
                    }
gm_lb39:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l61), 112);
                    goto gm_lb1;
                }
gm_lb38:;
            }
            {
                {
                    uint8_t t306 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t307 = (uint8_t)(t306 == ((uint8_t)12ULL));
                    if (!t307) {
                        goto gm_lb48;
                    }
                    gm_b16_8 t308 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 8));
                    gm_l30 = t308;
                    {
                        {
                            uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t310 = (uint8_t)(t309 == ((uint8_t)3ULL));
                            if (!t310) {
                                goto gm_lb50;
                            }
                            void * t311 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                            gm_l31 = t311;
                            void * t312 = gm_l31;
                            gm_b16_8 t313 = GM_LD(gm_b16_8, ((uint8_t *)t312));
                            gm_b16_8 t314 = GM_LD(gm_b16_8, ((uint8_t *)&t313));
                            gm_l32 = t314;
                            gm_l33 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t316 = gm_l33;
                                    uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                    uint8_t t318 = (t316 < t317);
                                    if (!t318) {
                                        goto gm_lb51;
                                    }
                                    {
                                        {
                                            uint64_t t319 = gm_l33;
                                            void * t320 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                            uint64_t t321 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                            uint64_t t322 = gm_l33;
                                            gm_t6evimt84lndq t323 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t320) + (uintptr_t)t322 * 48));
                                            GM_ST(uint64_t, (uint8_t *)&gm_l65 + 8, 0);
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l65 + 0), t319);
                                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l65 + 16), t323);
                                        }
                                        {
                                            {
                                                uint64_t t324 = GM_LD(uint64_t, ((uint8_t *)&gm_l65));
                                                gm_l34 = t324;
                                                {
                                                    memmove(((uint8_t *)&F.l35), (((uint8_t *)&gm_l65) + 16), 48);
                                                }
                                                {
                                                    void * t325 = F.l0;
                                                    void * t326 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                                    uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                                    uint64_t t328 = gm_l34;
                                                    if ((uintptr_t)t328 >= (uintptr_t)(t327)) gm_trap_index((uintptr_t)t328, t327, gm_src08qu1nakvept, 174, 66);
                                                    gm_t88rcucg1b7uk t329 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t326) + (uintptr_t)t328 * 4));
                                                    void * t330 = gm_l3;
                                                    gm_tl874t2atnlh3 t331 = gm_l4;
                                                    gm_t6evimt84lndq t332 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                                                    gm_f_hash_value_j2e3sqh_sso7d0d((void *)&gm_l66, (void *)NULL, cx, NULL, t325, &t332, t329, t330, t331);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll315;
                                                    }
                                                }
                                                uint8_t t333 = (uint8_t)!((((uint8_t *)&gm_l66))[0] != 0);
                                                if (t333) {
                                                } else {
                                                    gm_t39uai1ajk3qv t334 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l66) + 16));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                                    ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t334);
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb54;
                                            }
gm_lb55:;
                                            gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 174, 13);
                                        }
gm_lb54:;
                                    }
gm_lb53:;
                                    uint64_t t335 = gm_l33;
                                    uint64_t t336 = (uint64_t)((uint64_t)t335 + (uint64_t)((uint64_t)1ULL));
                                    gm_l33 = t336;
                                }
                            }
                            goto gm_ls337;
gm_ll315:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb51; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb53; }
                            }
                            goto gm_lad;
gm_ls337:;
gm_lb51:;
                            memset(&gm_l64, 0, sizeof gm_l64);
                            ((uint8_t *)&gm_l64)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l64 + 16), GM_ZERO(gm_b0_1));
                            goto gm_lb49;
                        }
gm_lb50:;
                        {
                            void * t338 = F.l0;
                            gm_tl874t2atnlh3 t339 = gm_l4;
                            gm_b16_8 t340;
                            GM_ST(void *, (uint8_t *)&t340, (void *)(gm_srtm6s969i45s));
                            GM_ST(uintptr_t, (uint8_t *)&t340 + 8, (uintptr_t)(21));
                            gm_t39uai1ajk3qv t341;
                            gm_f_unsupported_2seq49l((void *)&t341, t338, GM_CONV(gm_cseahvg8v7p0vs, t339), t340);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t341);
                            goto gm_fdone;
                        }
                        gm_l64 = GM_ZERO(gm_t9j082e6qvnjj);
                    }
gm_lb49:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l64), 112);
                    goto gm_lb1;
                }
gm_lb48:;
            }
            {
                {
                    uint8_t t342 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t343 = (uint8_t)(t342 == ((uint8_t)17ULL));
                    if (!t343) {
                        goto gm_lb56;
                    }
                    uint32_t t344 = GM_LD(uint32_t, (((uint8_t *)&gm_l51) + 8));
                    gm_l36 = t344;
                    void * t345 = F.l0;
                    void * t346 = GM_LD(void *, ((uint8_t *)t345));
                    void * t347 = GM_LD(void *, (((uint8_t *)t346) + 1200));
                    uint64_t t348 = GM_LD(uint64_t, ((((uint8_t *)t346) + 1200) + 8));
                    uint32_t t349 = gm_l36;
                    if ((uintptr_t)t349 >= (uintptr_t)(t348)) gm_trap_index((uintptr_t)t349, t348, gm_src08qu1nakvept, 176, 30);
                    {
                        {
                            uint8_t t350 = GM_LD(uint8_t, (((((uint8_t *)t347) + (uintptr_t)t349 * 208) + 24) + 0));
                            uint8_t t351 = (uint8_t)(t350 == ((uint8_t)0ULL));
                            if (!t351) {
                                goto gm_lb58;
                            }
                            {
                                memmove(((uint8_t *)&F.l37), (((((uint8_t *)t347) + (uintptr_t)t349 * 208) + 24) + 8), 48);
                            }
                            {
                                {
                                    uint8_t t352 = (uint8_t)(((((uint8_t *)&F.l37) + 40))[4] != 0);
                                    if (!t352) {
                                        goto gm_lb60;
                                    }
                                    gm_t88rcucg1b7uk t353 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l37) + 40));
                                    gm_l38 = t353;
                                    {
                                        void * t354 = F.l0;
                                        gm_t88rcucg1b7uk t355 = gm_l2;
                                        gm_t6evimt84lndq t356 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                                        gm_f_bits_of_hithcdi_sso7d0d((void *)&gm_l68, (void *)NULL, cx, NULL, t354, &t356, t355);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t357 = (uint8_t)((((uint8_t *)&gm_l68))[16] != 0);
                                    if (t357) {
                                        unsigned __int128 t358 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l68));
                                        gm_l39 = t358;
                                    } else {
                                        void * t359 = F.l0;
                                        gm_tl874t2atnlh3 t360 = gm_l4;
                                        gm_b16_8 t361;
                                        GM_ST(void *, (uint8_t *)&t361, (void *)(gm_srtm6s969i45s));
                                        GM_ST(uintptr_t, (uint8_t *)&t361 + 8, (uintptr_t)(21));
                                        gm_t39uai1ajk3qv t362;
                                        gm_f_unsupported_2seq49l((void *)&t362, t359, GM_CONV(gm_cseahvg8v7p0vs, t360), t361);
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                        ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t362);
                                        goto gm_fdone;
                                    }
                                    {
                                        void * t363 = F.l0;
                                        unsigned __int128 t364 = gm_l39;
                                        gm_t88rcucg1b7uk t365 = gm_l38;
                                        void * t366 = gm_l3;
                                        gm_tl874t2atnlh3 t367 = gm_l4;
                                        gm_t6evimt84lndq t368;
                                        GM_ST(uint8_t, (uint8_t *)&t368 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t368 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t368 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t368 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t368 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t368 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t368 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t368 + 16), t364);
                                        gm_f_hash_value_j2e3sqh_sso7d0d((void *)&(*(gm_t9j082e6qvnjj *)gm_out), (void *)NULL, cx, NULL, t363, &t368, t365, t366, t367);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_fdone;
                                    }
                                }
gm_lb60:;
                            }
gm_lb59:;
                            {
                                {
                                    uint8_t t369 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                    uint8_t t370 = (uint8_t)(t369 == ((uint8_t)3ULL));
                                    if (!t370) {
                                        goto gm_lb62;
                                    }
                                    void * t371 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                                    gm_l40 = t371;
                                    void * t372 = gm_l40;
                                    gm_b16_8 t373 = GM_LD(gm_b16_8, ((uint8_t *)t372));
                                    gm_b16_8 t374 = GM_LD(gm_b16_8, ((uint8_t *)&t373));
                                    gm_l41 = t374;
                                    gm_l42 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t376 = gm_l42;
                                            uint64_t t377 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                            uint8_t t378 = (t376 < t377);
                                            if (!t378) {
                                                goto gm_lb63;
                                            }
                                            {
                                                {
                                                    uint64_t t379 = gm_l42;
                                                    void * t380 = GM_LD(void *, ((uint8_t *)&gm_l41));
                                                    uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                    uint64_t t382 = gm_l42;
                                                    gm_t6evimt84lndq t383 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t380) + (uintptr_t)t382 * 48));
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l70 + 8, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l70 + 0), t379);
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l70 + 16), t383);
                                                }
                                                {
                                                    {
                                                        uint64_t t384 = GM_LD(uint64_t, ((uint8_t *)&gm_l70));
                                                        gm_l43 = t384;
                                                        {
                                                            memmove(((uint8_t *)&F.l44), (((uint8_t *)&gm_l70) + 16), 48);
                                                        }
                                                        {
                                                            void * t385 = F.l0;
                                                            void * t386 = GM_LD(void *, ((uint8_t *)&F.l37));
                                                            uint64_t t387 = GM_LD(uint64_t, (((uint8_t *)&F.l37) + 8));
                                                            uint64_t t388 = gm_l43;
                                                            if ((uintptr_t)t388 >= (uintptr_t)(t387)) gm_trap_index((uintptr_t)t388, t387, gm_src08qu1nakvept, 184, 70);
                                                            gm_t88rcucg1b7uk t389 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t386) + (uintptr_t)t388 * 40) + 16));
                                                            void * t390 = gm_l3;
                                                            gm_tl874t2atnlh3 t391 = gm_l4;
                                                            gm_t6evimt84lndq t392 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l44));
                                                            gm_f_hash_value_j2e3sqh_sso7d0d((void *)&gm_l71, (void *)NULL, cx, NULL, t385, &t392, t389, t390, t391);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll375;
                                                            }
                                                        }
                                                        uint8_t t393 = (uint8_t)!((((uint8_t *)&gm_l71))[0] != 0);
                                                        if (t393) {
                                                        } else {
                                                            gm_t39uai1ajk3qv t394 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l71) + 16));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t394);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb66;
                                                    }
gm_lb67:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 184, 17);
                                                }
gm_lb66:;
                                            }
gm_lb65:;
                                            uint64_t t395 = gm_l42;
                                            uint64_t t396 = (uint64_t)((uint64_t)t395 + (uint64_t)((uint64_t)1ULL));
                                            gm_l42 = t396;
                                        }
                                    }
                                    goto gm_ls397;
gm_ll375:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb63; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb65; }
                                    }
                                    goto gm_lad;
gm_ls397:;
gm_lb63:;
                                    memset(&gm_l69, 0, sizeof gm_l69);
                                    ((uint8_t *)&gm_l69)[0] = 0;
                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l69 + 16), GM_ZERO(gm_b0_1));
                                    goto gm_lb61;
                                }
gm_lb62:;
                                {
                                    void * t398 = F.l0;
                                    gm_tl874t2atnlh3 t399 = gm_l4;
                                    gm_b16_8 t400;
                                    GM_ST(void *, (uint8_t *)&t400, (void *)(gm_srtm6s969i45s));
                                    GM_ST(uintptr_t, (uint8_t *)&t400 + 8, (uintptr_t)(21));
                                    gm_t39uai1ajk3qv t401;
                                    gm_f_unsupported_2seq49l((void *)&t401, t398, GM_CONV(gm_cseahvg8v7p0vs, t399), t400);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t401);
                                    goto gm_fdone;
                                }
                                gm_l69 = GM_ZERO(gm_t9j082e6qvnjj);
                            }
gm_lb61:;
                            {
                                memmove(((uint8_t *)&gm_l67), ((uint8_t *)&gm_l69), 112);
                            }
                            goto gm_lb57;
                        }
gm_lb58:;
                        {
                            uint8_t t402 = GM_LD(uint8_t, (((((uint8_t *)t347) + (uintptr_t)t349 * 208) + 24) + 0));
                            uint8_t t403 = (uint8_t)(t402 == ((uint8_t)1ULL));
                            if (!t403) {
                                goto gm_lb68;
                            }
                            gm_b16_8 t404 = GM_LD(gm_b16_8, ((((((uint8_t *)t347) + (uintptr_t)t349 * 208) + 24) + 8) + 8));
                            gm_l45 = t404;
                            {
                                {
                                    uint8_t t405 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                    uint8_t t406 = (uint8_t)(t405 == ((uint8_t)10ULL));
                                    if (!t406) {
                                        goto gm_lb70;
                                    }
                                    uint32_t t407 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                                    gm_l46 = t407;
                                    void * t408 = GM_LD(void *, ((((uint8_t *)&F.l1) + 16) + 8));
                                    gm_l47 = t408;
                                    void * t409 = gm_l3;
                                    uint32_t t410 = gm_l46;
                                    uint64_t t411 = (uint64_t)t410;
                                    gm_f_hash_word_r89fvfg(t409, t411);
                                    {
                                        {
                                            void * t412 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                            uint64_t t413 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            uint32_t t414 = gm_l46;
                                            if ((uintptr_t)t414 >= (uintptr_t)(t413)) gm_trap_index((uintptr_t)t414, t413, gm_src08qu1nakvept, 189, 26);
                                            uint8_t t415 = (uint8_t)((((((uint8_t *)t412) + (uintptr_t)t414 * 72) + 16))[4] != 0);
                                            if (!t415) {
                                                goto gm_lb72;
                                            }
                                            gm_t88rcucg1b7uk t416 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t412) + (uintptr_t)t414 * 72) + 16));
                                            gm_l48 = t416;
                                            uint8_t t417 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l47)) != 0);
                                            if (t417) {
                                                void * t418 = GM_LD(void *, ((uint8_t *)&gm_l47));
                                                gm_l49 = t418;
                                            } else {
                                                void * t419 = F.l0;
                                                gm_tl874t2atnlh3 t420 = gm_l4;
                                                gm_b16_8 t421;
                                                GM_ST(void *, (uint8_t *)&t421, (void *)(gm_srtm6s969i45s));
                                                GM_ST(uintptr_t, (uint8_t *)&t421 + 8, (uintptr_t)(21));
                                                gm_t39uai1ajk3qv t422;
                                                gm_f_unsupported_2seq49l((void *)&t422, t419, GM_CONV(gm_cseahvg8v7p0vs, t420), t421);
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                                ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t422);
                                                goto gm_fdone;
                                            }
                                            {
                                                void * t423 = F.l0;
                                                void * t424 = gm_l49;
                                                gm_t88rcucg1b7uk t425 = gm_l48;
                                                void * t426 = gm_l3;
                                                gm_tl874t2atnlh3 t427 = gm_l4;
                                                gm_t6evimt84lndq t428 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t424));
                                                gm_f_hash_value_j2e3sqh_sso7d0d((void *)&(*(gm_t9j082e6qvnjj *)gm_out), (void *)NULL, cx, NULL, t423, &t428, t425, t426, t427);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_fdone;
                                            }
                                        }
gm_lb72:;
                                    }
gm_lb71:;
                                    memset(&gm_l72, 0, sizeof gm_l72);
                                    ((uint8_t *)&gm_l72)[0] = 0;
                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l72 + 16), GM_ZERO(gm_b0_1));
                                    goto gm_lb69;
                                }
gm_lb70:;
                                {
                                    void * t429 = F.l0;
                                    gm_tl874t2atnlh3 t430 = gm_l4;
                                    gm_b16_8 t431;
                                    GM_ST(void *, (uint8_t *)&t431, (void *)(gm_srtm6s969i45s));
                                    GM_ST(uintptr_t, (uint8_t *)&t431 + 8, (uintptr_t)(21));
                                    gm_t39uai1ajk3qv t432;
                                    gm_f_unsupported_2seq49l((void *)&t432, t429, GM_CONV(gm_cseahvg8v7p0vs, t430), t431);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t9j082e6qvnjj *)gm_out) + 16), t432);
                                    goto gm_fdone;
                                }
                                gm_l72 = GM_ZERO(gm_t9j082e6qvnjj);
                            }
gm_lb69:;
                            memmove(((uint8_t *)&gm_l67), ((uint8_t *)&gm_l72), 112);
                            goto gm_lb57;
                        }
gm_lb68:;
                        {
                            {
                                void * t433 = F.l0;
                                gm_tl874t2atnlh3 t434 = gm_l4;
                                gm_b16_8 t435;
                                GM_ST(void *, (uint8_t *)&t435, (void *)(gm_srfcp96u5v1ui));
                                GM_ST(uintptr_t, (uint8_t *)&t435 + 8, (uintptr_t)(36));
                                gm_t39uai1ajk3qv t436;
                                gm_f_unsupported_2seq49l((void *)&t436, t433, GM_CONV(gm_cseahvg8v7p0vs, t434), t435);
                                GM_ST(uint8_t, (uint8_t *)&gm_l67 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l67 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l67 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l67 + 8, 0);
                                ((uint8_t *)&gm_l67)[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l67 + 16), t436);
                            }
                            goto gm_lb57;
                        }
gm_lb73:;
                        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 176, 24);
                    }
gm_lb57:;
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&gm_l67), 112);
                    goto gm_lb1;
                }
gm_lb56:;
            }
            {
                {
                    {
                        {
                            uint8_t t437 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t438 = (uint8_t)(t437 == ((uint8_t)8ULL));
                            if (!t438) {
                                goto gm_lb76;
                            }
                            goto gm_lb75;
                        }
gm_lb76:;
                        {
                            uint8_t t439 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t440 = (uint8_t)(t439 == ((uint8_t)9ULL));
                            if (!t440) {
                                goto gm_lb77;
                            }
                            goto gm_lb75;
                        }
gm_lb77:;
                        {
                            uint8_t t441 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t442 = (uint8_t)(t441 == ((uint8_t)7ULL));
                            if (!t442) {
                                goto gm_lb78;
                            }
                            goto gm_lb75;
                        }
gm_lb78:;
                        {
                            uint8_t t443 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t444 = (uint8_t)(t443 == ((uint8_t)16ULL));
                            if (!t444) {
                                goto gm_lb79;
                            }
                            goto gm_lb75;
                        }
gm_lb79:;
                        {
                            uint8_t t445 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                            uint8_t t446 = (uint8_t)(t445 == ((uint8_t)15ULL));
                            if (!t446) {
                                goto gm_lb80;
                            }
                            goto gm_lb75;
                        }
gm_lb80:;
                        goto gm_lb74;
                    }
gm_lb75:;
                    {
                        void * t447 = F.l0;
                        gm_tl874t2atnlh3 t448 = gm_l4;
                        gm_b16_8 t449 = GM_LD(gm_b16_8, ((uint8_t *)gm_cpr60jghihe));
                        gm_t39uai1ajk3qv t450;
                        gm_f_no_address_pa23074_sso7d0d((void *)&t450, (void *)NULL, cx, NULL, t447, t448, t449);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l50 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l50 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l50 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l50 + 8, 0);
                        ((uint8_t *)&gm_l50)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l50 + 16), t450);
                    }
                    goto gm_lb1;
                }
gm_lb74:;
                {
                    {
                        void * t451 = F.l0;
                        gm_tl874t2atnlh3 t452 = gm_l4;
                        gm_b16_8 t453;
                        GM_ST(void *, (uint8_t *)&t453, (void *)(gm_srfcp96u5v1ui));
                        GM_ST(uintptr_t, (uint8_t *)&t453 + 8, (uintptr_t)(36));
                        gm_t39uai1ajk3qv t454;
                        gm_f_unsupported_2seq49l((void *)&t454, t451, GM_CONV(gm_cseahvg8v7p0vs, t452), t453);
                        GM_ST(uint8_t, (uint8_t *)&gm_l50 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l50 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l50 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l50 + 8, 0);
                        ((uint8_t *)&gm_l50)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l50 + 16), t454);
                    }
                    goto gm_lb1;
                }
gm_lb81:;
                gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 105, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l50), 112);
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
extern __attribute__((aligned(4))) void gm_f_hash_word_r89fvfg(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_less_d82rkss(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_less_d82rkss F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    uint8_t gm_l6; /* r */
    uint8_t gm_l7; /* x */
    uint8_t gm_l8; /* y */
    uint32_t gm_l9; /* i */
    uint32_t gm_l10; /* j */
    void * gm_l13; /* x */
    void * gm_l14; /* y */
    gm_b16_8 gm_l15; /* elems */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* i */
    gm_to6glrduves6o gm_l19; /* x */
    gm_to6glrduves6o gm_l20; /* y */
    gm_t88rcucg1b7uk gm_l21; /* et */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* i */
    GM_STACK_CHECK(&F, 4995u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tsg40glpvq01o gm_l27;
    gm_tsg40glpvq01o gm_l28;
    gm_ttk92ufj2f6eh gm_l29;
    gm_t6evimt84lndq gm_l30;
    gm_tsg40glpvq01o gm_l31;
    uint8_t gm_l32;
    gm_tsg40glpvq01o gm_l33;
    gm_tttf9il9dihkp gm_l34;
    gm_tttf9il9dihkp gm_l35;
    gm_tsg40glpvq01o gm_l36;
    gm_th2lqbo77pvsc gm_l37;
    gm_tsg40glpvq01o gm_l38;
    gm_tsg40glpvq01o gm_l39;
    gm_tsg40glpvq01o gm_l40;
    gm_tlehlk3mrhb8h gm_l41;
    gm_tsg40glpvq01o gm_l42;
    {
        void * t39 = gm_l0;
        void * t40 = GM_LD(void *, ((uint8_t *)t39));
        void * t41 = (void *)(((uint8_t *)t40) + 8);
        gm_l5 = t41;
        {
            {
                {
                    {
                        {
                            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)0ULL));
                            if (!t43) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)1ULL));
                            if (!t45) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    {
                        {
                            {
                                void * t46 = gm_l0;
                                gm_t88rcucg1b7uk t47 = gm_l3;
                                gm_t88rcucg1b7uk t48 = gm_l3;
                                gm_tl874t2atnlh3 t49 = gm_l4;
                                gm_ts6oqppjh0ba3 t50;
                                GM_ST(uint8_t, (uint8_t *)&t50 + 1, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)10ULL));
                                gm_t6evimt84lndq t51 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                                gm_t6evimt84lndq t52 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l2));
                                gm_f_scalar_binary_bvc65kt((void *)&gm_l29, (void *)NULL, cx, NULL, t46, t50, &t51, &t52, t47, t48, t49);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t53 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                            if (t53) {
                            } else {
                                gm_t39uai1ajk3qv t54 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l29) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t54);
                                goto gm_fdone;
                            }
                            {
                                memmove(((uint8_t *)&gm_l30), (((uint8_t *)&gm_l29) + 16), 48);
                            }
                            uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                            uint8_t t56 = (uint8_t)(t55 == ((uint8_t)2ULL));
                            if (!t56) {
                                goto gm_lb7;
                            }
                            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 16));
                            gm_l6 = t57;
                            {
                                uint8_t t58 = gm_l6;
                                memset(&gm_l28, 0, sizeof gm_l28);
                                ((uint8_t *)&gm_l28)[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&gm_l28 + 16), t58);
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        {
                            void * t59 = gm_l0;
                            gm_tl874t2atnlh3 t60 = gm_l4;
                            gm_b16_8 t61;
                            GM_ST(void *, (uint8_t *)&t61, (void *)(gm_s9ofbo8c28rrv));
                            GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t62;
                            gm_f_unsupported_2seq49l((void *)&t62, t59, GM_CONV(gm_cseahvg8v7p0vs, t60), t61);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t62);
                            goto gm_fdone;
                        }
                        gm_l28 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb6:;
                    memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l28), 112);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t64 = (uint8_t)(t63 == ((uint8_t)2ULL));
                    if (!t64) {
                        goto gm_lb8;
                    }
                    uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
                    gm_l7 = t65;
                    {
                        {
                            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t67 = (uint8_t)(t66 == ((uint8_t)2ULL));
                            if (!t67) {
                                goto gm_lb10;
                            }
                            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 16));
                            gm_l8 = t68;
                            uint8_t t69 = gm_l7;
                            uint8_t t70 = (uint8_t)!t69;
                            if (t70) {
                                uint8_t t71 = gm_l8;
                                gm_l32 = t71;
                            } else {
                                gm_l32 = ((uint8_t)0);
                            }
                            uint8_t t72 = gm_l32;
                            memset(&gm_l31, 0, sizeof gm_l31);
                            ((uint8_t *)&gm_l31)[0] = 0;
                            GM_ST(uint8_t, ((uint8_t *)&gm_l31 + 16), t72);
                            goto gm_lb9;
                        }
gm_lb10:;
                        {
                            void * t73 = gm_l0;
                            gm_tl874t2atnlh3 t74 = gm_l4;
                            gm_b16_8 t75;
                            GM_ST(void *, (uint8_t *)&t75, (void *)(gm_s9ofbo8c28rrv));
                            GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t76;
                            gm_f_unsupported_2seq49l((void *)&t76, t73, GM_CONV(gm_cseahvg8v7p0vs, t74), t75);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t76);
                            goto gm_fdone;
                        }
                        gm_l31 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb9:;
                    memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l31), 112);
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t78 = (uint8_t)(t77 == ((uint8_t)10ULL));
                    if (!t78) {
                        goto gm_lb11;
                    }
                    uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l9 = t79;
                    {
                        {
                            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)10ULL));
                            if (!t81) {
                                goto gm_lb13;
                            }
                            uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
                            gm_l10 = t82;
                            {
                                void * t83 = gm_l0;
                                gm_t88rcucg1b7uk t84 = gm_l3;
                                uint32_t t85 = gm_l9;
                                gm_f_variant_tag_4pbamin((void *)&gm_l34, t83, GM_CONV(gm_csguankko4lmhd, t84), t85);
                            }
                            uint8_t t86 = (uint8_t)((((uint8_t *)&gm_l34))[48] != 0);
                            if (t86) {
                                memmove(((uint8_t *)&F.l11), ((uint8_t *)&gm_l34), 48);
                            } else {
                                void * t87 = gm_l0;
                                gm_tl874t2atnlh3 t88 = gm_l4;
                                gm_b16_8 t89;
                                GM_ST(void *, (uint8_t *)&t89, (void *)(gm_s9ofbo8c28rrv));
                                GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(15));
                                gm_t39uai1ajk3qv t90;
                                gm_f_unsupported_2seq49l((void *)&t90, t87, GM_CONV(gm_cseahvg8v7p0vs, t88), t89);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t90);
                                goto gm_fdone;
                            }
                            {
                                void * t91 = gm_l0;
                                gm_t88rcucg1b7uk t92 = gm_l3;
                                uint32_t t93 = gm_l10;
                                gm_f_variant_tag_4pbamin((void *)&gm_l35, t91, GM_CONV(gm_csguankko4lmhd, t92), t93);
                            }
                            uint8_t t94 = (uint8_t)((((uint8_t *)&gm_l35))[48] != 0);
                            if (t94) {
                                memmove(((uint8_t *)&F.l12), ((uint8_t *)&gm_l35), 48);
                            } else {
                                void * t95 = gm_l0;
                                gm_tl874t2atnlh3 t96 = gm_l4;
                                gm_b16_8 t97;
                                GM_ST(void *, (uint8_t *)&t97, (void *)(gm_s9ofbo8c28rrv));
                                GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(15));
                                gm_t39uai1ajk3qv t98;
                                gm_f_unsupported_2seq49l((void *)&t98, t95, GM_CONV(gm_cseahvg8v7p0vs, t96), t97);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t98);
                                goto gm_fdone;
                            }
                            {
                                int32_t t99 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l11)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l12)));
                                uint8_t t100 = (t99 < ((int32_t)0LL));
                                memset(&gm_l33, 0, sizeof gm_l33);
                                ((uint8_t *)&gm_l33)[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&gm_l33 + 16), t100);
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            void * t101 = gm_l0;
                            gm_tl874t2atnlh3 t102 = gm_l4;
                            gm_b16_8 t103;
                            GM_ST(void *, (uint8_t *)&t103, (void *)(gm_s9ofbo8c28rrv));
                            GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t104;
                            gm_f_unsupported_2seq49l((void *)&t104, t101, GM_CONV(gm_cseahvg8v7p0vs, t102), t103);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t104);
                            goto gm_fdone;
                        }
                        gm_l33 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb12:;
                    memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l33), 112);
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)3ULL));
                    if (!t106) {
                        goto gm_lb14;
                    }
                    void * t107 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l13 = t107;
                    {
                        {
                            uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t109 = (uint8_t)(t108 == ((uint8_t)3ULL));
                            if (!t109) {
                                goto gm_lb16;
                            }
                            void * t110 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                            gm_l14 = t110;
                            {
                                void * t111 = gm_l0;
                                gm_t88rcucg1b7uk t112 = gm_l3;
                                void * t113 = gm_l13;
                                uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)t113) + 8));
                                gm_f_field_tys_foan32f((void *)&gm_l37, (void *)NULL, cx, NULL, t111, t112, t114);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t115 = (uint8_t)((((uint8_t *)&gm_l37))[16] != 0);
                            if (t115) {
                                gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l37));
                                gm_l15 = t116;
                            } else {
                                void * t117 = gm_l0;
                                gm_tl874t2atnlh3 t118 = gm_l4;
                                gm_b16_8 t119;
                                GM_ST(void *, (uint8_t *)&t119, (void *)(gm_s9ofbo8c28rrv));
                                GM_ST(uintptr_t, (uint8_t *)&t119 + 8, (uintptr_t)(15));
                                gm_t39uai1ajk3qv t120;
                                gm_f_unsupported_2seq49l((void *)&t120, t117, GM_CONV(gm_cseahvg8v7p0vs, t118), t119);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t120);
                                goto gm_fdone;
                            }
                            gm_l17 = ((uint64_t)0ULL);
                            void * t121 = gm_l13;
                            uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)t121) + 8));
                            void * t123 = gm_l14;
                            uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)t123) + 8));
                            uint64_t t125 = (t122 < t124 ? t122 : t124);
                            gm_l16 = t125;
                            {
                                {
                                    uint64_t t126 = gm_l17;
                                    uint64_t t127 = gm_l16;
                                    uint8_t t128 = (t126 < t127);
                                    if (!t128) {
                                        goto gm_lb33;
                                    }
                                    uint64_t t129 = (uint64_t)((uint64_t)t127 - (uint64_t)((uint64_t)1ULL));
                                    uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t131 = (t129 < t130);
                                    if (!t131) {
                                        goto gm_lb33;
                                    }
                                    for (;;) {
                                        uint64_t t132 = gm_l17;
                                        uint64_t t133 = gm_l16;
                                        uint8_t t134 = (t132 < t133);
                                        if (!t134) {
                                            goto gm_lb17;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t135 = gm_l17;
                                                    gm_l18 = t135;
                                                    {
                                                        void * t136 = gm_l0;
                                                        void * t137 = gm_l13;
                                                        void * t138 = GM_LD(void *, ((uint8_t *)t137));
                                                        uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)t137) + 8));
                                                        uint64_t t140 = gm_l18;
                                                        if ((uintptr_t)t140 >= (uintptr_t)(t139)) gm_trap_index((uintptr_t)t140, t139, gm_src08qu1nakvept, 312, 36);
                                                        void * t141 = gm_l14;
                                                        void * t142 = GM_LD(void *, ((uint8_t *)t141));
                                                        uint64_t t143 = GM_LD(uint64_t, (((uint8_t *)t141) + 8));
                                                        uint64_t t144 = gm_l18;
                                                        if ((uintptr_t)t144 >= (uintptr_t)(t143)) gm_trap_index((uintptr_t)t144, t143, gm_src08qu1nakvept, 312, 48);
                                                        void * t145 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                        uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                        uint64_t t147 = gm_l18;
                                                        gm_t88rcucg1b7uk t148 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t145) + (uintptr_t)t147 * 4));
                                                        gm_tl874t2atnlh3 t149 = gm_l4;
                                                        gm_t6evimt84lndq t150 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t138) + (uintptr_t)t140 * 48));
                                                        gm_t6evimt84lndq t151 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t142) + (uintptr_t)t144 * 48));
                                                        gm_f_equal_hinsj77((void *)&gm_l38, (void *)NULL, cx, NULL, t136, &t150, &t151, t148, t149);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t152 = (uint8_t)!((((uint8_t *)&gm_l38))[0] != 0);
                                                    if (t152) {
                                                    } else {
                                                        gm_t39uai1ajk3qv t153 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l38) + 16));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t153);
                                                        goto gm_fdone;
                                                    }
                                                    uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 16));
                                                    uint8_t t155 = (uint8_t)!t154;
                                                    if (t155) {
                                                        void * t156 = gm_l0;
                                                        void * t157 = gm_l13;
                                                        void * t158 = GM_LD(void *, ((uint8_t *)t157));
                                                        uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)t157) + 8));
                                                        uint64_t t160 = gm_l18;
                                                        if ((uintptr_t)t160 >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)t160, t159, gm_src08qu1nakvept, 312, 92);
                                                        void * t161 = gm_l14;
                                                        void * t162 = GM_LD(void *, ((uint8_t *)t161));
                                                        uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)t161) + 8));
                                                        uint64_t t164 = gm_l18;
                                                        if ((uintptr_t)t164 >= (uintptr_t)(t163)) gm_trap_index((uintptr_t)t164, t163, gm_src08qu1nakvept, 312, 104);
                                                        void * t165 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                        uint64_t t167 = gm_l18;
                                                        gm_t88rcucg1b7uk t168 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t165) + (uintptr_t)t167 * 4));
                                                        gm_tl874t2atnlh3 t169 = gm_l4;
                                                        gm_t6evimt84lndq t170 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t158) + (uintptr_t)t160 * 48));
                                                        gm_t6evimt84lndq t171 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t162) + (uintptr_t)t164 * 48));
                                                        gm_f_less_d82rkss((void *)&(*(gm_tsg40glpvq01o *)gm_out), (void *)NULL, cx, NULL, t156, &t170, &t171, t168, t169);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_fdone;
                                                    }
                                                    goto gm_lb35;
                                                }
gm_lb36:;
                                                gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 311, 13);
                                            }
gm_lb35:;
                                        }
gm_lb34:;
                                        uint64_t t172 = gm_l17;
                                        uint64_t t173 = (uint64_t)((uint64_t)t172 + (uint64_t)((uint64_t)1ULL));
                                        gm_l17 = t173;
                                    }
                                }
gm_lb33:;
                                for (;;) {
                                    uint64_t t174 = gm_l17;
                                    uint64_t t175 = gm_l16;
                                    uint8_t t176 = (t174 < t175);
                                    if (!t176) {
                                        goto gm_lb17;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t177 = gm_l17;
                                                gm_l18 = t177;
                                                {
                                                    void * t178 = gm_l0;
                                                    void * t179 = gm_l13;
                                                    void * t180 = GM_LD(void *, ((uint8_t *)t179));
                                                    uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)t179) + 8));
                                                    uint64_t t182 = gm_l18;
                                                    if ((uintptr_t)t182 >= (uintptr_t)(t181)) gm_trap_index((uintptr_t)t182, t181, gm_src08qu1nakvept, 312, 36);
                                                    void * t183 = gm_l14;
                                                    void * t184 = GM_LD(void *, ((uint8_t *)t183));
                                                    uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)t183) + 8));
                                                    uint64_t t186 = gm_l18;
                                                    if ((uintptr_t)t186 >= (uintptr_t)(t185)) gm_trap_index((uintptr_t)t186, t185, gm_src08qu1nakvept, 312, 48);
                                                    void * t187 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t189 = gm_l18;
                                                    if ((uintptr_t)t189 >= (uintptr_t)(t188)) gm_trap_index((uintptr_t)t189, t188, gm_src08qu1nakvept, 312, 60);
                                                    gm_t88rcucg1b7uk t190 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t187) + (uintptr_t)t189 * 4));
                                                    gm_tl874t2atnlh3 t191 = gm_l4;
                                                    gm_t6evimt84lndq t192 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t180) + (uintptr_t)t182 * 48));
                                                    gm_t6evimt84lndq t193 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t184) + (uintptr_t)t186 * 48));
                                                    gm_f_equal_hinsj77((void *)&gm_l38, (void *)NULL, cx, NULL, t178, &t192, &t193, t190, t191);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                uint8_t t194 = (uint8_t)!((((uint8_t *)&gm_l38))[0] != 0);
                                                if (t194) {
                                                } else {
                                                    gm_t39uai1ajk3qv t195 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l38) + 16));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t195);
                                                    goto gm_fdone;
                                                }
                                                uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 16));
                                                uint8_t t197 = (uint8_t)!t196;
                                                if (t197) {
                                                    void * t198 = gm_l0;
                                                    void * t199 = gm_l13;
                                                    void * t200 = GM_LD(void *, ((uint8_t *)t199));
                                                    uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)t199) + 8));
                                                    uint64_t t202 = gm_l18;
                                                    if ((uintptr_t)t202 >= (uintptr_t)(t201)) gm_trap_index((uintptr_t)t202, t201, gm_src08qu1nakvept, 312, 92);
                                                    void * t203 = gm_l14;
                                                    void * t204 = GM_LD(void *, ((uint8_t *)t203));
                                                    uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)t203) + 8));
                                                    uint64_t t206 = gm_l18;
                                                    if ((uintptr_t)t206 >= (uintptr_t)(t205)) gm_trap_index((uintptr_t)t206, t205, gm_src08qu1nakvept, 312, 104);
                                                    void * t207 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t209 = gm_l18;
                                                    if ((uintptr_t)t209 >= (uintptr_t)(t208)) gm_trap_index((uintptr_t)t209, t208, gm_src08qu1nakvept, 312, 116);
                                                    gm_t88rcucg1b7uk t210 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t207) + (uintptr_t)t209 * 4));
                                                    gm_tl874t2atnlh3 t211 = gm_l4;
                                                    gm_t6evimt84lndq t212 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t200) + (uintptr_t)t202 * 48));
                                                    gm_t6evimt84lndq t213 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t204) + (uintptr_t)t206 * 48));
                                                    gm_f_less_d82rkss((void *)&(*(gm_tsg40glpvq01o *)gm_out), (void *)NULL, cx, NULL, t198, &t212, &t213, t210, t211);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb20;
                                            }
gm_lb21:;
                                            gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 311, 13);
                                        }
gm_lb20:;
                                    }
gm_lb19:;
                                    uint64_t t214 = gm_l17;
                                    uint64_t t215 = (uint64_t)((uint64_t)t214 + (uint64_t)((uint64_t)1ULL));
                                    gm_l17 = t215;
                                }
                            }
gm_lb17:;
                            {
                                void * t216 = gm_l13;
                                uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)t216) + 8));
                                void * t218 = gm_l14;
                                uint64_t t219 = GM_LD(uint64_t, (((uint8_t *)t218) + 8));
                                uint8_t t220 = (t217 < t219);
                                memset(&gm_l36, 0, sizeof gm_l36);
                                ((uint8_t *)&gm_l36)[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&gm_l36 + 16), t220);
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                        {
                            void * t221 = gm_l0;
                            gm_tl874t2atnlh3 t222 = gm_l4;
                            gm_b16_8 t223;
                            GM_ST(void *, (uint8_t *)&t223, (void *)(gm_s9ofbo8c28rrv));
                            GM_ST(uintptr_t, (uint8_t *)&t223 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t224;
                            gm_f_unsupported_2seq49l((void *)&t224, t221, GM_CONV(gm_cseahvg8v7p0vs, t222), t223);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t224);
                            goto gm_fdone;
                        }
                        gm_l36 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb15:;
                    memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l36), 112);
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t225 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t226 = (uint8_t)(t225 == ((uint8_t)5ULL));
                    if (!t226) {
                        goto gm_lb22;
                    }
                    {
                        memmove(((uint8_t *)&gm_l19), (((uint8_t *)&F.l1) + 16), 32);
                    }
                    {
                        {
                            uint8_t t227 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t228 = (uint8_t)(t227 == ((uint8_t)5ULL));
                            if (!t228) {
                                goto gm_lb24;
                            }
                            {
                                memmove(((uint8_t *)&gm_l20), (((uint8_t *)&F.l2) + 16), 32);
                            }
                            {
                                {
                                    {
                                        void * t229 = gm_l5;
                                        gm_t88rcucg1b7uk t230 = gm_l3;
                                        gm_f_kind_jcnt4hm((void *)&gm_l41, t229, GM_CONV(gm_csguankko4lmhd, t230));
                                    }
                                    uint8_t t231 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                                    uint8_t t232 = (uint8_t)(t231 == ((uint8_t)10ULL));
                                    if (!t232) {
                                        goto gm_lb26;
                                    }
                                    gm_t88rcucg1b7uk t233 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l41) + 8) + 4));
                                    gm_l21 = t233;
                                    gm_l23 = ((uint64_t)0ULL);
                                    uint64_t t234 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 24));
                                    uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 24));
                                    uint64_t t236 = (t234 < t235 ? t234 : t235);
                                    gm_l22 = t236;
                                    {
                                        for (;;) {
                                            uint64_t t237 = gm_l23;
                                            uint64_t t238 = gm_l22;
                                            uint8_t t239 = (t237 < t238);
                                            if (!t239) {
                                                goto gm_lb27;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t240 = gm_l23;
                                                        gm_l24 = t240;
                                                        {
                                                            void * t241 = gm_l0;
                                                            uint64_t t242 = gm_l24;
                                                            gm_tkaapcii86udk t243;
                                                            gm_f_offset_nkn711s((void *)&t243, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&gm_l19)), t242);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_f_load_nf7o5kl((void *)&F.l25, t241, &t243);
                                                        }
                                                        {
                                                            void * t244 = gm_l0;
                                                            uint64_t t245 = gm_l24;
                                                            gm_tkaapcii86udk t246;
                                                            gm_f_offset_nkn711s((void *)&t246, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&gm_l20)), t245);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_f_load_nf7o5kl((void *)&F.l26, t244, &t246);
                                                        }
                                                        {
                                                            void * t247 = gm_l0;
                                                            gm_t88rcucg1b7uk t248 = gm_l21;
                                                            gm_tl874t2atnlh3 t249 = gm_l4;
                                                            gm_t6evimt84lndq t250 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l25));
                                                            gm_t6evimt84lndq t251 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l26));
                                                            gm_f_equal_hinsj77((void *)&gm_l42, (void *)NULL, cx, NULL, t247, &t250, &t251, t248, t249);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t252 = (uint8_t)!((((uint8_t *)&gm_l42))[0] != 0);
                                                        if (t252) {
                                                        } else {
                                                            gm_t39uai1ajk3qv t253 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l42) + 16));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t253);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t254 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 16));
                                                        uint8_t t255 = (uint8_t)!t254;
                                                        if (t255) {
                                                            void * t256 = gm_l0;
                                                            gm_t88rcucg1b7uk t257 = gm_l21;
                                                            gm_tl874t2atnlh3 t258 = gm_l4;
                                                            gm_t6evimt84lndq t259 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l25));
                                                            gm_t6evimt84lndq t260 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l26));
                                                            gm_f_less_d82rkss((void *)&(*(gm_tsg40glpvq01o *)gm_out), (void *)NULL, cx, NULL, t256, &t259, &t260, t257, t258);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb30;
                                                    }
gm_lb31:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 319, 13);
                                                }
gm_lb30:;
                                            }
gm_lb29:;
                                            uint64_t t261 = gm_l23;
                                            uint64_t t262 = (uint64_t)((uint64_t)t261 + (uint64_t)((uint64_t)1ULL));
                                            gm_l23 = t262;
                                        }
                                    }
gm_lb27:;
                                    {
                                        uint64_t t263 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 24));
                                        uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 24));
                                        uint8_t t265 = (t263 < t264);
                                        memset(&gm_l40, 0, sizeof gm_l40);
                                        ((uint8_t *)&gm_l40)[0] = 0;
                                        GM_ST(uint8_t, ((uint8_t *)&gm_l40 + 16), t265);
                                    }
                                    goto gm_lb25;
                                }
gm_lb26:;
                                {
                                    void * t266 = gm_l0;
                                    gm_tl874t2atnlh3 t267 = gm_l4;
                                    gm_b16_8 t268;
                                    GM_ST(void *, (uint8_t *)&t268, (void *)(gm_s9ofbo8c28rrv));
                                    GM_ST(uintptr_t, (uint8_t *)&t268 + 8, (uintptr_t)(15));
                                    gm_t39uai1ajk3qv t269;
                                    gm_f_unsupported_2seq49l((void *)&t269, t266, GM_CONV(gm_cseahvg8v7p0vs, t267), t268);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t269);
                                    goto gm_fdone;
                                }
                                gm_l40 = GM_ZERO(gm_tsg40glpvq01o);
                            }
gm_lb25:;
                            {
                                memmove(((uint8_t *)&gm_l39), ((uint8_t *)&gm_l40), 112);
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            void * t270 = gm_l0;
                            gm_tl874t2atnlh3 t271 = gm_l4;
                            gm_b16_8 t272;
                            GM_ST(void *, (uint8_t *)&t272, (void *)(gm_s9ofbo8c28rrv));
                            GM_ST(uintptr_t, (uint8_t *)&t272 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t273;
                            gm_f_unsupported_2seq49l((void *)&t273, t270, GM_CONV(gm_cseahvg8v7p0vs, t271), t272);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t273);
                            goto gm_fdone;
                        }
                        gm_l39 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb23:;
                    {
                        memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l39), 112);
                    }
                    goto gm_lb1;
                }
gm_lb22:;
            }
            {
                {
                    {
                        void * t274 = gm_l0;
                        gm_tl874t2atnlh3 t275 = gm_l4;
                        gm_b16_8 t276;
                        GM_ST(void *, (uint8_t *)&t276, (void *)(gm_s8afn1h3asffl));
                        GM_ST(uintptr_t, (uint8_t *)&t276 + 8, (uintptr_t)(31));
                        gm_t39uai1ajk3qv t277;
                        gm_f_unsupported_2seq49l((void *)&t277, t274, GM_CONV(gm_cseahvg8v7p0vs, t275), t276);
                        GM_ST(uint8_t, (uint8_t *)&gm_l27 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l27 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l27 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l27 + 8, 0);
                        ((uint8_t *)&gm_l27)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l27 + 16), t277);
                    }
                    goto gm_lb1;
                }
gm_lb32:;
                gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 293, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l27), 112);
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
__attribute__((aligned(4))) void gm_f_less_d82rkss_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_less_d82rkss F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    uint8_t gm_l6; /* r */
    uint8_t gm_l7; /* x */
    uint8_t gm_l8; /* y */
    uint32_t gm_l9; /* i */
    uint32_t gm_l10; /* j */
    void * gm_l13; /* x */
    void * gm_l14; /* y */
    gm_b16_8 gm_l15; /* elems */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* i */
    gm_to6glrduves6o gm_l19; /* x */
    gm_to6glrduves6o gm_l20; /* y */
    gm_t88rcucg1b7uk gm_l21; /* et */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* i */
    GM_STACK_CHECK(&F, 4995u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tsg40glpvq01o gm_l27;
    gm_tsg40glpvq01o gm_l28;
    gm_ttk92ufj2f6eh gm_l29;
    gm_t6evimt84lndq gm_l30;
    gm_tsg40glpvq01o gm_l31;
    uint8_t gm_l32;
    gm_tsg40glpvq01o gm_l33;
    gm_tttf9il9dihkp gm_l34;
    gm_tttf9il9dihkp gm_l35;
    gm_tsg40glpvq01o gm_l36;
    gm_th2lqbo77pvsc gm_l37;
    gm_tsg40glpvq01o gm_l38;
    gm_tsg40glpvq01o gm_l39;
    gm_tsg40glpvq01o gm_l40;
    gm_tlehlk3mrhb8h gm_l41;
    gm_tsg40glpvq01o gm_l42;
    {
        void * t39 = gm_l0;
        void * t40 = GM_LD(void *, ((uint8_t *)t39));
        void * t41 = (void *)(((uint8_t *)t40) + 8);
        gm_l5 = t41;
        {
            {
                {
                    {
                        {
                            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)0ULL));
                            if (!t43) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)1ULL));
                            if (!t45) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    {
                        {
                            {
                                void * t46 = gm_l0;
                                gm_t88rcucg1b7uk t47 = gm_l3;
                                gm_t88rcucg1b7uk t48 = gm_l3;
                                gm_tl874t2atnlh3 t49 = gm_l4;
                                gm_ts6oqppjh0ba3 t50;
                                GM_ST(uint8_t, (uint8_t *)&t50 + 1, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)10ULL));
                                gm_t6evimt84lndq t51 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                                gm_t6evimt84lndq t52 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l2));
                                gm_f_scalar_binary_bvc65kt_sso7d0d((void *)&gm_l29, (void *)NULL, cx, NULL, t46, t50, &t51, &t52, t47, t48, t49);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t53 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                            if (t53) {
                            } else {
                                gm_t39uai1ajk3qv t54 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l29) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t54);
                                goto gm_fdone;
                            }
                            {
                                memmove(((uint8_t *)&gm_l30), (((uint8_t *)&gm_l29) + 16), 48);
                            }
                            uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                            uint8_t t56 = (uint8_t)(t55 == ((uint8_t)2ULL));
                            if (!t56) {
                                goto gm_lb7;
                            }
                            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 16));
                            gm_l6 = t57;
                            {
                                uint8_t t58 = gm_l6;
                                memset(&gm_l28, 0, sizeof gm_l28);
                                ((uint8_t *)&gm_l28)[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&gm_l28 + 16), t58);
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        {
                            void * t59 = gm_l0;
                            gm_tl874t2atnlh3 t60 = gm_l4;
                            gm_b16_8 t61;
                            GM_ST(void *, (uint8_t *)&t61, (void *)(gm_s9ofbo8c28rrv));
                            GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t62;
                            gm_f_unsupported_2seq49l((void *)&t62, t59, GM_CONV(gm_cseahvg8v7p0vs, t60), t61);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t62);
                            goto gm_fdone;
                        }
                        gm_l28 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb6:;
                    memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l28), 112);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t64 = (uint8_t)(t63 == ((uint8_t)2ULL));
                    if (!t64) {
                        goto gm_lb8;
                    }
                    uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
                    gm_l7 = t65;
                    {
                        {
                            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t67 = (uint8_t)(t66 == ((uint8_t)2ULL));
                            if (!t67) {
                                goto gm_lb10;
                            }
                            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 16));
                            gm_l8 = t68;
                            uint8_t t69 = gm_l7;
                            uint8_t t70 = (uint8_t)!t69;
                            if (t70) {
                                uint8_t t71 = gm_l8;
                                gm_l32 = t71;
                            } else {
                                gm_l32 = ((uint8_t)0);
                            }
                            uint8_t t72 = gm_l32;
                            memset(&gm_l31, 0, sizeof gm_l31);
                            ((uint8_t *)&gm_l31)[0] = 0;
                            GM_ST(uint8_t, ((uint8_t *)&gm_l31 + 16), t72);
                            goto gm_lb9;
                        }
gm_lb10:;
                        {
                            void * t73 = gm_l0;
                            gm_tl874t2atnlh3 t74 = gm_l4;
                            gm_b16_8 t75;
                            GM_ST(void *, (uint8_t *)&t75, (void *)(gm_s9ofbo8c28rrv));
                            GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t76;
                            gm_f_unsupported_2seq49l((void *)&t76, t73, GM_CONV(gm_cseahvg8v7p0vs, t74), t75);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t76);
                            goto gm_fdone;
                        }
                        gm_l31 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb9:;
                    memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l31), 112);
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t78 = (uint8_t)(t77 == ((uint8_t)10ULL));
                    if (!t78) {
                        goto gm_lb11;
                    }
                    uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l9 = t79;
                    {
                        {
                            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)10ULL));
                            if (!t81) {
                                goto gm_lb13;
                            }
                            uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
                            gm_l10 = t82;
                            {
                                void * t83 = gm_l0;
                                gm_t88rcucg1b7uk t84 = gm_l3;
                                uint32_t t85 = gm_l9;
                                gm_f_variant_tag_4pbamin((void *)&gm_l34, t83, GM_CONV(gm_csguankko4lmhd, t84), t85);
                            }
                            uint8_t t86 = (uint8_t)((((uint8_t *)&gm_l34))[48] != 0);
                            if (t86) {
                                memmove(((uint8_t *)&F.l11), ((uint8_t *)&gm_l34), 48);
                            } else {
                                void * t87 = gm_l0;
                                gm_tl874t2atnlh3 t88 = gm_l4;
                                gm_b16_8 t89;
                                GM_ST(void *, (uint8_t *)&t89, (void *)(gm_s9ofbo8c28rrv));
                                GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(15));
                                gm_t39uai1ajk3qv t90;
                                gm_f_unsupported_2seq49l((void *)&t90, t87, GM_CONV(gm_cseahvg8v7p0vs, t88), t89);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t90);
                                goto gm_fdone;
                            }
                            {
                                void * t91 = gm_l0;
                                gm_t88rcucg1b7uk t92 = gm_l3;
                                uint32_t t93 = gm_l10;
                                gm_f_variant_tag_4pbamin((void *)&gm_l35, t91, GM_CONV(gm_csguankko4lmhd, t92), t93);
                            }
                            uint8_t t94 = (uint8_t)((((uint8_t *)&gm_l35))[48] != 0);
                            if (t94) {
                                memmove(((uint8_t *)&F.l12), ((uint8_t *)&gm_l35), 48);
                            } else {
                                void * t95 = gm_l0;
                                gm_tl874t2atnlh3 t96 = gm_l4;
                                gm_b16_8 t97;
                                GM_ST(void *, (uint8_t *)&t97, (void *)(gm_s9ofbo8c28rrv));
                                GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(15));
                                gm_t39uai1ajk3qv t98;
                                gm_f_unsupported_2seq49l((void *)&t98, t95, GM_CONV(gm_cseahvg8v7p0vs, t96), t97);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t98);
                                goto gm_fdone;
                            }
                            {
                                int32_t t99 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l11)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l12)));
                                uint8_t t100 = (t99 < ((int32_t)0LL));
                                memset(&gm_l33, 0, sizeof gm_l33);
                                ((uint8_t *)&gm_l33)[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&gm_l33 + 16), t100);
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            void * t101 = gm_l0;
                            gm_tl874t2atnlh3 t102 = gm_l4;
                            gm_b16_8 t103;
                            GM_ST(void *, (uint8_t *)&t103, (void *)(gm_s9ofbo8c28rrv));
                            GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t104;
                            gm_f_unsupported_2seq49l((void *)&t104, t101, GM_CONV(gm_cseahvg8v7p0vs, t102), t103);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t104);
                            goto gm_fdone;
                        }
                        gm_l33 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb12:;
                    memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l33), 112);
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)3ULL));
                    if (!t106) {
                        goto gm_lb14;
                    }
                    void * t107 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l13 = t107;
                    {
                        {
                            uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t109 = (uint8_t)(t108 == ((uint8_t)3ULL));
                            if (!t109) {
                                goto gm_lb16;
                            }
                            void * t110 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                            gm_l14 = t110;
                            {
                                void * t111 = gm_l0;
                                gm_t88rcucg1b7uk t112 = gm_l3;
                                void * t113 = gm_l13;
                                uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)t113) + 8));
                                gm_f_field_tys_foan32f_sso7d0d((void *)&gm_l37, (void *)NULL, cx, NULL, t111, t112, t114);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t115 = (uint8_t)((((uint8_t *)&gm_l37))[16] != 0);
                            if (t115) {
                                gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l37));
                                gm_l15 = t116;
                            } else {
                                void * t117 = gm_l0;
                                gm_tl874t2atnlh3 t118 = gm_l4;
                                gm_b16_8 t119;
                                GM_ST(void *, (uint8_t *)&t119, (void *)(gm_s9ofbo8c28rrv));
                                GM_ST(uintptr_t, (uint8_t *)&t119 + 8, (uintptr_t)(15));
                                gm_t39uai1ajk3qv t120;
                                gm_f_unsupported_2seq49l((void *)&t120, t117, GM_CONV(gm_cseahvg8v7p0vs, t118), t119);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t120);
                                goto gm_fdone;
                            }
                            gm_l17 = ((uint64_t)0ULL);
                            void * t121 = gm_l13;
                            uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)t121) + 8));
                            void * t123 = gm_l14;
                            uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)t123) + 8));
                            uint64_t t125 = (t122 < t124 ? t122 : t124);
                            gm_l16 = t125;
                            {
                                {
                                    uint64_t t126 = gm_l17;
                                    uint64_t t127 = gm_l16;
                                    uint8_t t128 = (t126 < t127);
                                    if (!t128) {
                                        goto gm_lb33;
                                    }
                                    uint64_t t129 = (uint64_t)((uint64_t)t127 - (uint64_t)((uint64_t)1ULL));
                                    uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t131 = (t129 < t130);
                                    if (!t131) {
                                        goto gm_lb33;
                                    }
                                    for (;;) {
                                        uint64_t t132 = gm_l17;
                                        uint64_t t133 = gm_l16;
                                        uint8_t t134 = (t132 < t133);
                                        if (!t134) {
                                            goto gm_lb17;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t135 = gm_l17;
                                                    gm_l18 = t135;
                                                    {
                                                        void * t136 = gm_l0;
                                                        void * t137 = gm_l13;
                                                        void * t138 = GM_LD(void *, ((uint8_t *)t137));
                                                        uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)t137) + 8));
                                                        uint64_t t140 = gm_l18;
                                                        if ((uintptr_t)t140 >= (uintptr_t)(t139)) gm_trap_index((uintptr_t)t140, t139, gm_src08qu1nakvept, 312, 36);
                                                        void * t141 = gm_l14;
                                                        void * t142 = GM_LD(void *, ((uint8_t *)t141));
                                                        uint64_t t143 = GM_LD(uint64_t, (((uint8_t *)t141) + 8));
                                                        uint64_t t144 = gm_l18;
                                                        if ((uintptr_t)t144 >= (uintptr_t)(t143)) gm_trap_index((uintptr_t)t144, t143, gm_src08qu1nakvept, 312, 48);
                                                        void * t145 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                        uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                        uint64_t t147 = gm_l18;
                                                        gm_t88rcucg1b7uk t148 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t145) + (uintptr_t)t147 * 4));
                                                        gm_tl874t2atnlh3 t149 = gm_l4;
                                                        gm_t6evimt84lndq t150 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t138) + (uintptr_t)t140 * 48));
                                                        gm_t6evimt84lndq t151 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t142) + (uintptr_t)t144 * 48));
                                                        gm_f_equal_hinsj77_sso7d0d((void *)&gm_l38, (void *)NULL, cx, NULL, t136, &t150, &t151, t148, t149);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t152 = (uint8_t)!((((uint8_t *)&gm_l38))[0] != 0);
                                                    if (t152) {
                                                    } else {
                                                        gm_t39uai1ajk3qv t153 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l38) + 16));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                                        ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t153);
                                                        goto gm_fdone;
                                                    }
                                                    uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 16));
                                                    uint8_t t155 = (uint8_t)!t154;
                                                    if (t155) {
                                                        void * t156 = gm_l0;
                                                        void * t157 = gm_l13;
                                                        void * t158 = GM_LD(void *, ((uint8_t *)t157));
                                                        uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)t157) + 8));
                                                        uint64_t t160 = gm_l18;
                                                        if ((uintptr_t)t160 >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)t160, t159, gm_src08qu1nakvept, 312, 92);
                                                        void * t161 = gm_l14;
                                                        void * t162 = GM_LD(void *, ((uint8_t *)t161));
                                                        uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)t161) + 8));
                                                        uint64_t t164 = gm_l18;
                                                        if ((uintptr_t)t164 >= (uintptr_t)(t163)) gm_trap_index((uintptr_t)t164, t163, gm_src08qu1nakvept, 312, 104);
                                                        void * t165 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                        uint64_t t167 = gm_l18;
                                                        gm_t88rcucg1b7uk t168 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t165) + (uintptr_t)t167 * 4));
                                                        gm_tl874t2atnlh3 t169 = gm_l4;
                                                        gm_t6evimt84lndq t170 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t158) + (uintptr_t)t160 * 48));
                                                        gm_t6evimt84lndq t171 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t162) + (uintptr_t)t164 * 48));
                                                        gm_f_less_d82rkss_sso7d0d((void *)&(*(gm_tsg40glpvq01o *)gm_out), (void *)NULL, cx, NULL, t156, &t170, &t171, t168, t169);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_fdone;
                                                    }
                                                    goto gm_lb35;
                                                }
gm_lb36:;
                                                gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 311, 13);
                                            }
gm_lb35:;
                                        }
gm_lb34:;
                                        uint64_t t172 = gm_l17;
                                        uint64_t t173 = (uint64_t)((uint64_t)t172 + (uint64_t)((uint64_t)1ULL));
                                        gm_l17 = t173;
                                    }
                                }
gm_lb33:;
                                for (;;) {
                                    uint64_t t174 = gm_l17;
                                    uint64_t t175 = gm_l16;
                                    uint8_t t176 = (t174 < t175);
                                    if (!t176) {
                                        goto gm_lb17;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t177 = gm_l17;
                                                gm_l18 = t177;
                                                {
                                                    void * t178 = gm_l0;
                                                    void * t179 = gm_l13;
                                                    void * t180 = GM_LD(void *, ((uint8_t *)t179));
                                                    uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)t179) + 8));
                                                    uint64_t t182 = gm_l18;
                                                    if ((uintptr_t)t182 >= (uintptr_t)(t181)) gm_trap_index((uintptr_t)t182, t181, gm_src08qu1nakvept, 312, 36);
                                                    void * t183 = gm_l14;
                                                    void * t184 = GM_LD(void *, ((uint8_t *)t183));
                                                    uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)t183) + 8));
                                                    uint64_t t186 = gm_l18;
                                                    if ((uintptr_t)t186 >= (uintptr_t)(t185)) gm_trap_index((uintptr_t)t186, t185, gm_src08qu1nakvept, 312, 48);
                                                    void * t187 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t189 = gm_l18;
                                                    if ((uintptr_t)t189 >= (uintptr_t)(t188)) gm_trap_index((uintptr_t)t189, t188, gm_src08qu1nakvept, 312, 60);
                                                    gm_t88rcucg1b7uk t190 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t187) + (uintptr_t)t189 * 4));
                                                    gm_tl874t2atnlh3 t191 = gm_l4;
                                                    gm_t6evimt84lndq t192 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t180) + (uintptr_t)t182 * 48));
                                                    gm_t6evimt84lndq t193 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t184) + (uintptr_t)t186 * 48));
                                                    gm_f_equal_hinsj77_sso7d0d((void *)&gm_l38, (void *)NULL, cx, NULL, t178, &t192, &t193, t190, t191);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                uint8_t t194 = (uint8_t)!((((uint8_t *)&gm_l38))[0] != 0);
                                                if (t194) {
                                                } else {
                                                    gm_t39uai1ajk3qv t195 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l38) + 16));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t195);
                                                    goto gm_fdone;
                                                }
                                                uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 16));
                                                uint8_t t197 = (uint8_t)!t196;
                                                if (t197) {
                                                    void * t198 = gm_l0;
                                                    void * t199 = gm_l13;
                                                    void * t200 = GM_LD(void *, ((uint8_t *)t199));
                                                    uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)t199) + 8));
                                                    uint64_t t202 = gm_l18;
                                                    if ((uintptr_t)t202 >= (uintptr_t)(t201)) gm_trap_index((uintptr_t)t202, t201, gm_src08qu1nakvept, 312, 92);
                                                    void * t203 = gm_l14;
                                                    void * t204 = GM_LD(void *, ((uint8_t *)t203));
                                                    uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)t203) + 8));
                                                    uint64_t t206 = gm_l18;
                                                    if ((uintptr_t)t206 >= (uintptr_t)(t205)) gm_trap_index((uintptr_t)t206, t205, gm_src08qu1nakvept, 312, 104);
                                                    void * t207 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t209 = gm_l18;
                                                    if ((uintptr_t)t209 >= (uintptr_t)(t208)) gm_trap_index((uintptr_t)t209, t208, gm_src08qu1nakvept, 312, 116);
                                                    gm_t88rcucg1b7uk t210 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t207) + (uintptr_t)t209 * 4));
                                                    gm_tl874t2atnlh3 t211 = gm_l4;
                                                    gm_t6evimt84lndq t212 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t200) + (uintptr_t)t202 * 48));
                                                    gm_t6evimt84lndq t213 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t204) + (uintptr_t)t206 * 48));
                                                    gm_f_less_d82rkss_sso7d0d((void *)&(*(gm_tsg40glpvq01o *)gm_out), (void *)NULL, cx, NULL, t198, &t212, &t213, t210, t211);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb20;
                                            }
gm_lb21:;
                                            gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 311, 13);
                                        }
gm_lb20:;
                                    }
gm_lb19:;
                                    uint64_t t214 = gm_l17;
                                    uint64_t t215 = (uint64_t)((uint64_t)t214 + (uint64_t)((uint64_t)1ULL));
                                    gm_l17 = t215;
                                }
                            }
gm_lb17:;
                            {
                                void * t216 = gm_l13;
                                uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)t216) + 8));
                                void * t218 = gm_l14;
                                uint64_t t219 = GM_LD(uint64_t, (((uint8_t *)t218) + 8));
                                uint8_t t220 = (t217 < t219);
                                memset(&gm_l36, 0, sizeof gm_l36);
                                ((uint8_t *)&gm_l36)[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&gm_l36 + 16), t220);
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                        {
                            void * t221 = gm_l0;
                            gm_tl874t2atnlh3 t222 = gm_l4;
                            gm_b16_8 t223;
                            GM_ST(void *, (uint8_t *)&t223, (void *)(gm_s9ofbo8c28rrv));
                            GM_ST(uintptr_t, (uint8_t *)&t223 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t224;
                            gm_f_unsupported_2seq49l((void *)&t224, t221, GM_CONV(gm_cseahvg8v7p0vs, t222), t223);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t224);
                            goto gm_fdone;
                        }
                        gm_l36 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb15:;
                    memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l36), 112);
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t225 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t226 = (uint8_t)(t225 == ((uint8_t)5ULL));
                    if (!t226) {
                        goto gm_lb22;
                    }
                    {
                        memmove(((uint8_t *)&gm_l19), (((uint8_t *)&F.l1) + 16), 32);
                    }
                    {
                        {
                            uint8_t t227 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t228 = (uint8_t)(t227 == ((uint8_t)5ULL));
                            if (!t228) {
                                goto gm_lb24;
                            }
                            {
                                memmove(((uint8_t *)&gm_l20), (((uint8_t *)&F.l2) + 16), 32);
                            }
                            {
                                {
                                    {
                                        void * t229 = gm_l5;
                                        gm_t88rcucg1b7uk t230 = gm_l3;
                                        gm_f_kind_jcnt4hm((void *)&gm_l41, t229, GM_CONV(gm_csguankko4lmhd, t230));
                                    }
                                    uint8_t t231 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                                    uint8_t t232 = (uint8_t)(t231 == ((uint8_t)10ULL));
                                    if (!t232) {
                                        goto gm_lb26;
                                    }
                                    gm_t88rcucg1b7uk t233 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l41) + 8) + 4));
                                    gm_l21 = t233;
                                    gm_l23 = ((uint64_t)0ULL);
                                    uint64_t t234 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 24));
                                    uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 24));
                                    uint64_t t236 = (t234 < t235 ? t234 : t235);
                                    gm_l22 = t236;
                                    {
                                        for (;;) {
                                            uint64_t t237 = gm_l23;
                                            uint64_t t238 = gm_l22;
                                            uint8_t t239 = (t237 < t238);
                                            if (!t239) {
                                                goto gm_lb27;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t240 = gm_l23;
                                                        gm_l24 = t240;
                                                        {
                                                            void * t241 = gm_l0;
                                                            uint64_t t242 = gm_l24;
                                                            gm_tkaapcii86udk t243;
                                                            gm_f_offset_nkn711s_sso7d0d((void *)&t243, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&gm_l19)), t242);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_f_load_nf7o5kl((void *)&F.l25, t241, &t243);
                                                        }
                                                        {
                                                            void * t244 = gm_l0;
                                                            uint64_t t245 = gm_l24;
                                                            gm_tkaapcii86udk t246;
                                                            gm_f_offset_nkn711s_sso7d0d((void *)&t246, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&gm_l20)), t245);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_f_load_nf7o5kl((void *)&F.l26, t244, &t246);
                                                        }
                                                        {
                                                            void * t247 = gm_l0;
                                                            gm_t88rcucg1b7uk t248 = gm_l21;
                                                            gm_tl874t2atnlh3 t249 = gm_l4;
                                                            gm_t6evimt84lndq t250 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l25));
                                                            gm_t6evimt84lndq t251 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l26));
                                                            gm_f_equal_hinsj77_sso7d0d((void *)&gm_l42, (void *)NULL, cx, NULL, t247, &t250, &t251, t248, t249);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t252 = (uint8_t)!((((uint8_t *)&gm_l42))[0] != 0);
                                                        if (t252) {
                                                        } else {
                                                            gm_t39uai1ajk3qv t253 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l42) + 16));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t253);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t254 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 16));
                                                        uint8_t t255 = (uint8_t)!t254;
                                                        if (t255) {
                                                            void * t256 = gm_l0;
                                                            gm_t88rcucg1b7uk t257 = gm_l21;
                                                            gm_tl874t2atnlh3 t258 = gm_l4;
                                                            gm_t6evimt84lndq t259 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l25));
                                                            gm_t6evimt84lndq t260 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l26));
                                                            gm_f_less_d82rkss_sso7d0d((void *)&(*(gm_tsg40glpvq01o *)gm_out), (void *)NULL, cx, NULL, t256, &t259, &t260, t257, t258);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb30;
                                                    }
gm_lb31:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 319, 13);
                                                }
gm_lb30:;
                                            }
gm_lb29:;
                                            uint64_t t261 = gm_l23;
                                            uint64_t t262 = (uint64_t)((uint64_t)t261 + (uint64_t)((uint64_t)1ULL));
                                            gm_l23 = t262;
                                        }
                                    }
gm_lb27:;
                                    {
                                        uint64_t t263 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 24));
                                        uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 24));
                                        uint8_t t265 = (t263 < t264);
                                        memset(&gm_l40, 0, sizeof gm_l40);
                                        ((uint8_t *)&gm_l40)[0] = 0;
                                        GM_ST(uint8_t, ((uint8_t *)&gm_l40 + 16), t265);
                                    }
                                    goto gm_lb25;
                                }
gm_lb26:;
                                {
                                    void * t266 = gm_l0;
                                    gm_tl874t2atnlh3 t267 = gm_l4;
                                    gm_b16_8 t268;
                                    GM_ST(void *, (uint8_t *)&t268, (void *)(gm_s9ofbo8c28rrv));
                                    GM_ST(uintptr_t, (uint8_t *)&t268 + 8, (uintptr_t)(15));
                                    gm_t39uai1ajk3qv t269;
                                    gm_f_unsupported_2seq49l((void *)&t269, t266, GM_CONV(gm_cseahvg8v7p0vs, t267), t268);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t269);
                                    goto gm_fdone;
                                }
                                gm_l40 = GM_ZERO(gm_tsg40glpvq01o);
                            }
gm_lb25:;
                            {
                                memmove(((uint8_t *)&gm_l39), ((uint8_t *)&gm_l40), 112);
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            void * t270 = gm_l0;
                            gm_tl874t2atnlh3 t271 = gm_l4;
                            gm_b16_8 t272;
                            GM_ST(void *, (uint8_t *)&t272, (void *)(gm_s9ofbo8c28rrv));
                            GM_ST(uintptr_t, (uint8_t *)&t272 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t273;
                            gm_f_unsupported_2seq49l((void *)&t273, t270, GM_CONV(gm_cseahvg8v7p0vs, t271), t272);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_tsg40glpvq01o *)gm_out) + 16), t273);
                            goto gm_fdone;
                        }
                        gm_l39 = GM_ZERO(gm_tsg40glpvq01o);
                    }
gm_lb23:;
                    {
                        memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l39), 112);
                    }
                    goto gm_lb1;
                }
gm_lb22:;
            }
            {
                {
                    {
                        void * t274 = gm_l0;
                        gm_tl874t2atnlh3 t275 = gm_l4;
                        gm_b16_8 t276;
                        GM_ST(void *, (uint8_t *)&t276, (void *)(gm_s8afn1h3asffl));
                        GM_ST(uintptr_t, (uint8_t *)&t276 + 8, (uintptr_t)(31));
                        gm_t39uai1ajk3qv t277;
                        gm_f_unsupported_2seq49l((void *)&t277, t274, GM_CONV(gm_cseahvg8v7p0vs, t275), t276);
                        GM_ST(uint8_t, (uint8_t *)&gm_l27 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l27 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l27 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l27 + 8, 0);
                        ((uint8_t *)&gm_l27)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l27 + 16), t277);
                    }
                    goto gm_lb1;
                }
gm_lb32:;
                gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 293, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l27), 112);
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
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_payload_ty_mu1ii1k(void * a0, gm_csguankko4lmhd a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_payload_ty_mu1ii1k F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* i */
    uint32_t gm_l3; /* id */
    gm_b16_8 gm_l4; /* variants */
    GM_STACK_CHECK_SHALLOW(&F, 301u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_l2 = a2;
    gm_tkn42u7na3t81 gm_l5;
    gm_tlehlk3mrhb8h gm_l6;
    gm_tkn42u7na3t81 gm_l7;
    {
        {
            void * t6 = gm_l0;
            void * t7 = GM_LD(void *, ((uint8_t *)t6));
            void * t8 = (void *)(((uint8_t *)t7) + 8);
            gm_t88rcucg1b7uk t9 = gm_l1;
            gm_f_kind_jcnt4hm((void *)&gm_l6, t8, GM_CONV(gm_csguankko4lmhd, t9));
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)17ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
            gm_l3 = t12;
            {
                {
                    void * t13 = gm_l0;
                    void * t14 = GM_LD(void *, ((uint8_t *)t13));
                    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 1200));
                    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 1200) + 8));
                    uint32_t t17 = gm_l3;
                    if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_src08qu1nakvept, 361, 27);
                    uint8_t t18 = GM_LD(uint8_t, (((((uint8_t *)t15) + (uintptr_t)t17 * 208) + 24) + 0));
                    uint8_t t19 = (uint8_t)(t18 == ((uint8_t)1ULL));
                    if (!t19) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t20 = GM_LD(gm_b16_8, ((((((uint8_t *)t15) + (uintptr_t)t17 * 208) + 24) + 8) + 8));
                    gm_l4 = t20;
                    uint32_t t21 = gm_l2;
                    uint64_t t22 = (uint64_t)t21;
                    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t24 = (t22 >= t23);
                    if (t24) {
                        gm_tkn42u7na3t81 t25;
                        memset(&t25, 0, sizeof t25);
                        F.ret = t25;
                        goto gm_fret;
                    }
                    void * t26 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint32_t t28 = gm_l2;
                    if ((uintptr_t)t28 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t28, t27, gm_src08qu1nakvept, 363, 5);
                    gm_tkn42u7na3t81 t29 = GM_LD(gm_tkn42u7na3t81, ((((uint8_t *)t26) + (uintptr_t)t28 * 72) + 16));
                    gm_l7 = t29;
                    goto gm_lb3;
                }
gm_lb4:;
                gm_tkn42u7na3t81 t30;
                memset(&t30, 0, sizeof t30);
                F.ret = t30;
                goto gm_fret;
                gm_l7 = GM_ZERO(gm_tkn42u7na3t81);
            }
gm_lb3:;
            gm_tkn42u7na3t81 t31 = gm_l7;
            gm_l5 = t31;
            goto gm_lb1;
        }
gm_lb2:;
        gm_tkn42u7na3t81 t32;
        memset(&t32, 0, sizeof t32);
        F.ret = t32;
        goto gm_fret;
        gm_l5 = GM_ZERO(gm_tkn42u7na3t81);
    }
gm_lb1:;
    gm_tkn42u7na3t81 t33 = gm_l5;
    F.ret = t33;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_same_place_1r7qrqk(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_same_place_1r7qrqk F;
    gm_tkaapcii86udk gm_l0; /* a */
    gm_tkaapcii86udk gm_l1; /* b */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 304u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l6;
    gm_t2lqu8jsj511d gm_l7;
    void * t7 = GM_LD(void *, ((uint8_t *)a0));
    void * t8 = GM_LD(void *, ((uint8_t *)a1));
    uint8_t t9 = (!(t7 == t8));
    if (t9) {
        gm_l6 = ((uint8_t)1);
    } else {
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
        uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
        uint8_t t12 = (!(t10 == t11));
        gm_l6 = t12;
    }
    uint8_t t13 = gm_l6;
    if (t13) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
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
                uint64_t t18 = gm_l3;
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t21 = gm_l3;
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t19) + (uintptr_t)t21 * 8));
                gm_t2lqu8jsj511d t23;
                GM_ST(uint64_t, ((uint8_t *)&t23 + 0), t18);
                GM_ST(uint64_t, ((uint8_t *)&t23 + 8), t22);
                gm_l7 = t23;
                {
                    {
                        uint64_t t24 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                        gm_l4 = t24;
                        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        gm_l5 = t25;
                        uint64_t t26 = gm_l5;
                        void * t27 = GM_LD(void *, (((uint8_t *)a1) + 8));
                        uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
                        uint64_t t29 = gm_l4;
                        if ((uintptr_t)t29 >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)t29, t28, gm_src08qu1nakvept, 333, 21);
                        uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t27) + (uintptr_t)t29 * 8));
                        uint8_t t31 = (!(t26 == t30));
                        if (t31) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 332, 5);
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
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_same_place_1r7qrqk_c(gm_tkaapcii86udk a0, gm_tkaapcii86udk a1) { return gm_f_same_place_1r7qrqk(&a0, &a1); }
inline __attribute__((aligned(4))) void gm_f_u8_elems_akjlvj2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_closure a3) {
    struct gm_fr_u8_elems_akjlvj2 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* et */
    uint64_t gm_l2; /* n */
    gm_closure gm_l3; /* elem */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    unsigned __int128 gm_l8; /* b */
    GM_STACK_CHECK(&F, 544u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t6evimt84lndq gm_l9;
    {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        void * t11 = (void *)(((uint8_t *)t10) + 8);
        gm_t88rcucg1b7uk t12 = gm_l1;
        gm_tlehlk3mrhb8h t13;
        gm_f_kind_jcnt4hm((void *)&t13, t11, GM_CONV(gm_csguankko4lmhd, t12));
        gm_tjcj4j2gbh6c8 t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0));
        GM_ST(uint16_t, ((uint8_t *)&t14 + 2), ((uint16_t)8ULL));
        uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&t13) + 0));
        uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
        if (t16) {
            gm_tjcj4j2gbh6c8 t17 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t13) + 8));
            t16 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t17), ((uint8_t *)&t14));
        }
        uint8_t t18 = (uint8_t)(t16);
        uint8_t t19 = (uint8_t)!t18;
        gm_tlehlk3mrhb8h t20;
        memset(&t20, 0, sizeof t20);
        GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t20 + 8), t14);
        if (t19) {
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t21;
        gm_f_list_uvfu1k1((void *)&t21, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t21;
    }
    gm_l6 = ((uint64_t)0ULL);
    uint64_t t22 = gm_l2;
    gm_l5 = t22;
    {
        for (;;) {
            uint64_t t23 = gm_l6;
            uint64_t t24 = gm_l5;
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t26 = gm_l6;
                        gm_l7 = t26;
                        {
                            {
                                gm_closure t27 = gm_l3;
                                uint64_t t28 = gm_l7;
                                gm_closure t29 = t27;
                                gm_node *ccx30 = t29.cx;
                                void * t31 = t29.code;
                                gm_t6evimt84lndq t32;
                                if (GM_PTR_TAGGED(t31)) {
                                    t32 = ((gm_t6evimt84lndq (*)(uint64_t))GM_PTR_UNTAG(t31))(t28);
                                } else {
                                    ((void (*)(void *, void *, gm_node *, gm_node *, uint64_t))t31)((void *)&t32, t29.env, ccx30, NULL, t28);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l9 = t32;
                                uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                                uint8_t t34 = (uint8_t)(t33 == ((uint8_t)0ULL));
                                if (!t34) {
                                    goto gm_lb7;
                                }
                                unsigned __int128 t35 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l9) + 16));
                                gm_l8 = t35;
                                void * t36 = (void *)((uint8_t *)&F.l4);
                                unsigned __int128 t37 = gm_l8;
                                uint8_t t38 = (uint8_t)t37;
                                gm_b0_1 t39 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t36, t38);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 34, 5);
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
    {
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t42);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
inline __attribute__((aligned(4))) void gm_f_u8_elems_akjlvj2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_closure a3) {
    struct gm_fr_u8_elems_akjlvj2 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* et */
    uint64_t gm_l2; /* n */
    gm_closure gm_l3; /* elem */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    unsigned __int128 gm_l8; /* b */
    GM_STACK_CHECK(&F, 544u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t6evimt84lndq gm_l9;
    {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        void * t11 = (void *)(((uint8_t *)t10) + 8);
        gm_t88rcucg1b7uk t12 = gm_l1;
        gm_tlehlk3mrhb8h t13;
        gm_f_kind_jcnt4hm((void *)&t13, t11, GM_CONV(gm_csguankko4lmhd, t12));
        gm_tjcj4j2gbh6c8 t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0));
        GM_ST(uint16_t, ((uint8_t *)&t14 + 2), ((uint16_t)8ULL));
        uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&t13) + 0));
        uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
        if (t16) {
            gm_tjcj4j2gbh6c8 t17 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t13) + 8));
            t16 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t17), ((uint8_t *)&t14));
        }
        uint8_t t18 = (uint8_t)(t16);
        uint8_t t19 = (uint8_t)!t18;
        gm_tlehlk3mrhb8h t20;
        memset(&t20, 0, sizeof t20);
        GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t20 + 8), t14);
        if (t19) {
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t21;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t21, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t21;
    }
    gm_l6 = ((uint64_t)0ULL);
    uint64_t t22 = gm_l2;
    gm_l5 = t22;
    {
        for (;;) {
            uint64_t t23 = gm_l6;
            uint64_t t24 = gm_l5;
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t26 = gm_l6;
                        gm_l7 = t26;
                        {
                            {
                                gm_closure t27 = gm_l3;
                                uint64_t t28 = gm_l7;
                                gm_closure t29 = t27;
                                gm_node *ccx30 = t29.cx;
                                void * t31 = t29.code;
                                gm_t6evimt84lndq t32;
                                if (GM_PTR_TAGGED(t31)) {
                                    t32 = ((gm_t6evimt84lndq (*)(uint64_t))GM_PTR_UNTAG(t31))(t28);
                                } else {
                                    ((void (*)(void *, void *, gm_node *, gm_node *, uint64_t))t31)((void *)&t32, t29.env, ccx30, NULL, t28);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l9 = t32;
                                uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                                uint8_t t34 = (uint8_t)(t33 == ((uint8_t)0ULL));
                                if (!t34) {
                                    goto gm_lb7;
                                }
                                unsigned __int128 t35 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l9) + 16));
                                gm_l8 = t35;
                                void * t36 = (void *)((uint8_t *)&F.l4);
                                unsigned __int128 t37 = gm_l8;
                                uint8_t t38 = (uint8_t)t37;
                                gm_b0_1 t39 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t36, t38);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 34, 5);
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
    {
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t42);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
__attribute__((aligned(4))) void gm_f_value_of_bits_03s554h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_value_of_bits_03s554h F;
    void * gm_l0; /* m */
    unsigned __int128 gm_l1; /* raw */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* w */
    unsigned __int128 gm_l4; /* x */
    uint32_t gm_l5; /* id */
    gm_tcmkompbl09il gm_l7; /* bl */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    gm_tov4mtrfp5e7v gm_l12; /* f */
    unsigned __int128 gm_l13; /* x */
    gm_t88rcucg1b7uk gm_l14; /* tag_ty */
    gm_b16_8 gm_l15; /* variants */
    uint32_t gm_l16; /* w */
    unsigned __int128 gm_l17; /* x */
    unsigned __int128 gm_l18; /* tag_bits */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* i */
    GM_STACK_CHECK(&F, 2280u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l23;
    gm_t57euh612ligr gm_l24;
    gm_tji1ull97ruec gm_l25;
    gm_t6evimt84lndq gm_l26;
    gm_tjoi8o798ne9k gm_l27;
    gm_tr07c0cocqm1g gm_l28;
    {
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, ((uint8_t *)t22));
        void * t24 = (void *)(((uint8_t *)t23) + 8);
        gm_t88rcucg1b7uk t25 = gm_l2;
        gm_tlehlk3mrhb8h t26;
        gm_f_kind_jcnt4hm((void *)&t26, t24, GM_CONV(gm_csguankko4lmhd, t25));
        uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&t26) + 0));
        uint8_t t28 = (uint8_t)((t27 == ((uint8_t)4ULL)));
        gm_tlehlk3mrhb8h t29;
        memset(&t29, 0, sizeof t29);
        GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)4ULL));
        if (t28) {
            unsigned __int128 t30 = gm_l1;
            unsigned __int128 t31 = (unsigned __int128)(t30 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
            uint8_t t32 = ((t31 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
            gm_t6evimt84lndq t33;
            memset(&t33, 0, sizeof t33);
            GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)2ULL));
            GM_ST(uint8_t, ((uint8_t *)&t33 + 16), t32);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 49, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 50, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 52, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 56, 0);
            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out)), t33);
            ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out))[48] = 1;
            goto gm_fdone;
        }
        void * t34 = gm_l0;
        void * t35 = GM_LD(void *, ((uint8_t *)t34));
        void * t36 = (void *)(((uint8_t *)t35) + 8);
        gm_t88rcucg1b7uk t37 = gm_l2;
        uint8_t t38 = gm_f_is_integer_8d4f9ek(t36, GM_CONV(gm_csguankko4lmhd, t37));
        if (t38) {
            void * t39 = gm_l0;
            void * t40 = GM_LD(void *, ((uint8_t *)t39));
            gm_t88rcucg1b7uk t41 = gm_l2;
            uint32_t t42 = gm_f_field_bits_2ktfm1k((void *)NULL, cx, NULL, t40, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t42;
            unsigned __int128 t43 = gm_l1;
            uint32_t t44 = gm_l3;
            unsigned __int128 t45 = gm_f_mask_gbhl4hp(t44);
            unsigned __int128 t46 = (unsigned __int128)(t43 & t45);
            gm_l4 = t46;
            {
                {
                    void * t47 = gm_l0;
                    void * t48 = GM_LD(void *, ((uint8_t *)t47));
                    void * t49 = (void *)(((uint8_t *)t48) + 8);
                    gm_t88rcucg1b7uk t50 = gm_l2;
                    uint8_t t51 = gm_f_is_signed_integer_s66djm7(t49, GM_CONV(gm_csguankko4lmhd, t50));
                    if (!t51) {
                        goto gm_lb2;
                    }
                    uint32_t t52 = gm_l3;
                    uint8_t t53 = (t52 > ((uint32_t)0ULL));
                    if (!t53) {
                        goto gm_lb2;
                    }
                    uint32_t t54 = gm_l3;
                    uint8_t t55 = (t54 < ((uint32_t)128ULL));
                    if (!t55) {
                        goto gm_lb2;
                    }
                    unsigned __int128 t56 = gm_l4;
                    uint32_t t57 = gm_l3;
                    uint32_t x60 = t57;
                    uint32_t r58 = (uint32_t)(x60 - ((uint32_t)1ULL)); bool o59 = r58 > x60;
                    if (o59) gm_trap("integer overflow in `-`", gm_src08qu1nakvept, 72, 78);
                    uint32_t t61 = r58;
                    unsigned __int128 t62 = (unsigned __int128)t61;
                    unsigned __int128 n63 = (unsigned __int128)t62;
                    if (n63 >= 128) gm_trap_shift((uint64_t)n63, "u128", gm_src08qu1nakvept, 72, 68);
                    unsigned __int128 t64 = (unsigned __int128)(t56 >> (int)n63);
                    unsigned __int128 t65 = (unsigned __int128)(t64 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
                    uint8_t t66 = ((t65 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
                    if (!t66) {
                        goto gm_lb2;
                    }
                    unsigned __int128 t67 = gm_l4;
                    uint32_t t68 = gm_l3;
                    unsigned __int128 t69 = gm_f_mask_gbhl4hp(t68);
                    unsigned __int128 t70 = (unsigned __int128)~t69;
                    unsigned __int128 t71 = (unsigned __int128)(t67 | t70);
                    gm_l4 = t71;
                    goto gm_lb1;
                }
gm_lb2:;
            }
gm_lb1:;
            {
                void * t72 = gm_l0;
                unsigned __int128 t73 = gm_l4;
                gm_t88rcucg1b7uk t74 = gm_l2;
                unsigned __int128 t75 = gm_f_wrap_bt8r149(t72, t73, GM_CONV(gm_csguankko4lmhd, t74));
                gm_t6evimt84lndq t76;
                GM_ST(uint8_t, (uint8_t *)&t76 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t76 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t76 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t76 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t76 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t76 + 40, 0);
                GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)0ULL));
                GM_ST(unsigned __int128, ((uint8_t *)&t76 + 16), t75);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 52, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 56, 0);
                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out)), t76);
                ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out))[48] = 1;
                goto gm_fdone;
            }
        }
    }
    {
        {
            {
                void * t77 = gm_l0;
                void * t78 = GM_LD(void *, ((uint8_t *)t77));
                void * t79 = (void *)(((uint8_t *)t78) + 8);
                gm_t88rcucg1b7uk t80 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l23, t79, GM_CONV(gm_csguankko4lmhd, t80));
                uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                uint8_t t82 = (uint8_t)(t81 == ((uint8_t)17ULL));
                if (!t82) {
                    goto gm_lb4;
                }
                uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)&gm_l23) + 8));
                gm_l5 = t83;
                void * t84 = gm_l0;
                void * t85 = GM_LD(void *, ((uint8_t *)t84));
                void * t86 = GM_LD(void *, (((uint8_t *)t85) + 1200));
                uint64_t t87 = GM_LD(uint64_t, ((((uint8_t *)t85) + 1200) + 8));
                uint32_t t88 = gm_l5;
                if ((uintptr_t)t88 >= (uintptr_t)(t87)) gm_trap_index((uintptr_t)t88, t87, gm_src08qu1nakvept, 76, 15);
                {
                    {
                        uint8_t t89 = GM_LD(uint8_t, (((((uint8_t *)t86) + (uintptr_t)t88 * 208) + 24) + 0));
                        uint8_t t90 = (uint8_t)(t89 == ((uint8_t)0ULL));
                        if (!t90) {
                            goto gm_lb6;
                        }
                        {
                            memmove(((uint8_t *)&F.l6), (((((uint8_t *)t86) + (uintptr_t)t88 * 208) + 24) + 8), 48);
                        }
                        {
                            void * t91 = gm_l0;
                            void * t92 = GM_LD(void *, ((uint8_t *)t91));
                            gm_t88rcucg1b7uk t93 = gm_l2;
                            gm_f_bits_layout_u6kkccp((void *)&gm_l24, (void *)NULL, cx, NULL, t92, t93);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t94 = (uint8_t)((((uint8_t *)&gm_l24))[24] != 0);
                        if (t94) {
                            memmove(((uint8_t *)&gm_l7), ((uint8_t *)&gm_l24), 24);
                        } else {
                            memset(&(*(gm_tjoi8o798ne9k *)gm_out), 0, sizeof (*(gm_tjoi8o798ne9k *)gm_out));
                            goto gm_fdone;
                        }
                        {
                            gm_trqfvmjtt4sij t95;
                            gm_f_list_0202sdh_2((void *)&t95, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l8 = t95;
                        }
                        gm_b16_8 t96 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
                        gm_l9 = t96;
                        gm_l10 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t97 = gm_l10;
                                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint8_t t99 = (t97 < t98);
                                if (!t99) {
                                    goto gm_lb7;
                                }
                                {
                                    uint64_t t100 = gm_l10;
                                    void * t101 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                    uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                    uint64_t t103 = gm_l10;
                                    gm_tov4mtrfp5e7v t104 = GM_LD(gm_tov4mtrfp5e7v, (((uint8_t *)t101) + (uintptr_t)t103 * 12));
                                    GM_ST(uint32_t, (uint8_t *)&gm_l25 + 20, 0);
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l25 + 0), t100);
                                    GM_ST(gm_tov4mtrfp5e7v, ((uint8_t *)&gm_l25 + 8), t104);
                                    {
                                        {
                                            uint64_t t105 = GM_LD(uint64_t, ((uint8_t *)&gm_l25));
                                            gm_l11 = t105;
                                            gm_tov4mtrfp5e7v t106 = GM_LD(gm_tov4mtrfp5e7v, (((uint8_t *)&gm_l25) + 8));
                                            gm_l12 = t106;
                                            void * t107 = GM_LD(void *, ((uint8_t *)&F.l6));
                                            uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                            uint64_t t109 = gm_l11;
                                            if ((uintptr_t)t109 >= (uintptr_t)(t108)) gm_trap_index((uintptr_t)t109, t108, gm_src08qu1nakvept, 81, 29);
                                            gm_b16_8 t110 = GM_LD(gm_b16_8, (((uint8_t *)t107) + (uintptr_t)t109 * 40));
                                            gm_b16_8 t111;
                                            GM_ST(void *, (uint8_t *)&t111, (void *)(gm_sfdbfrv46lihd));
                                            GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(1));
                                            uint8_t t112 = (gm_eq0iqiubfm7e(((uint8_t *)&t110), ((uint8_t *)&t111)));
                                            if (t112) {
                                                gm_l13 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                            } else {
                                                unsigned __int128 t113 = gm_l1;
                                                uint32_t t114 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                                                unsigned __int128 t115 = (unsigned __int128)t114;
                                                unsigned __int128 n116 = (unsigned __int128)t115;
                                                if (n116 >= 128) gm_trap_shift((uint64_t)n116, "u128", gm_src08qu1nakvept, 81, 72);
                                                unsigned __int128 t117 = (unsigned __int128)(t113 >> (int)n116);
                                                uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
                                                unsigned __int128 t119 = gm_f_mask_gbhl4hp(t118);
                                                unsigned __int128 t120 = (unsigned __int128)(t117 & t119);
                                                gm_l13 = t120;
                                            }
                                            {
                                                void * t121 = (void *)((uint8_t *)&F.l8);
                                                void * t122 = gm_l0;
                                                unsigned __int128 t123 = gm_l13;
                                                gm_t88rcucg1b7uk t124 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 8));
                                                gm_f_value_of_bits_03s554h((void *)&gm_l27, (void *)NULL, cx, NULL, t122, t123, t124);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t125 = (uint8_t)((((uint8_t *)&gm_l27))[48] != 0);
                                                if (t125) {
                                                    memmove(((uint8_t *)&gm_l26), ((uint8_t *)&gm_l27), 48);
                                                } else {
                                                    memset(&(*(gm_tjoi8o798ne9k *)gm_out), 0, sizeof (*(gm_tjoi8o798ne9k *)gm_out));
                                                    goto gm_fdone;
                                                }
                                                gm_b0_1 t126 = gm_f_push_0pgacsj_2((void *)NULL, cx, NULL, t121, &(*(gm_t6evimt84lndq *)((uint8_t *)&gm_l26)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb10;
                                        }
gm_lb11:;
                                        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 80, 17);
                                    }
gm_lb10:;
                                }
gm_lb9:;
                                uint64_t t127 = gm_l10;
                                uint64_t t128 = (uint64_t)((uint64_t)t127 + (uint64_t)((uint64_t)1ULL));
                                gm_l10 = t128;
                            }
                        }
gm_lb7:;
                        {
                            gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                            gm_tnpifv20irnph t130;
                            GM_ST(gm_b16_8, ((uint8_t *)&t130 + 0), t129);
                            void * t131 = gm_f_new_lcff781((void *)NULL, cx, NULL, t130, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kq7al2b46o7)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6evimt84lndq t132;
                            memset(&t132, 0, sizeof t132);
                            GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)3ULL));
                            GM_ST(void *, ((uint8_t *)&t132 + 16), t131);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 49, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 50, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 52, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 56, 0);
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out)), t132);
                            ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out))[48] = 1;
                            goto gm_fdone;
                        }
                    }
gm_lb6:;
                    {
                        uint8_t t133 = GM_LD(uint8_t, (((((uint8_t *)t86) + (uintptr_t)t88 * 208) + 24) + 0));
                        uint8_t t134 = (uint8_t)(t133 == ((uint8_t)1ULL));
                        if (!t134) {
                            goto gm_lb12;
                        }
                        gm_t88rcucg1b7uk t135 = GM_LD(gm_t88rcucg1b7uk, (((((uint8_t *)t86) + (uintptr_t)t88 * 208) + 24) + 8));
                        gm_l14 = t135;
                        gm_b16_8 t136 = GM_LD(gm_b16_8, ((((((uint8_t *)t86) + (uintptr_t)t88 * 208) + 24) + 8) + 8));
                        gm_l15 = t136;
                        void * t137 = gm_l0;
                        void * t138 = GM_LD(void *, ((uint8_t *)t137));
                        gm_t88rcucg1b7uk t139 = gm_l2;
                        uint32_t t140 = gm_f_field_bits_2ktfm1k((void *)NULL, cx, NULL, t138, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l16 = t140;
                        unsigned __int128 t141 = gm_l1;
                        uint32_t t142 = gm_l16;
                        unsigned __int128 t143 = gm_f_mask_gbhl4hp(t142);
                        unsigned __int128 t144 = (unsigned __int128)(t141 & t143);
                        gm_l17 = t144;
                        {
                            {
                                void * t145 = gm_l0;
                                void * t146 = GM_LD(void *, ((uint8_t *)t145));
                                void * t147 = (void *)(((uint8_t *)t146) + 8);
                                gm_t88rcucg1b7uk t148 = gm_l14;
                                uint8_t t149 = gm_f_is_signed_integer_s66djm7(t147, GM_CONV(gm_csguankko4lmhd, t148));
                                if (!t149) {
                                    goto gm_lb14;
                                }
                                uint32_t t150 = gm_l16;
                                uint8_t t151 = (t150 > ((uint32_t)0ULL));
                                if (!t151) {
                                    goto gm_lb14;
                                }
                                uint32_t t152 = gm_l16;
                                uint8_t t153 = (t152 < ((uint32_t)128ULL));
                                if (!t153) {
                                    goto gm_lb14;
                                }
                                unsigned __int128 t154 = gm_l17;
                                uint32_t t155 = gm_l16;
                                uint32_t x158 = t155;
                                uint32_t r156 = (uint32_t)(x158 - ((uint32_t)1ULL)); bool o157 = r156 > x158;
                                if (o157) gm_trap("integer overflow in `-`", gm_src08qu1nakvept, 89, 91);
                                uint32_t t159 = r156;
                                unsigned __int128 t160 = (unsigned __int128)t159;
                                unsigned __int128 n161 = (unsigned __int128)t160;
                                if (n161 >= 128) gm_trap_shift((uint64_t)n161, "u128", gm_src08qu1nakvept, 89, 81);
                                unsigned __int128 t162 = (unsigned __int128)(t154 >> (int)n161);
                                unsigned __int128 t163 = (unsigned __int128)(t162 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
                                uint8_t t164 = ((t163 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
                                if (!t164) {
                                    goto gm_lb14;
                                }
                                unsigned __int128 t165 = gm_l17;
                                uint32_t t166 = gm_l16;
                                unsigned __int128 t167 = gm_f_mask_gbhl4hp(t166);
                                unsigned __int128 t168 = (unsigned __int128)~t167;
                                unsigned __int128 t169 = (unsigned __int128)(t165 | t168);
                                gm_l17 = t169;
                                goto gm_lb13;
                            }
gm_lb14:;
                        }
gm_lb13:;
                        void * t170 = gm_l0;
                        unsigned __int128 t171 = gm_l17;
                        gm_t88rcucg1b7uk t172 = gm_l14;
                        unsigned __int128 t173 = gm_f_wrap_bt8r149(t170, t171, GM_CONV(gm_csguankko4lmhd, t172));
                        gm_l18 = t173;
                        gm_b16_8 t174 = gm_l15;
                        gm_b16_8 t175 = GM_LD(gm_b16_8, ((uint8_t *)&t174));
                        gm_l19 = t175;
                        gm_l20 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t176 = gm_l20;
                                uint64_t t177 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                uint8_t t178 = (t176 < t177);
                                if (!t178) {
                                    goto gm_lb15;
                                }
                                {
                                    {
                                        uint64_t t179 = gm_l20;
                                        void * t180 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                        uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                        uint64_t t182 = gm_l20;
                                        gm_tn8h8p6g79tcs t183 = GM_LD(gm_tn8h8p6g79tcs, (((uint8_t *)t180) + (uintptr_t)t182 * 72));
                                        GM_ST(uint64_t, ((uint8_t *)&gm_l28 + 0), t179);
                                        GM_ST(gm_tn8h8p6g79tcs, ((uint8_t *)&gm_l28 + 8), t183);
                                    }
                                    {
                                        {
                                            uint64_t t184 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                                            gm_l21 = t184;
                                            {
                                                memmove(((uint8_t *)&F.l22), (((uint8_t *)&gm_l28) + 8), 72);
                                            }
                                            {
                                                void * t185 = gm_l0;
                                                unsigned __int128 t186 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l22) + 24)));
                                                gm_t88rcucg1b7uk t187 = gm_l14;
                                                unsigned __int128 t188 = gm_f_wrap_bt8r149(t185, t186, GM_CONV(gm_csguankko4lmhd, t187));
                                                unsigned __int128 t189 = gm_l18;
                                                uint8_t t190 = ((t188 == t189));
                                                if (t190) {
                                                    uint64_t t191 = gm_l21;
                                                    if (!((uint64_t)(t191) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src08qu1nakvept, 92, 92);
                                                    uint32_t t192 = (uint32_t)t191;
                                                    gm_ttggq7ng4kp3p t193;
                                                    GM_ST(uint32_t, (uint8_t *)&t193 + 4, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&t193 + 0), t192);
                                                    GM_ST(void *, ((uint8_t *)&t193 + 8), ((void *)0));
                                                    gm_t6evimt84lndq t194;
                                                    GM_ST(uint8_t, (uint8_t *)&t194 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t194 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t194 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t194 + 8, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t194 + 32, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t194 + 40, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t194 + 0), ((uint8_t)10ULL));
                                                    GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t194 + 16), t193);
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 49, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 50, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 52, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 56, 0);
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out)), t194);
                                                    ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out))[48] = 1;
                                                    goto gm_fdone;
                                                }
                                            }
                                            goto gm_lb18;
                                        }
gm_lb19:;
                                        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 91, 17);
                                    }
gm_lb18:;
                                }
gm_lb17:;
                                uint64_t t195 = gm_l20;
                                uint64_t t196 = (uint64_t)((uint64_t)t195 + (uint64_t)((uint64_t)1ULL));
                                gm_l20 = t196;
                            }
                        }
gm_lb15:;
                        memset(&(*(gm_tjoi8o798ne9k *)gm_out), 0, sizeof (*(gm_tjoi8o798ne9k *)gm_out));
                        goto gm_fdone;
                    }
gm_lb12:;
                    {
                        goto gm_lb5;
                    }
gm_lb20:;
                    gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 76, 9);
                }
gm_lb5:;
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        memset(&(*(gm_tjoi8o798ne9k *)gm_out), 0, sizeof (*(gm_tjoi8o798ne9k *)gm_out));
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
__attribute__((aligned(4))) void gm_f_value_of_bits_03s554h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_value_of_bits_03s554h F;
    void * gm_l0; /* m */
    unsigned __int128 gm_l1; /* raw */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* w */
    unsigned __int128 gm_l4; /* x */
    uint32_t gm_l5; /* id */
    gm_tcmkompbl09il gm_l7; /* bl */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    gm_tov4mtrfp5e7v gm_l12; /* f */
    unsigned __int128 gm_l13; /* x */
    gm_t88rcucg1b7uk gm_l14; /* tag_ty */
    gm_b16_8 gm_l15; /* variants */
    uint32_t gm_l16; /* w */
    unsigned __int128 gm_l17; /* x */
    unsigned __int128 gm_l18; /* tag_bits */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* i */
    GM_STACK_CHECK(&F, 2280u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l23;
    gm_t57euh612ligr gm_l24;
    gm_tji1ull97ruec gm_l25;
    gm_t6evimt84lndq gm_l26;
    gm_tjoi8o798ne9k gm_l27;
    gm_tr07c0cocqm1g gm_l28;
    {
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, ((uint8_t *)t22));
        void * t24 = (void *)(((uint8_t *)t23) + 8);
        gm_t88rcucg1b7uk t25 = gm_l2;
        gm_tlehlk3mrhb8h t26;
        gm_f_kind_jcnt4hm((void *)&t26, t24, GM_CONV(gm_csguankko4lmhd, t25));
        uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&t26) + 0));
        uint8_t t28 = (uint8_t)((t27 == ((uint8_t)4ULL)));
        gm_tlehlk3mrhb8h t29;
        memset(&t29, 0, sizeof t29);
        GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)4ULL));
        if (t28) {
            unsigned __int128 t30 = gm_l1;
            unsigned __int128 t31 = (unsigned __int128)(t30 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
            uint8_t t32 = ((t31 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
            gm_t6evimt84lndq t33;
            memset(&t33, 0, sizeof t33);
            GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)2ULL));
            GM_ST(uint8_t, ((uint8_t *)&t33 + 16), t32);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 49, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 50, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 52, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 56, 0);
            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out)), t33);
            ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out))[48] = 1;
            goto gm_fdone;
        }
        void * t34 = gm_l0;
        void * t35 = GM_LD(void *, ((uint8_t *)t34));
        void * t36 = (void *)(((uint8_t *)t35) + 8);
        gm_t88rcucg1b7uk t37 = gm_l2;
        uint8_t t38 = gm_f_is_integer_8d4f9ek(t36, GM_CONV(gm_csguankko4lmhd, t37));
        if (t38) {
            void * t39 = gm_l0;
            void * t40 = GM_LD(void *, ((uint8_t *)t39));
            gm_t88rcucg1b7uk t41 = gm_l2;
            uint32_t t42 = gm_f_field_bits_2ktfm1k_sso7d0d((void *)NULL, cx, NULL, t40, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t42;
            unsigned __int128 t43 = gm_l1;
            uint32_t t44 = gm_l3;
            unsigned __int128 t45 = gm_f_mask_gbhl4hp(t44);
            unsigned __int128 t46 = (unsigned __int128)(t43 & t45);
            gm_l4 = t46;
            {
                {
                    void * t47 = gm_l0;
                    void * t48 = GM_LD(void *, ((uint8_t *)t47));
                    void * t49 = (void *)(((uint8_t *)t48) + 8);
                    gm_t88rcucg1b7uk t50 = gm_l2;
                    uint8_t t51 = gm_f_is_signed_integer_s66djm7(t49, GM_CONV(gm_csguankko4lmhd, t50));
                    if (!t51) {
                        goto gm_lb2;
                    }
                    uint32_t t52 = gm_l3;
                    uint8_t t53 = (t52 > ((uint32_t)0ULL));
                    if (!t53) {
                        goto gm_lb2;
                    }
                    uint32_t t54 = gm_l3;
                    uint8_t t55 = (t54 < ((uint32_t)128ULL));
                    if (!t55) {
                        goto gm_lb2;
                    }
                    unsigned __int128 t56 = gm_l4;
                    uint32_t t57 = gm_l3;
                    uint32_t x60 = t57;
                    uint32_t r58 = (uint32_t)(x60 - ((uint32_t)1ULL)); bool o59 = r58 > x60;
                    if (o59) gm_trap("integer overflow in `-`", gm_src08qu1nakvept, 72, 78);
                    uint32_t t61 = r58;
                    unsigned __int128 t62 = (unsigned __int128)t61;
                    unsigned __int128 n63 = (unsigned __int128)t62;
                    if (n63 >= 128) gm_trap_shift((uint64_t)n63, "u128", gm_src08qu1nakvept, 72, 68);
                    unsigned __int128 t64 = (unsigned __int128)(t56 >> (int)n63);
                    unsigned __int128 t65 = (unsigned __int128)(t64 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
                    uint8_t t66 = ((t65 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
                    if (!t66) {
                        goto gm_lb2;
                    }
                    unsigned __int128 t67 = gm_l4;
                    uint32_t t68 = gm_l3;
                    unsigned __int128 t69 = gm_f_mask_gbhl4hp(t68);
                    unsigned __int128 t70 = (unsigned __int128)~t69;
                    unsigned __int128 t71 = (unsigned __int128)(t67 | t70);
                    gm_l4 = t71;
                    goto gm_lb1;
                }
gm_lb2:;
            }
gm_lb1:;
            {
                void * t72 = gm_l0;
                unsigned __int128 t73 = gm_l4;
                gm_t88rcucg1b7uk t74 = gm_l2;
                unsigned __int128 t75 = gm_f_wrap_bt8r149(t72, t73, GM_CONV(gm_csguankko4lmhd, t74));
                gm_t6evimt84lndq t76;
                GM_ST(uint8_t, (uint8_t *)&t76 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t76 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t76 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t76 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t76 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t76 + 40, 0);
                GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)0ULL));
                GM_ST(unsigned __int128, ((uint8_t *)&t76 + 16), t75);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 52, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 56, 0);
                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out)), t76);
                ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out))[48] = 1;
                goto gm_fdone;
            }
        }
    }
    {
        {
            {
                void * t77 = gm_l0;
                void * t78 = GM_LD(void *, ((uint8_t *)t77));
                void * t79 = (void *)(((uint8_t *)t78) + 8);
                gm_t88rcucg1b7uk t80 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l23, t79, GM_CONV(gm_csguankko4lmhd, t80));
                uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                uint8_t t82 = (uint8_t)(t81 == ((uint8_t)17ULL));
                if (!t82) {
                    goto gm_lb4;
                }
                uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)&gm_l23) + 8));
                gm_l5 = t83;
                void * t84 = gm_l0;
                void * t85 = GM_LD(void *, ((uint8_t *)t84));
                void * t86 = GM_LD(void *, (((uint8_t *)t85) + 1200));
                uint64_t t87 = GM_LD(uint64_t, ((((uint8_t *)t85) + 1200) + 8));
                uint32_t t88 = gm_l5;
                if ((uintptr_t)t88 >= (uintptr_t)(t87)) gm_trap_index((uintptr_t)t88, t87, gm_src08qu1nakvept, 76, 15);
                {
                    {
                        uint8_t t89 = GM_LD(uint8_t, (((((uint8_t *)t86) + (uintptr_t)t88 * 208) + 24) + 0));
                        uint8_t t90 = (uint8_t)(t89 == ((uint8_t)0ULL));
                        if (!t90) {
                            goto gm_lb6;
                        }
                        {
                            memmove(((uint8_t *)&F.l6), (((((uint8_t *)t86) + (uintptr_t)t88 * 208) + 24) + 8), 48);
                        }
                        {
                            void * t91 = gm_l0;
                            void * t92 = GM_LD(void *, ((uint8_t *)t91));
                            gm_t88rcucg1b7uk t93 = gm_l2;
                            gm_f_bits_layout_u6kkccp_sso7d0d((void *)&gm_l24, (void *)NULL, cx, NULL, t92, t93);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t94 = (uint8_t)((((uint8_t *)&gm_l24))[24] != 0);
                        if (t94) {
                            memmove(((uint8_t *)&gm_l7), ((uint8_t *)&gm_l24), 24);
                        } else {
                            memset(&(*(gm_tjoi8o798ne9k *)gm_out), 0, sizeof (*(gm_tjoi8o798ne9k *)gm_out));
                            goto gm_fdone;
                        }
                        {
                            gm_trqfvmjtt4sij t95;
                            gm_f_list_0202sdh_2_sso7d0d((void *)&t95, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l8 = t95;
                        }
                        gm_b16_8 t96 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
                        gm_l9 = t96;
                        gm_l10 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t97 = gm_l10;
                                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint8_t t99 = (t97 < t98);
                                if (!t99) {
                                    goto gm_lb7;
                                }
                                {
                                    uint64_t t100 = gm_l10;
                                    void * t101 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                    uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                    uint64_t t103 = gm_l10;
                                    gm_tov4mtrfp5e7v t104 = GM_LD(gm_tov4mtrfp5e7v, (((uint8_t *)t101) + (uintptr_t)t103 * 12));
                                    GM_ST(uint32_t, (uint8_t *)&gm_l25 + 20, 0);
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l25 + 0), t100);
                                    GM_ST(gm_tov4mtrfp5e7v, ((uint8_t *)&gm_l25 + 8), t104);
                                    {
                                        {
                                            uint64_t t105 = GM_LD(uint64_t, ((uint8_t *)&gm_l25));
                                            gm_l11 = t105;
                                            gm_tov4mtrfp5e7v t106 = GM_LD(gm_tov4mtrfp5e7v, (((uint8_t *)&gm_l25) + 8));
                                            gm_l12 = t106;
                                            void * t107 = GM_LD(void *, ((uint8_t *)&F.l6));
                                            uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                            uint64_t t109 = gm_l11;
                                            if ((uintptr_t)t109 >= (uintptr_t)(t108)) gm_trap_index((uintptr_t)t109, t108, gm_src08qu1nakvept, 81, 29);
                                            gm_b16_8 t110 = GM_LD(gm_b16_8, (((uint8_t *)t107) + (uintptr_t)t109 * 40));
                                            gm_b16_8 t111;
                                            GM_ST(void *, (uint8_t *)&t111, (void *)(gm_sfdbfrv46lihd));
                                            GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(1));
                                            uint8_t t112 = (gm_eq0iqiubfm7e(((uint8_t *)&t110), ((uint8_t *)&t111)));
                                            if (t112) {
                                                gm_l13 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                            } else {
                                                unsigned __int128 t113 = gm_l1;
                                                uint32_t t114 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                                                unsigned __int128 t115 = (unsigned __int128)t114;
                                                unsigned __int128 n116 = (unsigned __int128)t115;
                                                if (n116 >= 128) gm_trap_shift((uint64_t)n116, "u128", gm_src08qu1nakvept, 81, 72);
                                                unsigned __int128 t117 = (unsigned __int128)(t113 >> (int)n116);
                                                uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
                                                unsigned __int128 t119 = gm_f_mask_gbhl4hp(t118);
                                                unsigned __int128 t120 = (unsigned __int128)(t117 & t119);
                                                gm_l13 = t120;
                                            }
                                            {
                                                void * t121 = (void *)((uint8_t *)&F.l8);
                                                void * t122 = gm_l0;
                                                unsigned __int128 t123 = gm_l13;
                                                gm_t88rcucg1b7uk t124 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 8));
                                                gm_f_value_of_bits_03s554h_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t122, t123, t124);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t125 = (uint8_t)((((uint8_t *)&gm_l27))[48] != 0);
                                                if (t125) {
                                                    memmove(((uint8_t *)&gm_l26), ((uint8_t *)&gm_l27), 48);
                                                } else {
                                                    memset(&(*(gm_tjoi8o798ne9k *)gm_out), 0, sizeof (*(gm_tjoi8o798ne9k *)gm_out));
                                                    goto gm_fdone;
                                                }
                                                gm_b0_1 t126 = gm_f_push_0pgacsj_2_sso7d0d((void *)NULL, cx, NULL, t121, &(*(gm_t6evimt84lndq *)((uint8_t *)&gm_l26)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb10;
                                        }
gm_lb11:;
                                        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 80, 17);
                                    }
gm_lb10:;
                                }
gm_lb9:;
                                uint64_t t127 = gm_l10;
                                uint64_t t128 = (uint64_t)((uint64_t)t127 + (uint64_t)((uint64_t)1ULL));
                                gm_l10 = t128;
                            }
                        }
gm_lb7:;
                        {
                            gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                            gm_tnpifv20irnph t130;
                            GM_ST(gm_b16_8, ((uint8_t *)&t130 + 0), t129);
                            void * t131 = gm_f_new_lcff781_sso7d0d((void *)NULL, cx, NULL, t130, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kq7al2b46o7)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6evimt84lndq t132;
                            memset(&t132, 0, sizeof t132);
                            GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)3ULL));
                            GM_ST(void *, ((uint8_t *)&t132 + 16), t131);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 49, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 50, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 52, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 56, 0);
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out)), t132);
                            ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out))[48] = 1;
                            goto gm_fdone;
                        }
                    }
gm_lb6:;
                    {
                        uint8_t t133 = GM_LD(uint8_t, (((((uint8_t *)t86) + (uintptr_t)t88 * 208) + 24) + 0));
                        uint8_t t134 = (uint8_t)(t133 == ((uint8_t)1ULL));
                        if (!t134) {
                            goto gm_lb12;
                        }
                        gm_t88rcucg1b7uk t135 = GM_LD(gm_t88rcucg1b7uk, (((((uint8_t *)t86) + (uintptr_t)t88 * 208) + 24) + 8));
                        gm_l14 = t135;
                        gm_b16_8 t136 = GM_LD(gm_b16_8, ((((((uint8_t *)t86) + (uintptr_t)t88 * 208) + 24) + 8) + 8));
                        gm_l15 = t136;
                        void * t137 = gm_l0;
                        void * t138 = GM_LD(void *, ((uint8_t *)t137));
                        gm_t88rcucg1b7uk t139 = gm_l2;
                        uint32_t t140 = gm_f_field_bits_2ktfm1k_sso7d0d((void *)NULL, cx, NULL, t138, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l16 = t140;
                        unsigned __int128 t141 = gm_l1;
                        uint32_t t142 = gm_l16;
                        unsigned __int128 t143 = gm_f_mask_gbhl4hp(t142);
                        unsigned __int128 t144 = (unsigned __int128)(t141 & t143);
                        gm_l17 = t144;
                        {
                            {
                                void * t145 = gm_l0;
                                void * t146 = GM_LD(void *, ((uint8_t *)t145));
                                void * t147 = (void *)(((uint8_t *)t146) + 8);
                                gm_t88rcucg1b7uk t148 = gm_l14;
                                uint8_t t149 = gm_f_is_signed_integer_s66djm7(t147, GM_CONV(gm_csguankko4lmhd, t148));
                                if (!t149) {
                                    goto gm_lb14;
                                }
                                uint32_t t150 = gm_l16;
                                uint8_t t151 = (t150 > ((uint32_t)0ULL));
                                if (!t151) {
                                    goto gm_lb14;
                                }
                                uint32_t t152 = gm_l16;
                                uint8_t t153 = (t152 < ((uint32_t)128ULL));
                                if (!t153) {
                                    goto gm_lb14;
                                }
                                unsigned __int128 t154 = gm_l17;
                                uint32_t t155 = gm_l16;
                                uint32_t x158 = t155;
                                uint32_t r156 = (uint32_t)(x158 - ((uint32_t)1ULL)); bool o157 = r156 > x158;
                                if (o157) gm_trap("integer overflow in `-`", gm_src08qu1nakvept, 89, 91);
                                uint32_t t159 = r156;
                                unsigned __int128 t160 = (unsigned __int128)t159;
                                unsigned __int128 n161 = (unsigned __int128)t160;
                                if (n161 >= 128) gm_trap_shift((uint64_t)n161, "u128", gm_src08qu1nakvept, 89, 81);
                                unsigned __int128 t162 = (unsigned __int128)(t154 >> (int)n161);
                                unsigned __int128 t163 = (unsigned __int128)(t162 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
                                uint8_t t164 = ((t163 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
                                if (!t164) {
                                    goto gm_lb14;
                                }
                                unsigned __int128 t165 = gm_l17;
                                uint32_t t166 = gm_l16;
                                unsigned __int128 t167 = gm_f_mask_gbhl4hp(t166);
                                unsigned __int128 t168 = (unsigned __int128)~t167;
                                unsigned __int128 t169 = (unsigned __int128)(t165 | t168);
                                gm_l17 = t169;
                                goto gm_lb13;
                            }
gm_lb14:;
                        }
gm_lb13:;
                        void * t170 = gm_l0;
                        unsigned __int128 t171 = gm_l17;
                        gm_t88rcucg1b7uk t172 = gm_l14;
                        unsigned __int128 t173 = gm_f_wrap_bt8r149(t170, t171, GM_CONV(gm_csguankko4lmhd, t172));
                        gm_l18 = t173;
                        gm_b16_8 t174 = gm_l15;
                        gm_b16_8 t175 = GM_LD(gm_b16_8, ((uint8_t *)&t174));
                        gm_l19 = t175;
                        gm_l20 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t176 = gm_l20;
                                uint64_t t177 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                uint8_t t178 = (t176 < t177);
                                if (!t178) {
                                    goto gm_lb15;
                                }
                                {
                                    {
                                        uint64_t t179 = gm_l20;
                                        void * t180 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                        uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                        uint64_t t182 = gm_l20;
                                        gm_tn8h8p6g79tcs t183 = GM_LD(gm_tn8h8p6g79tcs, (((uint8_t *)t180) + (uintptr_t)t182 * 72));
                                        GM_ST(uint64_t, ((uint8_t *)&gm_l28 + 0), t179);
                                        GM_ST(gm_tn8h8p6g79tcs, ((uint8_t *)&gm_l28 + 8), t183);
                                    }
                                    {
                                        {
                                            uint64_t t184 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                                            gm_l21 = t184;
                                            {
                                                memmove(((uint8_t *)&F.l22), (((uint8_t *)&gm_l28) + 8), 72);
                                            }
                                            {
                                                void * t185 = gm_l0;
                                                unsigned __int128 t186 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l22) + 24)));
                                                gm_t88rcucg1b7uk t187 = gm_l14;
                                                unsigned __int128 t188 = gm_f_wrap_bt8r149(t185, t186, GM_CONV(gm_csguankko4lmhd, t187));
                                                unsigned __int128 t189 = gm_l18;
                                                uint8_t t190 = ((t188 == t189));
                                                if (t190) {
                                                    uint64_t t191 = gm_l21;
                                                    if (!((uint64_t)(t191) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src08qu1nakvept, 92, 92);
                                                    uint32_t t192 = (uint32_t)t191;
                                                    gm_ttggq7ng4kp3p t193;
                                                    GM_ST(uint32_t, (uint8_t *)&t193 + 4, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&t193 + 0), t192);
                                                    GM_ST(void *, ((uint8_t *)&t193 + 8), ((void *)0));
                                                    gm_t6evimt84lndq t194;
                                                    GM_ST(uint8_t, (uint8_t *)&t194 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t194 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t194 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t194 + 8, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t194 + 32, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t194 + 40, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t194 + 0), ((uint8_t)10ULL));
                                                    GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t194 + 16), t193);
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 49, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 50, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 52, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out) + 56, 0);
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out)), t194);
                                                    ((uint8_t *)&(*(gm_tjoi8o798ne9k *)gm_out))[48] = 1;
                                                    goto gm_fdone;
                                                }
                                            }
                                            goto gm_lb18;
                                        }
gm_lb19:;
                                        gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 91, 17);
                                    }
gm_lb18:;
                                }
gm_lb17:;
                                uint64_t t195 = gm_l20;
                                uint64_t t196 = (uint64_t)((uint64_t)t195 + (uint64_t)((uint64_t)1ULL));
                                gm_l20 = t196;
                            }
                        }
gm_lb15:;
                        memset(&(*(gm_tjoi8o798ne9k *)gm_out), 0, sizeof (*(gm_tjoi8o798ne9k *)gm_out));
                        goto gm_fdone;
                    }
gm_lb12:;
                    {
                        goto gm_lb5;
                    }
gm_lb20:;
                    gm_trap("no match arm matched the scrutinee", gm_src08qu1nakvept, 76, 9);
                }
gm_lb5:;
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        memset(&(*(gm_tjoi8o798ne9k *)gm_out), 0, sizeof (*(gm_tjoi8o798ne9k *)gm_out));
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
inline __attribute__((aligned(4))) void gm_f_variant_tag_4pbamin(void *gm_out, void * a0, gm_csguankko4lmhd a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_variant_tag_4pbamin F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* i */
    uint32_t gm_l3; /* id */
    gm_b16_8 gm_l4; /* variants */
    GM_STACK_CHECK_SHALLOW(&F, 381u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_l2 = a2;
    gm_tttf9il9dihkp gm_l5;
    gm_tlehlk3mrhb8h gm_l6;
    gm_tttf9il9dihkp gm_l7;
    {
        {
            {
                void * t6 = gm_l0;
                void * t7 = GM_LD(void *, ((uint8_t *)t6));
                void * t8 = (void *)(((uint8_t *)t7) + 8);
                gm_t88rcucg1b7uk t9 = gm_l1;
                gm_f_kind_jcnt4hm((void *)&gm_l6, t8, GM_CONV(gm_csguankko4lmhd, t9));
            }
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)17ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
            gm_l3 = t12;
            {
                {
                    void * t13 = gm_l0;
                    void * t14 = GM_LD(void *, ((uint8_t *)t13));
                    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 1200));
                    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 1200) + 8));
                    uint32_t t17 = gm_l3;
                    if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_src08qu1nakvept, 210, 27);
                    uint8_t t18 = GM_LD(uint8_t, (((((uint8_t *)t15) + (uintptr_t)t17 * 208) + 24) + 0));
                    uint8_t t19 = (uint8_t)(t18 == ((uint8_t)1ULL));
                    if (!t19) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t20 = GM_LD(gm_b16_8, ((((((uint8_t *)t15) + (uintptr_t)t17 * 208) + 24) + 8) + 8));
                    gm_l4 = t20;
                    uint32_t t21 = gm_l2;
                    uint64_t t22 = (uint64_t)t21;
                    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t24 = (t22 >= t23);
                    if (t24) {
                        memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
                        goto gm_fdone;
                    }
                    {
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint32_t t27 = gm_l2;
                        if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_src08qu1nakvept, 212, 5);
                        gm_tbil905j7kv47 t28 = GM_LD(gm_tbil905j7kv47, ((((uint8_t *)t25) + (uintptr_t)t27 * 72) + 24));
                        GM_ST(uint8_t, (uint8_t *)&gm_l7 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l7 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l7 + 52, 0);
                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&gm_l7), t28);
                        ((uint8_t *)&gm_l7)[48] = 1;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
                goto gm_fdone;
                gm_l7 = GM_ZERO(gm_tttf9il9dihkp);
            }
gm_lb3:;
            {
                memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l7), 56);
            }
            goto gm_lb1;
        }
gm_lb2:;
        memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
        goto gm_fdone;
        gm_l5 = GM_ZERO(gm_tttf9il9dihkp);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l5), 56);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tttf9il9dihkp gm_f_variant_tag_4pbamin_c(void * a0, gm_csguankko4lmhd a1, uint32_t a2) { gm_tttf9il9dihkp gm_r; gm_f_variant_tag_4pbamin(&gm_r, a0, a1, a2); return gm_r; }
