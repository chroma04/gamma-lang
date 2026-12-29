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
typedef struct gm_cs2lqoac0a5ng4 { _Bool f0; uint32_t f1; uint64_t f2; } gm_cs2lqoac0a5ng4;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t f1; uint8_t p2[6]; uint64_t f2; } gm_tgfvecdm744qn;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; uint32_t v1; } f1; } gm_tj2m9dbh1ekv6;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; uint64_t f4; uint64_t f5; uint64_t f6; } gm_tksdpd0j2e9hn;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; uint64_t f2; } gm_tuglhjjmj2g58;
_Static_assert(sizeof(gm_cs2lqoac0a5ng4) == 16 && _Alignof(gm_cs2lqoac0a5ng4) == 8 && offsetof(gm_cs2lqoac0a5ng4, f0) == 0 && offsetof(gm_cs2lqoac0a5ng4, f1) == 4 && offsetof(gm_cs2lqoac0a5ng4, f2) == 8, "layout of `IntInfo`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_tj2m9dbh1ekv6 f0; uint8_t f1; uint8_t pe[3]; } gm_t46lmulm8gaj3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { gm_tgfvecdm744qn f0; uint8_t f1; uint8_t pe[7]; } gm_t71g51ji7lh3m;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tgfvecdm744qn) == 16 && _Alignof(gm_tgfvecdm744qn) == 8 && offsetof(gm_tgfvecdm744qn, f0) == 0 && offsetof(gm_tgfvecdm744qn, f1) == 1 && offsetof(gm_tgfvecdm744qn, f2) == 8, "layout of `Lane`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; uint64_t f2; } gm_tismvprs8r13f;
_Static_assert(sizeof(gm_tj2m9dbh1ekv6) == 8 && _Alignof(gm_tj2m9dbh1ekv6) == 4 && offsetof(gm_tj2m9dbh1ekv6, f0) == 0 && offsetof(gm_tj2m9dbh1ekv6, f1) == 4, "layout of `IntSuffix`");
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tksdpd0j2e9hn) == 56 && _Alignof(gm_tksdpd0j2e9hn) == 8 && offsetof(gm_tksdpd0j2e9hn, f0) == 0 && offsetof(gm_tksdpd0j2e9hn, f1) == 8 && offsetof(gm_tksdpd0j2e9hn, f2) == 16 && offsetof(gm_tksdpd0j2e9hn, f3) == 24 && offsetof(gm_tksdpd0j2e9hn, f4) == 32 && offsetof(gm_tksdpd0j2e9hn, f5) == 40 && offsetof(gm_tksdpd0j2e9hn, f6) == 48, "layout of `(u64, u64, u64, u64, u64, u64, u64)`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_tuglhjjmj2g58 f0; uint8_t f1; uint8_t pe[7]; } gm_tqcc6dmlne11b;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tuglhjjmj2g58) == 16 && _Alignof(gm_tuglhjjmj2g58) == 8 && offsetof(gm_tuglhjjmj2g58, f0) == 0 && offsetof(gm_tuglhjjmj2g58, f1) == 4 && offsetof(gm_tuglhjjmj2g58, f2) == 8, "layout of `(signed: bool, bits: u32, storage: u64)`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; uint8_t f4; uint8_t p5[3]; uint32_t f5; uint32_t f6; uint32_t f7; uint32_t f8; uint32_t f9; uint8_t p10[4]; int64_t f10; } gm_tv02ib90236ti;
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t46lmulm8gaj3) == 12 && _Alignof(gm_t46lmulm8gaj3) == 4 && offsetof(gm_t46lmulm8gaj3, f0) == 0 && offsetof(gm_t46lmulm8gaj3, f1) == 8, "layout of `?IntSuffix`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t71g51ji7lh3m) == 24 && _Alignof(gm_t71g51ji7lh3m) == 8 && offsetof(gm_t71g51ji7lh3m, f0) == 0 && offsetof(gm_t71g51ji7lh3m, f1) == 16, "layout of `?Lane`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_t15hmfia7l7vj f0; gm_t15hmfia7l7vj f1; } gm_tb272fuhtlf5u;
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tismvprs8r13f) == 24 && _Alignof(gm_tismvprs8r13f) == 8 && offsetof(gm_tismvprs8r13f, f0) == 0 && offsetof(gm_tismvprs8r13f, f1) == 8 && offsetof(gm_tismvprs8r13f, f2) == 16, "layout of `VecParts`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tqcc6dmlne11b) == 24 && _Alignof(gm_tqcc6dmlne11b) == 8 && offsetof(gm_tqcc6dmlne11b, f0) == 0 && offsetof(gm_tqcc6dmlne11b, f1) == 16, "layout of `?IntInfo`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tv02ib90236ti) == 40 && _Alignof(gm_tv02ib90236ti) == 8 && offsetof(gm_tv02ib90236ti, f0) == 0 && offsetof(gm_tv02ib90236ti, f1) == 1 && offsetof(gm_tv02ib90236ti, f2) == 2 && offsetof(gm_tv02ib90236ti, f3) == 3 && offsetof(gm_tv02ib90236ti, f4) == 4 && offsetof(gm_tv02ib90236ti, f5) == 8 && offsetof(gm_tv02ib90236ti, f6) == 12 && offsetof(gm_tv02ib90236ti, f7) == 16 && offsetof(gm_tv02ib90236ti, f8) == 20 && offsetof(gm_tv02ib90236ti, f9) == 24 && offsetof(gm_tv02ib90236ti, f10) == 32, "layout of `Ins`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tb272fuhtlf5u) == 24 && _Alignof(gm_tb272fuhtlf5u) == 4 && offsetof(gm_tb272fuhtlf5u, f0) == 0 && offsetof(gm_tb272fuhtlf5u, f1) == 12, "layout of `(Builtin, Builtin)`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
struct gm_fr_add_jpm83m4 {
    gm_frame h;
    gm_tv02ib90236ti l1; /* i */
    uint32_t ret;
};
struct gm_fr_align_of_jdv3811 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_at_oov2rmq {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_binary_simd_s46ttnb {
    gm_frame h;
    void * l0; /* b */
    uint32_t l3; /* x */
    uint32_t l4; /* y */
    uint32_t l12; /* code */
    gm_t46lmulm8gaj3 ret;
};
struct gm_fr_by_size_c3ckrn6 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_compare_simd_r8hjr61 {
    gm_frame h;
    gm_trqfvmjtt4sij l9; /* ms */
    gm_t46lmulm8gaj3 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_dist_of_iafd5dc {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_j41rrvu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_flight_align_ihp7c9k {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_flight_size_3nl6msu {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_flip_7knmlis {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_fn_18ntaic {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_fn_47pprca {
    gm_frame h;
    uint64_t l0; /* k */
    uint32_t ret;
};
struct gm_fr_fn_530nk6r {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_fn_848c2n3 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_fn_9rhni7j {
    gm_frame h;
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_fn_b2vjn53 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_fn_jhovigu {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_fn_qmfn81j {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_fn_soujdjj {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_fn_upuacev {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_of_3jjrs0s {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_lane_kind_1v1s1u3 {
    gm_frame h;
    gm_t71g51ji7lh3m ret;
};
struct gm_fr_lanes_compare_nboj9bu {
    gm_frame h;
    void * l0; /* b */
    gm_t9805qtonbsag ret;
};
struct gm_fr_least_simd_kgm95at {
    gm_frame h;
    void * l0; /* b */
    uint32_t l3; /* x */
    uint32_t l4; /* y */
    uint32_t l7; /* code */
    gm_t46lmulm8gaj3 ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_make_parts_of_q6qd71g {
    gm_frame h;
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_map_simd_lc14o5p {
    gm_frame h;
    void * l0; /* b */
    uint32_t l3; /* x */
    uint32_t l6; /* p */
    uint32_t l7; /* sign */
    gm_t46lmulm8gaj3 ret;
};
struct gm_fr_mask_simd_n4ds4rk {
    gm_frame h;
    void * l0; /* b */
    uint32_t l5; /* acc */
    gm_t46lmulm8gaj3 ret;
};
struct gm_fr_negate_simd_mt971ae {
    gm_frame h;
    void * l0; /* b */
    uint32_t l2; /* x */
    uint32_t l5; /* sign */
    gm_t46lmulm8gaj3 ret;
};
struct gm_fr_new_ins_0iqo16j {
    gm_frame h;
    gm_tv02ib90236ti l1; /* i */
    uint32_t ret;
};
struct gm_fr_num_exact_7ijaaf4 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_pack_mask_94qkj7p {
    gm_frame h;
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_part_h2lj4gp {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_parts_of_a7b164m {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_push_7g6eqp6 {
    gm_frame h;
    gm_tv02ib90236ti l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reg_of_p4jsgjl {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_80s6ctu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_round_up_p5a4o2u {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_select_simd_k0r1eov {
    gm_frame h;
    void * l0; /* b */
    uint32_t l3; /* x */
    uint32_t l4; /* y */
    gm_trqfvmjtt4sij l8; /* ms */
    gm_trqfvmjtt4sij l16; /* wider */
    gm_t46lmulm8gaj3 ret;
};
struct gm_fr_shift_simd_vv0btg0 {
    gm_frame h;
    void * l0; /* b */
    uint32_t l3; /* x */
    uint32_t l8; /* code */
    uint32_t l9; /* count */
    gm_t46lmulm8gaj3 ret;
};
struct gm_fr_shuffle_simd_cok22be {
    gm_frame h;
    void * l0; /* b */
    uint32_t l3; /* x */
    uint32_t l4; /* y */
    gm_b16_8 l5; /* lanes */
    gm_tismvprs8r13f l7; /* from */
    gm_tgfvecdm744qn l8; /* l */
    uint64_t l9; /* per */
    gm_closure l13; /* reg_of */
    gm_t46lmulm8gaj3 ret;
};
struct gm_fr_sign_bits_gm40g62 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_size_of_na7dscb {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_slot_bytes_lhh2p0m {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_splat_dokflbk {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_splat_simd_3r2j2ma {
    gm_frame h;
    uint32_t l5; /* x */
    gm_t46lmulm8gaj3 ret;
};
struct gm_fr_temp_slot_3guqtdo {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_vop_34593hm {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_vop_imm_9tpp4vg {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_vzero_rh25odi {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_with_caps_qi9kdrv {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_wraps_3ckur9c {
    gm_frame h;
    uint8_t ret;
};
inline bool gm_eq0lfe1s2pin(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eqasplg81cl8(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb2nno7n67r(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline bool gm_eqg63o53ar52(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
inline bool gm_eqov4e3mbi0f(const uint8_t *a, const uint8_t *b);
inline bool gm_eqtje7cegoml(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_at_oov2rmq(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_binary_simd_s46ttnb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_ts6oqppjh0ba3 a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_binary_simd_s46ttnb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_ts6oqppjh0ba3 a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_binary_simd_s46ttnb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_ts6oqppjh0ba3 a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) uint32_t gm_f_by_size_c3ckrn6(uint32_t a0, uint64_t a1);
__attribute__((aligned(4))) uint32_t gm_f_cmp_imm_qaovhot(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_cmp_imm_qaovhot_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_cmp_imm_qaovhot_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_compare_simd_r8hjr61(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, uint32_t a4, uint32_t a5);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_compare_simd_r8hjr61_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, uint32_t a4, uint32_t a5);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_compare_simd_r8hjr61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, uint32_t a4, uint32_t a5);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) uint64_t gm_f_dist_of_iafd5dc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_dist_of_iafd5dc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_dist_of_iafd5dc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void);
inline __attribute__((aligned(4))) uint64_t gm_f_flight_align_ihp7c9k(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_flight_align_ihp7c9k_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_flight_align_ihp7c9k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_flight_size_3nl6msu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_flight_size_3nl6msu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_flight_size_3nl6msu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint32_t gm_f_flip_7knmlis(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fn_18ntaic(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) uint32_t gm_f_fn_47pprca(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) uint32_t gm_f_fn_530nk6r(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) uint32_t gm_f_fn_848c2n3(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_9rhni7j(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint32_t gm_f_fn_b2vjn53(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fn_jhovigu(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fn_qmfn81j(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fn_soujdjj(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) uint32_t gm_f_fn_upuacev(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) uint32_t gm_f_get_mem_0eoode2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_get_mem_0eoode2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_get_mem_0eoode2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) uint8_t gm_f_has_caps_b9qnvk5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_has_caps_b9qnvk5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_has_caps_b9qnvk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_in_flight_e3spvun(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_in_flight_e3spvun_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_in_flight_e3spvun_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_int_8pufbas(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
__attribute__((aligned(4))) uint32_t gm_f_int_8pufbas_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
__attribute__((aligned(4))) uint32_t gm_f_int_8pufbas_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_vector_qcuk36d(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_of_3jjrs0s(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_lane_kind_1v1s1u3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_lane_kind_1v1s1u3_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_lane_kind_1v1s1u3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_lanes_compare_nboj9bu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1, gm_t15hmfia7l7vj a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_lanes_compare_nboj9bu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1, gm_t15hmfia7l7vj a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_lanes_compare_nboj9bu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1, gm_t15hmfia7l7vj a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) void gm_f_lanes_of_g09btv8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_lanes_of_g09btv8_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_lanes_of_g09btv8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_least_simd_kgm95at(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_least_simd_kgm95at_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_least_simd_kgm95at_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_make_parts_of_q6qd71g(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_closure a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_make_parts_of_q6qd71g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_closure a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_make_parts_of_q6qd71g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_closure a3);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_map_simd_lc14o5p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_map_simd_lc14o5p_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_map_simd_lc14o5p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_mask_simd_n4ds4rk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, uint64_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_mask_simd_n4ds4rk_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, uint64_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_mask_simd_n4ds4rk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, uint64_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_negate_simd_mt971ae(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_negate_simd_mt971ae_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_negate_simd_mt971ae_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_slot_0agjbb3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_new_slot_0agjbb3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_new_slot_0agjbb3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint8_t gm_f_num_exact_7ijaaf4(gm_cs2lqoac0a5ng4 a0);
__attribute__((aligned(4))) void gm_f_num_of_422e9hl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_num_of_422e9hl_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_num_of_422e9hl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_op2_b8ruras(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op2_b8ruras_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op2_b8ruras_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op_imm_6gjhs1o(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op_imm_6gjhs1o_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op_imm_6gjhs1o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_optional_g1addmj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_closure a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_optional_g1addmj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_closure a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_optional_g1addmj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_closure a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_pack_mask_94qkj7p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, uint64_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_pack_mask_94qkj7p_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, uint64_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_pack_mask_94qkj7p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, uint64_t a3, gm_b16_8 a4);
inline __attribute__((aligned(4))) uint32_t gm_f_part_h2lj4gp(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_part_h2lj4gp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_part_h2lj4gp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_parts_of_a7b164m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_parts_of_a7b164m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_parts_of_a7b164m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_reg_of_p4jsgjl(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) uint64_t gm_f_round_up_p5a4o2u(uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_select_simd_k0r1eov(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_select_simd_k0r1eov_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_select_simd_k0r1eov_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_mem_ki6qrhr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_mem_ki6qrhr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_mem_ki6qrhr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shift_simd_vv0btg0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shift_simd_vv0btg0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shift_simd_vv0btg0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shuffle_simd_cok22be(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint32_t a3, uint32_t a4, gm_b16_8 a5);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shuffle_simd_cok22be_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint32_t a3, uint32_t a4, gm_b16_8 a5);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shuffle_simd_cok22be_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint32_t a3, uint32_t a4, gm_b16_8 a5);
__attribute__((aligned(4))) uint32_t gm_f_sign_bits_gm40g62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1);
__attribute__((aligned(4))) uint32_t gm_f_sign_bits_gm40g62_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1);
__attribute__((aligned(4))) uint32_t gm_f_sign_bits_gm40g62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_slot_addr_46umsoc(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_slot_addr_46umsoc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_slot_addr_46umsoc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_splat_dokflbk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_splat_dokflbk_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_splat_dokflbk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1, uint32_t a2);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_splat_simd_3r2j2ma(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_splat_simd_3r2j2ma_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_splat_simd_3r2j2ma_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_slot_3guqtdo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_slot_3guqtdo_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_slot_3guqtdo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unsigned_uadkmut(uint64_t a0);
__attribute__((aligned(4))) uint32_t gm_f_vop_34593hm(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_vop_34593hm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_vop_34593hm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_vop_imm_9tpp4vg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3, int64_t a4);
__attribute__((aligned(4))) uint32_t gm_f_vop_imm_9tpp4vg_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3, int64_t a4);
__attribute__((aligned(4))) uint32_t gm_f_vop_imm_9tpp4vg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3, int64_t a4);
__attribute__((aligned(4))) uint32_t gm_f_vzero_rh25odi(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_vzero_rh25odi_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_vzero_rh25odi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_with_caps_qi9kdrv(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_wraps_3ckur9c(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
extern const uint8_t gm_cdeitfka372[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_2[1] __attribute__((aligned(1)));
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcb9ccvcdlp6nm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclihpvinlr4pp[];
extern const char gm_srco6vk2t1k7lkg[];
extern const char gm_srcpup0bch340j5[];
extern const char gm_srcrgc9bkquf6nr[];
inline bool gm_eq0lfe1s2pin(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    return true;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eqasplg81cl8(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqb2nno7n67r(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint64_t, a) == GM_LD(uint64_t, b);
}
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqg63o53ar52(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)22) return gm_eqehhdtpeti1(a + 4, b + 4);
    if (ta == (uint8_t)59) return gm_eqasplg81cl8(a + 4, b + 4);
    if (ta == (uint8_t)60) return gm_eqjmccqdb90f(a + 4, b + 4);
    if (ta == (uint8_t)72) return gm_eqov4e3mbi0f(a + 4, b + 4);
    if (ta == (uint8_t)76) return gm_eqtje7cegoml(a + 4, b + 4);
    if (ta == (uint8_t)87) return gm_eq0lfe1s2pin(a + 4, b + 4);
    if (ta == (uint8_t)88) return gm_eq467d5cm1d5(a + 4, b + 4);
    if (ta == (uint8_t)89) return gm_eq467d5cm1d5(a + 4, b + 4);
    if (ta == (uint8_t)90) return gm_eq467d5cm1d5(a + 4, b + 4);
    return true;
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline bool gm_eqov4e3mbi0f(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqtje7cegoml(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_jpm83m4 F;
    void * gm_l0; /* b */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 88));
    uint64_t t7 = GM_LD(uint64_t, (((((uint8_t *)t5) + 8) + 88) + 8));
    void * t8 = gm_l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 584));
    if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srcb9ccvcdlp6nm, 427, 5);
    void * t10 = (void *)(((uint8_t *)t6) + (uintptr_t)t9 * 88);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_l2;
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_jpm83m4 F;
    void * gm_l0; /* b */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 88));
    uint64_t t7 = GM_LD(uint64_t, (((((uint8_t *)t5) + 8) + 88) + 8));
    void * t8 = gm_l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 584));
    if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srcb9ccvcdlp6nm, 427, 5);
    void * t10 = (void *)(((uint8_t *)t6) + (uintptr_t)t9 * 88);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_l2;
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_jpm83m4 F;
    void * gm_l0; /* b */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 88));
    uint64_t t7 = GM_LD(uint64_t, (((((uint8_t *)t5) + 8) + 88) + 8));
    void * t8 = gm_l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 584));
    if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srcb9ccvcdlp6nm, 427, 5);
    void * t10 = (void *)(((uint8_t *)t6) + (uintptr_t)t9 * 88);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_l2;
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_of_jdv3811 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 96u);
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
    uint64_t t6 = (t5 > ((uint64_t)1ULL) ? t5 : ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_of_jdv3811 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_s8bq5vr((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t6 = (t5 > ((uint64_t)1ULL) ? t5 : ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_of_jdv3811 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t6 = (t5 > ((uint64_t)1ULL) ? t5 : ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) uint64_t gm_f_at_oov2rmq(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_at_oov2rmq F;
    uint64_t gm_l0; /* j */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)(((&F.h)->up)->up))->l5));
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)(((&F.h)->up)->up))->l5) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_fn_47pprca *)((&F.h)->up))->l0));
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)(((&F.h)->up)->up))->l9));
    uint64_t r6; bool o7 = __builtin_mul_overflow(t4, t5, &r6);
    if (o7) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 313, 43);
    uint64_t t8 = r6;
    uint64_t t9 = gm_l0;
    uint64_t r10; bool o11 = __builtin_add_overflow(t8, t9, &r10);
    if (o11) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 313, 43);
    uint64_t t12 = r10;
    uint64_t t13 = (uint64_t)t12;
    if ((uintptr_t)t13 >= (uintptr_t)(t3)) gm_trap_index((uintptr_t)t13, t3, gm_srcpup0bch340j5, 313, 36);
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t2) + (uintptr_t)t13 * 8));
    F.ret = t14;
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
inline __attribute__((aligned(4))) uint64_t gm_f_dist_of_iafd5dc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_dist_of_iafd5dc F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint64_t t4 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = gm_f_round_up_p5a4o2u(t4, ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) uint64_t gm_f_dist_of_iafd5dc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_dist_of_iafd5dc F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint64_t t4 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = gm_f_round_up_p5a4o2u(t4, ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) uint64_t gm_f_dist_of_iafd5dc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_dist_of_iafd5dc F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint64_t t4 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = gm_f_round_up_p5a4o2u(t4, ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_d914i5u F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_j41rrvu F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_flight_align_ihp7c9k(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_flight_align_ihp7c9k F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint8_t t4 = gm_f_has_caps_b9qnvk5((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t4) {
        void * t5 = gm_l0;
        gm_t88rcucg1b7uk t6 = gm_l1;
        uint64_t t7 = gm_f_align_of_jdv3811((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t8 = (t7 > ((uint64_t)8ULL) ? t7 : ((uint64_t)8ULL));
        gm_l2 = t8;
    } else {
        void * t9 = gm_l0;
        gm_t88rcucg1b7uk t10 = gm_l1;
        uint64_t t11 = gm_f_align_of_jdv3811((void *)NULL, cx, NULL, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t11;
    }
    uint64_t t12 = gm_l2;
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
inline __attribute__((aligned(4))) uint64_t gm_f_flight_align_ihp7c9k_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_flight_align_ihp7c9k F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint8_t t4 = gm_f_has_caps_b9qnvk5_s8bq5vr((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t4) {
        void * t5 = gm_l0;
        gm_t88rcucg1b7uk t6 = gm_l1;
        uint64_t t7 = gm_f_align_of_jdv3811_s8bq5vr((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t8 = (t7 > ((uint64_t)8ULL) ? t7 : ((uint64_t)8ULL));
        gm_l2 = t8;
    } else {
        void * t9 = gm_l0;
        gm_t88rcucg1b7uk t10 = gm_l1;
        uint64_t t11 = gm_f_align_of_jdv3811_s8bq5vr((void *)NULL, cx, NULL, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t11;
    }
    uint64_t t12 = gm_l2;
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
inline __attribute__((aligned(4))) uint64_t gm_f_flight_align_ihp7c9k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_flight_align_ihp7c9k F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint8_t t4 = gm_f_has_caps_b9qnvk5_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t4) {
        void * t5 = gm_l0;
        gm_t88rcucg1b7uk t6 = gm_l1;
        uint64_t t7 = gm_f_align_of_jdv3811_sso7d0d((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t8 = (t7 > ((uint64_t)8ULL) ? t7 : ((uint64_t)8ULL));
        gm_l2 = t8;
    } else {
        void * t9 = gm_l0;
        gm_t88rcucg1b7uk t10 = gm_l1;
        uint64_t t11 = gm_f_align_of_jdv3811_sso7d0d((void *)NULL, cx, NULL, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t11;
    }
    uint64_t t12 = gm_l2;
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
inline __attribute__((aligned(4))) uint64_t gm_f_flight_size_3nl6msu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_flight_size_3nl6msu F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint8_t t4 = gm_f_has_caps_b9qnvk5((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = gm_l0;
        gm_t88rcucg1b7uk t7 = gm_l1;
        uint64_t t8 = gm_f_dist_of_iafd5dc((void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t9 = gm_f_with_caps_qi9kdrv(t5, t8);
        gm_l2 = t9;
    } else {
        void * t10 = gm_l0;
        gm_t88rcucg1b7uk t11 = gm_l1;
        uint64_t t12 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t12;
    }
    uint64_t t13 = gm_l2;
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_flight_size_3nl6msu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_flight_size_3nl6msu F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint8_t t4 = gm_f_has_caps_b9qnvk5_s8bq5vr((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = gm_l0;
        gm_t88rcucg1b7uk t7 = gm_l1;
        uint64_t t8 = gm_f_dist_of_iafd5dc_s8bq5vr((void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t9 = gm_f_with_caps_qi9kdrv(t5, t8);
        gm_l2 = t9;
    } else {
        void * t10 = gm_l0;
        gm_t88rcucg1b7uk t11 = gm_l1;
        uint64_t t12 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t12;
    }
    uint64_t t13 = gm_l2;
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_flight_size_3nl6msu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_flight_size_3nl6msu F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint8_t t4 = gm_f_has_caps_b9qnvk5_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = gm_l0;
        gm_t88rcucg1b7uk t7 = gm_l1;
        uint64_t t8 = gm_f_dist_of_iafd5dc_sso7d0d((void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t9 = gm_f_with_caps_qi9kdrv(t5, t8);
        gm_l2 = t9;
    } else {
        void * t10 = gm_l0;
        gm_t88rcucg1b7uk t11 = gm_l1;
        uint64_t t12 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t12;
    }
    uint64_t t13 = gm_l2;
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_flip_7knmlis(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_flip_7knmlis F;
    uint32_t gm_l0; /* m */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lanes_compare_nboj9bu *)((&F.h)->up))->l0));
    uint32_t t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lanes_compare_nboj9bu *)((&F.h)->up))->l0));
    uint32_t t5 = gm_f_vzero_rh25odi((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t6 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t2, ((uint32_t)26228ULL), t3, t5);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fn_18ntaic(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_fn_18ntaic F;
    uint64_t gm_l0; /* k */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_shift_simd_vv0btg0 *)((&F.h)->up))->l0));
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_shift_simd_vv0btg0 *)((&F.h)->up))->l8));
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_shift_simd_vv0btg0 *)((&F.h)->up))->l0));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_shift_simd_vv0btg0 *)((&F.h)->up))->l3));
    uint64_t t6 = gm_l0;
    uint32_t t7 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_shift_simd_vv0btg0 *)((&F.h)->up))->l9));
    uint32_t t9 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t2, t3, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t9;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_fn_jhovigu(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_fn_jhovigu F;
    uint64_t gm_l0; /* k */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_negate_simd_mt971ae *)((&F.h)->up))->l0));
    void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_negate_simd_mt971ae *)((&F.h)->up))->l0));
    uint32_t t4 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_negate_simd_mt971ae *)((&F.h)->up))->l2));
    uint64_t t5 = gm_l0;
    uint32_t t6 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_negate_simd_mt971ae *)((&F.h)->up))->l5));
    uint32_t t8 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t2, ((uint32_t)26351ULL), t6, t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fn_qmfn81j(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_fn_qmfn81j F;
    uint64_t gm_l0; /* k */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_map_simd_lc14o5p *)((&F.h)->up))->l0));
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_map_simd_lc14o5p *)((&F.h)->up))->l7));
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_map_simd_lc14o5p *)((&F.h)->up))->l0));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_map_simd_lc14o5p *)((&F.h)->up))->l3));
    uint64_t t6 = gm_l0;
    uint32_t t7 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t2, ((uint32_t)26335ULL), t3, t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fn_soujdjj(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_fn_soujdjj F;
    uint64_t gm_l0; /* _ */
    GM_STACK_CHECK_SHALLOW(&F, 20u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t2 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_splat_simd_3r2j2ma *)((&F.h)->up))->l5));
    F.ret = t2;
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
inline __attribute__((aligned(4))) void gm_f_kind_of_3jjrs0s(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_of_3jjrs0s F;
    void * gm_l0; /* g */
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
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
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
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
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
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_new_ins_0iqo16j F;
    void * gm_l0; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_7g6eqp6((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 346, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 346, 5);
    uint32_t t11 = (uint32_t)t10;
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_new_ins_0iqo16j F;
    void * gm_l0; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_7g6eqp6_s8bq5vr((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 346, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 346, 5);
    uint32_t t11 = (uint32_t)t10;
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_new_ins_0iqo16j F;
    void * gm_l0; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_7g6eqp6_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 346, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 346, 5);
    uint32_t t11 = (uint32_t)t10;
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
inline __attribute__((aligned(4))) uint8_t gm_f_num_exact_7ijaaf4(gm_cs2lqoac0a5ng4 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_num_exact_7ijaaf4 F;
    gm_tuglhjjmj2g58 gm_l0; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 47u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_tuglhjjmj2g58, a0);
    uint32_t t2 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    uint64_t t3 = (uint64_t)t2;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r5; bool o6 = __builtin_mul_overflow(t4, ((uint64_t)8ULL), &r5);
    if (o6) gm_trap("integer overflow in `*`", gm_srcb9ccvcdlp6nm, 199, 51);
    uint64_t t7 = r5;
    uint8_t t8 = ((t3 == t7));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_part_h2lj4gp(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_part_h2lj4gp F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    uint64_t gm_l2; /* k */
    GM_STACK_CHECK(&F, 61u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint64_t t4 = gm_l2;
    uint64_t r5; bool o6 = __builtin_mul_overflow(t4, ((uint64_t)16ULL), &r5);
    if (o6) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 57, 80);
    uint64_t t7 = r5;
    gm_t9qkh0rsooc8d t8;
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)10ULL));
    uint32_t t9 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t2, t8, t3, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t9;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_part_h2lj4gp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_part_h2lj4gp F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    uint64_t gm_l2; /* k */
    GM_STACK_CHECK(&F, 61u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint64_t t4 = gm_l2;
    uint64_t r5; bool o6 = __builtin_mul_overflow(t4, ((uint64_t)16ULL), &r5);
    if (o6) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 57, 80);
    uint64_t t7 = r5;
    gm_t9qkh0rsooc8d t8;
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)10ULL));
    uint32_t t9 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t2, t8, t3, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t9;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_part_h2lj4gp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_part_h2lj4gp F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    uint64_t gm_l2; /* k */
    GM_STACK_CHECK(&F, 61u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint64_t t4 = gm_l2;
    uint64_t r5; bool o6 = __builtin_mul_overflow(t4, ((uint64_t)16ULL), &r5);
    if (o6) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 57, 80);
    uint64_t t7 = r5;
    gm_t9qkh0rsooc8d t8;
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)10ULL));
    uint32_t t9 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t2, t8, t3, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t9;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_push_im9d4ro F;
    void * gm_l0; /* l */
    uint32_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_d914i5u();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_2onqfca((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint32_t t15 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_push_im9d4ro F;
    void * gm_l0; /* l */
    uint32_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_d914i5u();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_2onqfca_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint32_t t15 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_push_im9d4ro F;
    void * gm_l0; /* l */
    uint32_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_d914i5u();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_2onqfca_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint32_t t15 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_2onqfca F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_2onqfca F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_2onqfca F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_round_up_p5a4o2u(uint64_t a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_round_up_p5a4o2u F;
    uint64_t gm_l0; /* n */
    uint64_t gm_l1; /* align */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint64_t r4; bool o5 = __builtin_add_overflow(t2, t3, &r4);
    if (o5) gm_trap("integer overflow in `+`", gm_srcb9ccvcdlp6nm, 151, 47);
    uint64_t t6 = r4;
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srcb9ccvcdlp6nm, 151, 47);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    if (t11 == 0) gm_trap("division by zero", gm_srcb9ccvcdlp6nm, 151, 46);
    uint64_t t12 = (uint64_t)(t10 / t11);
    uint64_t t13 = gm_l1;
    uint64_t r14; bool o15 = __builtin_mul_overflow(t12, t13, &r14);
    if (o15) gm_trap("integer overflow in `*`", gm_srcb9ccvcdlp6nm, 151, 46);
    uint64_t t16 = r14;
    F.ret = t16;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_na7dscb F;
    void * gm_l0; /* g */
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
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_na7dscb F;
    void * gm_l0; /* g */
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
    gm_f_layout_a5ovnrm_s8bq5vr((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_na7dscb F;
    void * gm_l0; /* g */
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
    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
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
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_slot_bytes_lhh2p0m F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    uint32_t t7 = gm_f_new_slot_0agjbb3((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = gm_f_slot_addr_46umsoc((void *)NULL, cx, NULL, t2, t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_slot_bytes_lhh2p0m F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    uint32_t t7 = gm_f_new_slot_0agjbb3_s8bq5vr((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = gm_f_slot_addr_46umsoc_s8bq5vr((void *)NULL, cx, NULL, t2, t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_slot_bytes_lhh2p0m F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    uint32_t t7 = gm_f_new_slot_0agjbb3_sso7d0d((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = gm_f_slot_addr_46umsoc_sso7d0d((void *)NULL, cx, NULL, t2, t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_temp_slot_3guqtdo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_temp_slot_3guqtdo F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    void * t4 = gm_l0;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    gm_t88rcucg1b7uk t7 = gm_l1;
    uint64_t t8 = gm_f_flight_size_3nl6msu((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    gm_t88rcucg1b7uk t11 = gm_l1;
    uint64_t t12 = gm_f_flight_align_ihp7c9k((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_f_slot_bytes_lhh2p0m((void *)NULL, cx, NULL, t4, t8, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t14 = gm_f_in_flight_e3spvun((void *)NULL, cx, NULL, t2, t3, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t14;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_temp_slot_3guqtdo_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_temp_slot_3guqtdo F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    void * t4 = gm_l0;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    gm_t88rcucg1b7uk t7 = gm_l1;
    uint64_t t8 = gm_f_flight_size_3nl6msu_s8bq5vr((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    gm_t88rcucg1b7uk t11 = gm_l1;
    uint64_t t12 = gm_f_flight_align_ihp7c9k_s8bq5vr((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_f_slot_bytes_lhh2p0m_s8bq5vr((void *)NULL, cx, NULL, t4, t8, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t14 = gm_f_in_flight_e3spvun_s8bq5vr((void *)NULL, cx, NULL, t2, t3, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t14;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_temp_slot_3guqtdo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_temp_slot_3guqtdo F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    void * t4 = gm_l0;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    gm_t88rcucg1b7uk t7 = gm_l1;
    uint64_t t8 = gm_f_flight_size_3nl6msu_sso7d0d((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    gm_t88rcucg1b7uk t11 = gm_l1;
    uint64_t t12 = gm_f_flight_align_ihp7c9k_sso7d0d((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_f_slot_bytes_lhh2p0m_sso7d0d((void *)NULL, cx, NULL, t4, t8, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t14 = gm_f_in_flight_e3spvun_sso7d0d((void *)NULL, cx, NULL, t2, t3, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t14;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_with_caps_qi9kdrv(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_with_caps_qi9kdrv F;
    void * gm_l0; /* g */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 496));
    if (t4 == 0) gm_trap("division by zero", gm_srclihpvinlr4pp, 98, 54);
    uint64_t t5 = (uint64_t)(((uint64_t)8ULL) / t4);
    uint64_t t6 = gm_l1;
    uint64_t r7; bool o8 = __builtin_mul_overflow(t5, t6, &r7);
    if (o8) gm_trap("integer overflow in `*`", gm_srclihpvinlr4pp, 98, 54);
    uint64_t t9 = r7;
    uint64_t r10; bool o11 = __builtin_add_overflow(t2, t9, &r10);
    if (o11) gm_trap("integer overflow in `+`", gm_srclihpvinlr4pp, 98, 50);
    uint64_t t12 = r10;
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_wraps_3ckur9c(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0) {
    struct gm_fr_wraps_3ckur9c F;
    gm_t9qkh0rsooc8d gm_l0; /* fl */
    GM_STACK_CHECK_SHALLOW(&F, 33u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)&t2) + 0));
    uint8_t t4 = (uint8_t)((t3 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)1ULL));
    if (t4) {
        gm_l1 = ((uint8_t)1);
    } else {
        gm_t9qkh0rsooc8d t6 = gm_l0;
        uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
        uint8_t t8 = (uint8_t)((t7 == ((uint8_t)0ULL)));
        gm_t9qkh0rsooc8d t9;
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)0ULL));
        if (t8) {
            void * t10 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_binary_simd_s46ttnb *)((&F.h)->up))->l0));
            void * t11 = GM_LD(void *, ((uint8_t *)t10));
            uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t11) + 432) + 2));
            uint8_t t13 = (uint8_t)!t12;
            gm_l2 = t13;
        } else {
            gm_l2 = ((uint8_t)0);
        }
        uint8_t t14 = gm_l2;
        gm_l1 = t14;
    }
    uint8_t t15 = gm_l1;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint64_t gm_f_at_oov2rmq(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_binary_simd_s46ttnb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_ts6oqppjh0ba3 a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_binary_simd_s46ttnb F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_ts6oqppjh0ba3 gm_l2; /* op */
    uint64_t gm_l5; /* n */
    gm_tgfvecdm744qn gm_l6; /* l */
    uint32_t gm_l7; /* p */
    gm_closure gm_l8; /* wraps */
    gm_t9qkh0rsooc8d gm_l9; /* fl */
    gm_t9qkh0rsooc8d gm_l10; /* fl */
    gm_t9qkh0rsooc8d gm_l11; /* fl */
    GM_STACK_CHECK(&F, 757u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    F.l4 = a4;
    gm_tf5srh4mp4b3i gm_l13;
    gm_tismvprs8r13f gm_l14;
    gm_t71g51ji7lh3m gm_l15;
    uint32_t gm_l16;
    uint32_t gm_l17;
    uint32_t gm_l18;
    uint32_t gm_l19;
    uint32_t gm_l20;
    uint32_t gm_l21;
    void * t18 = F.l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    gm_t88rcucg1b7uk t20 = gm_l1;
    gm_tf5srh4mp4b3i t21 = gm_f_parts_of_a7b164m((void *)NULL, cx, NULL, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t21;
    uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
    if (t22) {
        uint64_t t23 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
        gm_l5 = t23;
    } else {
        gm_t46lmulm8gaj3 t24;
        memset(&t24, 0, sizeof t24);
        F.ret = t24;
        goto gm_fret;
    }
    {
        void * t25 = F.l0;
        void * t26 = GM_LD(void *, ((uint8_t *)t25));
        void * t27 = F.l0;
        void * t28 = GM_LD(void *, ((uint8_t *)t27));
        gm_t88rcucg1b7uk t29 = gm_l1;
        gm_f_lanes_of_g09btv8((void *)&gm_l14, (void *)NULL, cx, NULL, t28, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l14) + 8));
        gm_f_lane_kind_1v1s1u3((void *)&gm_l15, (void *)NULL, cx, NULL, t26, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l15))[16] != 0);
    if (t31) {
        gm_tgfvecdm744qn t32 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l15));
        gm_l6 = t32;
    } else {
        gm_t46lmulm8gaj3 t33;
        memset(&t33, 0, sizeof t33);
        F.ret = t33;
        goto gm_fret;
    }
    uint8_t t34 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
    if (t34) {
        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint8_t t36 = ((t35 == ((uint64_t)8ULL)));
        if (t36) {
            gm_l7 = ((uint32_t)26112ULL);
        } else {
            gm_l7 = ((uint32_t)0ULL);
        }
        {
            {
                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)0ULL));
                if (!t38) {
                    goto gm_lb2;
                }
                uint32_t t39 = gm_l7;
                uint32_t t40 = (uint32_t)(t39 | ((uint32_t)88ULL));
                gm_l16 = t40;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)1ULL));
                if (!t42) {
                    goto gm_lb3;
                }
                uint32_t t43 = gm_l7;
                uint32_t t44 = (uint32_t)(t43 | ((uint32_t)92ULL));
                gm_l16 = t44;
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t46 = (uint8_t)(t45 == ((uint8_t)2ULL));
                if (!t46) {
                    goto gm_lb4;
                }
                uint32_t t47 = gm_l7;
                uint32_t t48 = (uint32_t)(t47 | ((uint32_t)89ULL));
                gm_l16 = t48;
                goto gm_lb1;
            }
gm_lb4:;
            {
                uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t50 = (uint8_t)(t49 == ((uint8_t)4ULL));
                if (!t50) {
                    goto gm_lb5;
                }
                uint32_t t51 = gm_l7;
                uint32_t t52 = (uint32_t)(t51 | ((uint32_t)94ULL));
                gm_l16 = t52;
                goto gm_lb1;
            }
gm_lb5:;
            {
                gm_t46lmulm8gaj3 t53;
                memset(&t53, 0, sizeof t53);
                F.ret = t53;
                goto gm_fret;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 90, 9);
        }
gm_lb1:;
        uint32_t t54 = gm_l16;
        F.l12 = t54;
    } else {
        gm_closure t55 = ((gm_closure){(void *)gm_f_wraps_3ckur9c, (void *)&F.h, cx});
        gm_l8 = t55;
        {
            {
                uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t57 = (uint8_t)(t56 == ((uint8_t)0ULL));
                if (!t57) {
                    goto gm_lb8;
                }
                gm_t9qkh0rsooc8d t58 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 1));
                gm_l9 = t58;
                gm_closure t59 = gm_l8;
                gm_t9qkh0rsooc8d t60 = gm_l9;
                gm_closure t61 = t59;
                gm_node *ccx62 = t61.cx;
                void * t63 = t61.code;
                uint8_t t64;
                if (GM_PTR_TAGGED(t63)) {
                    t64 = ((uint8_t (*)(gm_t9qkh0rsooc8d))GM_PTR_UNTAG(t63))(t60);
                } else {
                    t64 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t9qkh0rsooc8d))t63)(t61.env, ccx62, NULL, t60);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t65 = (uint8_t)!t64;
                if (t65) {
                    gm_t46lmulm8gaj3 t66;
                    memset(&t66, 0, sizeof t66);
                    F.ret = t66;
                    goto gm_fret;
                    gm_l18 = ((uint32_t)0);
                } else {
                    uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t68 = ((t67 == ((uint64_t)8ULL)));
                    if (t68) {
                        gm_l19 = ((uint32_t)26324ULL);
                    } else {
                        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint32_t t70 = gm_f_by_size_c3ckrn6(((uint32_t)26364ULL), t69);
                        gm_l19 = t70;
                    }
                    uint32_t t71 = gm_l19;
                    gm_l18 = t71;
                }
                uint32_t t72 = gm_l18;
                gm_l17 = t72;
                goto gm_lb7;
            }
gm_lb8:;
            {
                uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t74 = (uint8_t)(t73 == ((uint8_t)1ULL));
                if (!t74) {
                    goto gm_lb9;
                }
                gm_t9qkh0rsooc8d t75 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 1));
                gm_l10 = t75;
                gm_closure t76 = gm_l8;
                gm_t9qkh0rsooc8d t77 = gm_l10;
                gm_closure t78 = t76;
                gm_node *ccx79 = t78.cx;
                void * t80 = t78.code;
                uint8_t t81;
                if (GM_PTR_TAGGED(t80)) {
                    t81 = ((uint8_t (*)(gm_t9qkh0rsooc8d))GM_PTR_UNTAG(t80))(t77);
                } else {
                    t81 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t9qkh0rsooc8d))t80)(t78.env, ccx79, NULL, t77);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                if (t81) {
                    uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint32_t t83 = gm_f_by_size_c3ckrn6(((uint32_t)26360ULL), t82);
                    gm_l20 = t83;
                } else {
                    gm_t46lmulm8gaj3 t84;
                    memset(&t84, 0, sizeof t84);
                    F.ret = t84;
                    goto gm_fret;
                    gm_l20 = ((uint32_t)0);
                }
                uint32_t t85 = gm_l20;
                gm_l17 = t85;
                goto gm_lb7;
            }
gm_lb9:;
            {
                uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t87 = (uint8_t)(t86 == ((uint8_t)2ULL));
                if (!t87) {
                    goto gm_lb10;
                }
                gm_t9qkh0rsooc8d t88 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 1));
                gm_l11 = t88;
                {
                    {
                        gm_closure t89 = gm_l8;
                        gm_t9qkh0rsooc8d t90 = gm_l11;
                        gm_closure t91 = t89;
                        gm_node *ccx92 = t91.cx;
                        void * t93 = t91.code;
                        uint8_t t94;
                        if (GM_PTR_TAGGED(t93)) {
                            t94 = ((uint8_t (*)(gm_t9qkh0rsooc8d))GM_PTR_UNTAG(t93))(t90);
                        } else {
                            t94 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t9qkh0rsooc8d))t93)(t91.env, ccx92, NULL, t90);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        if (!t94) {
                            goto gm_lb12;
                        }
                        uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t96 = ((t95 == ((uint64_t)2ULL)));
                        if (!t96) {
                            goto gm_lb12;
                        }
                        gm_l21 = ((uint32_t)26325ULL);
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_t46lmulm8gaj3 t97;
                    memset(&t97, 0, sizeof t97);
                    F.ret = t97;
                    goto gm_fret;
                    gm_l21 = ((uint32_t)0);
                }
gm_lb11:;
                uint32_t t98 = gm_l21;
                gm_l17 = t98;
                goto gm_lb7;
            }
gm_lb10:;
            {
                uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t100 = (uint8_t)(t99 == ((uint8_t)7ULL));
                if (!t100) {
                    goto gm_lb13;
                }
                gm_l17 = ((uint32_t)26331ULL);
                goto gm_lb7;
            }
gm_lb13:;
            {
                uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t102 = (uint8_t)(t101 == ((uint8_t)8ULL));
                if (!t102) {
                    goto gm_lb14;
                }
                gm_l17 = ((uint32_t)26347ULL);
                goto gm_lb7;
            }
gm_lb14:;
            {
                uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t104 = (uint8_t)(t103 == ((uint8_t)9ULL));
                if (!t104) {
                    goto gm_lb15;
                }
                gm_l17 = ((uint32_t)26351ULL);
                goto gm_lb7;
            }
gm_lb15:;
            {
                gm_t46lmulm8gaj3 t105;
                memset(&t105, 0, sizeof t105);
                F.ret = t105;
                goto gm_fret;
            }
gm_lb16:;
            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 100, 9);
        }
gm_lb7:;
        uint32_t t106 = gm_l17;
        F.l12 = t106;
    }
    uint32_t t107 = F.l12;
    F.l12 = t107;
    void * t108 = F.l0;
    gm_t88rcucg1b7uk t109 = gm_l1;
    uint64_t t110 = gm_l5;
    gm_closure t111 = ((gm_closure){(void *)gm_f_fn_upuacev, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t112 = gm_f_make_parts_of_q6qd71g((void *)NULL, cx, NULL, t108, t109, t110, t111);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t113;
    GM_ST(uint8_t, (uint8_t *)&t113 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t113 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t113), t112);
    ((uint8_t *)&t113)[8] = 1;
    F.ret = t113;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_binary_simd_s46ttnb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_ts6oqppjh0ba3 a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_binary_simd_s46ttnb F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_ts6oqppjh0ba3 gm_l2; /* op */
    uint64_t gm_l5; /* n */
    gm_tgfvecdm744qn gm_l6; /* l */
    uint32_t gm_l7; /* p */
    gm_closure gm_l8; /* wraps */
    gm_t9qkh0rsooc8d gm_l9; /* fl */
    gm_t9qkh0rsooc8d gm_l10; /* fl */
    gm_t9qkh0rsooc8d gm_l11; /* fl */
    GM_STACK_CHECK(&F, 757u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    F.l4 = a4;
    gm_tf5srh4mp4b3i gm_l13;
    gm_tismvprs8r13f gm_l14;
    gm_t71g51ji7lh3m gm_l15;
    uint32_t gm_l16;
    uint32_t gm_l17;
    uint32_t gm_l18;
    uint32_t gm_l19;
    uint32_t gm_l20;
    uint32_t gm_l21;
    void * t18 = F.l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    gm_t88rcucg1b7uk t20 = gm_l1;
    gm_tf5srh4mp4b3i t21 = gm_f_parts_of_a7b164m_s8bq5vr((void *)NULL, cx, NULL, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t21;
    uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
    if (t22) {
        uint64_t t23 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
        gm_l5 = t23;
    } else {
        gm_t46lmulm8gaj3 t24;
        memset(&t24, 0, sizeof t24);
        F.ret = t24;
        goto gm_fret;
    }
    {
        void * t25 = F.l0;
        void * t26 = GM_LD(void *, ((uint8_t *)t25));
        void * t27 = F.l0;
        void * t28 = GM_LD(void *, ((uint8_t *)t27));
        gm_t88rcucg1b7uk t29 = gm_l1;
        gm_f_lanes_of_g09btv8_s8bq5vr((void *)&gm_l14, (void *)NULL, cx, NULL, t28, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l14) + 8));
        gm_f_lane_kind_1v1s1u3_s8bq5vr((void *)&gm_l15, (void *)NULL, cx, NULL, t26, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l15))[16] != 0);
    if (t31) {
        gm_tgfvecdm744qn t32 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l15));
        gm_l6 = t32;
    } else {
        gm_t46lmulm8gaj3 t33;
        memset(&t33, 0, sizeof t33);
        F.ret = t33;
        goto gm_fret;
    }
    uint8_t t34 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
    if (t34) {
        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint8_t t36 = ((t35 == ((uint64_t)8ULL)));
        if (t36) {
            gm_l7 = ((uint32_t)26112ULL);
        } else {
            gm_l7 = ((uint32_t)0ULL);
        }
        {
            {
                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)0ULL));
                if (!t38) {
                    goto gm_lb2;
                }
                uint32_t t39 = gm_l7;
                uint32_t t40 = (uint32_t)(t39 | ((uint32_t)88ULL));
                gm_l16 = t40;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)1ULL));
                if (!t42) {
                    goto gm_lb3;
                }
                uint32_t t43 = gm_l7;
                uint32_t t44 = (uint32_t)(t43 | ((uint32_t)92ULL));
                gm_l16 = t44;
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t46 = (uint8_t)(t45 == ((uint8_t)2ULL));
                if (!t46) {
                    goto gm_lb4;
                }
                uint32_t t47 = gm_l7;
                uint32_t t48 = (uint32_t)(t47 | ((uint32_t)89ULL));
                gm_l16 = t48;
                goto gm_lb1;
            }
gm_lb4:;
            {
                uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t50 = (uint8_t)(t49 == ((uint8_t)4ULL));
                if (!t50) {
                    goto gm_lb5;
                }
                uint32_t t51 = gm_l7;
                uint32_t t52 = (uint32_t)(t51 | ((uint32_t)94ULL));
                gm_l16 = t52;
                goto gm_lb1;
            }
gm_lb5:;
            {
                gm_t46lmulm8gaj3 t53;
                memset(&t53, 0, sizeof t53);
                F.ret = t53;
                goto gm_fret;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 90, 9);
        }
gm_lb1:;
        uint32_t t54 = gm_l16;
        F.l12 = t54;
    } else {
        gm_closure t55 = ((gm_closure){(void *)gm_f_wraps_3ckur9c, (void *)&F.h, cx});
        gm_l8 = t55;
        {
            {
                uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t57 = (uint8_t)(t56 == ((uint8_t)0ULL));
                if (!t57) {
                    goto gm_lb8;
                }
                gm_t9qkh0rsooc8d t58 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 1));
                gm_l9 = t58;
                gm_closure t59 = gm_l8;
                gm_t9qkh0rsooc8d t60 = gm_l9;
                gm_closure t61 = t59;
                gm_node *ccx62 = t61.cx;
                void * t63 = t61.code;
                uint8_t t64;
                if (GM_PTR_TAGGED(t63)) {
                    t64 = ((uint8_t (*)(gm_t9qkh0rsooc8d))GM_PTR_UNTAG(t63))(t60);
                } else {
                    t64 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t9qkh0rsooc8d))t63)(t61.env, ccx62, NULL, t60);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t65 = (uint8_t)!t64;
                if (t65) {
                    gm_t46lmulm8gaj3 t66;
                    memset(&t66, 0, sizeof t66);
                    F.ret = t66;
                    goto gm_fret;
                    gm_l18 = ((uint32_t)0);
                } else {
                    uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t68 = ((t67 == ((uint64_t)8ULL)));
                    if (t68) {
                        gm_l19 = ((uint32_t)26324ULL);
                    } else {
                        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint32_t t70 = gm_f_by_size_c3ckrn6(((uint32_t)26364ULL), t69);
                        gm_l19 = t70;
                    }
                    uint32_t t71 = gm_l19;
                    gm_l18 = t71;
                }
                uint32_t t72 = gm_l18;
                gm_l17 = t72;
                goto gm_lb7;
            }
gm_lb8:;
            {
                uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t74 = (uint8_t)(t73 == ((uint8_t)1ULL));
                if (!t74) {
                    goto gm_lb9;
                }
                gm_t9qkh0rsooc8d t75 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 1));
                gm_l10 = t75;
                gm_closure t76 = gm_l8;
                gm_t9qkh0rsooc8d t77 = gm_l10;
                gm_closure t78 = t76;
                gm_node *ccx79 = t78.cx;
                void * t80 = t78.code;
                uint8_t t81;
                if (GM_PTR_TAGGED(t80)) {
                    t81 = ((uint8_t (*)(gm_t9qkh0rsooc8d))GM_PTR_UNTAG(t80))(t77);
                } else {
                    t81 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t9qkh0rsooc8d))t80)(t78.env, ccx79, NULL, t77);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                if (t81) {
                    uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint32_t t83 = gm_f_by_size_c3ckrn6(((uint32_t)26360ULL), t82);
                    gm_l20 = t83;
                } else {
                    gm_t46lmulm8gaj3 t84;
                    memset(&t84, 0, sizeof t84);
                    F.ret = t84;
                    goto gm_fret;
                    gm_l20 = ((uint32_t)0);
                }
                uint32_t t85 = gm_l20;
                gm_l17 = t85;
                goto gm_lb7;
            }
gm_lb9:;
            {
                uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t87 = (uint8_t)(t86 == ((uint8_t)2ULL));
                if (!t87) {
                    goto gm_lb10;
                }
                gm_t9qkh0rsooc8d t88 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 1));
                gm_l11 = t88;
                {
                    {
                        gm_closure t89 = gm_l8;
                        gm_t9qkh0rsooc8d t90 = gm_l11;
                        gm_closure t91 = t89;
                        gm_node *ccx92 = t91.cx;
                        void * t93 = t91.code;
                        uint8_t t94;
                        if (GM_PTR_TAGGED(t93)) {
                            t94 = ((uint8_t (*)(gm_t9qkh0rsooc8d))GM_PTR_UNTAG(t93))(t90);
                        } else {
                            t94 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t9qkh0rsooc8d))t93)(t91.env, ccx92, NULL, t90);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        if (!t94) {
                            goto gm_lb12;
                        }
                        uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t96 = ((t95 == ((uint64_t)2ULL)));
                        if (!t96) {
                            goto gm_lb12;
                        }
                        gm_l21 = ((uint32_t)26325ULL);
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_t46lmulm8gaj3 t97;
                    memset(&t97, 0, sizeof t97);
                    F.ret = t97;
                    goto gm_fret;
                    gm_l21 = ((uint32_t)0);
                }
gm_lb11:;
                uint32_t t98 = gm_l21;
                gm_l17 = t98;
                goto gm_lb7;
            }
gm_lb10:;
            {
                uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t100 = (uint8_t)(t99 == ((uint8_t)7ULL));
                if (!t100) {
                    goto gm_lb13;
                }
                gm_l17 = ((uint32_t)26331ULL);
                goto gm_lb7;
            }
gm_lb13:;
            {
                uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t102 = (uint8_t)(t101 == ((uint8_t)8ULL));
                if (!t102) {
                    goto gm_lb14;
                }
                gm_l17 = ((uint32_t)26347ULL);
                goto gm_lb7;
            }
gm_lb14:;
            {
                uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t104 = (uint8_t)(t103 == ((uint8_t)9ULL));
                if (!t104) {
                    goto gm_lb15;
                }
                gm_l17 = ((uint32_t)26351ULL);
                goto gm_lb7;
            }
gm_lb15:;
            {
                gm_t46lmulm8gaj3 t105;
                memset(&t105, 0, sizeof t105);
                F.ret = t105;
                goto gm_fret;
            }
gm_lb16:;
            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 100, 9);
        }
gm_lb7:;
        uint32_t t106 = gm_l17;
        F.l12 = t106;
    }
    uint32_t t107 = F.l12;
    F.l12 = t107;
    void * t108 = F.l0;
    gm_t88rcucg1b7uk t109 = gm_l1;
    uint64_t t110 = gm_l5;
    gm_closure t111 = ((gm_closure){(void *)gm_f_fn_upuacev, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t112 = gm_f_make_parts_of_q6qd71g_s8bq5vr((void *)NULL, cx, NULL, t108, t109, t110, t111);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t113;
    GM_ST(uint8_t, (uint8_t *)&t113 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t113 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t113), t112);
    ((uint8_t *)&t113)[8] = 1;
    F.ret = t113;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_binary_simd_s46ttnb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_ts6oqppjh0ba3 a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_binary_simd_s46ttnb F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_ts6oqppjh0ba3 gm_l2; /* op */
    uint64_t gm_l5; /* n */
    gm_tgfvecdm744qn gm_l6; /* l */
    uint32_t gm_l7; /* p */
    gm_closure gm_l8; /* wraps */
    gm_t9qkh0rsooc8d gm_l9; /* fl */
    gm_t9qkh0rsooc8d gm_l10; /* fl */
    gm_t9qkh0rsooc8d gm_l11; /* fl */
    GM_STACK_CHECK(&F, 757u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    F.l4 = a4;
    gm_tf5srh4mp4b3i gm_l13;
    gm_tismvprs8r13f gm_l14;
    gm_t71g51ji7lh3m gm_l15;
    uint32_t gm_l16;
    uint32_t gm_l17;
    uint32_t gm_l18;
    uint32_t gm_l19;
    uint32_t gm_l20;
    uint32_t gm_l21;
    void * t18 = F.l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    gm_t88rcucg1b7uk t20 = gm_l1;
    gm_tf5srh4mp4b3i t21 = gm_f_parts_of_a7b164m_sso7d0d((void *)NULL, cx, NULL, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t21;
    uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
    if (t22) {
        uint64_t t23 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
        gm_l5 = t23;
    } else {
        gm_t46lmulm8gaj3 t24;
        memset(&t24, 0, sizeof t24);
        F.ret = t24;
        goto gm_fret;
    }
    {
        void * t25 = F.l0;
        void * t26 = GM_LD(void *, ((uint8_t *)t25));
        void * t27 = F.l0;
        void * t28 = GM_LD(void *, ((uint8_t *)t27));
        gm_t88rcucg1b7uk t29 = gm_l1;
        gm_f_lanes_of_g09btv8_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t28, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l14) + 8));
        gm_f_lane_kind_1v1s1u3_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t26, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l15))[16] != 0);
    if (t31) {
        gm_tgfvecdm744qn t32 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l15));
        gm_l6 = t32;
    } else {
        gm_t46lmulm8gaj3 t33;
        memset(&t33, 0, sizeof t33);
        F.ret = t33;
        goto gm_fret;
    }
    uint8_t t34 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
    if (t34) {
        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint8_t t36 = ((t35 == ((uint64_t)8ULL)));
        if (t36) {
            gm_l7 = ((uint32_t)26112ULL);
        } else {
            gm_l7 = ((uint32_t)0ULL);
        }
        {
            {
                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)0ULL));
                if (!t38) {
                    goto gm_lb2;
                }
                uint32_t t39 = gm_l7;
                uint32_t t40 = (uint32_t)(t39 | ((uint32_t)88ULL));
                gm_l16 = t40;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)1ULL));
                if (!t42) {
                    goto gm_lb3;
                }
                uint32_t t43 = gm_l7;
                uint32_t t44 = (uint32_t)(t43 | ((uint32_t)92ULL));
                gm_l16 = t44;
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t46 = (uint8_t)(t45 == ((uint8_t)2ULL));
                if (!t46) {
                    goto gm_lb4;
                }
                uint32_t t47 = gm_l7;
                uint32_t t48 = (uint32_t)(t47 | ((uint32_t)89ULL));
                gm_l16 = t48;
                goto gm_lb1;
            }
gm_lb4:;
            {
                uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t50 = (uint8_t)(t49 == ((uint8_t)4ULL));
                if (!t50) {
                    goto gm_lb5;
                }
                uint32_t t51 = gm_l7;
                uint32_t t52 = (uint32_t)(t51 | ((uint32_t)94ULL));
                gm_l16 = t52;
                goto gm_lb1;
            }
gm_lb5:;
            {
                gm_t46lmulm8gaj3 t53;
                memset(&t53, 0, sizeof t53);
                F.ret = t53;
                goto gm_fret;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 90, 9);
        }
gm_lb1:;
        uint32_t t54 = gm_l16;
        F.l12 = t54;
    } else {
        gm_closure t55 = ((gm_closure){(void *)gm_f_wraps_3ckur9c, (void *)&F.h, cx});
        gm_l8 = t55;
        {
            {
                uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t57 = (uint8_t)(t56 == ((uint8_t)0ULL));
                if (!t57) {
                    goto gm_lb8;
                }
                gm_t9qkh0rsooc8d t58 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 1));
                gm_l9 = t58;
                gm_closure t59 = gm_l8;
                gm_t9qkh0rsooc8d t60 = gm_l9;
                gm_closure t61 = t59;
                gm_node *ccx62 = t61.cx;
                void * t63 = t61.code;
                uint8_t t64;
                if (GM_PTR_TAGGED(t63)) {
                    t64 = ((uint8_t (*)(gm_t9qkh0rsooc8d))GM_PTR_UNTAG(t63))(t60);
                } else {
                    t64 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t9qkh0rsooc8d))t63)(t61.env, ccx62, NULL, t60);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t65 = (uint8_t)!t64;
                if (t65) {
                    gm_t46lmulm8gaj3 t66;
                    memset(&t66, 0, sizeof t66);
                    F.ret = t66;
                    goto gm_fret;
                    gm_l18 = ((uint32_t)0);
                } else {
                    uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t68 = ((t67 == ((uint64_t)8ULL)));
                    if (t68) {
                        gm_l19 = ((uint32_t)26324ULL);
                    } else {
                        uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint32_t t70 = gm_f_by_size_c3ckrn6(((uint32_t)26364ULL), t69);
                        gm_l19 = t70;
                    }
                    uint32_t t71 = gm_l19;
                    gm_l18 = t71;
                }
                uint32_t t72 = gm_l18;
                gm_l17 = t72;
                goto gm_lb7;
            }
gm_lb8:;
            {
                uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t74 = (uint8_t)(t73 == ((uint8_t)1ULL));
                if (!t74) {
                    goto gm_lb9;
                }
                gm_t9qkh0rsooc8d t75 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 1));
                gm_l10 = t75;
                gm_closure t76 = gm_l8;
                gm_t9qkh0rsooc8d t77 = gm_l10;
                gm_closure t78 = t76;
                gm_node *ccx79 = t78.cx;
                void * t80 = t78.code;
                uint8_t t81;
                if (GM_PTR_TAGGED(t80)) {
                    t81 = ((uint8_t (*)(gm_t9qkh0rsooc8d))GM_PTR_UNTAG(t80))(t77);
                } else {
                    t81 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t9qkh0rsooc8d))t80)(t78.env, ccx79, NULL, t77);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                if (t81) {
                    uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint32_t t83 = gm_f_by_size_c3ckrn6(((uint32_t)26360ULL), t82);
                    gm_l20 = t83;
                } else {
                    gm_t46lmulm8gaj3 t84;
                    memset(&t84, 0, sizeof t84);
                    F.ret = t84;
                    goto gm_fret;
                    gm_l20 = ((uint32_t)0);
                }
                uint32_t t85 = gm_l20;
                gm_l17 = t85;
                goto gm_lb7;
            }
gm_lb9:;
            {
                uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t87 = (uint8_t)(t86 == ((uint8_t)2ULL));
                if (!t87) {
                    goto gm_lb10;
                }
                gm_t9qkh0rsooc8d t88 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 1));
                gm_l11 = t88;
                {
                    {
                        gm_closure t89 = gm_l8;
                        gm_t9qkh0rsooc8d t90 = gm_l11;
                        gm_closure t91 = t89;
                        gm_node *ccx92 = t91.cx;
                        void * t93 = t91.code;
                        uint8_t t94;
                        if (GM_PTR_TAGGED(t93)) {
                            t94 = ((uint8_t (*)(gm_t9qkh0rsooc8d))GM_PTR_UNTAG(t93))(t90);
                        } else {
                            t94 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t9qkh0rsooc8d))t93)(t91.env, ccx92, NULL, t90);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        if (!t94) {
                            goto gm_lb12;
                        }
                        uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t96 = ((t95 == ((uint64_t)2ULL)));
                        if (!t96) {
                            goto gm_lb12;
                        }
                        gm_l21 = ((uint32_t)26325ULL);
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_t46lmulm8gaj3 t97;
                    memset(&t97, 0, sizeof t97);
                    F.ret = t97;
                    goto gm_fret;
                    gm_l21 = ((uint32_t)0);
                }
gm_lb11:;
                uint32_t t98 = gm_l21;
                gm_l17 = t98;
                goto gm_lb7;
            }
gm_lb10:;
            {
                uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t100 = (uint8_t)(t99 == ((uint8_t)7ULL));
                if (!t100) {
                    goto gm_lb13;
                }
                gm_l17 = ((uint32_t)26331ULL);
                goto gm_lb7;
            }
gm_lb13:;
            {
                uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t102 = (uint8_t)(t101 == ((uint8_t)8ULL));
                if (!t102) {
                    goto gm_lb14;
                }
                gm_l17 = ((uint32_t)26347ULL);
                goto gm_lb7;
            }
gm_lb14:;
            {
                uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t104 = (uint8_t)(t103 == ((uint8_t)9ULL));
                if (!t104) {
                    goto gm_lb15;
                }
                gm_l17 = ((uint32_t)26351ULL);
                goto gm_lb7;
            }
gm_lb15:;
            {
                gm_t46lmulm8gaj3 t105;
                memset(&t105, 0, sizeof t105);
                F.ret = t105;
                goto gm_fret;
            }
gm_lb16:;
            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 100, 9);
        }
gm_lb7:;
        uint32_t t106 = gm_l17;
        F.l12 = t106;
    }
    uint32_t t107 = F.l12;
    F.l12 = t107;
    void * t108 = F.l0;
    gm_t88rcucg1b7uk t109 = gm_l1;
    uint64_t t110 = gm_l5;
    gm_closure t111 = ((gm_closure){(void *)gm_f_fn_upuacev, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t112 = gm_f_make_parts_of_q6qd71g_sso7d0d((void *)NULL, cx, NULL, t108, t109, t110, t111);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t113;
    GM_ST(uint8_t, (uint8_t *)&t113 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t113 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t113), t112);
    ((uint8_t *)&t113)[8] = 1;
    F.ret = t113;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_by_size_c3ckrn6(uint32_t a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_by_size_c3ckrn6 F;
    uint32_t gm_l0; /* base */
    uint64_t gm_l1; /* size */
    GM_STACK_CHECK_SHALLOW(&F, 63u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l2;
    uint32_t t7 = gm_l0;
    {
        {
            uint64_t t8 = gm_l1;
            uint8_t t9 = ((t8 == ((uint64_t)1ULL)));
            if (!t9) {
                goto gm_lb2;
            }
            gm_l2 = ((uint32_t)0ULL);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint64_t t10 = gm_l1;
            uint8_t t11 = ((t10 == ((uint64_t)2ULL)));
            if (!t11) {
                goto gm_lb3;
            }
            gm_l2 = ((uint32_t)1ULL);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint64_t t12 = gm_l1;
            uint8_t t13 = ((t12 == ((uint64_t)4ULL)));
            if (!t13) {
                goto gm_lb4;
            }
            gm_l2 = ((uint32_t)2ULL);
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_l2 = ((uint32_t)3ULL);
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 43, 55);
    }
gm_lb1:;
    uint32_t t14 = gm_l2;
    uint32_t r15; bool o16 = __builtin_add_overflow(t7, t14, &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 43, 47);
    uint32_t t17 = r15;
    F.ret = t17;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_compare_simd_r8hjr61(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, uint32_t a4, uint32_t a5) {
    struct gm_fr_compare_simd_r8hjr61 F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    gm_t15hmfia7l7vj gm_l3; /* op */
    uint32_t gm_l4; /* x */
    uint32_t gm_l5; /* y */
    gm_tismvprs8r13f gm_l6; /* lanes */
    uint64_t gm_l7; /* n */
    gm_tgfvecdm744qn gm_l8; /* l */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    uint32_t gm_l13; /* p */
    GM_STACK_CHECK(&F, 665u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tf5srh4mp4b3i gm_l14;
    gm_t71g51ji7lh3m gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_t9805qtonbsag gm_l18;
    {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        gm_t88rcucg1b7uk t9 = gm_l2;
        gm_f_lanes_of_g09btv8((void *)&gm_l6, (void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t10 = gm_l0;
    void * t11 = GM_LD(void *, ((uint8_t *)t10));
    gm_t88rcucg1b7uk t12 = gm_l2;
    gm_tf5srh4mp4b3i t13 = gm_f_parts_of_a7b164m((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t13;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
        gm_l7 = t15;
    } else {
        gm_t46lmulm8gaj3 t16;
        memset(&t16, 0, sizeof t16);
        F.ret = t16;
        goto gm_fret;
    }
    {
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
        gm_f_lane_kind_1v1s1u3((void *)&gm_l15, (void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l15))[16] != 0);
    if (t20) {
        gm_tgfvecdm744qn t21 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l15));
        gm_l8 = t21;
    } else {
        gm_t46lmulm8gaj3 t22;
        memset(&t22, 0, sizeof t22);
        F.ret = t22;
        goto gm_fret;
    }
    uint8_t t23 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
    uint8_t t24 = (uint8_t)!t23;
    if (t24) {
        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
        uint8_t t26 = ((t25 == ((uint64_t)8ULL)));
        gm_l17 = t26;
    } else {
        gm_l17 = ((uint8_t)0);
    }
    uint8_t t27 = gm_l17;
    if (t27) {
        gm_l16 = ((uint8_t)1);
    } else {
        uint64_t t28 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_tksdpd0j2e9hn t29;
        GM_ST(uint64_t, ((uint8_t *)&t29 + 0), ((uint64_t)2ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 8), ((uint64_t)4ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 16), ((uint64_t)8ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 24), ((uint64_t)16ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 32), ((uint64_t)32ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 40), ((uint64_t)64ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 48), ((uint64_t)128ULL));
        uint8_t t30 = 0;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 0, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 8, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 16, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 24, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 32, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 40, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 48, ((uint8_t *)&t28))) t30 = 1;
        uint8_t t31 = (uint8_t)(!t30);
        gm_l16 = t31;
    }
    uint8_t t32 = gm_l16;
    if (t32) {
        gm_t46lmulm8gaj3 t33;
        memset(&t33, 0, sizeof t33);
        F.ret = t33;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t34;
        gm_f_list_go2qg0b((void *)&t34, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t34;
    }
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t35 = gm_l7;
    gm_l10 = t35;
    {
        for (;;) {
            uint64_t t36 = gm_l11;
            uint64_t t37 = gm_l10;
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t39 = gm_l11;
                        gm_l12 = t39;
                        void * t40 = gm_l0;
                        uint32_t t41 = gm_l4;
                        uint64_t t42 = gm_l12;
                        uint32_t t43 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t40, t41, t42);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t43;
                        void * t44 = (void *)((uint8_t *)&F.l9);
                        void * t45 = gm_l0;
                        gm_tgfvecdm744qn t46 = gm_l8;
                        gm_t15hmfia7l7vj t47 = gm_l3;
                        uint32_t t48 = gm_l13;
                        void * t49 = gm_l0;
                        uint32_t t50 = gm_l5;
                        uint64_t t51 = gm_l12;
                        uint32_t t52 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t49, t50, t51);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t9805qtonbsag t53 = gm_f_lanes_compare_nboj9bu((void *)NULL, cx, NULL, t45, t46, t47, t48, t52);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l18 = t53;
                        uint8_t t54 = (uint8_t)((((uint8_t *)&gm_l18))[4] != 0);
                        if (!t54) gm_trap("unwrap of null", gm_srcpup0bch340j5, 213, 17);
                        uint32_t t55 = GM_LD(uint32_t, ((uint8_t *)&gm_l18));
                        gm_b0_1 t56 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t44, t55);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 211, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t57 = gm_l11;
            uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t58;
        }
    }
gm_lb1:;
    void * t59 = gm_l0;
    gm_t88rcucg1b7uk t60 = gm_l1;
    uint64_t t61 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
    gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
    gm_tj2m9dbh1ekv6 t64 = gm_f_pack_mask_94qkj7p((void *)NULL, cx, NULL, t59, t60, t61, t62, t63);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t65;
    GM_ST(uint8_t, (uint8_t *)&t65 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t65 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t65), t64);
    ((uint8_t *)&t65)[8] = 1;
    F.ret = t65;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_compare_simd_r8hjr61_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, uint32_t a4, uint32_t a5) {
    struct gm_fr_compare_simd_r8hjr61 F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    gm_t15hmfia7l7vj gm_l3; /* op */
    uint32_t gm_l4; /* x */
    uint32_t gm_l5; /* y */
    gm_tismvprs8r13f gm_l6; /* lanes */
    uint64_t gm_l7; /* n */
    gm_tgfvecdm744qn gm_l8; /* l */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    uint32_t gm_l13; /* p */
    GM_STACK_CHECK(&F, 665u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tf5srh4mp4b3i gm_l14;
    gm_t71g51ji7lh3m gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_t9805qtonbsag gm_l18;
    {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        gm_t88rcucg1b7uk t9 = gm_l2;
        gm_f_lanes_of_g09btv8_s8bq5vr((void *)&gm_l6, (void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t10 = gm_l0;
    void * t11 = GM_LD(void *, ((uint8_t *)t10));
    gm_t88rcucg1b7uk t12 = gm_l2;
    gm_tf5srh4mp4b3i t13 = gm_f_parts_of_a7b164m_s8bq5vr((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t13;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
        gm_l7 = t15;
    } else {
        gm_t46lmulm8gaj3 t16;
        memset(&t16, 0, sizeof t16);
        F.ret = t16;
        goto gm_fret;
    }
    {
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
        gm_f_lane_kind_1v1s1u3_s8bq5vr((void *)&gm_l15, (void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l15))[16] != 0);
    if (t20) {
        gm_tgfvecdm744qn t21 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l15));
        gm_l8 = t21;
    } else {
        gm_t46lmulm8gaj3 t22;
        memset(&t22, 0, sizeof t22);
        F.ret = t22;
        goto gm_fret;
    }
    uint8_t t23 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
    uint8_t t24 = (uint8_t)!t23;
    if (t24) {
        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
        uint8_t t26 = ((t25 == ((uint64_t)8ULL)));
        gm_l17 = t26;
    } else {
        gm_l17 = ((uint8_t)0);
    }
    uint8_t t27 = gm_l17;
    if (t27) {
        gm_l16 = ((uint8_t)1);
    } else {
        uint64_t t28 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_tksdpd0j2e9hn t29;
        GM_ST(uint64_t, ((uint8_t *)&t29 + 0), ((uint64_t)2ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 8), ((uint64_t)4ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 16), ((uint64_t)8ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 24), ((uint64_t)16ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 32), ((uint64_t)32ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 40), ((uint64_t)64ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 48), ((uint64_t)128ULL));
        uint8_t t30 = 0;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 0, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 8, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 16, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 24, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 32, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 40, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 48, ((uint8_t *)&t28))) t30 = 1;
        uint8_t t31 = (uint8_t)(!t30);
        gm_l16 = t31;
    }
    uint8_t t32 = gm_l16;
    if (t32) {
        gm_t46lmulm8gaj3 t33;
        memset(&t33, 0, sizeof t33);
        F.ret = t33;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t34;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t34, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t34;
    }
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t35 = gm_l7;
    gm_l10 = t35;
    {
        for (;;) {
            uint64_t t36 = gm_l11;
            uint64_t t37 = gm_l10;
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t39 = gm_l11;
                        gm_l12 = t39;
                        void * t40 = gm_l0;
                        uint32_t t41 = gm_l4;
                        uint64_t t42 = gm_l12;
                        uint32_t t43 = gm_f_part_h2lj4gp_s8bq5vr((void *)NULL, cx, NULL, t40, t41, t42);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t43;
                        void * t44 = (void *)((uint8_t *)&F.l9);
                        void * t45 = gm_l0;
                        gm_tgfvecdm744qn t46 = gm_l8;
                        gm_t15hmfia7l7vj t47 = gm_l3;
                        uint32_t t48 = gm_l13;
                        void * t49 = gm_l0;
                        uint32_t t50 = gm_l5;
                        uint64_t t51 = gm_l12;
                        uint32_t t52 = gm_f_part_h2lj4gp_s8bq5vr((void *)NULL, cx, NULL, t49, t50, t51);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t9805qtonbsag t53 = gm_f_lanes_compare_nboj9bu_s8bq5vr((void *)NULL, cx, NULL, t45, t46, t47, t48, t52);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l18 = t53;
                        uint8_t t54 = (uint8_t)((((uint8_t *)&gm_l18))[4] != 0);
                        if (!t54) gm_trap("unwrap of null", gm_srcpup0bch340j5, 213, 17);
                        uint32_t t55 = GM_LD(uint32_t, ((uint8_t *)&gm_l18));
                        gm_b0_1 t56 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t44, t55);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 211, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t57 = gm_l11;
            uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t58;
        }
    }
gm_lb1:;
    void * t59 = gm_l0;
    gm_t88rcucg1b7uk t60 = gm_l1;
    uint64_t t61 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
    gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
    gm_tj2m9dbh1ekv6 t64 = gm_f_pack_mask_94qkj7p_s8bq5vr((void *)NULL, cx, NULL, t59, t60, t61, t62, t63);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t65;
    GM_ST(uint8_t, (uint8_t *)&t65 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t65 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t65), t64);
    ((uint8_t *)&t65)[8] = 1;
    F.ret = t65;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_compare_simd_r8hjr61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, uint32_t a4, uint32_t a5) {
    struct gm_fr_compare_simd_r8hjr61 F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    gm_t15hmfia7l7vj gm_l3; /* op */
    uint32_t gm_l4; /* x */
    uint32_t gm_l5; /* y */
    gm_tismvprs8r13f gm_l6; /* lanes */
    uint64_t gm_l7; /* n */
    gm_tgfvecdm744qn gm_l8; /* l */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    uint32_t gm_l13; /* p */
    GM_STACK_CHECK(&F, 665u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tf5srh4mp4b3i gm_l14;
    gm_t71g51ji7lh3m gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_t9805qtonbsag gm_l18;
    {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        gm_t88rcucg1b7uk t9 = gm_l2;
        gm_f_lanes_of_g09btv8_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t10 = gm_l0;
    void * t11 = GM_LD(void *, ((uint8_t *)t10));
    gm_t88rcucg1b7uk t12 = gm_l2;
    gm_tf5srh4mp4b3i t13 = gm_f_parts_of_a7b164m_sso7d0d((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t13;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
        gm_l7 = t15;
    } else {
        gm_t46lmulm8gaj3 t16;
        memset(&t16, 0, sizeof t16);
        F.ret = t16;
        goto gm_fret;
    }
    {
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
        gm_f_lane_kind_1v1s1u3_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l15))[16] != 0);
    if (t20) {
        gm_tgfvecdm744qn t21 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l15));
        gm_l8 = t21;
    } else {
        gm_t46lmulm8gaj3 t22;
        memset(&t22, 0, sizeof t22);
        F.ret = t22;
        goto gm_fret;
    }
    uint8_t t23 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
    uint8_t t24 = (uint8_t)!t23;
    if (t24) {
        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
        uint8_t t26 = ((t25 == ((uint64_t)8ULL)));
        gm_l17 = t26;
    } else {
        gm_l17 = ((uint8_t)0);
    }
    uint8_t t27 = gm_l17;
    if (t27) {
        gm_l16 = ((uint8_t)1);
    } else {
        uint64_t t28 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_tksdpd0j2e9hn t29;
        GM_ST(uint64_t, ((uint8_t *)&t29 + 0), ((uint64_t)2ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 8), ((uint64_t)4ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 16), ((uint64_t)8ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 24), ((uint64_t)16ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 32), ((uint64_t)32ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 40), ((uint64_t)64ULL));
        GM_ST(uint64_t, ((uint8_t *)&t29 + 48), ((uint64_t)128ULL));
        uint8_t t30 = 0;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 0, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 8, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 16, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 24, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 32, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 40, ((uint8_t *)&t28))) t30 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t29) + 48, ((uint8_t *)&t28))) t30 = 1;
        uint8_t t31 = (uint8_t)(!t30);
        gm_l16 = t31;
    }
    uint8_t t32 = gm_l16;
    if (t32) {
        gm_t46lmulm8gaj3 t33;
        memset(&t33, 0, sizeof t33);
        F.ret = t33;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t34;
        gm_f_list_go2qg0b_sso7d0d((void *)&t34, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t34;
    }
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t35 = gm_l7;
    gm_l10 = t35;
    {
        for (;;) {
            uint64_t t36 = gm_l11;
            uint64_t t37 = gm_l10;
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t39 = gm_l11;
                        gm_l12 = t39;
                        void * t40 = gm_l0;
                        uint32_t t41 = gm_l4;
                        uint64_t t42 = gm_l12;
                        uint32_t t43 = gm_f_part_h2lj4gp_sso7d0d((void *)NULL, cx, NULL, t40, t41, t42);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t43;
                        void * t44 = (void *)((uint8_t *)&F.l9);
                        void * t45 = gm_l0;
                        gm_tgfvecdm744qn t46 = gm_l8;
                        gm_t15hmfia7l7vj t47 = gm_l3;
                        uint32_t t48 = gm_l13;
                        void * t49 = gm_l0;
                        uint32_t t50 = gm_l5;
                        uint64_t t51 = gm_l12;
                        uint32_t t52 = gm_f_part_h2lj4gp_sso7d0d((void *)NULL, cx, NULL, t49, t50, t51);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t9805qtonbsag t53 = gm_f_lanes_compare_nboj9bu_sso7d0d((void *)NULL, cx, NULL, t45, t46, t47, t48, t52);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l18 = t53;
                        uint8_t t54 = (uint8_t)((((uint8_t *)&gm_l18))[4] != 0);
                        if (!t54) gm_trap("unwrap of null", gm_srcpup0bch340j5, 213, 17);
                        uint32_t t55 = GM_LD(uint32_t, ((uint8_t *)&gm_l18));
                        gm_b0_1 t56 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t44, t55);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 211, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t57 = gm_l11;
            uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t58;
        }
    }
gm_lb1:;
    void * t59 = gm_l0;
    gm_t88rcucg1b7uk t60 = gm_l1;
    uint64_t t61 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
    gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
    gm_tj2m9dbh1ekv6 t64 = gm_f_pack_mask_94qkj7p_sso7d0d((void *)NULL, cx, NULL, t59, t60, t61, t62, t63);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t65;
    GM_ST(uint8_t, (uint8_t *)&t65 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t65 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t65), t64);
    ((uint8_t *)&t65)[8] = 1;
    F.ret = t65;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint32_t gm_f_flip_7knmlis(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
extern __attribute__((aligned(4))) uint32_t gm_f_fn_18ntaic(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) uint32_t gm_f_fn_47pprca(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_fn_47pprca F;
    gm_closure gm_l1; /* at */
    uint32_t gm_l2; /* p */
    uint32_t gm_l3; /* q */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* j */
    uint32_t gm_l6; /* p */
    uint32_t gm_l7; /* q */
    GM_STACK_CHECK(&F, 1293u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    uint32_t gm_l8;
    gm_t2lqu8jsj511d gm_l9;
    gm_closure t6 = ((gm_closure){(void *)gm_f_at_oov2rmq, (void *)&F.h, cx});
    gm_l1 = t6;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l8) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)8ULL)));
    if (t8) {
        gm_closure t9 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l13));
        gm_closure t10 = gm_l1;
        gm_closure t11 = t10;
        gm_node *ccx12 = t11.cx;
        void * t13 = t11.code;
        uint64_t t14;
        if (GM_PTR_TAGGED(t13)) {
            t14 = ((uint64_t (*)(uint64_t))GM_PTR_UNTAG(t13))(((uint64_t)0ULL));
        } else {
            t14 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint64_t))t13)(t11.env, ccx12, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t15 = t9;
        gm_node *ccx16 = t15.cx;
        gm_node cn17; { gm_node *f = gm_find(cx, 587034433); if (f) { cn17 = *f; cn17.next = ccx16; ccx16 = &cn17; } }
        void * t18 = t15.code;
        uint32_t t19;
        if (GM_PTR_TAGGED(t18)) {
            t19 = ((uint32_t (*)(uint64_t))GM_PTR_UNTAG(t18))(t14);
        } else {
            t19 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint64_t))t18)(t15.env, ccx16, NULL, t14);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t19;
        gm_closure t20 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l13));
        gm_closure t21 = gm_l1;
        gm_closure t22 = t21;
        gm_node *ccx23 = t22.cx;
        void * t24 = t22.code;
        uint64_t t25;
        if (GM_PTR_TAGGED(t24)) {
            t25 = ((uint64_t (*)(uint64_t))GM_PTR_UNTAG(t24))(((uint64_t)1ULL));
        } else {
            t25 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint64_t))t24)(t22.env, ccx23, NULL, ((uint64_t)1ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t26 = t20;
        gm_node *ccx27 = t26.cx;
        gm_node cn28; { gm_node *f = gm_find(cx, 587034433); if (f) { cn28 = *f; cn28.next = ccx27; ccx27 = &cn28; } }
        void * t29 = t26.code;
        uint32_t t30;
        if (GM_PTR_TAGGED(t29)) {
            t30 = ((uint32_t (*)(uint64_t))GM_PTR_UNTAG(t29))(t25);
        } else {
            t30 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint64_t))t29)(t26.env, ccx27, NULL, t25);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t30;
        gm_closure t31 = gm_l1;
        gm_closure t32 = t31;
        gm_node *ccx33 = t32.cx;
        void * t34 = t32.code;
        uint64_t t35;
        if (GM_PTR_TAGGED(t34)) {
            t35 = ((uint64_t (*)(uint64_t))GM_PTR_UNTAG(t34))(((uint64_t)0ULL));
        } else {
            t35 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint64_t))t34)(t32.env, ccx33, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 317, 27);
        uint64_t t36 = (uint64_t)(t35 % ((uint64_t)2ULL));
        gm_closure t37 = gm_l1;
        gm_closure t38 = t37;
        gm_node *ccx39 = t38.cx;
        void * t40 = t38.code;
        uint64_t t41;
        if (GM_PTR_TAGGED(t40)) {
            t41 = ((uint64_t (*)(uint64_t))GM_PTR_UNTAG(t40))(((uint64_t)1ULL));
        } else {
            t41 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint64_t))t40)(t38.env, ccx39, NULL, ((uint64_t)1ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 317, 38);
        uint64_t t42 = (uint64_t)(t41 % ((uint64_t)2ULL));
        gm_t2lqu8jsj511d t43;
        GM_ST(uint64_t, ((uint8_t *)&t43 + 0), t36);
        GM_ST(uint64_t, ((uint8_t *)&t43 + 8), t42);
        gm_l9 = t43;
        {
            {
                uint64_t t44 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                uint8_t t45 = ((t44 == ((uint64_t)0ULL)));
                if (!t45) {
                    goto gm_lb2;
                }
                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint8_t t47 = ((t46 == ((uint64_t)0ULL)));
                if (!t47) {
                    goto gm_lb2;
                }
                void * t48 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l0));
                uint32_t t49 = gm_l2;
                uint32_t t50 = gm_l3;
                uint32_t t51 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t48, ((uint32_t)26132ULL), t49, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t51;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint64_t t52 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                uint8_t t53 = ((t52 == ((uint64_t)1ULL)));
                if (!t53) {
                    goto gm_lb3;
                }
                uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint8_t t55 = ((t54 == ((uint64_t)1ULL)));
                if (!t55) {
                    goto gm_lb3;
                }
                void * t56 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l0));
                uint32_t t57 = gm_l2;
                uint32_t t58 = gm_l3;
                uint32_t t59 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t56, ((uint32_t)26133ULL), t57, t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t59;
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint64_t t60 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                gm_l4 = t60;
                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                gm_l5 = t61;
                void * t62 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l0));
                uint32_t t63 = gm_l2;
                uint32_t t64 = gm_l3;
                uint64_t t65 = gm_l4;
                uint64_t t66 = gm_l5;
                unsigned __int128 n67 = (unsigned __int128)((uint64_t)1ULL);
                if (n67 >= 64) gm_trap_shift((uint64_t)n67, "u64", gm_srcpup0bch340j5, 320, 56);
                uint64_t r68 = (uint64_t)((uint64_t)t66 << (int)n67);
                bool o69 = (uint64_t)(r68 >> (int)n67) != t66;
                if (o69) gm_trap("integer overflow in `<<`", gm_srcpup0bch340j5, 320, 56);
                uint64_t t70 = r68;
                uint64_t t71 = (uint64_t)(t65 | t70);
                if (!((uint64_t)(t71) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcpup0bch340j5, 320, 51);
                int64_t t72 = (int64_t)t71;
                uint32_t t73 = gm_f_vop_imm_9tpp4vg((void *)NULL, cx, NULL, t62, ((uint32_t)26310ULL), t63, t64, t72);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t73;
                goto gm_lb1;
            }
gm_lb4:;
            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 317, 20);
        }
gm_lb1:;
        uint32_t t74 = gm_l8;
        F.ret = t74;
        goto gm_fret;
    }
    gm_closure t75 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l13));
    gm_closure t76 = gm_l1;
    gm_closure t77 = t76;
    gm_node *ccx78 = t77.cx;
    void * t79 = t77.code;
    uint64_t t80;
    if (GM_PTR_TAGGED(t79)) {
        t80 = ((uint64_t (*)(uint64_t))GM_PTR_UNTAG(t79))(((uint64_t)0ULL));
    } else {
        t80 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint64_t))t79)(t77.env, ccx78, NULL, ((uint64_t)0ULL));
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t81 = t75;
    gm_node *ccx82 = t81.cx;
    gm_node cn83; { gm_node *f = gm_find(cx, 587034433); if (f) { cn83 = *f; cn83.next = ccx82; ccx82 = &cn83; } }
    void * t84 = t81.code;
    uint32_t t85;
    if (GM_PTR_TAGGED(t84)) {
        t85 = ((uint32_t (*)(uint64_t))GM_PTR_UNTAG(t84))(t80);
    } else {
        t85 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint64_t))t84)(t81.env, ccx82, NULL, t80);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t85;
    gm_closure t86 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l13));
    gm_closure t87 = gm_l1;
    gm_closure t88 = t87;
    gm_node *ccx89 = t88.cx;
    void * t90 = t88.code;
    uint64_t t91;
    if (GM_PTR_TAGGED(t90)) {
        t91 = ((uint64_t (*)(uint64_t))GM_PTR_UNTAG(t90))(((uint64_t)2ULL));
    } else {
        t91 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint64_t))t90)(t88.env, ccx89, NULL, ((uint64_t)2ULL));
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t92 = t86;
    gm_node *ccx93 = t92.cx;
    gm_node cn94; { gm_node *f = gm_find(cx, 587034433); if (f) { cn94 = *f; cn94.next = ccx93; ccx93 = &cn94; } }
    void * t95 = t92.code;
    uint32_t t96;
    if (GM_PTR_TAGGED(t95)) {
        t96 = ((uint32_t (*)(uint64_t))GM_PTR_UNTAG(t95))(t91);
    } else {
        t96 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint64_t))t95)(t92.env, ccx93, NULL, t91);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t96;
    void * t97 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l0));
    uint32_t t98 = gm_l6;
    uint32_t t99 = gm_l7;
    gm_closure t100 = gm_l1;
    gm_closure t101 = t100;
    gm_node *ccx102 = t101.cx;
    void * t103 = t101.code;
    uint64_t t104;
    if (GM_PTR_TAGGED(t103)) {
        t104 = ((uint64_t (*)(uint64_t))GM_PTR_UNTAG(t103))(((uint64_t)0ULL));
    } else {
        t104 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint64_t))t103)(t101.env, ccx102, NULL, ((uint64_t)0ULL));
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (((uint64_t)4ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 325, 34);
    uint64_t t105 = (uint64_t)(t104 % ((uint64_t)4ULL));
    gm_closure t106 = gm_l1;
    gm_closure t107 = t106;
    gm_node *ccx108 = t107.cx;
    void * t109 = t107.code;
    uint64_t t110;
    if (GM_PTR_TAGGED(t109)) {
        t110 = ((uint64_t (*)(uint64_t))GM_PTR_UNTAG(t109))(((uint64_t)1ULL));
    } else {
        t110 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint64_t))t109)(t107.env, ccx108, NULL, ((uint64_t)1ULL));
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (((uint64_t)4ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 325, 46);
    uint64_t t111 = (uint64_t)(t110 % ((uint64_t)4ULL));
    uint64_t r112; bool o113 = __builtin_mul_overflow(t111, ((uint64_t)4ULL), &r112);
    if (o113) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 325, 46);
    uint64_t t114 = r112;
    uint64_t r115; bool o116 = __builtin_add_overflow(t105, t114, &r115);
    if (o116) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 325, 34);
    uint64_t t117 = r115;
    gm_closure t118 = gm_l1;
    gm_closure t119 = t118;
    gm_node *ccx120 = t119.cx;
    void * t121 = t119.code;
    uint64_t t122;
    if (GM_PTR_TAGGED(t121)) {
        t122 = ((uint64_t (*)(uint64_t))GM_PTR_UNTAG(t121))(((uint64_t)2ULL));
    } else {
        t122 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint64_t))t121)(t119.env, ccx120, NULL, ((uint64_t)2ULL));
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (((uint64_t)4ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 325, 62);
    uint64_t t123 = (uint64_t)(t122 % ((uint64_t)4ULL));
    uint64_t r124; bool o125 = __builtin_mul_overflow(t123, ((uint64_t)16ULL), &r124);
    if (o125) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 325, 62);
    uint64_t t126 = r124;
    uint64_t r127; bool o128 = __builtin_add_overflow(t117, t126, &r127);
    if (o128) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 325, 34);
    uint64_t t129 = r127;
    gm_closure t130 = gm_l1;
    gm_closure t131 = t130;
    gm_node *ccx132 = t131.cx;
    void * t133 = t131.code;
    uint64_t t134;
    if (GM_PTR_TAGGED(t133)) {
        t134 = ((uint64_t (*)(uint64_t))GM_PTR_UNTAG(t133))(((uint64_t)3ULL));
    } else {
        t134 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint64_t))t133)(t131.env, ccx132, NULL, ((uint64_t)3ULL));
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (((uint64_t)4ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 325, 79);
    uint64_t t135 = (uint64_t)(t134 % ((uint64_t)4ULL));
    uint64_t r136; bool o137 = __builtin_mul_overflow(t135, ((uint64_t)64ULL), &r136);
    if (o137) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 325, 79);
    uint64_t t138 = r136;
    uint64_t r139; bool o140 = __builtin_add_overflow(t129, t138, &r139);
    if (o140) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 325, 34);
    uint64_t t141 = r139;
    if (!((uint64_t)(t141) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcpup0bch340j5, 325, 33);
    int64_t t142 = (int64_t)t141;
    uint32_t t143 = gm_f_vop_imm_9tpp4vg((void *)NULL, cx, NULL, t97, ((uint32_t)198ULL), t98, t99, t142);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t143;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_fn_530nk6r(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_fn_530nk6r F;
    uint64_t gm_l0; /* k */
    uint32_t gm_l1; /* w */
    uint32_t gm_l2; /* yes */
    GM_STACK_CHECK(&F, 156u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_select_simd_k0r1eov *)((&F.h)->up))->l8));
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_select_simd_k0r1eov *)((&F.h)->up))->l8) + 8));
    uint64_t t4 = gm_l0;
    uint64_t t5 = (uint64_t)t4;
    if ((uintptr_t)t5 >= (uintptr_t)(t3)) gm_trap_index((uintptr_t)t5, t3, gm_srcpup0bch340j5, 253, 14);
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t2) + (uintptr_t)t5 * 4));
    gm_l1 = t6;
    void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_select_simd_k0r1eov *)((&F.h)->up))->l0));
    void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_select_simd_k0r1eov *)((&F.h)->up))->l0));
    uint32_t t9 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_select_simd_k0r1eov *)((&F.h)->up))->l3));
    uint64_t t10 = gm_l0;
    uint32_t t11 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t8, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t12 = gm_l1;
    uint32_t t13 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t7, ((uint32_t)26331ULL), t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t13;
    void * t14 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_select_simd_k0r1eov *)((&F.h)->up))->l0));
    uint32_t t15 = gm_l2;
    void * t16 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_select_simd_k0r1eov *)((&F.h)->up))->l0));
    uint32_t t17 = gm_l1;
    void * t18 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_select_simd_k0r1eov *)((&F.h)->up))->l0));
    uint32_t t19 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_select_simd_k0r1eov *)((&F.h)->up))->l4));
    uint64_t t20 = gm_l0;
    uint32_t t21 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t18, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t22 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t16, ((uint32_t)26335ULL), t17, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t23 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t14, ((uint32_t)26347ULL), t15, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t23;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_fn_848c2n3(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_fn_848c2n3 F;
    uint64_t gm_l0; /* k */
    gm_t9qkh0rsooc8d gm_l1; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l2; /* <tmp> */
    uint32_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 124u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_map_simd_lc14o5p *)((&F.h)->up))->l0));
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)62ULL));
    gm_l1 = t3;
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)10ULL));
    gm_l2 = t4;
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_map_simd_lc14o5p *)((&F.h)->up))->l6));
    uint32_t t6 = (uint32_t)(t5 | ((uint32_t)81ULL));
    gm_l3 = t6;
    void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_map_simd_lc14o5p *)((&F.h)->up))->l0));
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_map_simd_lc14o5p *)((&F.h)->up))->l3));
    uint64_t t9 = gm_l0;
    uint32_t t10 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t7, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t10;
    gm_t9qkh0rsooc8d t11 = gm_l1;
    gm_t9qkh0rsooc8d t12 = gm_l2;
    gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    uint32_t t15 = gm_l4;
    uint32_t t16 = gm_l3;
    gm_tv02ib90236ti t17;
    GM_ST(uint8_t, (uint8_t *)&t17 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t17 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t17 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 0), t11);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 1), t12);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 2), t13);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 3), t14);
    GM_ST(uint8_t, ((uint8_t *)&t17 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t17 + 8), t15);
    GM_ST(uint32_t, ((uint8_t *)&t17 + 12), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t17 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t17 + 20), t16);
    GM_ST(uint32_t, ((uint8_t *)&t17 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t17 + 32), ((int64_t)0LL));
    uint32_t t18 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t2, &t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t18;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_fn_9rhni7j(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_9rhni7j F;
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_mask_simd_n4ds4rk *)((&F.h)->up))->l0));
    gm_t9qkh0rsooc8d t3 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
    gm_t9qkh0rsooc8d t4 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t5 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_mask_simd_n4ds4rk *)((&F.h)->up))->l5));
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)31ULL));
    gm_tv02ib90236ti t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t8 + 0), t7);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t8 + 1), t3);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t8 + 2), t4);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t8 + 3), t5);
    GM_ST(uint8_t, ((uint8_t *)&t8 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t8 + 8), t6);
    GM_ST(uint32_t, ((uint8_t *)&t8 + 12), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t8 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t8 + 20), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t8 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t8 + 32), ((int64_t)0LL));
    uint32_t t9 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t2, &t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tj2m9dbh1ekv6 t10;
    GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t10 + 4), t9);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fn_b2vjn53(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_fn_b2vjn53 F;
    uint64_t gm_l0; /* k */
    uint32_t gm_l1; /* p */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_least_simd_kgm95at *)((&F.h)->up))->l0));
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_least_simd_kgm95at *)((&F.h)->up))->l3));
    uint64_t t4 = gm_l0;
    uint32_t t5 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t5;
    void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_least_simd_kgm95at *)((&F.h)->up))->l0));
    uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_least_simd_kgm95at *)((&F.h)->up))->l7));
    uint32_t t8 = gm_l1;
    void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_least_simd_kgm95at *)((&F.h)->up))->l0));
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_least_simd_kgm95at *)((&F.h)->up))->l4));
    uint64_t t11 = gm_l0;
    uint32_t t12 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t6, t7, t8, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint32_t gm_f_fn_jhovigu(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern __attribute__((aligned(4))) uint32_t gm_f_fn_qmfn81j(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern __attribute__((aligned(4))) uint32_t gm_f_fn_soujdjj(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fn_upuacev(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_fn_upuacev F;
    uint64_t gm_l0; /* k */
    uint32_t gm_l1; /* p */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_binary_simd_s46ttnb *)((&F.h)->up))->l0));
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_binary_simd_s46ttnb *)((&F.h)->up))->l3));
    uint64_t t4 = gm_l0;
    uint32_t t5 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t5;
    void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_binary_simd_s46ttnb *)((&F.h)->up))->l0));
    uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_binary_simd_s46ttnb *)((&F.h)->up))->l12));
    uint32_t t8 = gm_l1;
    void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_binary_simd_s46ttnb *)((&F.h)->up))->l0));
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_binary_simd_s46ttnb *)((&F.h)->up))->l4));
    uint64_t t11 = gm_l0;
    uint32_t t12 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t6, t7, t8, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_lane_kind_1v1s1u3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_lane_kind_1v1s1u3 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tuglhjjmj2g58 gm_l2; /* n */
    GM_STACK_CHECK(&F, 310u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t71g51ji7lh3m gm_l3;
    gm_tlehlk3mrhb8h gm_l4;
    gm_tqcc6dmlne11b gm_l5;
    gm_t71g51ji7lh3m gm_l6;
    {
        void * t10 = gm_l0;
        gm_t88rcucg1b7uk t11 = gm_l1;
        gm_f_kind_of_3jjrs0s((void *)&gm_l4, t10, GM_CONV(gm_csguankko4lmhd, t11));
    }
    {
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)3ULL));
            if (!t13) {
                goto gm_lb2;
            }
            uint16_t t14 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t15 = ((t14 == ((uint16_t)32ULL)));
            if (!t15) {
                goto gm_lb2;
            }
            gm_tgfvecdm744qn t16;
            GM_ST(uint16_t, (uint8_t *)&t16 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t16 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t16 + 1), ((uint8_t)1));
            GM_ST(uint64_t, ((uint8_t *)&t16 + 8), ((uint64_t)4ULL));
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 20, 0);
            GM_ST(gm_tgfvecdm744qn, ((uint8_t *)&gm_l3), t16);
            ((uint8_t *)&gm_l3)[16] = 1;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)3ULL));
            if (!t18) {
                goto gm_lb3;
            }
            uint16_t t19 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t20 = ((t19 == ((uint16_t)64ULL)));
            if (!t20) {
                goto gm_lb3;
            }
            gm_tgfvecdm744qn t21;
            GM_ST(uint16_t, (uint8_t *)&t21 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t21 + 1), ((uint8_t)1));
            GM_ST(uint64_t, ((uint8_t *)&t21 + 8), ((uint64_t)8ULL));
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 20, 0);
            GM_ST(gm_tgfvecdm744qn, ((uint8_t *)&gm_l3), t21);
            ((uint8_t *)&gm_l3)[16] = 1;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)3ULL));
            if (!t23) {
                goto gm_lb4;
            }
            memset(&gm_l3, 0, sizeof gm_l3);
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)4ULL));
            if (!t25) {
                goto gm_lb5;
            }
            gm_tgfvecdm744qn t26;
            GM_ST(uint16_t, (uint8_t *)&t26 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t26 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t26 + 1), ((uint8_t)0));
            GM_ST(uint64_t, ((uint8_t *)&t26 + 8), ((uint64_t)1ULL));
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 20, 0);
            GM_ST(gm_tgfvecdm744qn, ((uint8_t *)&gm_l3), t26);
            ((uint8_t *)&gm_l3)[16] = 1;
            goto gm_lb1;
        }
gm_lb5:;
        {
            {
                void * t27 = gm_l0;
                gm_t88rcucg1b7uk t28 = gm_l1;
                gm_f_num_of_422e9hl((void *)&gm_l5, (void *)NULL, cx, NULL, t27, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
            if (t29) {
                gm_tuglhjjmj2g58 t30 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l5));
                gm_l2 = t30;
            } else {
                memset(&(*(gm_t71g51ji7lh3m *)gm_out), 0, sizeof (*(gm_t71g51ji7lh3m *)gm_out));
                goto gm_fdone;
            }
            {
                {
                    gm_tuglhjjmj2g58 t31 = gm_l2;
                    uint8_t t32 = gm_f_num_exact_7ijaaf4(GM_CONV(gm_cs2lqoac0a5ng4, t31));
                    if (!t32) {
                        goto gm_lb8;
                    }
                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint8_t t34 = (t33 <= ((uint64_t)8ULL));
                    if (!t34) {
                        goto gm_lb8;
                    }
                    uint8_t t35 = GM_LD(uint8_t, ((uint8_t *)&gm_l2));
                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    gm_tgfvecdm744qn t37;
                    GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)0));
                    GM_ST(uint8_t, ((uint8_t *)&t37 + 1), t35);
                    GM_ST(uint64_t, ((uint8_t *)&t37 + 8), t36);
                    GM_ST(uint8_t, (uint8_t *)&gm_l6 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l6 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l6 + 20, 0);
                    GM_ST(gm_tgfvecdm744qn, ((uint8_t *)&gm_l6), t37);
                    ((uint8_t *)&gm_l6)[16] = 1;
                    goto gm_lb7;
                }
gm_lb8:;
                memset(&gm_l6, 0, sizeof gm_l6);
            }
gm_lb7:;
            {
                memmove(((uint8_t *)&gm_l3), ((uint8_t *)&gm_l6), 24);
            }
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 25, 57);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l3), 24);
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
inline __attribute__((aligned(4))) void gm_f_lane_kind_1v1s1u3_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_lane_kind_1v1s1u3 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tuglhjjmj2g58 gm_l2; /* n */
    GM_STACK_CHECK(&F, 310u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t71g51ji7lh3m gm_l3;
    gm_tlehlk3mrhb8h gm_l4;
    gm_tqcc6dmlne11b gm_l5;
    gm_t71g51ji7lh3m gm_l6;
    {
        void * t10 = gm_l0;
        gm_t88rcucg1b7uk t11 = gm_l1;
        gm_f_kind_of_3jjrs0s((void *)&gm_l4, t10, GM_CONV(gm_csguankko4lmhd, t11));
    }
    {
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)3ULL));
            if (!t13) {
                goto gm_lb2;
            }
            uint16_t t14 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t15 = ((t14 == ((uint16_t)32ULL)));
            if (!t15) {
                goto gm_lb2;
            }
            gm_tgfvecdm744qn t16;
            GM_ST(uint16_t, (uint8_t *)&t16 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t16 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t16 + 1), ((uint8_t)1));
            GM_ST(uint64_t, ((uint8_t *)&t16 + 8), ((uint64_t)4ULL));
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 20, 0);
            GM_ST(gm_tgfvecdm744qn, ((uint8_t *)&gm_l3), t16);
            ((uint8_t *)&gm_l3)[16] = 1;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)3ULL));
            if (!t18) {
                goto gm_lb3;
            }
            uint16_t t19 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t20 = ((t19 == ((uint16_t)64ULL)));
            if (!t20) {
                goto gm_lb3;
            }
            gm_tgfvecdm744qn t21;
            GM_ST(uint16_t, (uint8_t *)&t21 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t21 + 1), ((uint8_t)1));
            GM_ST(uint64_t, ((uint8_t *)&t21 + 8), ((uint64_t)8ULL));
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 20, 0);
            GM_ST(gm_tgfvecdm744qn, ((uint8_t *)&gm_l3), t21);
            ((uint8_t *)&gm_l3)[16] = 1;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)3ULL));
            if (!t23) {
                goto gm_lb4;
            }
            memset(&gm_l3, 0, sizeof gm_l3);
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)4ULL));
            if (!t25) {
                goto gm_lb5;
            }
            gm_tgfvecdm744qn t26;
            GM_ST(uint16_t, (uint8_t *)&t26 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t26 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t26 + 1), ((uint8_t)0));
            GM_ST(uint64_t, ((uint8_t *)&t26 + 8), ((uint64_t)1ULL));
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 20, 0);
            GM_ST(gm_tgfvecdm744qn, ((uint8_t *)&gm_l3), t26);
            ((uint8_t *)&gm_l3)[16] = 1;
            goto gm_lb1;
        }
gm_lb5:;
        {
            {
                void * t27 = gm_l0;
                gm_t88rcucg1b7uk t28 = gm_l1;
                gm_f_num_of_422e9hl_s8bq5vr((void *)&gm_l5, (void *)NULL, cx, NULL, t27, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
            if (t29) {
                gm_tuglhjjmj2g58 t30 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l5));
                gm_l2 = t30;
            } else {
                memset(&(*(gm_t71g51ji7lh3m *)gm_out), 0, sizeof (*(gm_t71g51ji7lh3m *)gm_out));
                goto gm_fdone;
            }
            {
                {
                    gm_tuglhjjmj2g58 t31 = gm_l2;
                    uint8_t t32 = gm_f_num_exact_7ijaaf4(GM_CONV(gm_cs2lqoac0a5ng4, t31));
                    if (!t32) {
                        goto gm_lb8;
                    }
                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint8_t t34 = (t33 <= ((uint64_t)8ULL));
                    if (!t34) {
                        goto gm_lb8;
                    }
                    uint8_t t35 = GM_LD(uint8_t, ((uint8_t *)&gm_l2));
                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    gm_tgfvecdm744qn t37;
                    GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)0));
                    GM_ST(uint8_t, ((uint8_t *)&t37 + 1), t35);
                    GM_ST(uint64_t, ((uint8_t *)&t37 + 8), t36);
                    GM_ST(uint8_t, (uint8_t *)&gm_l6 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l6 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l6 + 20, 0);
                    GM_ST(gm_tgfvecdm744qn, ((uint8_t *)&gm_l6), t37);
                    ((uint8_t *)&gm_l6)[16] = 1;
                    goto gm_lb7;
                }
gm_lb8:;
                memset(&gm_l6, 0, sizeof gm_l6);
            }
gm_lb7:;
            {
                memmove(((uint8_t *)&gm_l3), ((uint8_t *)&gm_l6), 24);
            }
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 25, 57);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l3), 24);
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
inline __attribute__((aligned(4))) void gm_f_lane_kind_1v1s1u3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_lane_kind_1v1s1u3 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tuglhjjmj2g58 gm_l2; /* n */
    GM_STACK_CHECK(&F, 310u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t71g51ji7lh3m gm_l3;
    gm_tlehlk3mrhb8h gm_l4;
    gm_tqcc6dmlne11b gm_l5;
    gm_t71g51ji7lh3m gm_l6;
    {
        void * t10 = gm_l0;
        gm_t88rcucg1b7uk t11 = gm_l1;
        gm_f_kind_of_3jjrs0s((void *)&gm_l4, t10, GM_CONV(gm_csguankko4lmhd, t11));
    }
    {
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)3ULL));
            if (!t13) {
                goto gm_lb2;
            }
            uint16_t t14 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t15 = ((t14 == ((uint16_t)32ULL)));
            if (!t15) {
                goto gm_lb2;
            }
            gm_tgfvecdm744qn t16;
            GM_ST(uint16_t, (uint8_t *)&t16 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t16 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t16 + 1), ((uint8_t)1));
            GM_ST(uint64_t, ((uint8_t *)&t16 + 8), ((uint64_t)4ULL));
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 20, 0);
            GM_ST(gm_tgfvecdm744qn, ((uint8_t *)&gm_l3), t16);
            ((uint8_t *)&gm_l3)[16] = 1;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)3ULL));
            if (!t18) {
                goto gm_lb3;
            }
            uint16_t t19 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t20 = ((t19 == ((uint16_t)64ULL)));
            if (!t20) {
                goto gm_lb3;
            }
            gm_tgfvecdm744qn t21;
            GM_ST(uint16_t, (uint8_t *)&t21 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t21 + 1), ((uint8_t)1));
            GM_ST(uint64_t, ((uint8_t *)&t21 + 8), ((uint64_t)8ULL));
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 20, 0);
            GM_ST(gm_tgfvecdm744qn, ((uint8_t *)&gm_l3), t21);
            ((uint8_t *)&gm_l3)[16] = 1;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)3ULL));
            if (!t23) {
                goto gm_lb4;
            }
            memset(&gm_l3, 0, sizeof gm_l3);
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)4ULL));
            if (!t25) {
                goto gm_lb5;
            }
            gm_tgfvecdm744qn t26;
            GM_ST(uint16_t, (uint8_t *)&t26 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t26 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t26 + 1), ((uint8_t)0));
            GM_ST(uint64_t, ((uint8_t *)&t26 + 8), ((uint64_t)1ULL));
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 20, 0);
            GM_ST(gm_tgfvecdm744qn, ((uint8_t *)&gm_l3), t26);
            ((uint8_t *)&gm_l3)[16] = 1;
            goto gm_lb1;
        }
gm_lb5:;
        {
            {
                void * t27 = gm_l0;
                gm_t88rcucg1b7uk t28 = gm_l1;
                gm_f_num_of_422e9hl_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t27, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
            if (t29) {
                gm_tuglhjjmj2g58 t30 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l5));
                gm_l2 = t30;
            } else {
                memset(&(*(gm_t71g51ji7lh3m *)gm_out), 0, sizeof (*(gm_t71g51ji7lh3m *)gm_out));
                goto gm_fdone;
            }
            {
                {
                    gm_tuglhjjmj2g58 t31 = gm_l2;
                    uint8_t t32 = gm_f_num_exact_7ijaaf4(GM_CONV(gm_cs2lqoac0a5ng4, t31));
                    if (!t32) {
                        goto gm_lb8;
                    }
                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint8_t t34 = (t33 <= ((uint64_t)8ULL));
                    if (!t34) {
                        goto gm_lb8;
                    }
                    uint8_t t35 = GM_LD(uint8_t, ((uint8_t *)&gm_l2));
                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    gm_tgfvecdm744qn t37;
                    GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)0));
                    GM_ST(uint8_t, ((uint8_t *)&t37 + 1), t35);
                    GM_ST(uint64_t, ((uint8_t *)&t37 + 8), t36);
                    GM_ST(uint8_t, (uint8_t *)&gm_l6 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l6 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l6 + 20, 0);
                    GM_ST(gm_tgfvecdm744qn, ((uint8_t *)&gm_l6), t37);
                    ((uint8_t *)&gm_l6)[16] = 1;
                    goto gm_lb7;
                }
gm_lb8:;
                memset(&gm_l6, 0, sizeof gm_l6);
            }
gm_lb7:;
            {
                memmove(((uint8_t *)&gm_l3), ((uint8_t *)&gm_l6), 24);
            }
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 25, 57);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l3), 24);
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
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_lanes_compare_nboj9bu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1, gm_t15hmfia7l7vj a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_lanes_compare_nboj9bu F;
    gm_tgfvecdm744qn gm_l1; /* l */
    gm_t15hmfia7l7vj gm_l2; /* op */
    uint32_t gm_l3; /* x */
    uint32_t gm_l4; /* y */
    uint32_t gm_l5; /* code */
    gm_closure gm_l6; /* flip */
    uint32_t gm_l7; /* m */
    uint32_t gm_l8; /* lo */
    uint32_t gm_l9; /* hi */
    uint32_t gm_l10; /* m */
    uint32_t gm_l11; /* p */
    uint32_t gm_l12; /* q */
    uint32_t gm_l13; /* top */
    uint32_t gm_l14; /* code */
    GM_STACK_CHECK(&F, 1379u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t9805qtonbsag gm_l15;
    gm_t9805qtonbsag gm_l16;
    gm_t9805qtonbsag gm_l17;
    gm_t9805qtonbsag gm_l18;
    uint8_t t16 = GM_LD(uint8_t, ((uint8_t *)&gm_l1));
    if (t16) {
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t18 = ((t17 == ((uint64_t)8ULL)));
        if (t18) {
            gm_l5 = ((uint32_t)26306ULL);
        } else {
            gm_l5 = ((uint32_t)194ULL);
        }
        {
            {
                uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t20 = (uint8_t)(t19 == ((uint8_t)41ULL));
                if (!t20) {
                    goto gm_lb2;
                }
                void * t21 = F.l0;
                uint32_t t22 = gm_l5;
                uint32_t t23 = gm_l3;
                uint32_t t24 = gm_l4;
                uint32_t t25 = gm_f_vop_imm_9tpp4vg((void *)NULL, cx, NULL, t21, t22, t23, t24, ((int64_t)0LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t26;
                GM_ST(uint8_t, (uint8_t *)&t26 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t26 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t26), t25);
                ((uint8_t *)&t26)[4] = 1;
                gm_l15 = t26;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t28 = (uint8_t)(t27 == ((uint8_t)42ULL));
                if (!t28) {
                    goto gm_lb3;
                }
                void * t29 = F.l0;
                uint32_t t30 = gm_l5;
                uint32_t t31 = gm_l3;
                uint32_t t32 = gm_l4;
                uint32_t t33 = gm_f_vop_imm_9tpp4vg((void *)NULL, cx, NULL, t29, t30, t31, t32, ((int64_t)4LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t34;
                GM_ST(uint8_t, (uint8_t *)&t34 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t34 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t34), t33);
                ((uint8_t *)&t34)[4] = 1;
                gm_l15 = t34;
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t36 = (uint8_t)(t35 == ((uint8_t)43ULL));
                if (!t36) {
                    goto gm_lb4;
                }
                void * t37 = F.l0;
                uint32_t t38 = gm_l5;
                uint32_t t39 = gm_l3;
                uint32_t t40 = gm_l4;
                uint32_t t41 = gm_f_vop_imm_9tpp4vg((void *)NULL, cx, NULL, t37, t38, t39, t40, ((int64_t)1LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t42;
                GM_ST(uint8_t, (uint8_t *)&t42 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t42 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t42), t41);
                ((uint8_t *)&t42)[4] = 1;
                gm_l15 = t42;
                goto gm_lb1;
            }
gm_lb4:;
            {
                uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t44 = (uint8_t)(t43 == ((uint8_t)44ULL));
                if (!t44) {
                    goto gm_lb5;
                }
                void * t45 = F.l0;
                uint32_t t46 = gm_l5;
                uint32_t t47 = gm_l3;
                uint32_t t48 = gm_l4;
                uint32_t t49 = gm_f_vop_imm_9tpp4vg((void *)NULL, cx, NULL, t45, t46, t47, t48, ((int64_t)2LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t50;
                GM_ST(uint8_t, (uint8_t *)&t50 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t50 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t50), t49);
                ((uint8_t *)&t50)[4] = 1;
                gm_l15 = t50;
                goto gm_lb1;
            }
gm_lb5:;
            {
                uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t52 = (uint8_t)(t51 == ((uint8_t)45ULL));
                if (!t52) {
                    goto gm_lb6;
                }
                void * t53 = F.l0;
                uint32_t t54 = gm_l5;
                uint32_t t55 = gm_l4;
                uint32_t t56 = gm_l3;
                uint32_t t57 = gm_f_vop_imm_9tpp4vg((void *)NULL, cx, NULL, t53, t54, t55, t56, ((int64_t)1LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t58;
                GM_ST(uint8_t, (uint8_t *)&t58 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t58 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t58), t57);
                ((uint8_t *)&t58)[4] = 1;
                gm_l15 = t58;
                goto gm_lb1;
            }
gm_lb6:;
            {
                void * t59 = F.l0;
                uint32_t t60 = gm_l5;
                uint32_t t61 = gm_l4;
                uint32_t t62 = gm_l3;
                uint32_t t63 = gm_f_vop_imm_9tpp4vg((void *)NULL, cx, NULL, t59, t60, t61, t62, ((int64_t)2LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t64;
                GM_ST(uint8_t, (uint8_t *)&t64 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t64 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t64), t63);
                ((uint8_t *)&t64)[4] = 1;
                gm_l15 = t64;
                goto gm_lb1;
            }
gm_lb7:;
            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 133, 16);
        }
gm_lb1:;
        gm_t9805qtonbsag t65 = gm_l15;
        F.ret = t65;
        goto gm_fret;
    }
    uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t67 = ((t66 == ((uint64_t)8ULL)));
    if (t67) {
        gm_t9805qtonbsag t68;
        memset(&t68, 0, sizeof t68);
        F.ret = t68;
        goto gm_fret;
    }
    gm_closure t69 = ((gm_closure){(void *)gm_f_flip_7knmlis, (void *)&F.h, cx});
    gm_l6 = t69;
    gm_t15hmfia7l7vj t70 = gm_l2;
    gm_t15hmfia7l7vj t71;
    GM_ST(uint8_t, (uint8_t *)&t71 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t71 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t71 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)41ULL));
    gm_t15hmfia7l7vj t72;
    GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t72 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t72 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)42ULL));
    gm_tb272fuhtlf5u t73;
    GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t73 + 0), t71);
    GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t73 + 12), t72);
    uint8_t t74 = 0;
    if (gm_eqg63o53ar52(((uint8_t *)&t73) + 0, ((uint8_t *)&t70))) t74 = 1;
    if (gm_eqg63o53ar52(((uint8_t *)&t73) + 12, ((uint8_t *)&t70))) t74 = 1;
    uint8_t t75 = (uint8_t)(t74);
    if (t75) {
        void * t76 = F.l0;
        uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint32_t t78 = gm_f_by_size_c3ckrn6(((uint32_t)26228ULL), t77);
        uint32_t t79 = gm_l3;
        uint32_t t80 = gm_l4;
        uint32_t t81 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t76, t78, t79, t80);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t81;
        gm_t15hmfia7l7vj t82 = gm_l2;
        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&t82) + 0));
        uint8_t t84 = (uint8_t)((t83 == ((uint8_t)41ULL)));
        gm_t15hmfia7l7vj t85;
        GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t85 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)41ULL));
        if (t84) {
            uint32_t t86 = gm_l7;
            gm_t9805qtonbsag t87;
            GM_ST(uint8_t, (uint8_t *)&t87 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t87 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t87), t86);
            ((uint8_t *)&t87)[4] = 1;
            gm_l16 = t87;
        } else {
            gm_closure t88 = gm_l6;
            uint32_t t89 = gm_l7;
            gm_closure t90 = t88;
            gm_node *ccx91 = t90.cx;
            gm_node cn92; { gm_node *f = gm_find(cx, 587034433); if (f) { cn92 = *f; cn92.next = ccx91; ccx91 = &cn92; } }
            void * t93 = t90.code;
            uint32_t t94;
            if (GM_PTR_TAGGED(t93)) {
                t94 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t93))(t89);
            } else {
                t94 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t93)(t90.env, ccx91, NULL, t89);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t95;
            GM_ST(uint8_t, (uint8_t *)&t95 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t95 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t95), t94);
            ((uint8_t *)&t95)[4] = 1;
            gm_l16 = t95;
        }
        gm_t9805qtonbsag t96 = gm_l16;
        F.ret = t96;
        goto gm_fret;
    }
    {
        {
            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 1));
            uint8_t t98 = (uint8_t)!t97;
            if (!t98) {
                goto gm_lb9;
            }
            uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t100 = (t99 <= ((uint64_t)2ULL));
            if (!t100) {
                goto gm_lb9;
            }
            {
                gm_t15hmfia7l7vj t101 = gm_l2;
                gm_t15hmfia7l7vj t102;
                GM_ST(uint8_t, (uint8_t *)&t102 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t102 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t102 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t102 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)44ULL));
                gm_t15hmfia7l7vj t103;
                GM_ST(uint8_t, (uint8_t *)&t103 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t103 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t103 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t103 + 0), ((uint8_t)45ULL));
                gm_tb272fuhtlf5u t104;
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t104 + 0), t102);
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t104 + 12), t103);
                uint8_t t105 = 0;
                if (gm_eqg63o53ar52(((uint8_t *)&t104) + 0, ((uint8_t *)&t101))) t105 = 1;
                if (gm_eqg63o53ar52(((uint8_t *)&t104) + 12, ((uint8_t *)&t101))) t105 = 1;
                uint8_t t106 = (uint8_t)(t105);
                if (t106) {
                    uint32_t t107 = gm_l3;
                    gm_l8 = t107;
                } else {
                    uint32_t t108 = gm_l4;
                    gm_l8 = t108;
                }
            }
            {
                gm_t15hmfia7l7vj t109 = gm_l2;
                gm_t15hmfia7l7vj t110;
                GM_ST(uint8_t, (uint8_t *)&t110 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t110 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t110 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t110 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)44ULL));
                gm_t15hmfia7l7vj t111;
                GM_ST(uint8_t, (uint8_t *)&t111 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t111 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t111 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t111 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)45ULL));
                gm_tb272fuhtlf5u t112;
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t112 + 0), t110);
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t112 + 12), t111);
                uint8_t t113 = 0;
                if (gm_eqg63o53ar52(((uint8_t *)&t112) + 0, ((uint8_t *)&t109))) t113 = 1;
                if (gm_eqg63o53ar52(((uint8_t *)&t112) + 12, ((uint8_t *)&t109))) t113 = 1;
                uint8_t t114 = (uint8_t)(t113);
                if (t114) {
                    uint32_t t115 = gm_l4;
                    gm_l9 = t115;
                } else {
                    uint32_t t116 = gm_l3;
                    gm_l9 = t116;
                }
            }
            uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t118 = ((t117 == ((uint64_t)1ULL)));
            if (t118) {
                void * t119 = F.l0;
                void * t120 = F.l0;
                uint32_t t121 = gm_l8;
                uint32_t t122 = gm_l9;
                uint32_t t123 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t120, ((uint32_t)26330ULL), t121, t122);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t124 = gm_l8;
                uint32_t t125 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t119, ((uint32_t)26228ULL), t123, t124);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t125;
            } else {
                void * t126 = F.l0;
                uint32_t r127; bool o128 = __builtin_add_overflow(((uint32_t)26228ULL), ((uint32_t)1ULL), &r127);
                if (o128) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 152, 85);
                uint32_t t129 = r127;
                void * t130 = F.l0;
                uint32_t t131 = gm_l8;
                uint32_t t132 = gm_l9;
                uint32_t t133 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t130, ((uint32_t)26329ULL), t131, t132);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t134 = F.l0;
                uint32_t t135 = gm_f_vzero_rh25odi((void *)NULL, cx, NULL, t134);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t136 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t126, t129, t133, t135);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t136;
            }
            {
                gm_t15hmfia7l7vj t137 = gm_l2;
                gm_t15hmfia7l7vj t138;
                GM_ST(uint8_t, (uint8_t *)&t138 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t138 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t138 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t138 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)44ULL));
                gm_t15hmfia7l7vj t139;
                GM_ST(uint8_t, (uint8_t *)&t139 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t139 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t139 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t139 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t139 + 0), ((uint8_t)46ULL));
                gm_tb272fuhtlf5u t140;
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t140 + 0), t138);
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t140 + 12), t139);
                uint8_t t141 = 0;
                if (gm_eqg63o53ar52(((uint8_t *)&t140) + 0, ((uint8_t *)&t137))) t141 = 1;
                if (gm_eqg63o53ar52(((uint8_t *)&t140) + 12, ((uint8_t *)&t137))) t141 = 1;
                uint8_t t142 = (uint8_t)(t141);
                if (t142) {
                    uint32_t t143 = gm_l10;
                    gm_t9805qtonbsag t144;
                    GM_ST(uint8_t, (uint8_t *)&t144 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t144 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t144), t143);
                    ((uint8_t *)&t144)[4] = 1;
                    gm_l17 = t144;
                } else {
                    gm_closure t145 = gm_l6;
                    uint32_t t146 = gm_l10;
                    gm_closure t147 = t145;
                    gm_node *ccx148 = t147.cx;
                    gm_node cn149; { gm_node *f = gm_find(cx, 587034433); if (f) { cn149 = *f; cn149.next = ccx148; ccx148 = &cn149; } }
                    void * t150 = t147.code;
                    uint32_t t151;
                    if (GM_PTR_TAGGED(t150)) {
                        t151 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t150))(t146);
                    } else {
                        t151 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t150)(t147.env, ccx148, NULL, t146);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t9805qtonbsag t152;
                    GM_ST(uint8_t, (uint8_t *)&t152 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t152 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t152), t151);
                    ((uint8_t *)&t152)[4] = 1;
                    gm_l17 = t152;
                }
            }
            gm_t9805qtonbsag t153 = gm_l17;
            F.ret = t153;
            goto gm_fret;
        }
gm_lb9:;
    }
gm_lb8:;
    uint32_t t154 = gm_l3;
    gm_l11 = t154;
    uint32_t t155 = gm_l4;
    gm_l12 = t155;
    uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 1));
    uint8_t t157 = (uint8_t)!t156;
    if (t157) {
        void * t158 = F.l0;
        gm_tgfvecdm744qn t159 = gm_l1;
        void * t160 = F.l0;
        uint32_t t161 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t160, ((int64_t)2147483648LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t162 = gm_f_splat_dokflbk((void *)NULL, cx, NULL, t158, t159, t161);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t162;
        void * t163 = F.l0;
        uint32_t t164 = gm_l3;
        uint32_t t165 = gm_l13;
        uint32_t t166 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t163, ((uint32_t)26351ULL), t164, t165);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t166;
        void * t167 = F.l0;
        uint32_t t168 = gm_l4;
        uint32_t t169 = gm_l13;
        uint32_t t170 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t167, ((uint32_t)26351ULL), t168, t169);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l12 = t170;
    }
    uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint32_t t172 = gm_f_by_size_c3ckrn6(((uint32_t)26212ULL), t171);
    gm_l14 = t172;
    {
        {
            uint8_t t173 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t174 = (uint8_t)(t173 == ((uint8_t)45ULL));
            if (!t174) {
                goto gm_lb11;
            }
            void * t175 = F.l0;
            uint32_t t176 = gm_l14;
            uint32_t t177 = gm_l11;
            uint32_t t178 = gm_l12;
            uint32_t t179 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t175, t176, t177, t178);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t180;
            GM_ST(uint8_t, (uint8_t *)&t180 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t180 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t180), t179);
            ((uint8_t *)&t180)[4] = 1;
            gm_l18 = t180;
            goto gm_lb10;
        }
gm_lb11:;
        {
            uint8_t t181 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t182 = (uint8_t)(t181 == ((uint8_t)43ULL));
            if (!t182) {
                goto gm_lb12;
            }
            void * t183 = F.l0;
            uint32_t t184 = gm_l14;
            uint32_t t185 = gm_l12;
            uint32_t t186 = gm_l11;
            uint32_t t187 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t183, t184, t185, t186);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t188;
            GM_ST(uint8_t, (uint8_t *)&t188 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t188 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t188), t187);
            ((uint8_t *)&t188)[4] = 1;
            gm_l18 = t188;
            goto gm_lb10;
        }
gm_lb12:;
        {
            uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t190 = (uint8_t)(t189 == ((uint8_t)44ULL));
            if (!t190) {
                goto gm_lb13;
            }
            gm_closure t191 = gm_l6;
            void * t192 = F.l0;
            uint32_t t193 = gm_l14;
            uint32_t t194 = gm_l11;
            uint32_t t195 = gm_l12;
            uint32_t t196 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t192, t193, t194, t195);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_closure t197 = t191;
            gm_node *ccx198 = t197.cx;
            gm_node cn199; { gm_node *f = gm_find(cx, 587034433); if (f) { cn199 = *f; cn199.next = ccx198; ccx198 = &cn199; } }
            void * t200 = t197.code;
            uint32_t t201;
            if (GM_PTR_TAGGED(t200)) {
                t201 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t200))(t196);
            } else {
                t201 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t200)(t197.env, ccx198, NULL, t196);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t202;
            GM_ST(uint8_t, (uint8_t *)&t202 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t202 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t202), t201);
            ((uint8_t *)&t202)[4] = 1;
            gm_l18 = t202;
            goto gm_lb10;
        }
gm_lb13:;
        {
            gm_closure t203 = gm_l6;
            void * t204 = F.l0;
            uint32_t t205 = gm_l14;
            uint32_t t206 = gm_l12;
            uint32_t t207 = gm_l11;
            uint32_t t208 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t204, t205, t206, t207);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_closure t209 = t203;
            gm_node *ccx210 = t209.cx;
            gm_node cn211; { gm_node *f = gm_find(cx, 587034433); if (f) { cn211 = *f; cn211.next = ccx210; ccx210 = &cn211; } }
            void * t212 = t209.code;
            uint32_t t213;
            if (GM_PTR_TAGGED(t212)) {
                t213 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t212))(t208);
            } else {
                t213 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t212)(t209.env, ccx210, NULL, t208);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t214;
            GM_ST(uint8_t, (uint8_t *)&t214 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t214 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t214), t213);
            ((uint8_t *)&t214)[4] = 1;
            gm_l18 = t214;
            goto gm_lb10;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 163, 5);
    }
gm_lb10:;
    gm_t9805qtonbsag t215 = gm_l18;
    F.ret = t215;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_lanes_compare_nboj9bu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1, gm_t15hmfia7l7vj a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_lanes_compare_nboj9bu F;
    gm_tgfvecdm744qn gm_l1; /* l */
    gm_t15hmfia7l7vj gm_l2; /* op */
    uint32_t gm_l3; /* x */
    uint32_t gm_l4; /* y */
    uint32_t gm_l5; /* code */
    gm_closure gm_l6; /* flip */
    uint32_t gm_l7; /* m */
    uint32_t gm_l8; /* lo */
    uint32_t gm_l9; /* hi */
    uint32_t gm_l10; /* m */
    uint32_t gm_l11; /* p */
    uint32_t gm_l12; /* q */
    uint32_t gm_l13; /* top */
    uint32_t gm_l14; /* code */
    GM_STACK_CHECK(&F, 1379u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t9805qtonbsag gm_l15;
    gm_t9805qtonbsag gm_l16;
    gm_t9805qtonbsag gm_l17;
    gm_t9805qtonbsag gm_l18;
    uint8_t t16 = GM_LD(uint8_t, ((uint8_t *)&gm_l1));
    if (t16) {
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t18 = ((t17 == ((uint64_t)8ULL)));
        if (t18) {
            gm_l5 = ((uint32_t)26306ULL);
        } else {
            gm_l5 = ((uint32_t)194ULL);
        }
        {
            {
                uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t20 = (uint8_t)(t19 == ((uint8_t)41ULL));
                if (!t20) {
                    goto gm_lb2;
                }
                void * t21 = F.l0;
                uint32_t t22 = gm_l5;
                uint32_t t23 = gm_l3;
                uint32_t t24 = gm_l4;
                uint32_t t25 = gm_f_vop_imm_9tpp4vg_s8bq5vr((void *)NULL, cx, NULL, t21, t22, t23, t24, ((int64_t)0LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t26;
                GM_ST(uint8_t, (uint8_t *)&t26 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t26 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t26), t25);
                ((uint8_t *)&t26)[4] = 1;
                gm_l15 = t26;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t28 = (uint8_t)(t27 == ((uint8_t)42ULL));
                if (!t28) {
                    goto gm_lb3;
                }
                void * t29 = F.l0;
                uint32_t t30 = gm_l5;
                uint32_t t31 = gm_l3;
                uint32_t t32 = gm_l4;
                uint32_t t33 = gm_f_vop_imm_9tpp4vg_s8bq5vr((void *)NULL, cx, NULL, t29, t30, t31, t32, ((int64_t)4LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t34;
                GM_ST(uint8_t, (uint8_t *)&t34 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t34 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t34), t33);
                ((uint8_t *)&t34)[4] = 1;
                gm_l15 = t34;
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t36 = (uint8_t)(t35 == ((uint8_t)43ULL));
                if (!t36) {
                    goto gm_lb4;
                }
                void * t37 = F.l0;
                uint32_t t38 = gm_l5;
                uint32_t t39 = gm_l3;
                uint32_t t40 = gm_l4;
                uint32_t t41 = gm_f_vop_imm_9tpp4vg_s8bq5vr((void *)NULL, cx, NULL, t37, t38, t39, t40, ((int64_t)1LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t42;
                GM_ST(uint8_t, (uint8_t *)&t42 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t42 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t42), t41);
                ((uint8_t *)&t42)[4] = 1;
                gm_l15 = t42;
                goto gm_lb1;
            }
gm_lb4:;
            {
                uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t44 = (uint8_t)(t43 == ((uint8_t)44ULL));
                if (!t44) {
                    goto gm_lb5;
                }
                void * t45 = F.l0;
                uint32_t t46 = gm_l5;
                uint32_t t47 = gm_l3;
                uint32_t t48 = gm_l4;
                uint32_t t49 = gm_f_vop_imm_9tpp4vg_s8bq5vr((void *)NULL, cx, NULL, t45, t46, t47, t48, ((int64_t)2LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t50;
                GM_ST(uint8_t, (uint8_t *)&t50 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t50 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t50), t49);
                ((uint8_t *)&t50)[4] = 1;
                gm_l15 = t50;
                goto gm_lb1;
            }
gm_lb5:;
            {
                uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t52 = (uint8_t)(t51 == ((uint8_t)45ULL));
                if (!t52) {
                    goto gm_lb6;
                }
                void * t53 = F.l0;
                uint32_t t54 = gm_l5;
                uint32_t t55 = gm_l4;
                uint32_t t56 = gm_l3;
                uint32_t t57 = gm_f_vop_imm_9tpp4vg_s8bq5vr((void *)NULL, cx, NULL, t53, t54, t55, t56, ((int64_t)1LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t58;
                GM_ST(uint8_t, (uint8_t *)&t58 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t58 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t58), t57);
                ((uint8_t *)&t58)[4] = 1;
                gm_l15 = t58;
                goto gm_lb1;
            }
gm_lb6:;
            {
                void * t59 = F.l0;
                uint32_t t60 = gm_l5;
                uint32_t t61 = gm_l4;
                uint32_t t62 = gm_l3;
                uint32_t t63 = gm_f_vop_imm_9tpp4vg_s8bq5vr((void *)NULL, cx, NULL, t59, t60, t61, t62, ((int64_t)2LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t64;
                GM_ST(uint8_t, (uint8_t *)&t64 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t64 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t64), t63);
                ((uint8_t *)&t64)[4] = 1;
                gm_l15 = t64;
                goto gm_lb1;
            }
gm_lb7:;
            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 133, 16);
        }
gm_lb1:;
        gm_t9805qtonbsag t65 = gm_l15;
        F.ret = t65;
        goto gm_fret;
    }
    uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t67 = ((t66 == ((uint64_t)8ULL)));
    if (t67) {
        gm_t9805qtonbsag t68;
        memset(&t68, 0, sizeof t68);
        F.ret = t68;
        goto gm_fret;
    }
    gm_closure t69 = ((gm_closure){(void *)gm_f_flip_7knmlis, (void *)&F.h, cx});
    gm_l6 = t69;
    gm_t15hmfia7l7vj t70 = gm_l2;
    gm_t15hmfia7l7vj t71;
    GM_ST(uint8_t, (uint8_t *)&t71 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t71 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t71 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)41ULL));
    gm_t15hmfia7l7vj t72;
    GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t72 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t72 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)42ULL));
    gm_tb272fuhtlf5u t73;
    GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t73 + 0), t71);
    GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t73 + 12), t72);
    uint8_t t74 = 0;
    if (gm_eqg63o53ar52(((uint8_t *)&t73) + 0, ((uint8_t *)&t70))) t74 = 1;
    if (gm_eqg63o53ar52(((uint8_t *)&t73) + 12, ((uint8_t *)&t70))) t74 = 1;
    uint8_t t75 = (uint8_t)(t74);
    if (t75) {
        void * t76 = F.l0;
        uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint32_t t78 = gm_f_by_size_c3ckrn6(((uint32_t)26228ULL), t77);
        uint32_t t79 = gm_l3;
        uint32_t t80 = gm_l4;
        uint32_t t81 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t76, t78, t79, t80);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t81;
        gm_t15hmfia7l7vj t82 = gm_l2;
        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&t82) + 0));
        uint8_t t84 = (uint8_t)((t83 == ((uint8_t)41ULL)));
        gm_t15hmfia7l7vj t85;
        GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t85 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)41ULL));
        if (t84) {
            uint32_t t86 = gm_l7;
            gm_t9805qtonbsag t87;
            GM_ST(uint8_t, (uint8_t *)&t87 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t87 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t87), t86);
            ((uint8_t *)&t87)[4] = 1;
            gm_l16 = t87;
        } else {
            gm_closure t88 = gm_l6;
            uint32_t t89 = gm_l7;
            gm_closure t90 = t88;
            gm_node *ccx91 = t90.cx;
            gm_node cn92; { gm_node *f = gm_find(cx, 587034433); if (f) { cn92 = *f; cn92.next = ccx91; ccx91 = &cn92; } }
            void * t93 = t90.code;
            uint32_t t94;
            if (GM_PTR_TAGGED(t93)) {
                t94 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t93))(t89);
            } else {
                t94 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t93)(t90.env, ccx91, NULL, t89);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t95;
            GM_ST(uint8_t, (uint8_t *)&t95 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t95 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t95), t94);
            ((uint8_t *)&t95)[4] = 1;
            gm_l16 = t95;
        }
        gm_t9805qtonbsag t96 = gm_l16;
        F.ret = t96;
        goto gm_fret;
    }
    {
        {
            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 1));
            uint8_t t98 = (uint8_t)!t97;
            if (!t98) {
                goto gm_lb9;
            }
            uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t100 = (t99 <= ((uint64_t)2ULL));
            if (!t100) {
                goto gm_lb9;
            }
            {
                gm_t15hmfia7l7vj t101 = gm_l2;
                gm_t15hmfia7l7vj t102;
                GM_ST(uint8_t, (uint8_t *)&t102 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t102 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t102 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t102 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)44ULL));
                gm_t15hmfia7l7vj t103;
                GM_ST(uint8_t, (uint8_t *)&t103 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t103 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t103 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t103 + 0), ((uint8_t)45ULL));
                gm_tb272fuhtlf5u t104;
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t104 + 0), t102);
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t104 + 12), t103);
                uint8_t t105 = 0;
                if (gm_eqg63o53ar52(((uint8_t *)&t104) + 0, ((uint8_t *)&t101))) t105 = 1;
                if (gm_eqg63o53ar52(((uint8_t *)&t104) + 12, ((uint8_t *)&t101))) t105 = 1;
                uint8_t t106 = (uint8_t)(t105);
                if (t106) {
                    uint32_t t107 = gm_l3;
                    gm_l8 = t107;
                } else {
                    uint32_t t108 = gm_l4;
                    gm_l8 = t108;
                }
            }
            {
                gm_t15hmfia7l7vj t109 = gm_l2;
                gm_t15hmfia7l7vj t110;
                GM_ST(uint8_t, (uint8_t *)&t110 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t110 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t110 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t110 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)44ULL));
                gm_t15hmfia7l7vj t111;
                GM_ST(uint8_t, (uint8_t *)&t111 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t111 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t111 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t111 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)45ULL));
                gm_tb272fuhtlf5u t112;
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t112 + 0), t110);
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t112 + 12), t111);
                uint8_t t113 = 0;
                if (gm_eqg63o53ar52(((uint8_t *)&t112) + 0, ((uint8_t *)&t109))) t113 = 1;
                if (gm_eqg63o53ar52(((uint8_t *)&t112) + 12, ((uint8_t *)&t109))) t113 = 1;
                uint8_t t114 = (uint8_t)(t113);
                if (t114) {
                    uint32_t t115 = gm_l4;
                    gm_l9 = t115;
                } else {
                    uint32_t t116 = gm_l3;
                    gm_l9 = t116;
                }
            }
            uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t118 = ((t117 == ((uint64_t)1ULL)));
            if (t118) {
                void * t119 = F.l0;
                void * t120 = F.l0;
                uint32_t t121 = gm_l8;
                uint32_t t122 = gm_l9;
                uint32_t t123 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t120, ((uint32_t)26330ULL), t121, t122);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t124 = gm_l8;
                uint32_t t125 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t119, ((uint32_t)26228ULL), t123, t124);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t125;
            } else {
                void * t126 = F.l0;
                uint32_t r127; bool o128 = __builtin_add_overflow(((uint32_t)26228ULL), ((uint32_t)1ULL), &r127);
                if (o128) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 152, 85);
                uint32_t t129 = r127;
                void * t130 = F.l0;
                uint32_t t131 = gm_l8;
                uint32_t t132 = gm_l9;
                uint32_t t133 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t130, ((uint32_t)26329ULL), t131, t132);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t134 = F.l0;
                uint32_t t135 = gm_f_vzero_rh25odi_s8bq5vr((void *)NULL, cx, NULL, t134);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t136 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t126, t129, t133, t135);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t136;
            }
            {
                gm_t15hmfia7l7vj t137 = gm_l2;
                gm_t15hmfia7l7vj t138;
                GM_ST(uint8_t, (uint8_t *)&t138 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t138 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t138 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t138 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)44ULL));
                gm_t15hmfia7l7vj t139;
                GM_ST(uint8_t, (uint8_t *)&t139 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t139 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t139 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t139 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t139 + 0), ((uint8_t)46ULL));
                gm_tb272fuhtlf5u t140;
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t140 + 0), t138);
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t140 + 12), t139);
                uint8_t t141 = 0;
                if (gm_eqg63o53ar52(((uint8_t *)&t140) + 0, ((uint8_t *)&t137))) t141 = 1;
                if (gm_eqg63o53ar52(((uint8_t *)&t140) + 12, ((uint8_t *)&t137))) t141 = 1;
                uint8_t t142 = (uint8_t)(t141);
                if (t142) {
                    uint32_t t143 = gm_l10;
                    gm_t9805qtonbsag t144;
                    GM_ST(uint8_t, (uint8_t *)&t144 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t144 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t144), t143);
                    ((uint8_t *)&t144)[4] = 1;
                    gm_l17 = t144;
                } else {
                    gm_closure t145 = gm_l6;
                    uint32_t t146 = gm_l10;
                    gm_closure t147 = t145;
                    gm_node *ccx148 = t147.cx;
                    gm_node cn149; { gm_node *f = gm_find(cx, 587034433); if (f) { cn149 = *f; cn149.next = ccx148; ccx148 = &cn149; } }
                    void * t150 = t147.code;
                    uint32_t t151;
                    if (GM_PTR_TAGGED(t150)) {
                        t151 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t150))(t146);
                    } else {
                        t151 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t150)(t147.env, ccx148, NULL, t146);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t9805qtonbsag t152;
                    GM_ST(uint8_t, (uint8_t *)&t152 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t152 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t152), t151);
                    ((uint8_t *)&t152)[4] = 1;
                    gm_l17 = t152;
                }
            }
            gm_t9805qtonbsag t153 = gm_l17;
            F.ret = t153;
            goto gm_fret;
        }
gm_lb9:;
    }
gm_lb8:;
    uint32_t t154 = gm_l3;
    gm_l11 = t154;
    uint32_t t155 = gm_l4;
    gm_l12 = t155;
    uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 1));
    uint8_t t157 = (uint8_t)!t156;
    if (t157) {
        void * t158 = F.l0;
        gm_tgfvecdm744qn t159 = gm_l1;
        void * t160 = F.l0;
        uint32_t t161 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t160, ((int64_t)2147483648LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t162 = gm_f_splat_dokflbk_s8bq5vr((void *)NULL, cx, NULL, t158, t159, t161);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t162;
        void * t163 = F.l0;
        uint32_t t164 = gm_l3;
        uint32_t t165 = gm_l13;
        uint32_t t166 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t163, ((uint32_t)26351ULL), t164, t165);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t166;
        void * t167 = F.l0;
        uint32_t t168 = gm_l4;
        uint32_t t169 = gm_l13;
        uint32_t t170 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t167, ((uint32_t)26351ULL), t168, t169);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l12 = t170;
    }
    uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint32_t t172 = gm_f_by_size_c3ckrn6(((uint32_t)26212ULL), t171);
    gm_l14 = t172;
    {
        {
            uint8_t t173 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t174 = (uint8_t)(t173 == ((uint8_t)45ULL));
            if (!t174) {
                goto gm_lb11;
            }
            void * t175 = F.l0;
            uint32_t t176 = gm_l14;
            uint32_t t177 = gm_l11;
            uint32_t t178 = gm_l12;
            uint32_t t179 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t175, t176, t177, t178);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t180;
            GM_ST(uint8_t, (uint8_t *)&t180 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t180 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t180), t179);
            ((uint8_t *)&t180)[4] = 1;
            gm_l18 = t180;
            goto gm_lb10;
        }
gm_lb11:;
        {
            uint8_t t181 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t182 = (uint8_t)(t181 == ((uint8_t)43ULL));
            if (!t182) {
                goto gm_lb12;
            }
            void * t183 = F.l0;
            uint32_t t184 = gm_l14;
            uint32_t t185 = gm_l12;
            uint32_t t186 = gm_l11;
            uint32_t t187 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t183, t184, t185, t186);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t188;
            GM_ST(uint8_t, (uint8_t *)&t188 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t188 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t188), t187);
            ((uint8_t *)&t188)[4] = 1;
            gm_l18 = t188;
            goto gm_lb10;
        }
gm_lb12:;
        {
            uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t190 = (uint8_t)(t189 == ((uint8_t)44ULL));
            if (!t190) {
                goto gm_lb13;
            }
            gm_closure t191 = gm_l6;
            void * t192 = F.l0;
            uint32_t t193 = gm_l14;
            uint32_t t194 = gm_l11;
            uint32_t t195 = gm_l12;
            uint32_t t196 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t192, t193, t194, t195);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_closure t197 = t191;
            gm_node *ccx198 = t197.cx;
            gm_node cn199; { gm_node *f = gm_find(cx, 587034433); if (f) { cn199 = *f; cn199.next = ccx198; ccx198 = &cn199; } }
            void * t200 = t197.code;
            uint32_t t201;
            if (GM_PTR_TAGGED(t200)) {
                t201 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t200))(t196);
            } else {
                t201 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t200)(t197.env, ccx198, NULL, t196);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t202;
            GM_ST(uint8_t, (uint8_t *)&t202 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t202 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t202), t201);
            ((uint8_t *)&t202)[4] = 1;
            gm_l18 = t202;
            goto gm_lb10;
        }
gm_lb13:;
        {
            gm_closure t203 = gm_l6;
            void * t204 = F.l0;
            uint32_t t205 = gm_l14;
            uint32_t t206 = gm_l12;
            uint32_t t207 = gm_l11;
            uint32_t t208 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t204, t205, t206, t207);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_closure t209 = t203;
            gm_node *ccx210 = t209.cx;
            gm_node cn211; { gm_node *f = gm_find(cx, 587034433); if (f) { cn211 = *f; cn211.next = ccx210; ccx210 = &cn211; } }
            void * t212 = t209.code;
            uint32_t t213;
            if (GM_PTR_TAGGED(t212)) {
                t213 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t212))(t208);
            } else {
                t213 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t212)(t209.env, ccx210, NULL, t208);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t214;
            GM_ST(uint8_t, (uint8_t *)&t214 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t214 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t214), t213);
            ((uint8_t *)&t214)[4] = 1;
            gm_l18 = t214;
            goto gm_lb10;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 163, 5);
    }
gm_lb10:;
    gm_t9805qtonbsag t215 = gm_l18;
    F.ret = t215;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_lanes_compare_nboj9bu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1, gm_t15hmfia7l7vj a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_lanes_compare_nboj9bu F;
    gm_tgfvecdm744qn gm_l1; /* l */
    gm_t15hmfia7l7vj gm_l2; /* op */
    uint32_t gm_l3; /* x */
    uint32_t gm_l4; /* y */
    uint32_t gm_l5; /* code */
    gm_closure gm_l6; /* flip */
    uint32_t gm_l7; /* m */
    uint32_t gm_l8; /* lo */
    uint32_t gm_l9; /* hi */
    uint32_t gm_l10; /* m */
    uint32_t gm_l11; /* p */
    uint32_t gm_l12; /* q */
    uint32_t gm_l13; /* top */
    uint32_t gm_l14; /* code */
    GM_STACK_CHECK(&F, 1379u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t9805qtonbsag gm_l15;
    gm_t9805qtonbsag gm_l16;
    gm_t9805qtonbsag gm_l17;
    gm_t9805qtonbsag gm_l18;
    uint8_t t16 = GM_LD(uint8_t, ((uint8_t *)&gm_l1));
    if (t16) {
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t18 = ((t17 == ((uint64_t)8ULL)));
        if (t18) {
            gm_l5 = ((uint32_t)26306ULL);
        } else {
            gm_l5 = ((uint32_t)194ULL);
        }
        {
            {
                uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t20 = (uint8_t)(t19 == ((uint8_t)41ULL));
                if (!t20) {
                    goto gm_lb2;
                }
                void * t21 = F.l0;
                uint32_t t22 = gm_l5;
                uint32_t t23 = gm_l3;
                uint32_t t24 = gm_l4;
                uint32_t t25 = gm_f_vop_imm_9tpp4vg_sso7d0d((void *)NULL, cx, NULL, t21, t22, t23, t24, ((int64_t)0LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t26;
                GM_ST(uint8_t, (uint8_t *)&t26 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t26 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t26), t25);
                ((uint8_t *)&t26)[4] = 1;
                gm_l15 = t26;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t28 = (uint8_t)(t27 == ((uint8_t)42ULL));
                if (!t28) {
                    goto gm_lb3;
                }
                void * t29 = F.l0;
                uint32_t t30 = gm_l5;
                uint32_t t31 = gm_l3;
                uint32_t t32 = gm_l4;
                uint32_t t33 = gm_f_vop_imm_9tpp4vg_sso7d0d((void *)NULL, cx, NULL, t29, t30, t31, t32, ((int64_t)4LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t34;
                GM_ST(uint8_t, (uint8_t *)&t34 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t34 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t34), t33);
                ((uint8_t *)&t34)[4] = 1;
                gm_l15 = t34;
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t36 = (uint8_t)(t35 == ((uint8_t)43ULL));
                if (!t36) {
                    goto gm_lb4;
                }
                void * t37 = F.l0;
                uint32_t t38 = gm_l5;
                uint32_t t39 = gm_l3;
                uint32_t t40 = gm_l4;
                uint32_t t41 = gm_f_vop_imm_9tpp4vg_sso7d0d((void *)NULL, cx, NULL, t37, t38, t39, t40, ((int64_t)1LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t42;
                GM_ST(uint8_t, (uint8_t *)&t42 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t42 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t42), t41);
                ((uint8_t *)&t42)[4] = 1;
                gm_l15 = t42;
                goto gm_lb1;
            }
gm_lb4:;
            {
                uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t44 = (uint8_t)(t43 == ((uint8_t)44ULL));
                if (!t44) {
                    goto gm_lb5;
                }
                void * t45 = F.l0;
                uint32_t t46 = gm_l5;
                uint32_t t47 = gm_l3;
                uint32_t t48 = gm_l4;
                uint32_t t49 = gm_f_vop_imm_9tpp4vg_sso7d0d((void *)NULL, cx, NULL, t45, t46, t47, t48, ((int64_t)2LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t50;
                GM_ST(uint8_t, (uint8_t *)&t50 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t50 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t50), t49);
                ((uint8_t *)&t50)[4] = 1;
                gm_l15 = t50;
                goto gm_lb1;
            }
gm_lb5:;
            {
                uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t52 = (uint8_t)(t51 == ((uint8_t)45ULL));
                if (!t52) {
                    goto gm_lb6;
                }
                void * t53 = F.l0;
                uint32_t t54 = gm_l5;
                uint32_t t55 = gm_l4;
                uint32_t t56 = gm_l3;
                uint32_t t57 = gm_f_vop_imm_9tpp4vg_sso7d0d((void *)NULL, cx, NULL, t53, t54, t55, t56, ((int64_t)1LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t58;
                GM_ST(uint8_t, (uint8_t *)&t58 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t58 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t58), t57);
                ((uint8_t *)&t58)[4] = 1;
                gm_l15 = t58;
                goto gm_lb1;
            }
gm_lb6:;
            {
                void * t59 = F.l0;
                uint32_t t60 = gm_l5;
                uint32_t t61 = gm_l4;
                uint32_t t62 = gm_l3;
                uint32_t t63 = gm_f_vop_imm_9tpp4vg_sso7d0d((void *)NULL, cx, NULL, t59, t60, t61, t62, ((int64_t)2LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t64;
                GM_ST(uint8_t, (uint8_t *)&t64 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t64 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t64), t63);
                ((uint8_t *)&t64)[4] = 1;
                gm_l15 = t64;
                goto gm_lb1;
            }
gm_lb7:;
            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 133, 16);
        }
gm_lb1:;
        gm_t9805qtonbsag t65 = gm_l15;
        F.ret = t65;
        goto gm_fret;
    }
    uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t67 = ((t66 == ((uint64_t)8ULL)));
    if (t67) {
        gm_t9805qtonbsag t68;
        memset(&t68, 0, sizeof t68);
        F.ret = t68;
        goto gm_fret;
    }
    gm_closure t69 = ((gm_closure){(void *)gm_f_flip_7knmlis, (void *)&F.h, cx});
    gm_l6 = t69;
    gm_t15hmfia7l7vj t70 = gm_l2;
    gm_t15hmfia7l7vj t71;
    GM_ST(uint8_t, (uint8_t *)&t71 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t71 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t71 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)41ULL));
    gm_t15hmfia7l7vj t72;
    GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t72 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t72 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)42ULL));
    gm_tb272fuhtlf5u t73;
    GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t73 + 0), t71);
    GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t73 + 12), t72);
    uint8_t t74 = 0;
    if (gm_eqg63o53ar52(((uint8_t *)&t73) + 0, ((uint8_t *)&t70))) t74 = 1;
    if (gm_eqg63o53ar52(((uint8_t *)&t73) + 12, ((uint8_t *)&t70))) t74 = 1;
    uint8_t t75 = (uint8_t)(t74);
    if (t75) {
        void * t76 = F.l0;
        uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint32_t t78 = gm_f_by_size_c3ckrn6(((uint32_t)26228ULL), t77);
        uint32_t t79 = gm_l3;
        uint32_t t80 = gm_l4;
        uint32_t t81 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t76, t78, t79, t80);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t81;
        gm_t15hmfia7l7vj t82 = gm_l2;
        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&t82) + 0));
        uint8_t t84 = (uint8_t)((t83 == ((uint8_t)41ULL)));
        gm_t15hmfia7l7vj t85;
        GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t85 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)41ULL));
        if (t84) {
            uint32_t t86 = gm_l7;
            gm_t9805qtonbsag t87;
            GM_ST(uint8_t, (uint8_t *)&t87 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t87 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t87), t86);
            ((uint8_t *)&t87)[4] = 1;
            gm_l16 = t87;
        } else {
            gm_closure t88 = gm_l6;
            uint32_t t89 = gm_l7;
            gm_closure t90 = t88;
            gm_node *ccx91 = t90.cx;
            gm_node cn92; { gm_node *f = gm_find(cx, 587034433); if (f) { cn92 = *f; cn92.next = ccx91; ccx91 = &cn92; } }
            void * t93 = t90.code;
            uint32_t t94;
            if (GM_PTR_TAGGED(t93)) {
                t94 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t93))(t89);
            } else {
                t94 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t93)(t90.env, ccx91, NULL, t89);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t95;
            GM_ST(uint8_t, (uint8_t *)&t95 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t95 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t95), t94);
            ((uint8_t *)&t95)[4] = 1;
            gm_l16 = t95;
        }
        gm_t9805qtonbsag t96 = gm_l16;
        F.ret = t96;
        goto gm_fret;
    }
    {
        {
            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 1));
            uint8_t t98 = (uint8_t)!t97;
            if (!t98) {
                goto gm_lb9;
            }
            uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t100 = (t99 <= ((uint64_t)2ULL));
            if (!t100) {
                goto gm_lb9;
            }
            {
                gm_t15hmfia7l7vj t101 = gm_l2;
                gm_t15hmfia7l7vj t102;
                GM_ST(uint8_t, (uint8_t *)&t102 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t102 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t102 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t102 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)44ULL));
                gm_t15hmfia7l7vj t103;
                GM_ST(uint8_t, (uint8_t *)&t103 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t103 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t103 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t103 + 0), ((uint8_t)45ULL));
                gm_tb272fuhtlf5u t104;
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t104 + 0), t102);
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t104 + 12), t103);
                uint8_t t105 = 0;
                if (gm_eqg63o53ar52(((uint8_t *)&t104) + 0, ((uint8_t *)&t101))) t105 = 1;
                if (gm_eqg63o53ar52(((uint8_t *)&t104) + 12, ((uint8_t *)&t101))) t105 = 1;
                uint8_t t106 = (uint8_t)(t105);
                if (t106) {
                    uint32_t t107 = gm_l3;
                    gm_l8 = t107;
                } else {
                    uint32_t t108 = gm_l4;
                    gm_l8 = t108;
                }
            }
            {
                gm_t15hmfia7l7vj t109 = gm_l2;
                gm_t15hmfia7l7vj t110;
                GM_ST(uint8_t, (uint8_t *)&t110 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t110 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t110 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t110 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)44ULL));
                gm_t15hmfia7l7vj t111;
                GM_ST(uint8_t, (uint8_t *)&t111 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t111 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t111 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t111 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)45ULL));
                gm_tb272fuhtlf5u t112;
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t112 + 0), t110);
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t112 + 12), t111);
                uint8_t t113 = 0;
                if (gm_eqg63o53ar52(((uint8_t *)&t112) + 0, ((uint8_t *)&t109))) t113 = 1;
                if (gm_eqg63o53ar52(((uint8_t *)&t112) + 12, ((uint8_t *)&t109))) t113 = 1;
                uint8_t t114 = (uint8_t)(t113);
                if (t114) {
                    uint32_t t115 = gm_l4;
                    gm_l9 = t115;
                } else {
                    uint32_t t116 = gm_l3;
                    gm_l9 = t116;
                }
            }
            uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t118 = ((t117 == ((uint64_t)1ULL)));
            if (t118) {
                void * t119 = F.l0;
                void * t120 = F.l0;
                uint32_t t121 = gm_l8;
                uint32_t t122 = gm_l9;
                uint32_t t123 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t120, ((uint32_t)26330ULL), t121, t122);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t124 = gm_l8;
                uint32_t t125 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t119, ((uint32_t)26228ULL), t123, t124);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t125;
            } else {
                void * t126 = F.l0;
                uint32_t r127; bool o128 = __builtin_add_overflow(((uint32_t)26228ULL), ((uint32_t)1ULL), &r127);
                if (o128) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 152, 85);
                uint32_t t129 = r127;
                void * t130 = F.l0;
                uint32_t t131 = gm_l8;
                uint32_t t132 = gm_l9;
                uint32_t t133 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t130, ((uint32_t)26329ULL), t131, t132);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t134 = F.l0;
                uint32_t t135 = gm_f_vzero_rh25odi_sso7d0d((void *)NULL, cx, NULL, t134);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t136 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t126, t129, t133, t135);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t136;
            }
            {
                gm_t15hmfia7l7vj t137 = gm_l2;
                gm_t15hmfia7l7vj t138;
                GM_ST(uint8_t, (uint8_t *)&t138 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t138 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t138 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t138 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)44ULL));
                gm_t15hmfia7l7vj t139;
                GM_ST(uint8_t, (uint8_t *)&t139 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t139 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t139 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t139 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t139 + 0), ((uint8_t)46ULL));
                gm_tb272fuhtlf5u t140;
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t140 + 0), t138);
                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t140 + 12), t139);
                uint8_t t141 = 0;
                if (gm_eqg63o53ar52(((uint8_t *)&t140) + 0, ((uint8_t *)&t137))) t141 = 1;
                if (gm_eqg63o53ar52(((uint8_t *)&t140) + 12, ((uint8_t *)&t137))) t141 = 1;
                uint8_t t142 = (uint8_t)(t141);
                if (t142) {
                    uint32_t t143 = gm_l10;
                    gm_t9805qtonbsag t144;
                    GM_ST(uint8_t, (uint8_t *)&t144 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t144 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t144), t143);
                    ((uint8_t *)&t144)[4] = 1;
                    gm_l17 = t144;
                } else {
                    gm_closure t145 = gm_l6;
                    uint32_t t146 = gm_l10;
                    gm_closure t147 = t145;
                    gm_node *ccx148 = t147.cx;
                    gm_node cn149; { gm_node *f = gm_find(cx, 587034433); if (f) { cn149 = *f; cn149.next = ccx148; ccx148 = &cn149; } }
                    void * t150 = t147.code;
                    uint32_t t151;
                    if (GM_PTR_TAGGED(t150)) {
                        t151 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t150))(t146);
                    } else {
                        t151 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t150)(t147.env, ccx148, NULL, t146);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t9805qtonbsag t152;
                    GM_ST(uint8_t, (uint8_t *)&t152 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t152 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t152), t151);
                    ((uint8_t *)&t152)[4] = 1;
                    gm_l17 = t152;
                }
            }
            gm_t9805qtonbsag t153 = gm_l17;
            F.ret = t153;
            goto gm_fret;
        }
gm_lb9:;
    }
gm_lb8:;
    uint32_t t154 = gm_l3;
    gm_l11 = t154;
    uint32_t t155 = gm_l4;
    gm_l12 = t155;
    uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 1));
    uint8_t t157 = (uint8_t)!t156;
    if (t157) {
        void * t158 = F.l0;
        gm_tgfvecdm744qn t159 = gm_l1;
        void * t160 = F.l0;
        uint32_t t161 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t160, ((int64_t)2147483648LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t162 = gm_f_splat_dokflbk_sso7d0d((void *)NULL, cx, NULL, t158, t159, t161);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t162;
        void * t163 = F.l0;
        uint32_t t164 = gm_l3;
        uint32_t t165 = gm_l13;
        uint32_t t166 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t163, ((uint32_t)26351ULL), t164, t165);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t166;
        void * t167 = F.l0;
        uint32_t t168 = gm_l4;
        uint32_t t169 = gm_l13;
        uint32_t t170 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t167, ((uint32_t)26351ULL), t168, t169);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l12 = t170;
    }
    uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint32_t t172 = gm_f_by_size_c3ckrn6(((uint32_t)26212ULL), t171);
    gm_l14 = t172;
    {
        {
            uint8_t t173 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t174 = (uint8_t)(t173 == ((uint8_t)45ULL));
            if (!t174) {
                goto gm_lb11;
            }
            void * t175 = F.l0;
            uint32_t t176 = gm_l14;
            uint32_t t177 = gm_l11;
            uint32_t t178 = gm_l12;
            uint32_t t179 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t175, t176, t177, t178);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t180;
            GM_ST(uint8_t, (uint8_t *)&t180 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t180 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t180), t179);
            ((uint8_t *)&t180)[4] = 1;
            gm_l18 = t180;
            goto gm_lb10;
        }
gm_lb11:;
        {
            uint8_t t181 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t182 = (uint8_t)(t181 == ((uint8_t)43ULL));
            if (!t182) {
                goto gm_lb12;
            }
            void * t183 = F.l0;
            uint32_t t184 = gm_l14;
            uint32_t t185 = gm_l12;
            uint32_t t186 = gm_l11;
            uint32_t t187 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t183, t184, t185, t186);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t188;
            GM_ST(uint8_t, (uint8_t *)&t188 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t188 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t188), t187);
            ((uint8_t *)&t188)[4] = 1;
            gm_l18 = t188;
            goto gm_lb10;
        }
gm_lb12:;
        {
            uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t190 = (uint8_t)(t189 == ((uint8_t)44ULL));
            if (!t190) {
                goto gm_lb13;
            }
            gm_closure t191 = gm_l6;
            void * t192 = F.l0;
            uint32_t t193 = gm_l14;
            uint32_t t194 = gm_l11;
            uint32_t t195 = gm_l12;
            uint32_t t196 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t192, t193, t194, t195);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_closure t197 = t191;
            gm_node *ccx198 = t197.cx;
            gm_node cn199; { gm_node *f = gm_find(cx, 587034433); if (f) { cn199 = *f; cn199.next = ccx198; ccx198 = &cn199; } }
            void * t200 = t197.code;
            uint32_t t201;
            if (GM_PTR_TAGGED(t200)) {
                t201 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t200))(t196);
            } else {
                t201 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t200)(t197.env, ccx198, NULL, t196);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t202;
            GM_ST(uint8_t, (uint8_t *)&t202 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t202 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t202), t201);
            ((uint8_t *)&t202)[4] = 1;
            gm_l18 = t202;
            goto gm_lb10;
        }
gm_lb13:;
        {
            gm_closure t203 = gm_l6;
            void * t204 = F.l0;
            uint32_t t205 = gm_l14;
            uint32_t t206 = gm_l12;
            uint32_t t207 = gm_l11;
            uint32_t t208 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t204, t205, t206, t207);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_closure t209 = t203;
            gm_node *ccx210 = t209.cx;
            gm_node cn211; { gm_node *f = gm_find(cx, 587034433); if (f) { cn211 = *f; cn211.next = ccx210; ccx210 = &cn211; } }
            void * t212 = t209.code;
            uint32_t t213;
            if (GM_PTR_TAGGED(t212)) {
                t213 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t212))(t208);
            } else {
                t213 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t212)(t209.env, ccx210, NULL, t208);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t214;
            GM_ST(uint8_t, (uint8_t *)&t214 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t214 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t214), t213);
            ((uint8_t *)&t214)[4] = 1;
            gm_l18 = t214;
            goto gm_lb10;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 163, 5);
    }
gm_lb10:;
    gm_t9805qtonbsag t215 = gm_l18;
    F.ret = t215;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_least_simd_kgm95at(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_least_simd_kgm95at F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* min_ */
    uint64_t gm_l5; /* n */
    gm_tgfvecdm744qn gm_l6; /* l */
    GM_STACK_CHECK(&F, 379u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    F.l4 = a4;
    gm_tf5srh4mp4b3i gm_l8;
    gm_tismvprs8r13f gm_l9;
    gm_t71g51ji7lh3m gm_l10;
    uint32_t gm_l11;
    uint32_t gm_l12;
    uint32_t gm_l13;
    void * t6 = F.l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    gm_t88rcucg1b7uk t8 = gm_l1;
    gm_tf5srh4mp4b3i t9 = gm_f_parts_of_a7b164m((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t9;
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
    if (t10) {
        uint64_t t11 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
        gm_l5 = t11;
    } else {
        gm_t46lmulm8gaj3 t12;
        memset(&t12, 0, sizeof t12);
        F.ret = t12;
        goto gm_fret;
    }
    {
        void * t13 = F.l0;
        void * t14 = GM_LD(void *, ((uint8_t *)t13));
        void * t15 = F.l0;
        void * t16 = GM_LD(void *, ((uint8_t *)t15));
        gm_t88rcucg1b7uk t17 = gm_l1;
        gm_f_lanes_of_g09btv8((void *)&gm_l9, (void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l9) + 8));
        gm_f_lane_kind_1v1s1u3((void *)&gm_l10, (void *)NULL, cx, NULL, t14, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
    if (t19) {
        gm_tgfvecdm744qn t20 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l10));
        gm_l6 = t20;
    } else {
        gm_t46lmulm8gaj3 t21;
        memset(&t21, 0, sizeof t21);
        F.ret = t21;
        goto gm_fret;
    }
    uint8_t t22 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
    if (t22) {
        gm_t46lmulm8gaj3 t23;
        memset(&t23, 0, sizeof t23);
        F.ret = t23;
        goto gm_fret;
    }
    {
        {
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t25 = ((t24 == ((uint64_t)1ULL)));
            if (!t25) {
                goto gm_lb2;
            }
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 1));
            uint8_t t27 = (uint8_t)!t26;
            if (!t27) {
                goto gm_lb2;
            }
            uint8_t t28 = gm_l2;
            if (t28) {
                gm_l11 = ((uint32_t)26330ULL);
            } else {
                gm_l11 = ((uint32_t)26334ULL);
            }
            uint32_t t29 = gm_l11;
            F.l7 = t29;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t31 = ((t30 == ((uint64_t)2ULL)));
                if (!t31) {
                    goto gm_lb4;
                }
                uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 1));
                if (!t32) {
                    goto gm_lb4;
                }
                uint8_t t33 = gm_l2;
                if (t33) {
                    gm_l13 = ((uint32_t)26346ULL);
                } else {
                    gm_l13 = ((uint32_t)26350ULL);
                }
                uint32_t t34 = gm_l13;
                gm_l12 = t34;
                goto gm_lb3;
            }
gm_lb4:;
            gm_t46lmulm8gaj3 t35;
            memset(&t35, 0, sizeof t35);
            F.ret = t35;
            goto gm_fret;
            gm_l12 = ((uint32_t)0);
        }
gm_lb3:;
        uint32_t t36 = gm_l12;
        F.l7 = t36;
    }
gm_lb1:;
    void * t37 = F.l0;
    gm_t88rcucg1b7uk t38 = gm_l1;
    uint64_t t39 = gm_l5;
    gm_closure t40 = ((gm_closure){(void *)gm_f_fn_b2vjn53, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t41 = gm_f_make_parts_of_q6qd71g((void *)NULL, cx, NULL, t37, t38, t39, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t42;
    GM_ST(uint8_t, (uint8_t *)&t42 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t42 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t42), t41);
    ((uint8_t *)&t42)[8] = 1;
    F.ret = t42;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_least_simd_kgm95at_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_least_simd_kgm95at F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* min_ */
    uint64_t gm_l5; /* n */
    gm_tgfvecdm744qn gm_l6; /* l */
    GM_STACK_CHECK(&F, 379u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    F.l4 = a4;
    gm_tf5srh4mp4b3i gm_l8;
    gm_tismvprs8r13f gm_l9;
    gm_t71g51ji7lh3m gm_l10;
    uint32_t gm_l11;
    uint32_t gm_l12;
    uint32_t gm_l13;
    void * t6 = F.l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    gm_t88rcucg1b7uk t8 = gm_l1;
    gm_tf5srh4mp4b3i t9 = gm_f_parts_of_a7b164m_s8bq5vr((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t9;
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
    if (t10) {
        uint64_t t11 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
        gm_l5 = t11;
    } else {
        gm_t46lmulm8gaj3 t12;
        memset(&t12, 0, sizeof t12);
        F.ret = t12;
        goto gm_fret;
    }
    {
        void * t13 = F.l0;
        void * t14 = GM_LD(void *, ((uint8_t *)t13));
        void * t15 = F.l0;
        void * t16 = GM_LD(void *, ((uint8_t *)t15));
        gm_t88rcucg1b7uk t17 = gm_l1;
        gm_f_lanes_of_g09btv8_s8bq5vr((void *)&gm_l9, (void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l9) + 8));
        gm_f_lane_kind_1v1s1u3_s8bq5vr((void *)&gm_l10, (void *)NULL, cx, NULL, t14, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
    if (t19) {
        gm_tgfvecdm744qn t20 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l10));
        gm_l6 = t20;
    } else {
        gm_t46lmulm8gaj3 t21;
        memset(&t21, 0, sizeof t21);
        F.ret = t21;
        goto gm_fret;
    }
    uint8_t t22 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
    if (t22) {
        gm_t46lmulm8gaj3 t23;
        memset(&t23, 0, sizeof t23);
        F.ret = t23;
        goto gm_fret;
    }
    {
        {
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t25 = ((t24 == ((uint64_t)1ULL)));
            if (!t25) {
                goto gm_lb2;
            }
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 1));
            uint8_t t27 = (uint8_t)!t26;
            if (!t27) {
                goto gm_lb2;
            }
            uint8_t t28 = gm_l2;
            if (t28) {
                gm_l11 = ((uint32_t)26330ULL);
            } else {
                gm_l11 = ((uint32_t)26334ULL);
            }
            uint32_t t29 = gm_l11;
            F.l7 = t29;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t31 = ((t30 == ((uint64_t)2ULL)));
                if (!t31) {
                    goto gm_lb4;
                }
                uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 1));
                if (!t32) {
                    goto gm_lb4;
                }
                uint8_t t33 = gm_l2;
                if (t33) {
                    gm_l13 = ((uint32_t)26346ULL);
                } else {
                    gm_l13 = ((uint32_t)26350ULL);
                }
                uint32_t t34 = gm_l13;
                gm_l12 = t34;
                goto gm_lb3;
            }
gm_lb4:;
            gm_t46lmulm8gaj3 t35;
            memset(&t35, 0, sizeof t35);
            F.ret = t35;
            goto gm_fret;
            gm_l12 = ((uint32_t)0);
        }
gm_lb3:;
        uint32_t t36 = gm_l12;
        F.l7 = t36;
    }
gm_lb1:;
    void * t37 = F.l0;
    gm_t88rcucg1b7uk t38 = gm_l1;
    uint64_t t39 = gm_l5;
    gm_closure t40 = ((gm_closure){(void *)gm_f_fn_b2vjn53, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t41 = gm_f_make_parts_of_q6qd71g_s8bq5vr((void *)NULL, cx, NULL, t37, t38, t39, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t42;
    GM_ST(uint8_t, (uint8_t *)&t42 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t42 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t42), t41);
    ((uint8_t *)&t42)[8] = 1;
    F.ret = t42;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_least_simd_kgm95at_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_least_simd_kgm95at F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* min_ */
    uint64_t gm_l5; /* n */
    gm_tgfvecdm744qn gm_l6; /* l */
    GM_STACK_CHECK(&F, 379u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    F.l4 = a4;
    gm_tf5srh4mp4b3i gm_l8;
    gm_tismvprs8r13f gm_l9;
    gm_t71g51ji7lh3m gm_l10;
    uint32_t gm_l11;
    uint32_t gm_l12;
    uint32_t gm_l13;
    void * t6 = F.l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    gm_t88rcucg1b7uk t8 = gm_l1;
    gm_tf5srh4mp4b3i t9 = gm_f_parts_of_a7b164m_sso7d0d((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t9;
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
    if (t10) {
        uint64_t t11 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
        gm_l5 = t11;
    } else {
        gm_t46lmulm8gaj3 t12;
        memset(&t12, 0, sizeof t12);
        F.ret = t12;
        goto gm_fret;
    }
    {
        void * t13 = F.l0;
        void * t14 = GM_LD(void *, ((uint8_t *)t13));
        void * t15 = F.l0;
        void * t16 = GM_LD(void *, ((uint8_t *)t15));
        gm_t88rcucg1b7uk t17 = gm_l1;
        gm_f_lanes_of_g09btv8_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l9) + 8));
        gm_f_lane_kind_1v1s1u3_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t14, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
    if (t19) {
        gm_tgfvecdm744qn t20 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l10));
        gm_l6 = t20;
    } else {
        gm_t46lmulm8gaj3 t21;
        memset(&t21, 0, sizeof t21);
        F.ret = t21;
        goto gm_fret;
    }
    uint8_t t22 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
    if (t22) {
        gm_t46lmulm8gaj3 t23;
        memset(&t23, 0, sizeof t23);
        F.ret = t23;
        goto gm_fret;
    }
    {
        {
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t25 = ((t24 == ((uint64_t)1ULL)));
            if (!t25) {
                goto gm_lb2;
            }
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 1));
            uint8_t t27 = (uint8_t)!t26;
            if (!t27) {
                goto gm_lb2;
            }
            uint8_t t28 = gm_l2;
            if (t28) {
                gm_l11 = ((uint32_t)26330ULL);
            } else {
                gm_l11 = ((uint32_t)26334ULL);
            }
            uint32_t t29 = gm_l11;
            F.l7 = t29;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t31 = ((t30 == ((uint64_t)2ULL)));
                if (!t31) {
                    goto gm_lb4;
                }
                uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 1));
                if (!t32) {
                    goto gm_lb4;
                }
                uint8_t t33 = gm_l2;
                if (t33) {
                    gm_l13 = ((uint32_t)26346ULL);
                } else {
                    gm_l13 = ((uint32_t)26350ULL);
                }
                uint32_t t34 = gm_l13;
                gm_l12 = t34;
                goto gm_lb3;
            }
gm_lb4:;
            gm_t46lmulm8gaj3 t35;
            memset(&t35, 0, sizeof t35);
            F.ret = t35;
            goto gm_fret;
            gm_l12 = ((uint32_t)0);
        }
gm_lb3:;
        uint32_t t36 = gm_l12;
        F.l7 = t36;
    }
gm_lb1:;
    void * t37 = F.l0;
    gm_t88rcucg1b7uk t38 = gm_l1;
    uint64_t t39 = gm_l5;
    gm_closure t40 = ((gm_closure){(void *)gm_f_fn_b2vjn53, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t41 = gm_f_make_parts_of_q6qd71g_sso7d0d((void *)NULL, cx, NULL, t37, t38, t39, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t42;
    GM_ST(uint8_t, (uint8_t *)&t42 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t42 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t42), t41);
    ((uint8_t *)&t42)[8] = 1;
    F.ret = t42;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_make_parts_of_q6qd71g(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_closure a3) {
    struct gm_fr_make_parts_of_q6qd71g F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* n */
    gm_closure gm_l3; /* f */
    uint32_t gm_l4; /* res */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    GM_STACK_CHECK(&F, 262u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l1;
    uint32_t t9 = gm_f_temp_slot_3guqtdo((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t9;
    gm_l6 = ((uint64_t)0ULL);
    uint64_t t10 = gm_l2;
    gm_l5 = t10;
    {
        for (;;) {
            uint64_t t11 = gm_l6;
            uint64_t t12 = gm_l5;
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l6;
                        gm_l7 = t14;
                        void * t15 = gm_l0;
                        uint32_t t16 = gm_l4;
                        gm_closure t17 = gm_l3;
                        uint64_t t18 = gm_l7;
                        gm_t9qkh0rsooc8d t19;
                        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)10ULL));
                        gm_closure t20 = t17;
                        gm_node *ccx21 = t20.cx;
                        gm_node cn22; { gm_node *f = gm_find(cx, 587034433); if (f) { cn22 = *f; cn22.next = ccx21; ccx21 = &cn22; } }
                        void * t23 = t20.code;
                        uint32_t t24;
                        if (GM_PTR_TAGGED(t23)) {
                            t24 = ((uint32_t (*)(uint64_t))GM_PTR_UNTAG(t23))(t18);
                        } else {
                            t24 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint64_t))t23)(t20.env, ccx21, NULL, t18);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t25 = gm_l7;
                        uint64_t r26; bool o27 = __builtin_mul_overflow(t25, ((uint64_t)16ULL), &r26);
                        if (o27) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 53, 49);
                        uint64_t t28 = r26;
                        gm_b0_1 t29 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t15, t19, t16, t24, t28);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 53, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t30 = gm_l6;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t31;
        }
    }
gm_lb1:;
    uint32_t t32 = gm_l4;
    gm_tj2m9dbh1ekv6 t33;
    GM_ST(uint8_t, (uint8_t *)&t33 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t33 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)2ULL));
    GM_ST(uint32_t, ((uint8_t *)&t33 + 4), t32);
    F.ret = t33;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_make_parts_of_q6qd71g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_closure a3) {
    struct gm_fr_make_parts_of_q6qd71g F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* n */
    gm_closure gm_l3; /* f */
    uint32_t gm_l4; /* res */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    GM_STACK_CHECK(&F, 262u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l1;
    uint32_t t9 = gm_f_temp_slot_3guqtdo_s8bq5vr((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t9;
    gm_l6 = ((uint64_t)0ULL);
    uint64_t t10 = gm_l2;
    gm_l5 = t10;
    {
        for (;;) {
            uint64_t t11 = gm_l6;
            uint64_t t12 = gm_l5;
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l6;
                        gm_l7 = t14;
                        void * t15 = gm_l0;
                        uint32_t t16 = gm_l4;
                        gm_closure t17 = gm_l3;
                        uint64_t t18 = gm_l7;
                        gm_t9qkh0rsooc8d t19;
                        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)10ULL));
                        gm_closure t20 = t17;
                        gm_node *ccx21 = t20.cx;
                        gm_node cn22; { gm_node *f = gm_find(cx, 587034433); if (f) { cn22 = *f; cn22.next = ccx21; ccx21 = &cn22; } }
                        void * t23 = t20.code;
                        uint32_t t24;
                        if (GM_PTR_TAGGED(t23)) {
                            t24 = ((uint32_t (*)(uint64_t))GM_PTR_UNTAG(t23))(t18);
                        } else {
                            t24 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint64_t))t23)(t20.env, ccx21, NULL, t18);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t25 = gm_l7;
                        uint64_t r26; bool o27 = __builtin_mul_overflow(t25, ((uint64_t)16ULL), &r26);
                        if (o27) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 53, 49);
                        uint64_t t28 = r26;
                        gm_b0_1 t29 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t15, t19, t16, t24, t28);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 53, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t30 = gm_l6;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t31;
        }
    }
gm_lb1:;
    uint32_t t32 = gm_l4;
    gm_tj2m9dbh1ekv6 t33;
    GM_ST(uint8_t, (uint8_t *)&t33 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t33 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)2ULL));
    GM_ST(uint32_t, ((uint8_t *)&t33 + 4), t32);
    F.ret = t33;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_make_parts_of_q6qd71g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_closure a3) {
    struct gm_fr_make_parts_of_q6qd71g F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* n */
    gm_closure gm_l3; /* f */
    uint32_t gm_l4; /* res */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    GM_STACK_CHECK(&F, 262u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l1;
    uint32_t t9 = gm_f_temp_slot_3guqtdo_sso7d0d((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t9;
    gm_l6 = ((uint64_t)0ULL);
    uint64_t t10 = gm_l2;
    gm_l5 = t10;
    {
        for (;;) {
            uint64_t t11 = gm_l6;
            uint64_t t12 = gm_l5;
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l6;
                        gm_l7 = t14;
                        void * t15 = gm_l0;
                        uint32_t t16 = gm_l4;
                        gm_closure t17 = gm_l3;
                        uint64_t t18 = gm_l7;
                        gm_t9qkh0rsooc8d t19;
                        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)10ULL));
                        gm_closure t20 = t17;
                        gm_node *ccx21 = t20.cx;
                        gm_node cn22; { gm_node *f = gm_find(cx, 587034433); if (f) { cn22 = *f; cn22.next = ccx21; ccx21 = &cn22; } }
                        void * t23 = t20.code;
                        uint32_t t24;
                        if (GM_PTR_TAGGED(t23)) {
                            t24 = ((uint32_t (*)(uint64_t))GM_PTR_UNTAG(t23))(t18);
                        } else {
                            t24 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint64_t))t23)(t20.env, ccx21, NULL, t18);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t25 = gm_l7;
                        uint64_t r26; bool o27 = __builtin_mul_overflow(t25, ((uint64_t)16ULL), &r26);
                        if (o27) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 53, 49);
                        uint64_t t28 = r26;
                        gm_b0_1 t29 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t15, t19, t16, t24, t28);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 53, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t30 = gm_l6;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t31;
        }
    }
gm_lb1:;
    uint32_t t32 = gm_l4;
    gm_tj2m9dbh1ekv6 t33;
    GM_ST(uint8_t, (uint8_t *)&t33 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t33 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)2ULL));
    GM_ST(uint32_t, ((uint8_t *)&t33 + 4), t32);
    F.ret = t33;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_map_simd_lc14o5p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3) {
    struct gm_fr_map_simd_lc14o5p F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* root */
    uint64_t gm_l4; /* n */
    gm_tgfvecdm744qn gm_l5; /* l */
    GM_STACK_CHECK(&F, 423u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_tf5srh4mp4b3i gm_l8;
    gm_tismvprs8r13f gm_l9;
    gm_t71g51ji7lh3m gm_l10;
    void * t2 = F.l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tf5srh4mp4b3i t5 = gm_f_parts_of_a7b164m((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t5;
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
        gm_l4 = t7;
    } else {
        gm_t46lmulm8gaj3 t8;
        memset(&t8, 0, sizeof t8);
        F.ret = t8;
        goto gm_fret;
    }
    {
        void * t9 = F.l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        void * t11 = F.l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        gm_t88rcucg1b7uk t13 = gm_l1;
        gm_f_lanes_of_g09btv8((void *)&gm_l9, (void *)NULL, cx, NULL, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l9) + 8));
        gm_f_lane_kind_1v1s1u3((void *)&gm_l10, (void *)NULL, cx, NULL, t10, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
    if (t15) {
        gm_tgfvecdm744qn t16 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l10));
        gm_l5 = t16;
    } else {
        gm_t46lmulm8gaj3 t17;
        memset(&t17, 0, sizeof t17);
        F.ret = t17;
        goto gm_fret;
    }
    uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)&gm_l5));
    uint8_t t19 = (uint8_t)!t18;
    if (t19) {
        gm_t46lmulm8gaj3 t20;
        memset(&t20, 0, sizeof t20);
        F.ret = t20;
        goto gm_fret;
    }
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint8_t t22 = ((t21 == ((uint64_t)8ULL)));
    if (t22) {
        F.l6 = ((uint32_t)26112ULL);
    } else {
        F.l6 = ((uint32_t)0ULL);
    }
    uint8_t t23 = gm_l2;
    if (t23) {
        void * t24 = F.l0;
        gm_t88rcucg1b7uk t25 = gm_l1;
        uint64_t t26 = gm_l4;
        gm_closure t27 = ((gm_closure){(void *)gm_f_fn_848c2n3, (void *)&F.h, cx});
        gm_tj2m9dbh1ekv6 t28 = gm_f_make_parts_of_q6qd71g((void *)NULL, cx, NULL, t24, t25, t26, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t46lmulm8gaj3 t29;
        GM_ST(uint8_t, (uint8_t *)&t29 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t29 + 10, 0);
        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t29), t28);
        ((uint8_t *)&t29)[8] = 1;
        F.ret = t29;
        goto gm_fret;
    }
    void * t30 = F.l0;
    gm_tgfvecdm744qn t31 = gm_l5;
    uint32_t t32 = gm_f_sign_bits_gm40g62((void *)NULL, cx, NULL, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t32;
    void * t33 = F.l0;
    gm_t88rcucg1b7uk t34 = gm_l1;
    uint64_t t35 = gm_l4;
    gm_closure t36 = ((gm_closure){(void *)gm_f_fn_qmfn81j, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t37 = gm_f_make_parts_of_q6qd71g((void *)NULL, cx, NULL, t33, t34, t35, t36);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t38;
    GM_ST(uint8_t, (uint8_t *)&t38 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t38 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t38), t37);
    ((uint8_t *)&t38)[8] = 1;
    F.ret = t38;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_map_simd_lc14o5p_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3) {
    struct gm_fr_map_simd_lc14o5p F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* root */
    uint64_t gm_l4; /* n */
    gm_tgfvecdm744qn gm_l5; /* l */
    GM_STACK_CHECK(&F, 423u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_tf5srh4mp4b3i gm_l8;
    gm_tismvprs8r13f gm_l9;
    gm_t71g51ji7lh3m gm_l10;
    void * t2 = F.l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tf5srh4mp4b3i t5 = gm_f_parts_of_a7b164m_s8bq5vr((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t5;
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
        gm_l4 = t7;
    } else {
        gm_t46lmulm8gaj3 t8;
        memset(&t8, 0, sizeof t8);
        F.ret = t8;
        goto gm_fret;
    }
    {
        void * t9 = F.l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        void * t11 = F.l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        gm_t88rcucg1b7uk t13 = gm_l1;
        gm_f_lanes_of_g09btv8_s8bq5vr((void *)&gm_l9, (void *)NULL, cx, NULL, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l9) + 8));
        gm_f_lane_kind_1v1s1u3_s8bq5vr((void *)&gm_l10, (void *)NULL, cx, NULL, t10, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
    if (t15) {
        gm_tgfvecdm744qn t16 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l10));
        gm_l5 = t16;
    } else {
        gm_t46lmulm8gaj3 t17;
        memset(&t17, 0, sizeof t17);
        F.ret = t17;
        goto gm_fret;
    }
    uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)&gm_l5));
    uint8_t t19 = (uint8_t)!t18;
    if (t19) {
        gm_t46lmulm8gaj3 t20;
        memset(&t20, 0, sizeof t20);
        F.ret = t20;
        goto gm_fret;
    }
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint8_t t22 = ((t21 == ((uint64_t)8ULL)));
    if (t22) {
        F.l6 = ((uint32_t)26112ULL);
    } else {
        F.l6 = ((uint32_t)0ULL);
    }
    uint8_t t23 = gm_l2;
    if (t23) {
        void * t24 = F.l0;
        gm_t88rcucg1b7uk t25 = gm_l1;
        uint64_t t26 = gm_l4;
        gm_closure t27 = ((gm_closure){(void *)gm_f_fn_848c2n3, (void *)&F.h, cx});
        gm_tj2m9dbh1ekv6 t28 = gm_f_make_parts_of_q6qd71g_s8bq5vr((void *)NULL, cx, NULL, t24, t25, t26, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t46lmulm8gaj3 t29;
        GM_ST(uint8_t, (uint8_t *)&t29 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t29 + 10, 0);
        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t29), t28);
        ((uint8_t *)&t29)[8] = 1;
        F.ret = t29;
        goto gm_fret;
    }
    void * t30 = F.l0;
    gm_tgfvecdm744qn t31 = gm_l5;
    uint32_t t32 = gm_f_sign_bits_gm40g62_s8bq5vr((void *)NULL, cx, NULL, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t32;
    void * t33 = F.l0;
    gm_t88rcucg1b7uk t34 = gm_l1;
    uint64_t t35 = gm_l4;
    gm_closure t36 = ((gm_closure){(void *)gm_f_fn_qmfn81j, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t37 = gm_f_make_parts_of_q6qd71g_s8bq5vr((void *)NULL, cx, NULL, t33, t34, t35, t36);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t38;
    GM_ST(uint8_t, (uint8_t *)&t38 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t38 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t38), t37);
    ((uint8_t *)&t38)[8] = 1;
    F.ret = t38;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_map_simd_lc14o5p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3) {
    struct gm_fr_map_simd_lc14o5p F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* root */
    uint64_t gm_l4; /* n */
    gm_tgfvecdm744qn gm_l5; /* l */
    GM_STACK_CHECK(&F, 423u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_tf5srh4mp4b3i gm_l8;
    gm_tismvprs8r13f gm_l9;
    gm_t71g51ji7lh3m gm_l10;
    void * t2 = F.l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tf5srh4mp4b3i t5 = gm_f_parts_of_a7b164m_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t5;
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
        gm_l4 = t7;
    } else {
        gm_t46lmulm8gaj3 t8;
        memset(&t8, 0, sizeof t8);
        F.ret = t8;
        goto gm_fret;
    }
    {
        void * t9 = F.l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        void * t11 = F.l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        gm_t88rcucg1b7uk t13 = gm_l1;
        gm_f_lanes_of_g09btv8_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l9) + 8));
        gm_f_lane_kind_1v1s1u3_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t10, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
    if (t15) {
        gm_tgfvecdm744qn t16 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l10));
        gm_l5 = t16;
    } else {
        gm_t46lmulm8gaj3 t17;
        memset(&t17, 0, sizeof t17);
        F.ret = t17;
        goto gm_fret;
    }
    uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)&gm_l5));
    uint8_t t19 = (uint8_t)!t18;
    if (t19) {
        gm_t46lmulm8gaj3 t20;
        memset(&t20, 0, sizeof t20);
        F.ret = t20;
        goto gm_fret;
    }
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint8_t t22 = ((t21 == ((uint64_t)8ULL)));
    if (t22) {
        F.l6 = ((uint32_t)26112ULL);
    } else {
        F.l6 = ((uint32_t)0ULL);
    }
    uint8_t t23 = gm_l2;
    if (t23) {
        void * t24 = F.l0;
        gm_t88rcucg1b7uk t25 = gm_l1;
        uint64_t t26 = gm_l4;
        gm_closure t27 = ((gm_closure){(void *)gm_f_fn_848c2n3, (void *)&F.h, cx});
        gm_tj2m9dbh1ekv6 t28 = gm_f_make_parts_of_q6qd71g_sso7d0d((void *)NULL, cx, NULL, t24, t25, t26, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t46lmulm8gaj3 t29;
        GM_ST(uint8_t, (uint8_t *)&t29 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t29 + 10, 0);
        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t29), t28);
        ((uint8_t *)&t29)[8] = 1;
        F.ret = t29;
        goto gm_fret;
    }
    void * t30 = F.l0;
    gm_tgfvecdm744qn t31 = gm_l5;
    uint32_t t32 = gm_f_sign_bits_gm40g62_sso7d0d((void *)NULL, cx, NULL, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t32;
    void * t33 = F.l0;
    gm_t88rcucg1b7uk t34 = gm_l1;
    uint64_t t35 = gm_l4;
    gm_closure t36 = ((gm_closure){(void *)gm_f_fn_qmfn81j, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t37 = gm_f_make_parts_of_q6qd71g_sso7d0d((void *)NULL, cx, NULL, t33, t34, t35, t36);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t38;
    GM_ST(uint8_t, (uint8_t *)&t38 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t38 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t38), t37);
    ((uint8_t *)&t38)[8] = 1;
    F.ret = t38;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_mask_simd_n4ds4rk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, uint64_t a3, uint32_t a4) {
    struct gm_fr_mask_simd_n4ds4rk F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t15hmfia7l7vj gm_l2; /* op */
    uint64_t gm_l3; /* n */
    uint32_t gm_l4; /* a */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* k */
    gm_t9qkh0rsooc8d gm_l9; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l10; /* <tmp> */
    uint32_t gm_l11; /* <tmp> */
    int64_t gm_l12; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l13; /* <tmp> */
    uint32_t gm_l14; /* <tmp> */
    uint32_t gm_l15; /* m */
    GM_STACK_CHECK(&F, 655u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l16;
    uint32_t gm_l17;
    gm_t46lmulm8gaj3 gm_l18;
    uint64_t t11 = gm_l3;
    gm_t2lqu8jsj511d t12;
    GM_ST(uint64_t, ((uint8_t *)&t12 + 0), ((uint64_t)16ULL));
    GM_ST(uint64_t, ((uint8_t *)&t12 + 8), ((uint64_t)32ULL));
    uint8_t t13 = 0;
    if (gm_eqb2nno7n67r(((uint8_t *)&t12) + 0, ((uint8_t *)&t11))) t13 = 1;
    if (gm_eqb2nno7n67r(((uint8_t *)&t12) + 8, ((uint8_t *)&t11))) t13 = 1;
    uint8_t t14 = (uint8_t)(!t13);
    if (t14) {
        gm_l16 = ((uint8_t)1);
    } else {
        gm_t15hmfia7l7vj t15 = gm_l2;
        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&t15) + 0));
        uint8_t t17 = (uint8_t)((t16 == ((uint8_t)52ULL)));
        gm_t15hmfia7l7vj t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)52ULL));
        gm_l16 = t17;
    }
    uint8_t t19 = gm_l16;
    if (t19) {
        gm_t46lmulm8gaj3 t20;
        memset(&t20, 0, sizeof t20);
        F.ret = t20;
        goto gm_fret;
    }
    F.l5 = ((uint32_t)4294967295ULL);
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t21 = gm_l3;
    if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 222, 17);
    uint64_t t22 = (uint64_t)(t21 / ((uint64_t)16ULL));
    gm_l6 = t22;
    {
        for (;;) {
            uint64_t t24 = gm_l7;
            uint64_t t25 = gm_l6;
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t27 = gm_l7;
                        gm_l8 = t27;
                        {
                            void * t28 = F.l0;
                            gm_t9qkh0rsooc8d t29;
                            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)64ULL));
                            gm_l13 = t29;
                            void * t30 = F.l0;
                            gm_t9qkh0rsooc8d t31;
                            GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)63ULL));
                            gm_l9 = t31;
                            gm_t9qkh0rsooc8d t32;
                            GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)10ULL));
                            gm_l10 = t32;
                            void * t33 = F.l0;
                            uint32_t t34 = gm_l4;
                            uint64_t t35 = gm_l8;
                            uint32_t t36 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t33, t34, t35);
                            if (gm_unw.kind) {
                                goto gm_ll23;
                            }
                            gm_l11 = t36;
                            gm_l12 = ((int64_t)7LL);
                            gm_t9qkh0rsooc8d t37 = gm_l9;
                            gm_t9qkh0rsooc8d t38 = gm_l10;
                            gm_t9qkh0rsooc8d t39 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t40 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            uint32_t t41 = gm_l11;
                            int64_t t42 = gm_l12;
                            gm_tv02ib90236ti t43;
                            GM_ST(uint8_t, (uint8_t *)&t43 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t43 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t43 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 0), t37);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 1), t38);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 2), t39);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 3), t40);
                            GM_ST(uint8_t, ((uint8_t *)&t43 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t43 + 8), t41);
                            GM_ST(uint32_t, ((uint8_t *)&t43 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t43 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t43 + 20), ((uint32_t)419441ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t43 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t43 + 32), t42);
                            uint32_t t44 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t30, &t43);
                            if (gm_unw.kind) {
                                goto gm_ll23;
                            }
                            gm_l14 = t44;
                            gm_t9qkh0rsooc8d t45 = gm_l13;
                            gm_t9qkh0rsooc8d t46 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                            gm_t9qkh0rsooc8d t47 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t48 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            uint32_t t49 = gm_l14;
                            gm_tv02ib90236ti t50;
                            GM_ST(uint8_t, (uint8_t *)&t50 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t50 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t50 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 0), t45);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 1), t46);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 2), t47);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 3), t48);
                            GM_ST(uint8_t, ((uint8_t *)&t50 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t50 + 8), t49);
                            GM_ST(uint32_t, ((uint8_t *)&t50 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t50 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t50 + 20), ((uint32_t)26327ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t50 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t50 + 32), ((int64_t)0LL));
                            uint32_t t51 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t28, &t50);
                            if (gm_unw.kind) {
                                goto gm_ll23;
                            }
                            gm_l15 = t51;
                        }
                        uint64_t t52 = gm_l8;
                        uint8_t t53 = ((t52 == ((uint64_t)0ULL)));
                        if (t53) {
                            uint32_t t54 = gm_l15;
                            gm_l17 = t54;
                        } else {
                            void * t55 = F.l0;
                            uint32_t t56 = F.l5;
                            void * t57 = F.l0;
                            uint32_t t58 = gm_l15;
                            uint64_t t59 = gm_l8;
                            uint64_t r60; bool o61 = __builtin_mul_overflow(t59, ((uint64_t)16ULL), &r60);
                            if (o61) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 224, 70);
                            uint64_t t62 = r60;
                            gm_t9qkh0rsooc8d t63;
                            GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)13ULL));
                            gm_t9qkh0rsooc8d t64;
                            GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)15ULL));
                            if (!((uint64_t)(t62) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcpup0bch340j5, 224, 69);
                            int64_t t65 = (int64_t)t62;
                            uint32_t t66 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t57, t64, t58, t65);
                            if (gm_unw.kind) {
                                goto gm_ll23;
                            }
                            uint32_t t67 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t55, t63, t56, t66);
                            if (gm_unw.kind) {
                                goto gm_ll23;
                            }
                            gm_l17 = t67;
                        }
                        uint32_t t68 = gm_l17;
                        F.l5 = t68;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 222, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t69 = gm_l7;
            uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t70;
        }
    }
    goto gm_ls71;
gm_ll23:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls71:;
gm_lb1:;
    {
        {
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)50ULL));
            if (!t73) {
                goto gm_lb7;
            }
            void * t74 = F.l0;
            uint32_t t75 = F.l5;
            uint64_t t76 = gm_l3;
            unsigned __int128 n77 = (unsigned __int128)t76;
            if (n77 >= 64) gm_trap_shift((uint64_t)n77, "i64", gm_srcpup0bch340j5, 227, 45);
            int64_t r78 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n77);
            bool o79 = (int64_t)(r78 >> (int)n77) != ((int64_t)1LL);
            if (o79) gm_trap("integer overflow in `<<`", gm_srcpup0bch340j5, 227, 45);
            int64_t t80 = r78;
            int64_t r81; bool o82 = __builtin_sub_overflow(t80, ((int64_t)1LL), &r81);
            if (o82) gm_trap("integer overflow in `-`", gm_srcpup0bch340j5, 227, 44);
            int64_t t83 = r81;
            gm_t9qkh0rsooc8d t84;
            GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)0ULL));
            uint32_t t85 = gm_f_cmp_imm_qaovhot((void *)NULL, cx, NULL, t74, t84, t75, t83);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tj2m9dbh1ekv6 t86;
            GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t86 + 4), t85);
            gm_t46lmulm8gaj3 t87;
            GM_ST(uint8_t, (uint8_t *)&t87 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t87 + 10, 0);
            GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t87), t86);
            ((uint8_t *)&t87)[8] = 1;
            gm_l18 = t87;
            goto gm_lb6;
        }
gm_lb7:;
        {
            uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t89 = (uint8_t)(t88 == ((uint8_t)51ULL));
            if (!t89) {
                goto gm_lb8;
            }
            void * t90 = F.l0;
            uint32_t t91 = F.l5;
            gm_t9qkh0rsooc8d t92;
            GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)1ULL));
            uint32_t t93 = gm_f_cmp_imm_qaovhot((void *)NULL, cx, NULL, t90, t92, t91, ((int64_t)0LL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tj2m9dbh1ekv6 t94;
            GM_ST(uint8_t, (uint8_t *)&t94 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t94 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t94 + 4), t93);
            gm_t46lmulm8gaj3 t95;
            GM_ST(uint8_t, (uint8_t *)&t95 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t95 + 10, 0);
            GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t95), t94);
            ((uint8_t *)&t95)[8] = 1;
            gm_l18 = t95;
            goto gm_lb6;
        }
gm_lb8:;
        {
            void * t96 = F.l0;
            gm_t88rcucg1b7uk t97 = gm_l1;
            void * t98 = F.l0;
            uint32_t t99 = F.l5;
            gm_t9qkh0rsooc8d t100;
            GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)1ULL));
            uint32_t t101 = gm_f_cmp_imm_qaovhot((void *)NULL, cx, NULL, t98, t100, t99, ((int64_t)0LL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_closure t102 = ((gm_closure){(void *)gm_f_fn_9rhni7j, (void *)&F.h, cx});
            gm_tj2m9dbh1ekv6 t103 = gm_f_optional_g1addmj((void *)NULL, cx, NULL, t96, t97, t101, t102);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t46lmulm8gaj3 t104;
            GM_ST(uint8_t, (uint8_t *)&t104 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t104 + 10, 0);
            GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t104), t103);
            ((uint8_t *)&t104)[8] = 1;
            gm_l18 = t104;
            goto gm_lb6;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 226, 5);
    }
gm_lb6:;
    gm_t46lmulm8gaj3 t105 = gm_l18;
    F.ret = t105;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_mask_simd_n4ds4rk_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, uint64_t a3, uint32_t a4) {
    struct gm_fr_mask_simd_n4ds4rk F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t15hmfia7l7vj gm_l2; /* op */
    uint64_t gm_l3; /* n */
    uint32_t gm_l4; /* a */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* k */
    gm_t9qkh0rsooc8d gm_l9; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l10; /* <tmp> */
    uint32_t gm_l11; /* <tmp> */
    int64_t gm_l12; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l13; /* <tmp> */
    uint32_t gm_l14; /* <tmp> */
    uint32_t gm_l15; /* m */
    GM_STACK_CHECK(&F, 655u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l16;
    uint32_t gm_l17;
    gm_t46lmulm8gaj3 gm_l18;
    uint64_t t11 = gm_l3;
    gm_t2lqu8jsj511d t12;
    GM_ST(uint64_t, ((uint8_t *)&t12 + 0), ((uint64_t)16ULL));
    GM_ST(uint64_t, ((uint8_t *)&t12 + 8), ((uint64_t)32ULL));
    uint8_t t13 = 0;
    if (gm_eqb2nno7n67r(((uint8_t *)&t12) + 0, ((uint8_t *)&t11))) t13 = 1;
    if (gm_eqb2nno7n67r(((uint8_t *)&t12) + 8, ((uint8_t *)&t11))) t13 = 1;
    uint8_t t14 = (uint8_t)(!t13);
    if (t14) {
        gm_l16 = ((uint8_t)1);
    } else {
        gm_t15hmfia7l7vj t15 = gm_l2;
        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&t15) + 0));
        uint8_t t17 = (uint8_t)((t16 == ((uint8_t)52ULL)));
        gm_t15hmfia7l7vj t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)52ULL));
        gm_l16 = t17;
    }
    uint8_t t19 = gm_l16;
    if (t19) {
        gm_t46lmulm8gaj3 t20;
        memset(&t20, 0, sizeof t20);
        F.ret = t20;
        goto gm_fret;
    }
    F.l5 = ((uint32_t)4294967295ULL);
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t21 = gm_l3;
    if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 222, 17);
    uint64_t t22 = (uint64_t)(t21 / ((uint64_t)16ULL));
    gm_l6 = t22;
    {
        for (;;) {
            uint64_t t24 = gm_l7;
            uint64_t t25 = gm_l6;
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t27 = gm_l7;
                        gm_l8 = t27;
                        {
                            void * t28 = F.l0;
                            gm_t9qkh0rsooc8d t29;
                            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)64ULL));
                            gm_l13 = t29;
                            void * t30 = F.l0;
                            gm_t9qkh0rsooc8d t31;
                            GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)63ULL));
                            gm_l9 = t31;
                            gm_t9qkh0rsooc8d t32;
                            GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)10ULL));
                            gm_l10 = t32;
                            void * t33 = F.l0;
                            uint32_t t34 = gm_l4;
                            uint64_t t35 = gm_l8;
                            uint32_t t36 = gm_f_part_h2lj4gp_s8bq5vr((void *)NULL, cx, NULL, t33, t34, t35);
                            if (gm_unw.kind) {
                                goto gm_ll23;
                            }
                            gm_l11 = t36;
                            gm_l12 = ((int64_t)7LL);
                            gm_t9qkh0rsooc8d t37 = gm_l9;
                            gm_t9qkh0rsooc8d t38 = gm_l10;
                            gm_t9qkh0rsooc8d t39 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t40 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            uint32_t t41 = gm_l11;
                            int64_t t42 = gm_l12;
                            gm_tv02ib90236ti t43;
                            GM_ST(uint8_t, (uint8_t *)&t43 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t43 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t43 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 0), t37);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 1), t38);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 2), t39);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 3), t40);
                            GM_ST(uint8_t, ((uint8_t *)&t43 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t43 + 8), t41);
                            GM_ST(uint32_t, ((uint8_t *)&t43 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t43 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t43 + 20), ((uint32_t)419441ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t43 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t43 + 32), t42);
                            uint32_t t44 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t30, &t43);
                            if (gm_unw.kind) {
                                goto gm_ll23;
                            }
                            gm_l14 = t44;
                            gm_t9qkh0rsooc8d t45 = gm_l13;
                            gm_t9qkh0rsooc8d t46 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                            gm_t9qkh0rsooc8d t47 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t48 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            uint32_t t49 = gm_l14;
                            gm_tv02ib90236ti t50;
                            GM_ST(uint8_t, (uint8_t *)&t50 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t50 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t50 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 0), t45);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 1), t46);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 2), t47);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 3), t48);
                            GM_ST(uint8_t, ((uint8_t *)&t50 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t50 + 8), t49);
                            GM_ST(uint32_t, ((uint8_t *)&t50 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t50 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t50 + 20), ((uint32_t)26327ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t50 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t50 + 32), ((int64_t)0LL));
                            uint32_t t51 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t28, &t50);
                            if (gm_unw.kind) {
                                goto gm_ll23;
                            }
                            gm_l15 = t51;
                        }
                        uint64_t t52 = gm_l8;
                        uint8_t t53 = ((t52 == ((uint64_t)0ULL)));
                        if (t53) {
                            uint32_t t54 = gm_l15;
                            gm_l17 = t54;
                        } else {
                            void * t55 = F.l0;
                            uint32_t t56 = F.l5;
                            void * t57 = F.l0;
                            uint32_t t58 = gm_l15;
                            uint64_t t59 = gm_l8;
                            uint64_t r60; bool o61 = __builtin_mul_overflow(t59, ((uint64_t)16ULL), &r60);
                            if (o61) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 224, 70);
                            uint64_t t62 = r60;
                            gm_t9qkh0rsooc8d t63;
                            GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)13ULL));
                            gm_t9qkh0rsooc8d t64;
                            GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)15ULL));
                            if (!((uint64_t)(t62) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcpup0bch340j5, 224, 69);
                            int64_t t65 = (int64_t)t62;
                            uint32_t t66 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t57, t64, t58, t65);
                            if (gm_unw.kind) {
                                goto gm_ll23;
                            }
                            uint32_t t67 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t55, t63, t56, t66);
                            if (gm_unw.kind) {
                                goto gm_ll23;
                            }
                            gm_l17 = t67;
                        }
                        uint32_t t68 = gm_l17;
                        F.l5 = t68;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 222, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t69 = gm_l7;
            uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t70;
        }
    }
    goto gm_ls71;
gm_ll23:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls71:;
gm_lb1:;
    {
        {
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)50ULL));
            if (!t73) {
                goto gm_lb7;
            }
            void * t74 = F.l0;
            uint32_t t75 = F.l5;
            uint64_t t76 = gm_l3;
            unsigned __int128 n77 = (unsigned __int128)t76;
            if (n77 >= 64) gm_trap_shift((uint64_t)n77, "i64", gm_srcpup0bch340j5, 227, 45);
            int64_t r78 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n77);
            bool o79 = (int64_t)(r78 >> (int)n77) != ((int64_t)1LL);
            if (o79) gm_trap("integer overflow in `<<`", gm_srcpup0bch340j5, 227, 45);
            int64_t t80 = r78;
            int64_t r81; bool o82 = __builtin_sub_overflow(t80, ((int64_t)1LL), &r81);
            if (o82) gm_trap("integer overflow in `-`", gm_srcpup0bch340j5, 227, 44);
            int64_t t83 = r81;
            gm_t9qkh0rsooc8d t84;
            GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)0ULL));
            uint32_t t85 = gm_f_cmp_imm_qaovhot_s8bq5vr((void *)NULL, cx, NULL, t74, t84, t75, t83);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tj2m9dbh1ekv6 t86;
            GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t86 + 4), t85);
            gm_t46lmulm8gaj3 t87;
            GM_ST(uint8_t, (uint8_t *)&t87 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t87 + 10, 0);
            GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t87), t86);
            ((uint8_t *)&t87)[8] = 1;
            gm_l18 = t87;
            goto gm_lb6;
        }
gm_lb7:;
        {
            uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t89 = (uint8_t)(t88 == ((uint8_t)51ULL));
            if (!t89) {
                goto gm_lb8;
            }
            void * t90 = F.l0;
            uint32_t t91 = F.l5;
            gm_t9qkh0rsooc8d t92;
            GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)1ULL));
            uint32_t t93 = gm_f_cmp_imm_qaovhot_s8bq5vr((void *)NULL, cx, NULL, t90, t92, t91, ((int64_t)0LL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tj2m9dbh1ekv6 t94;
            GM_ST(uint8_t, (uint8_t *)&t94 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t94 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t94 + 4), t93);
            gm_t46lmulm8gaj3 t95;
            GM_ST(uint8_t, (uint8_t *)&t95 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t95 + 10, 0);
            GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t95), t94);
            ((uint8_t *)&t95)[8] = 1;
            gm_l18 = t95;
            goto gm_lb6;
        }
gm_lb8:;
        {
            void * t96 = F.l0;
            gm_t88rcucg1b7uk t97 = gm_l1;
            void * t98 = F.l0;
            uint32_t t99 = F.l5;
            gm_t9qkh0rsooc8d t100;
            GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)1ULL));
            uint32_t t101 = gm_f_cmp_imm_qaovhot_s8bq5vr((void *)NULL, cx, NULL, t98, t100, t99, ((int64_t)0LL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_closure t102 = ((gm_closure){(void *)gm_f_fn_9rhni7j, (void *)&F.h, cx});
            gm_tj2m9dbh1ekv6 t103 = gm_f_optional_g1addmj_s8bq5vr((void *)NULL, cx, NULL, t96, t97, t101, t102);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t46lmulm8gaj3 t104;
            GM_ST(uint8_t, (uint8_t *)&t104 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t104 + 10, 0);
            GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t104), t103);
            ((uint8_t *)&t104)[8] = 1;
            gm_l18 = t104;
            goto gm_lb6;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 226, 5);
    }
gm_lb6:;
    gm_t46lmulm8gaj3 t105 = gm_l18;
    F.ret = t105;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_mask_simd_n4ds4rk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, uint64_t a3, uint32_t a4) {
    struct gm_fr_mask_simd_n4ds4rk F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t15hmfia7l7vj gm_l2; /* op */
    uint64_t gm_l3; /* n */
    uint32_t gm_l4; /* a */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* k */
    gm_t9qkh0rsooc8d gm_l9; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l10; /* <tmp> */
    uint32_t gm_l11; /* <tmp> */
    int64_t gm_l12; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l13; /* <tmp> */
    uint32_t gm_l14; /* <tmp> */
    uint32_t gm_l15; /* m */
    GM_STACK_CHECK(&F, 655u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l16;
    uint32_t gm_l17;
    gm_t46lmulm8gaj3 gm_l18;
    uint64_t t11 = gm_l3;
    gm_t2lqu8jsj511d t12;
    GM_ST(uint64_t, ((uint8_t *)&t12 + 0), ((uint64_t)16ULL));
    GM_ST(uint64_t, ((uint8_t *)&t12 + 8), ((uint64_t)32ULL));
    uint8_t t13 = 0;
    if (gm_eqb2nno7n67r(((uint8_t *)&t12) + 0, ((uint8_t *)&t11))) t13 = 1;
    if (gm_eqb2nno7n67r(((uint8_t *)&t12) + 8, ((uint8_t *)&t11))) t13 = 1;
    uint8_t t14 = (uint8_t)(!t13);
    if (t14) {
        gm_l16 = ((uint8_t)1);
    } else {
        gm_t15hmfia7l7vj t15 = gm_l2;
        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&t15) + 0));
        uint8_t t17 = (uint8_t)((t16 == ((uint8_t)52ULL)));
        gm_t15hmfia7l7vj t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)52ULL));
        gm_l16 = t17;
    }
    uint8_t t19 = gm_l16;
    if (t19) {
        gm_t46lmulm8gaj3 t20;
        memset(&t20, 0, sizeof t20);
        F.ret = t20;
        goto gm_fret;
    }
    F.l5 = ((uint32_t)4294967295ULL);
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t21 = gm_l3;
    if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 222, 17);
    uint64_t t22 = (uint64_t)(t21 / ((uint64_t)16ULL));
    gm_l6 = t22;
    {
        for (;;) {
            uint64_t t24 = gm_l7;
            uint64_t t25 = gm_l6;
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t27 = gm_l7;
                        gm_l8 = t27;
                        {
                            void * t28 = F.l0;
                            gm_t9qkh0rsooc8d t29;
                            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)64ULL));
                            gm_l13 = t29;
                            void * t30 = F.l0;
                            gm_t9qkh0rsooc8d t31;
                            GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)63ULL));
                            gm_l9 = t31;
                            gm_t9qkh0rsooc8d t32;
                            GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)10ULL));
                            gm_l10 = t32;
                            void * t33 = F.l0;
                            uint32_t t34 = gm_l4;
                            uint64_t t35 = gm_l8;
                            uint32_t t36 = gm_f_part_h2lj4gp_sso7d0d((void *)NULL, cx, NULL, t33, t34, t35);
                            if (gm_unw.kind) {
                                goto gm_ll23;
                            }
                            gm_l11 = t36;
                            gm_l12 = ((int64_t)7LL);
                            gm_t9qkh0rsooc8d t37 = gm_l9;
                            gm_t9qkh0rsooc8d t38 = gm_l10;
                            gm_t9qkh0rsooc8d t39 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t40 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            uint32_t t41 = gm_l11;
                            int64_t t42 = gm_l12;
                            gm_tv02ib90236ti t43;
                            GM_ST(uint8_t, (uint8_t *)&t43 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t43 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t43 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 0), t37);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 1), t38);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 2), t39);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 3), t40);
                            GM_ST(uint8_t, ((uint8_t *)&t43 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t43 + 8), t41);
                            GM_ST(uint32_t, ((uint8_t *)&t43 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t43 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t43 + 20), ((uint32_t)419441ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t43 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t43 + 32), t42);
                            uint32_t t44 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t30, &t43);
                            if (gm_unw.kind) {
                                goto gm_ll23;
                            }
                            gm_l14 = t44;
                            gm_t9qkh0rsooc8d t45 = gm_l13;
                            gm_t9qkh0rsooc8d t46 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                            gm_t9qkh0rsooc8d t47 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t48 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            uint32_t t49 = gm_l14;
                            gm_tv02ib90236ti t50;
                            GM_ST(uint8_t, (uint8_t *)&t50 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t50 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t50 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 0), t45);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 1), t46);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 2), t47);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 3), t48);
                            GM_ST(uint8_t, ((uint8_t *)&t50 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t50 + 8), t49);
                            GM_ST(uint32_t, ((uint8_t *)&t50 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t50 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t50 + 20), ((uint32_t)26327ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t50 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t50 + 32), ((int64_t)0LL));
                            uint32_t t51 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t28, &t50);
                            if (gm_unw.kind) {
                                goto gm_ll23;
                            }
                            gm_l15 = t51;
                        }
                        uint64_t t52 = gm_l8;
                        uint8_t t53 = ((t52 == ((uint64_t)0ULL)));
                        if (t53) {
                            uint32_t t54 = gm_l15;
                            gm_l17 = t54;
                        } else {
                            void * t55 = F.l0;
                            uint32_t t56 = F.l5;
                            void * t57 = F.l0;
                            uint32_t t58 = gm_l15;
                            uint64_t t59 = gm_l8;
                            uint64_t r60; bool o61 = __builtin_mul_overflow(t59, ((uint64_t)16ULL), &r60);
                            if (o61) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 224, 70);
                            uint64_t t62 = r60;
                            gm_t9qkh0rsooc8d t63;
                            GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)13ULL));
                            gm_t9qkh0rsooc8d t64;
                            GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)15ULL));
                            if (!((uint64_t)(t62) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcpup0bch340j5, 224, 69);
                            int64_t t65 = (int64_t)t62;
                            uint32_t t66 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t57, t64, t58, t65);
                            if (gm_unw.kind) {
                                goto gm_ll23;
                            }
                            uint32_t t67 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t55, t63, t56, t66);
                            if (gm_unw.kind) {
                                goto gm_ll23;
                            }
                            gm_l17 = t67;
                        }
                        uint32_t t68 = gm_l17;
                        F.l5 = t68;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 222, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t69 = gm_l7;
            uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t70;
        }
    }
    goto gm_ls71;
gm_ll23:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls71:;
gm_lb1:;
    {
        {
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)50ULL));
            if (!t73) {
                goto gm_lb7;
            }
            void * t74 = F.l0;
            uint32_t t75 = F.l5;
            uint64_t t76 = gm_l3;
            unsigned __int128 n77 = (unsigned __int128)t76;
            if (n77 >= 64) gm_trap_shift((uint64_t)n77, "i64", gm_srcpup0bch340j5, 227, 45);
            int64_t r78 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n77);
            bool o79 = (int64_t)(r78 >> (int)n77) != ((int64_t)1LL);
            if (o79) gm_trap("integer overflow in `<<`", gm_srcpup0bch340j5, 227, 45);
            int64_t t80 = r78;
            int64_t r81; bool o82 = __builtin_sub_overflow(t80, ((int64_t)1LL), &r81);
            if (o82) gm_trap("integer overflow in `-`", gm_srcpup0bch340j5, 227, 44);
            int64_t t83 = r81;
            gm_t9qkh0rsooc8d t84;
            GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)0ULL));
            uint32_t t85 = gm_f_cmp_imm_qaovhot_sso7d0d((void *)NULL, cx, NULL, t74, t84, t75, t83);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tj2m9dbh1ekv6 t86;
            GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t86 + 4), t85);
            gm_t46lmulm8gaj3 t87;
            GM_ST(uint8_t, (uint8_t *)&t87 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t87 + 10, 0);
            GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t87), t86);
            ((uint8_t *)&t87)[8] = 1;
            gm_l18 = t87;
            goto gm_lb6;
        }
gm_lb7:;
        {
            uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t89 = (uint8_t)(t88 == ((uint8_t)51ULL));
            if (!t89) {
                goto gm_lb8;
            }
            void * t90 = F.l0;
            uint32_t t91 = F.l5;
            gm_t9qkh0rsooc8d t92;
            GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)1ULL));
            uint32_t t93 = gm_f_cmp_imm_qaovhot_sso7d0d((void *)NULL, cx, NULL, t90, t92, t91, ((int64_t)0LL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tj2m9dbh1ekv6 t94;
            GM_ST(uint8_t, (uint8_t *)&t94 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t94 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t94 + 4), t93);
            gm_t46lmulm8gaj3 t95;
            GM_ST(uint8_t, (uint8_t *)&t95 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t95 + 10, 0);
            GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t95), t94);
            ((uint8_t *)&t95)[8] = 1;
            gm_l18 = t95;
            goto gm_lb6;
        }
gm_lb8:;
        {
            void * t96 = F.l0;
            gm_t88rcucg1b7uk t97 = gm_l1;
            void * t98 = F.l0;
            uint32_t t99 = F.l5;
            gm_t9qkh0rsooc8d t100;
            GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)1ULL));
            uint32_t t101 = gm_f_cmp_imm_qaovhot_sso7d0d((void *)NULL, cx, NULL, t98, t100, t99, ((int64_t)0LL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_closure t102 = ((gm_closure){(void *)gm_f_fn_9rhni7j, (void *)&F.h, cx});
            gm_tj2m9dbh1ekv6 t103 = gm_f_optional_g1addmj_sso7d0d((void *)NULL, cx, NULL, t96, t97, t101, t102);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t46lmulm8gaj3 t104;
            GM_ST(uint8_t, (uint8_t *)&t104 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t104 + 10, 0);
            GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t104), t103);
            ((uint8_t *)&t104)[8] = 1;
            gm_l18 = t104;
            goto gm_lb6;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 226, 5);
    }
gm_lb6:;
    gm_t46lmulm8gaj3 t105 = gm_l18;
    F.ret = t105;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_negate_simd_mt971ae(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2) {
    struct gm_fr_negate_simd_mt971ae F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l3; /* n */
    gm_tgfvecdm744qn gm_l4; /* l */
    GM_STACK_CHECK(&F, 348u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_tf5srh4mp4b3i gm_l6;
    gm_tismvprs8r13f gm_l7;
    gm_t71g51ji7lh3m gm_l8;
    void * t2 = F.l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tf5srh4mp4b3i t5 = gm_f_parts_of_a7b164m((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t5;
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_l3 = t7;
    } else {
        gm_t46lmulm8gaj3 t8;
        memset(&t8, 0, sizeof t8);
        F.ret = t8;
        goto gm_fret;
    }
    {
        void * t9 = F.l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        void * t11 = F.l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        gm_t88rcucg1b7uk t13 = gm_l1;
        gm_f_lanes_of_g09btv8((void *)&gm_l7, (void *)NULL, cx, NULL, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
        gm_f_lane_kind_1v1s1u3((void *)&gm_l8, (void *)NULL, cx, NULL, t10, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
    if (t15) {
        gm_tgfvecdm744qn t16 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l8));
        gm_l4 = t16;
    } else {
        gm_t46lmulm8gaj3 t17;
        memset(&t17, 0, sizeof t17);
        F.ret = t17;
        goto gm_fret;
    }
    uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)&gm_l4));
    uint8_t t19 = (uint8_t)!t18;
    if (t19) {
        gm_t46lmulm8gaj3 t20;
        memset(&t20, 0, sizeof t20);
        F.ret = t20;
        goto gm_fret;
    }
    void * t21 = F.l0;
    gm_tgfvecdm744qn t22 = gm_l4;
    uint32_t t23 = gm_f_sign_bits_gm40g62((void *)NULL, cx, NULL, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t23;
    void * t24 = F.l0;
    gm_t88rcucg1b7uk t25 = gm_l1;
    uint64_t t26 = gm_l3;
    gm_closure t27 = ((gm_closure){(void *)gm_f_fn_jhovigu, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t28 = gm_f_make_parts_of_q6qd71g((void *)NULL, cx, NULL, t24, t25, t26, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t29;
    GM_ST(uint8_t, (uint8_t *)&t29 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t29 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t29), t28);
    ((uint8_t *)&t29)[8] = 1;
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
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_negate_simd_mt971ae_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2) {
    struct gm_fr_negate_simd_mt971ae F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l3; /* n */
    gm_tgfvecdm744qn gm_l4; /* l */
    GM_STACK_CHECK(&F, 348u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_tf5srh4mp4b3i gm_l6;
    gm_tismvprs8r13f gm_l7;
    gm_t71g51ji7lh3m gm_l8;
    void * t2 = F.l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tf5srh4mp4b3i t5 = gm_f_parts_of_a7b164m_s8bq5vr((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t5;
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_l3 = t7;
    } else {
        gm_t46lmulm8gaj3 t8;
        memset(&t8, 0, sizeof t8);
        F.ret = t8;
        goto gm_fret;
    }
    {
        void * t9 = F.l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        void * t11 = F.l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        gm_t88rcucg1b7uk t13 = gm_l1;
        gm_f_lanes_of_g09btv8_s8bq5vr((void *)&gm_l7, (void *)NULL, cx, NULL, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
        gm_f_lane_kind_1v1s1u3_s8bq5vr((void *)&gm_l8, (void *)NULL, cx, NULL, t10, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
    if (t15) {
        gm_tgfvecdm744qn t16 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l8));
        gm_l4 = t16;
    } else {
        gm_t46lmulm8gaj3 t17;
        memset(&t17, 0, sizeof t17);
        F.ret = t17;
        goto gm_fret;
    }
    uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)&gm_l4));
    uint8_t t19 = (uint8_t)!t18;
    if (t19) {
        gm_t46lmulm8gaj3 t20;
        memset(&t20, 0, sizeof t20);
        F.ret = t20;
        goto gm_fret;
    }
    void * t21 = F.l0;
    gm_tgfvecdm744qn t22 = gm_l4;
    uint32_t t23 = gm_f_sign_bits_gm40g62_s8bq5vr((void *)NULL, cx, NULL, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t23;
    void * t24 = F.l0;
    gm_t88rcucg1b7uk t25 = gm_l1;
    uint64_t t26 = gm_l3;
    gm_closure t27 = ((gm_closure){(void *)gm_f_fn_jhovigu, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t28 = gm_f_make_parts_of_q6qd71g_s8bq5vr((void *)NULL, cx, NULL, t24, t25, t26, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t29;
    GM_ST(uint8_t, (uint8_t *)&t29 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t29 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t29), t28);
    ((uint8_t *)&t29)[8] = 1;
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
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_negate_simd_mt971ae_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2) {
    struct gm_fr_negate_simd_mt971ae F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l3; /* n */
    gm_tgfvecdm744qn gm_l4; /* l */
    GM_STACK_CHECK(&F, 348u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_tf5srh4mp4b3i gm_l6;
    gm_tismvprs8r13f gm_l7;
    gm_t71g51ji7lh3m gm_l8;
    void * t2 = F.l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tf5srh4mp4b3i t5 = gm_f_parts_of_a7b164m_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t5;
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_l3 = t7;
    } else {
        gm_t46lmulm8gaj3 t8;
        memset(&t8, 0, sizeof t8);
        F.ret = t8;
        goto gm_fret;
    }
    {
        void * t9 = F.l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        void * t11 = F.l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        gm_t88rcucg1b7uk t13 = gm_l1;
        gm_f_lanes_of_g09btv8_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
        gm_f_lane_kind_1v1s1u3_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t10, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
    if (t15) {
        gm_tgfvecdm744qn t16 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l8));
        gm_l4 = t16;
    } else {
        gm_t46lmulm8gaj3 t17;
        memset(&t17, 0, sizeof t17);
        F.ret = t17;
        goto gm_fret;
    }
    uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)&gm_l4));
    uint8_t t19 = (uint8_t)!t18;
    if (t19) {
        gm_t46lmulm8gaj3 t20;
        memset(&t20, 0, sizeof t20);
        F.ret = t20;
        goto gm_fret;
    }
    void * t21 = F.l0;
    gm_tgfvecdm744qn t22 = gm_l4;
    uint32_t t23 = gm_f_sign_bits_gm40g62_sso7d0d((void *)NULL, cx, NULL, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t23;
    void * t24 = F.l0;
    gm_t88rcucg1b7uk t25 = gm_l1;
    uint64_t t26 = gm_l3;
    gm_closure t27 = ((gm_closure){(void *)gm_f_fn_jhovigu, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t28 = gm_f_make_parts_of_q6qd71g_sso7d0d((void *)NULL, cx, NULL, t24, t25, t26, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t29;
    GM_ST(uint8_t, (uint8_t *)&t29 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t29 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t29), t28);
    ((uint8_t *)&t29)[8] = 1;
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
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_pack_mask_94qkj7p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, uint64_t a3, gm_b16_8 a4) {
    struct gm_fr_pack_mask_94qkj7p F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* n */
    uint64_t gm_l3; /* size */
    gm_b16_8 gm_l4; /* ms */
    uint64_t gm_l5; /* count */
    uint64_t gm_l6; /* s */
    uint64_t gm_l7; /* half */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* k */
    uint32_t gm_l11; /* x */
    uint32_t gm_l12; /* y */
    uint32_t gm_l13; /* res */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* k */
    uint32_t gm_l17; /* v */
    uint32_t gm_l18; /* x */
    GM_STACK_CHECK(&F, 1510u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint32_t gm_l19;
    uint32_t gm_l20;
    {
        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_l5 = t33;
        uint64_t t34 = gm_l3;
        gm_l6 = t34;
        {
            for (;;) {
                uint64_t t35 = gm_l6;
                uint8_t t36 = (t35 > ((uint64_t)1ULL));
                if (!t36) {
                    goto gm_lb1;
                }
                {
                    uint64_t t37 = gm_l5;
                    uint64_t r38; bool o39 = __builtin_add_overflow(t37, ((uint64_t)1ULL), &r38);
                    if (o39) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 177, 18);
                    uint64_t t40 = r38;
                    if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 177, 17);
                    uint64_t t41 = (uint64_t)(t40 / ((uint64_t)2ULL));
                    gm_l7 = t41;
                    gm_l9 = ((uint64_t)0ULL);
                    uint64_t t42 = gm_l7;
                    gm_l8 = t42;
                    {
                        {
                            uint64_t t43 = gm_l9;
                            uint64_t t44 = gm_l8;
                            uint8_t t45 = (t43 < t44);
                            if (!t45) {
                                goto gm_lb18;
                            }
                            uint64_t t46 = (uint64_t)((uint64_t)t44 - (uint64_t)((uint64_t)1ULL));
                            uint8_t t47 = (t46 <= ((uint64_t)9223372036854775807ULL));
                            if (!t47) {
                                goto gm_lb18;
                            }
                            uint64_t t48 = (uint64_t)((uint64_t)((uint64_t)2ULL) * (uint64_t)t46);
                            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint8_t t50 = (t48 < t49);
                            if (!t50) {
                                goto gm_lb18;
                            }
                            uint64_t t51 = (uint64_t)((uint64_t)t48 + (uint64_t)((uint64_t)1ULL));
                            uint8_t t52 = (t51 >= t48);
                            if (!t52) {
                                goto gm_lb18;
                            }
                            uint8_t t53 = (t46 < t49);
                            if (!t53) {
                                goto gm_lb18;
                            }
                            for (;;) {
                                uint64_t t54 = gm_l9;
                                uint64_t t55 = gm_l8;
                                uint8_t t56 = (t54 < t55);
                                if (!t56) {
                                    goto gm_lb4;
                                }
                                {
                                    {
                                        {
                                            uint64_t t57 = gm_l9;
                                            gm_l10 = t57;
                                            void * t58 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t60 = gm_l10;
                                            uint64_t t61 = (uint64_t)((uint64_t)((uint64_t)2ULL) * (uint64_t)t60);
                                            uint32_t t62 = GM_LD(uint32_t, (((uint8_t *)t58) + (uintptr_t)t61 * 4));
                                            gm_l11 = t62;
                                            uint64_t t63 = gm_l10;
                                            uint64_t t64 = (uint64_t)((uint64_t)((uint64_t)2ULL) * (uint64_t)t63);
                                            uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                                            uint64_t t66 = gm_l5;
                                            uint8_t t67 = (t65 < t66);
                                            if (t67) {
                                                void * t68 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                uint64_t t70 = gm_l10;
                                                uint64_t t71 = (uint64_t)((uint64_t)((uint64_t)2ULL) * (uint64_t)t70);
                                                uint64_t t72 = (uint64_t)((uint64_t)t71 + (uint64_t)((uint64_t)1ULL));
                                                if ((uintptr_t)t72 >= (uintptr_t)(t69)) gm_trap_index((uintptr_t)t72, t69, gm_srcpup0bch340j5, 180, 42);
                                                uint32_t t73 = GM_LD(uint32_t, (((uint8_t *)t68) + (uintptr_t)t72 * 4));
                                                gm_l12 = t73;
                                            } else {
                                                uint32_t t74 = gm_l11;
                                                gm_l12 = t74;
                                            }
                                            void * t75 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t77 = gm_l10;
                                            {
                                                {
                                                    uint64_t t78 = gm_l6;
                                                    uint8_t t79 = ((t78 == ((uint64_t)8ULL)));
                                                    if (!t79) {
                                                        goto gm_lb23;
                                                    }
                                                    void * t80 = gm_l0;
                                                    uint32_t t81 = gm_l11;
                                                    uint32_t t82 = gm_l12;
                                                    uint32_t t83 = gm_f_vop_imm_9tpp4vg((void *)NULL, cx, NULL, t80, ((uint32_t)198ULL), t81, t82, ((int64_t)136LL));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l19 = t83;
                                                    goto gm_lb22;
                                                }
gm_lb23:;
                                                {
                                                    uint64_t t84 = gm_l6;
                                                    uint8_t t85 = ((t84 == ((uint64_t)4ULL)));
                                                    if (!t85) {
                                                        goto gm_lb24;
                                                    }
                                                    void * t86 = gm_l0;
                                                    uint32_t t87 = gm_l11;
                                                    uint32_t t88 = gm_l12;
                                                    uint32_t t89 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t86, ((uint32_t)26219ULL), t87, t88);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l19 = t89;
                                                    goto gm_lb22;
                                                }
gm_lb24:;
                                                {
                                                    void * t90 = gm_l0;
                                                    uint32_t t91 = gm_l11;
                                                    uint32_t t92 = gm_l12;
                                                    uint32_t t93 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t90, ((uint32_t)26211ULL), t91, t92);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l19 = t93;
                                                    goto gm_lb22;
                                                }
gm_lb25:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 183, 21);
                                            }
gm_lb22:;
                                            uint32_t t94 = gm_l19;
                                            GM_ST(uint32_t, (((uint8_t *)t75) + (uintptr_t)t77 * 4), t94);
                                            goto gm_lb20;
                                        }
gm_lb21:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 178, 9);
                                    }
gm_lb20:;
                                }
gm_lb19:;
                                uint64_t t95 = gm_l9;
                                uint64_t t96 = (uint64_t)((uint64_t)t95 + (uint64_t)((uint64_t)1ULL));
                                gm_l9 = t96;
                            }
                        }
gm_lb18:;
                        for (;;) {
                            uint64_t t97 = gm_l9;
                            uint64_t t98 = gm_l8;
                            uint8_t t99 = (t97 < t98);
                            if (!t99) {
                                goto gm_lb4;
                            }
                            {
                                {
                                    {
                                        uint64_t t100 = gm_l9;
                                        gm_l10 = t100;
                                        void * t101 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                        uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint64_t t103 = gm_l10;
                                        uint64_t r104; bool o105 = __builtin_mul_overflow(((uint64_t)2ULL), t103, &r104);
                                        if (o105) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 179, 21);
                                        uint64_t t106 = r104;
                                        if ((uintptr_t)t106 >= (uintptr_t)(t102)) gm_trap_index((uintptr_t)t106, t102, gm_srcpup0bch340j5, 179, 18);
                                        uint32_t t107 = GM_LD(uint32_t, (((uint8_t *)t101) + (uintptr_t)t106 * 4));
                                        gm_l11 = t107;
                                        uint64_t t108 = gm_l10;
                                        uint64_t r109; bool o110 = __builtin_mul_overflow(((uint64_t)2ULL), t108, &r109);
                                        if (o110) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 180, 21);
                                        uint64_t t111 = r109;
                                        uint64_t r112; bool o113 = __builtin_add_overflow(t111, ((uint64_t)1ULL), &r112);
                                        if (o113) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 180, 21);
                                        uint64_t t114 = r112;
                                        uint64_t t115 = gm_l5;
                                        uint8_t t116 = (t114 < t115);
                                        if (t116) {
                                            void * t117 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                            uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t119 = gm_l10;
                                            uint64_t r120; bool o121 = __builtin_mul_overflow(((uint64_t)2ULL), t119, &r120);
                                            if (o121) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 180, 45);
                                            uint64_t t122 = r120;
                                            uint64_t r123; bool o124 = __builtin_add_overflow(t122, ((uint64_t)1ULL), &r123);
                                            if (o124) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 180, 45);
                                            uint64_t t125 = r123;
                                            if ((uintptr_t)t125 >= (uintptr_t)(t118)) gm_trap_index((uintptr_t)t125, t118, gm_srcpup0bch340j5, 180, 42);
                                            uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)t117) + (uintptr_t)t125 * 4));
                                            gm_l12 = t126;
                                        } else {
                                            uint32_t t127 = gm_l11;
                                            gm_l12 = t127;
                                        }
                                        void * t128 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint64_t t130 = gm_l10;
                                        if ((uintptr_t)t130 >= (uintptr_t)(t129)) gm_trap_index((uintptr_t)t130, t129, gm_srcpup0bch340j5, 183, 13);
                                        {
                                            {
                                                uint64_t t131 = gm_l6;
                                                uint8_t t132 = ((t131 == ((uint64_t)8ULL)));
                                                if (!t132) {
                                                    goto gm_lb10;
                                                }
                                                void * t133 = gm_l0;
                                                uint32_t t134 = gm_l11;
                                                uint32_t t135 = gm_l12;
                                                uint32_t t136 = gm_f_vop_imm_9tpp4vg((void *)NULL, cx, NULL, t133, ((uint32_t)198ULL), t134, t135, ((int64_t)136LL));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l19 = t136;
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            {
                                                uint64_t t137 = gm_l6;
                                                uint8_t t138 = ((t137 == ((uint64_t)4ULL)));
                                                if (!t138) {
                                                    goto gm_lb11;
                                                }
                                                void * t139 = gm_l0;
                                                uint32_t t140 = gm_l11;
                                                uint32_t t141 = gm_l12;
                                                uint32_t t142 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t139, ((uint32_t)26219ULL), t140, t141);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l19 = t142;
                                                goto gm_lb9;
                                            }
gm_lb11:;
                                            {
                                                void * t143 = gm_l0;
                                                uint32_t t144 = gm_l11;
                                                uint32_t t145 = gm_l12;
                                                uint32_t t146 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t143, ((uint32_t)26211ULL), t144, t145);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l19 = t146;
                                                goto gm_lb9;
                                            }
gm_lb12:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 183, 21);
                                        }
gm_lb9:;
                                        uint32_t t147 = gm_l19;
                                        GM_ST(uint32_t, (((uint8_t *)t128) + (uintptr_t)t130 * 4), t147);
                                        goto gm_lb7;
                                    }
gm_lb8:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 178, 9);
                                }
gm_lb7:;
                            }
gm_lb6:;
                            uint64_t t148 = gm_l9;
                            uint64_t t149 = (uint64_t)((uint64_t)t148 + (uint64_t)((uint64_t)1ULL));
                            gm_l9 = t149;
                        }
                    }
gm_lb4:;
                    uint64_t t150 = gm_l7;
                    gm_l5 = t150;
                    uint64_t t151 = gm_l6;
                    if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 190, 13);
                    uint64_t t152 = (uint64_t)(t151 / ((uint64_t)2ULL));
                    gm_l6 = t152;
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    {
        void * t153 = gm_l0;
        gm_t88rcucg1b7uk t154 = gm_l1;
        uint32_t t155 = gm_f_temp_slot_3guqtdo((void *)NULL, cx, NULL, t153, t154);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t155;
        gm_l15 = ((uint64_t)0ULL);
        uint64_t t156 = gm_l5;
        gm_l14 = t156;
        {
            {
                uint64_t t157 = gm_l15;
                uint64_t t158 = gm_l14;
                uint8_t t159 = (t157 < t158);
                if (!t159) {
                    goto gm_lb27;
                }
                uint64_t t160 = (uint64_t)((uint64_t)t158 - (uint64_t)((uint64_t)1ULL));
                uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t162 = (t160 < t161);
                if (!t162) {
                    goto gm_lb27;
                }
                for (;;) {
                    uint64_t t163 = gm_l15;
                    uint64_t t164 = gm_l14;
                    uint8_t t165 = (t163 < t164);
                    if (!t165) {
                        goto gm_lb13;
                    }
                    {
                        {
                            {
                                uint64_t t166 = gm_l15;
                                gm_l16 = t166;
                                void * t167 = gm_l0;
                                void * t168 = gm_l0;
                                uint32_t t169 = gm_f_vzero_rh25odi((void *)NULL, cx, NULL, t168);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t170 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t172 = gm_l16;
                                uint32_t t173 = GM_LD(uint32_t, (((uint8_t *)t170) + (uintptr_t)t172 * 4));
                                uint32_t t174 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t167, ((uint32_t)26360ULL), t169, t173);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l17 = t174;
                                uint64_t t175 = gm_l2;
                                uint8_t t176 = (t175 >= ((uint64_t)16ULL));
                                if (t176) {
                                    void * t177 = gm_l0;
                                    uint32_t t178 = gm_l13;
                                    uint32_t t179 = gm_l17;
                                    uint64_t t180 = gm_l16;
                                    gm_t9qkh0rsooc8d t181;
                                    GM_ST(uint8_t, ((uint8_t *)&t181 + 0), ((uint8_t)10ULL));
                                    uint64_t t182 = (uint64_t)t180;
                                    uint64_t r183; bool o184 = __builtin_mul_overflow(t182, ((uint64_t)16ULL), &r183);
                                    if (o184) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 196, 38);
                                    uint64_t t185 = r183;
                                    gm_b0_1 t186 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t177, t181, t178, t179, t185);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb28;
                                }
                                void * t187 = gm_l0;
                                gm_t9qkh0rsooc8d t188 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t189 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t190 = gm_l17;
                                gm_t9qkh0rsooc8d t191;
                                GM_ST(uint8_t, ((uint8_t *)&t191 + 0), ((uint8_t)60ULL));
                                gm_t9qkh0rsooc8d t192;
                                GM_ST(uint8_t, ((uint8_t *)&t192 + 0), ((uint8_t)9ULL));
                                gm_tv02ib90236ti t193;
                                GM_ST(uint8_t, (uint8_t *)&t193 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t193 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t193 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t193 + 0), t191);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t193 + 1), t192);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t193 + 2), t188);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t193 + 3), t189);
                                GM_ST(uint8_t, ((uint8_t *)&t193 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t193 + 8), t190);
                                GM_ST(uint32_t, ((uint8_t *)&t193 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t193 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t193 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t193 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t193 + 32), ((int64_t)0LL));
                                uint32_t t194 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t187, &t193);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l18 = t194;
                                void * t195 = gm_l0;
                                uint64_t t196 = gm_l2;
                                gm_t9qkh0rsooc8d t197 = gm_f_unsigned_uadkmut(t196);
                                uint32_t t198 = gm_l13;
                                uint64_t t199 = gm_l2;
                                uint8_t t200 = ((t199 == ((uint64_t)8ULL)));
                                if (t200) {
                                    uint32_t t201 = gm_l18;
                                    gm_l20 = t201;
                                } else {
                                    void * t202 = gm_l0;
                                    uint64_t t203 = gm_l2;
                                    gm_t9qkh0rsooc8d t204;
                                    GM_ST(uint8_t, ((uint8_t *)&t204 + 0), ((uint8_t)29ULL));
                                    gm_t9qkh0rsooc8d t205 = gm_f_unsigned_uadkmut(t203);
                                    gm_t9qkh0rsooc8d t206 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                    gm_t9qkh0rsooc8d t207 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                    uint32_t t208 = gm_l18;
                                    gm_tv02ib90236ti t209;
                                    GM_ST(uint8_t, (uint8_t *)&t209 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t209 + 6, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t209 + 28, 0);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t209 + 0), t204);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t209 + 1), t205);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t209 + 2), t206);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t209 + 3), t207);
                                    GM_ST(uint8_t, ((uint8_t *)&t209 + 4), ((uint8_t)1ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 8), t208);
                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 12), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 16), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 20), ((uint32_t)0ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 24), ((uint32_t)0ULL));
                                    GM_ST(int64_t, ((uint8_t *)&t209 + 32), ((int64_t)0LL));
                                    uint32_t t210 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t202, &t209);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l20 = t210;
                                }
                                uint32_t t211 = gm_l20;
                                gm_b0_1 t212 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t195, t197, t198, t211, ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb29;
                            }
gm_lb30:;
                            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 193, 5);
                        }
gm_lb29:;
                    }
gm_lb28:;
                    uint64_t t213 = gm_l15;
                    uint64_t t214 = (uint64_t)((uint64_t)t213 + (uint64_t)((uint64_t)1ULL));
                    gm_l15 = t214;
                }
            }
gm_lb27:;
            for (;;) {
                uint64_t t215 = gm_l15;
                uint64_t t216 = gm_l14;
                uint8_t t217 = (t215 < t216);
                if (!t217) {
                    goto gm_lb13;
                }
                {
                    {
                        {
                            uint64_t t218 = gm_l15;
                            gm_l16 = t218;
                            void * t219 = gm_l0;
                            void * t220 = gm_l0;
                            uint32_t t221 = gm_f_vzero_rh25odi((void *)NULL, cx, NULL, t220);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t222 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t224 = gm_l16;
                            if ((uintptr_t)t224 >= (uintptr_t)(t223)) gm_trap_index((uintptr_t)t224, t223, gm_srcpup0bch340j5, 194, 38);
                            uint32_t t225 = GM_LD(uint32_t, (((uint8_t *)t222) + (uintptr_t)t224 * 4));
                            uint32_t t226 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t219, ((uint32_t)26360ULL), t221, t225);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l17 = t226;
                            uint64_t t227 = gm_l2;
                            uint8_t t228 = (t227 >= ((uint64_t)16ULL));
                            if (t228) {
                                void * t229 = gm_l0;
                                uint32_t t230 = gm_l13;
                                uint32_t t231 = gm_l17;
                                uint64_t t232 = gm_l16;
                                gm_t9qkh0rsooc8d t233;
                                GM_ST(uint8_t, ((uint8_t *)&t233 + 0), ((uint8_t)10ULL));
                                uint64_t t234 = (uint64_t)t232;
                                uint64_t r235; bool o236 = __builtin_mul_overflow(t234, ((uint64_t)16ULL), &r235);
                                if (o236) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 196, 38);
                                uint64_t t237 = r235;
                                gm_b0_1 t238 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t229, t233, t230, t231, t237);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb15;
                            }
                            void * t239 = gm_l0;
                            gm_t9qkh0rsooc8d t240 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t241 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            uint32_t t242 = gm_l17;
                            gm_t9qkh0rsooc8d t243;
                            GM_ST(uint8_t, ((uint8_t *)&t243 + 0), ((uint8_t)60ULL));
                            gm_t9qkh0rsooc8d t244;
                            GM_ST(uint8_t, ((uint8_t *)&t244 + 0), ((uint8_t)9ULL));
                            gm_tv02ib90236ti t245;
                            GM_ST(uint8_t, (uint8_t *)&t245 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t245 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t245 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t245 + 0), t243);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t245 + 1), t244);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t245 + 2), t240);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t245 + 3), t241);
                            GM_ST(uint8_t, ((uint8_t *)&t245 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t245 + 8), t242);
                            GM_ST(uint32_t, ((uint8_t *)&t245 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t245 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t245 + 20), ((uint32_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t245 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t245 + 32), ((int64_t)0LL));
                            uint32_t t246 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t239, &t245);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t246;
                            void * t247 = gm_l0;
                            uint64_t t248 = gm_l2;
                            gm_t9qkh0rsooc8d t249 = gm_f_unsigned_uadkmut(t248);
                            uint32_t t250 = gm_l13;
                            uint64_t t251 = gm_l2;
                            uint8_t t252 = ((t251 == ((uint64_t)8ULL)));
                            if (t252) {
                                uint32_t t253 = gm_l18;
                                gm_l20 = t253;
                            } else {
                                void * t254 = gm_l0;
                                uint64_t t255 = gm_l2;
                                gm_t9qkh0rsooc8d t256;
                                GM_ST(uint8_t, ((uint8_t *)&t256 + 0), ((uint8_t)29ULL));
                                gm_t9qkh0rsooc8d t257 = gm_f_unsigned_uadkmut(t255);
                                gm_t9qkh0rsooc8d t258 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t259 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t260 = gm_l18;
                                gm_tv02ib90236ti t261;
                                GM_ST(uint8_t, (uint8_t *)&t261 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t261 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t261 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t261 + 0), t256);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t261 + 1), t257);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t261 + 2), t258);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t261 + 3), t259);
                                GM_ST(uint8_t, ((uint8_t *)&t261 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t261 + 8), t260);
                                GM_ST(uint32_t, ((uint8_t *)&t261 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t261 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t261 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t261 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t261 + 32), ((int64_t)0LL));
                                uint32_t t262 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t254, &t261);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l20 = t262;
                            }
                            uint32_t t263 = gm_l20;
                            gm_b0_1 t264 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t247, t249, t250, t263, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 193, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t265 = gm_l15;
                uint64_t t266 = (uint64_t)((uint64_t)t265 + (uint64_t)((uint64_t)1ULL));
                gm_l15 = t266;
            }
        }
gm_lb13:;
    }
    {
        uint32_t t267 = gm_l13;
        gm_tj2m9dbh1ekv6 t268;
        GM_ST(uint8_t, (uint8_t *)&t268 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t268 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t268 + 0), ((uint8_t)2ULL));
        GM_ST(uint32_t, ((uint8_t *)&t268 + 4), t267);
        F.ret = t268;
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
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_pack_mask_94qkj7p_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, uint64_t a3, gm_b16_8 a4) {
    struct gm_fr_pack_mask_94qkj7p F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* n */
    uint64_t gm_l3; /* size */
    gm_b16_8 gm_l4; /* ms */
    uint64_t gm_l5; /* count */
    uint64_t gm_l6; /* s */
    uint64_t gm_l7; /* half */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* k */
    uint32_t gm_l11; /* x */
    uint32_t gm_l12; /* y */
    uint32_t gm_l13; /* res */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* k */
    uint32_t gm_l17; /* v */
    uint32_t gm_l18; /* x */
    GM_STACK_CHECK(&F, 1510u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint32_t gm_l19;
    uint32_t gm_l20;
    {
        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_l5 = t33;
        uint64_t t34 = gm_l3;
        gm_l6 = t34;
        {
            for (;;) {
                uint64_t t35 = gm_l6;
                uint8_t t36 = (t35 > ((uint64_t)1ULL));
                if (!t36) {
                    goto gm_lb1;
                }
                {
                    uint64_t t37 = gm_l5;
                    uint64_t r38; bool o39 = __builtin_add_overflow(t37, ((uint64_t)1ULL), &r38);
                    if (o39) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 177, 18);
                    uint64_t t40 = r38;
                    if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 177, 17);
                    uint64_t t41 = (uint64_t)(t40 / ((uint64_t)2ULL));
                    gm_l7 = t41;
                    gm_l9 = ((uint64_t)0ULL);
                    uint64_t t42 = gm_l7;
                    gm_l8 = t42;
                    {
                        {
                            uint64_t t43 = gm_l9;
                            uint64_t t44 = gm_l8;
                            uint8_t t45 = (t43 < t44);
                            if (!t45) {
                                goto gm_lb18;
                            }
                            uint64_t t46 = (uint64_t)((uint64_t)t44 - (uint64_t)((uint64_t)1ULL));
                            uint8_t t47 = (t46 <= ((uint64_t)9223372036854775807ULL));
                            if (!t47) {
                                goto gm_lb18;
                            }
                            uint64_t t48 = (uint64_t)((uint64_t)((uint64_t)2ULL) * (uint64_t)t46);
                            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint8_t t50 = (t48 < t49);
                            if (!t50) {
                                goto gm_lb18;
                            }
                            uint64_t t51 = (uint64_t)((uint64_t)t48 + (uint64_t)((uint64_t)1ULL));
                            uint8_t t52 = (t51 >= t48);
                            if (!t52) {
                                goto gm_lb18;
                            }
                            uint8_t t53 = (t46 < t49);
                            if (!t53) {
                                goto gm_lb18;
                            }
                            for (;;) {
                                uint64_t t54 = gm_l9;
                                uint64_t t55 = gm_l8;
                                uint8_t t56 = (t54 < t55);
                                if (!t56) {
                                    goto gm_lb4;
                                }
                                {
                                    {
                                        {
                                            uint64_t t57 = gm_l9;
                                            gm_l10 = t57;
                                            void * t58 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t60 = gm_l10;
                                            uint64_t t61 = (uint64_t)((uint64_t)((uint64_t)2ULL) * (uint64_t)t60);
                                            uint32_t t62 = GM_LD(uint32_t, (((uint8_t *)t58) + (uintptr_t)t61 * 4));
                                            gm_l11 = t62;
                                            uint64_t t63 = gm_l10;
                                            uint64_t t64 = (uint64_t)((uint64_t)((uint64_t)2ULL) * (uint64_t)t63);
                                            uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                                            uint64_t t66 = gm_l5;
                                            uint8_t t67 = (t65 < t66);
                                            if (t67) {
                                                void * t68 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                uint64_t t70 = gm_l10;
                                                uint64_t t71 = (uint64_t)((uint64_t)((uint64_t)2ULL) * (uint64_t)t70);
                                                uint64_t t72 = (uint64_t)((uint64_t)t71 + (uint64_t)((uint64_t)1ULL));
                                                if ((uintptr_t)t72 >= (uintptr_t)(t69)) gm_trap_index((uintptr_t)t72, t69, gm_srcpup0bch340j5, 180, 42);
                                                uint32_t t73 = GM_LD(uint32_t, (((uint8_t *)t68) + (uintptr_t)t72 * 4));
                                                gm_l12 = t73;
                                            } else {
                                                uint32_t t74 = gm_l11;
                                                gm_l12 = t74;
                                            }
                                            void * t75 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t77 = gm_l10;
                                            {
                                                {
                                                    uint64_t t78 = gm_l6;
                                                    uint8_t t79 = ((t78 == ((uint64_t)8ULL)));
                                                    if (!t79) {
                                                        goto gm_lb23;
                                                    }
                                                    void * t80 = gm_l0;
                                                    uint32_t t81 = gm_l11;
                                                    uint32_t t82 = gm_l12;
                                                    uint32_t t83 = gm_f_vop_imm_9tpp4vg_s8bq5vr((void *)NULL, cx, NULL, t80, ((uint32_t)198ULL), t81, t82, ((int64_t)136LL));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l19 = t83;
                                                    goto gm_lb22;
                                                }
gm_lb23:;
                                                {
                                                    uint64_t t84 = gm_l6;
                                                    uint8_t t85 = ((t84 == ((uint64_t)4ULL)));
                                                    if (!t85) {
                                                        goto gm_lb24;
                                                    }
                                                    void * t86 = gm_l0;
                                                    uint32_t t87 = gm_l11;
                                                    uint32_t t88 = gm_l12;
                                                    uint32_t t89 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t86, ((uint32_t)26219ULL), t87, t88);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l19 = t89;
                                                    goto gm_lb22;
                                                }
gm_lb24:;
                                                {
                                                    void * t90 = gm_l0;
                                                    uint32_t t91 = gm_l11;
                                                    uint32_t t92 = gm_l12;
                                                    uint32_t t93 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t90, ((uint32_t)26211ULL), t91, t92);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l19 = t93;
                                                    goto gm_lb22;
                                                }
gm_lb25:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 183, 21);
                                            }
gm_lb22:;
                                            uint32_t t94 = gm_l19;
                                            GM_ST(uint32_t, (((uint8_t *)t75) + (uintptr_t)t77 * 4), t94);
                                            goto gm_lb20;
                                        }
gm_lb21:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 178, 9);
                                    }
gm_lb20:;
                                }
gm_lb19:;
                                uint64_t t95 = gm_l9;
                                uint64_t t96 = (uint64_t)((uint64_t)t95 + (uint64_t)((uint64_t)1ULL));
                                gm_l9 = t96;
                            }
                        }
gm_lb18:;
                        for (;;) {
                            uint64_t t97 = gm_l9;
                            uint64_t t98 = gm_l8;
                            uint8_t t99 = (t97 < t98);
                            if (!t99) {
                                goto gm_lb4;
                            }
                            {
                                {
                                    {
                                        uint64_t t100 = gm_l9;
                                        gm_l10 = t100;
                                        void * t101 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                        uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint64_t t103 = gm_l10;
                                        uint64_t r104; bool o105 = __builtin_mul_overflow(((uint64_t)2ULL), t103, &r104);
                                        if (o105) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 179, 21);
                                        uint64_t t106 = r104;
                                        if ((uintptr_t)t106 >= (uintptr_t)(t102)) gm_trap_index((uintptr_t)t106, t102, gm_srcpup0bch340j5, 179, 18);
                                        uint32_t t107 = GM_LD(uint32_t, (((uint8_t *)t101) + (uintptr_t)t106 * 4));
                                        gm_l11 = t107;
                                        uint64_t t108 = gm_l10;
                                        uint64_t r109; bool o110 = __builtin_mul_overflow(((uint64_t)2ULL), t108, &r109);
                                        if (o110) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 180, 21);
                                        uint64_t t111 = r109;
                                        uint64_t r112; bool o113 = __builtin_add_overflow(t111, ((uint64_t)1ULL), &r112);
                                        if (o113) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 180, 21);
                                        uint64_t t114 = r112;
                                        uint64_t t115 = gm_l5;
                                        uint8_t t116 = (t114 < t115);
                                        if (t116) {
                                            void * t117 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                            uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t119 = gm_l10;
                                            uint64_t r120; bool o121 = __builtin_mul_overflow(((uint64_t)2ULL), t119, &r120);
                                            if (o121) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 180, 45);
                                            uint64_t t122 = r120;
                                            uint64_t r123; bool o124 = __builtin_add_overflow(t122, ((uint64_t)1ULL), &r123);
                                            if (o124) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 180, 45);
                                            uint64_t t125 = r123;
                                            if ((uintptr_t)t125 >= (uintptr_t)(t118)) gm_trap_index((uintptr_t)t125, t118, gm_srcpup0bch340j5, 180, 42);
                                            uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)t117) + (uintptr_t)t125 * 4));
                                            gm_l12 = t126;
                                        } else {
                                            uint32_t t127 = gm_l11;
                                            gm_l12 = t127;
                                        }
                                        void * t128 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint64_t t130 = gm_l10;
                                        if ((uintptr_t)t130 >= (uintptr_t)(t129)) gm_trap_index((uintptr_t)t130, t129, gm_srcpup0bch340j5, 183, 13);
                                        {
                                            {
                                                uint64_t t131 = gm_l6;
                                                uint8_t t132 = ((t131 == ((uint64_t)8ULL)));
                                                if (!t132) {
                                                    goto gm_lb10;
                                                }
                                                void * t133 = gm_l0;
                                                uint32_t t134 = gm_l11;
                                                uint32_t t135 = gm_l12;
                                                uint32_t t136 = gm_f_vop_imm_9tpp4vg_s8bq5vr((void *)NULL, cx, NULL, t133, ((uint32_t)198ULL), t134, t135, ((int64_t)136LL));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l19 = t136;
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            {
                                                uint64_t t137 = gm_l6;
                                                uint8_t t138 = ((t137 == ((uint64_t)4ULL)));
                                                if (!t138) {
                                                    goto gm_lb11;
                                                }
                                                void * t139 = gm_l0;
                                                uint32_t t140 = gm_l11;
                                                uint32_t t141 = gm_l12;
                                                uint32_t t142 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t139, ((uint32_t)26219ULL), t140, t141);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l19 = t142;
                                                goto gm_lb9;
                                            }
gm_lb11:;
                                            {
                                                void * t143 = gm_l0;
                                                uint32_t t144 = gm_l11;
                                                uint32_t t145 = gm_l12;
                                                uint32_t t146 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t143, ((uint32_t)26211ULL), t144, t145);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l19 = t146;
                                                goto gm_lb9;
                                            }
gm_lb12:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 183, 21);
                                        }
gm_lb9:;
                                        uint32_t t147 = gm_l19;
                                        GM_ST(uint32_t, (((uint8_t *)t128) + (uintptr_t)t130 * 4), t147);
                                        goto gm_lb7;
                                    }
gm_lb8:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 178, 9);
                                }
gm_lb7:;
                            }
gm_lb6:;
                            uint64_t t148 = gm_l9;
                            uint64_t t149 = (uint64_t)((uint64_t)t148 + (uint64_t)((uint64_t)1ULL));
                            gm_l9 = t149;
                        }
                    }
gm_lb4:;
                    uint64_t t150 = gm_l7;
                    gm_l5 = t150;
                    uint64_t t151 = gm_l6;
                    if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 190, 13);
                    uint64_t t152 = (uint64_t)(t151 / ((uint64_t)2ULL));
                    gm_l6 = t152;
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    {
        void * t153 = gm_l0;
        gm_t88rcucg1b7uk t154 = gm_l1;
        uint32_t t155 = gm_f_temp_slot_3guqtdo_s8bq5vr((void *)NULL, cx, NULL, t153, t154);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t155;
        gm_l15 = ((uint64_t)0ULL);
        uint64_t t156 = gm_l5;
        gm_l14 = t156;
        {
            {
                uint64_t t157 = gm_l15;
                uint64_t t158 = gm_l14;
                uint8_t t159 = (t157 < t158);
                if (!t159) {
                    goto gm_lb27;
                }
                uint64_t t160 = (uint64_t)((uint64_t)t158 - (uint64_t)((uint64_t)1ULL));
                uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t162 = (t160 < t161);
                if (!t162) {
                    goto gm_lb27;
                }
                for (;;) {
                    uint64_t t163 = gm_l15;
                    uint64_t t164 = gm_l14;
                    uint8_t t165 = (t163 < t164);
                    if (!t165) {
                        goto gm_lb13;
                    }
                    {
                        {
                            {
                                uint64_t t166 = gm_l15;
                                gm_l16 = t166;
                                void * t167 = gm_l0;
                                void * t168 = gm_l0;
                                uint32_t t169 = gm_f_vzero_rh25odi_s8bq5vr((void *)NULL, cx, NULL, t168);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t170 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t172 = gm_l16;
                                uint32_t t173 = GM_LD(uint32_t, (((uint8_t *)t170) + (uintptr_t)t172 * 4));
                                uint32_t t174 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t167, ((uint32_t)26360ULL), t169, t173);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l17 = t174;
                                uint64_t t175 = gm_l2;
                                uint8_t t176 = (t175 >= ((uint64_t)16ULL));
                                if (t176) {
                                    void * t177 = gm_l0;
                                    uint32_t t178 = gm_l13;
                                    uint32_t t179 = gm_l17;
                                    uint64_t t180 = gm_l16;
                                    gm_t9qkh0rsooc8d t181;
                                    GM_ST(uint8_t, ((uint8_t *)&t181 + 0), ((uint8_t)10ULL));
                                    uint64_t t182 = (uint64_t)t180;
                                    uint64_t r183; bool o184 = __builtin_mul_overflow(t182, ((uint64_t)16ULL), &r183);
                                    if (o184) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 196, 38);
                                    uint64_t t185 = r183;
                                    gm_b0_1 t186 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t177, t181, t178, t179, t185);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb28;
                                }
                                void * t187 = gm_l0;
                                gm_t9qkh0rsooc8d t188 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t189 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t190 = gm_l17;
                                gm_t9qkh0rsooc8d t191;
                                GM_ST(uint8_t, ((uint8_t *)&t191 + 0), ((uint8_t)60ULL));
                                gm_t9qkh0rsooc8d t192;
                                GM_ST(uint8_t, ((uint8_t *)&t192 + 0), ((uint8_t)9ULL));
                                gm_tv02ib90236ti t193;
                                GM_ST(uint8_t, (uint8_t *)&t193 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t193 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t193 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t193 + 0), t191);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t193 + 1), t192);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t193 + 2), t188);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t193 + 3), t189);
                                GM_ST(uint8_t, ((uint8_t *)&t193 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t193 + 8), t190);
                                GM_ST(uint32_t, ((uint8_t *)&t193 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t193 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t193 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t193 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t193 + 32), ((int64_t)0LL));
                                uint32_t t194 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t187, &t193);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l18 = t194;
                                void * t195 = gm_l0;
                                uint64_t t196 = gm_l2;
                                gm_t9qkh0rsooc8d t197 = gm_f_unsigned_uadkmut(t196);
                                uint32_t t198 = gm_l13;
                                uint64_t t199 = gm_l2;
                                uint8_t t200 = ((t199 == ((uint64_t)8ULL)));
                                if (t200) {
                                    uint32_t t201 = gm_l18;
                                    gm_l20 = t201;
                                } else {
                                    void * t202 = gm_l0;
                                    uint64_t t203 = gm_l2;
                                    gm_t9qkh0rsooc8d t204;
                                    GM_ST(uint8_t, ((uint8_t *)&t204 + 0), ((uint8_t)29ULL));
                                    gm_t9qkh0rsooc8d t205 = gm_f_unsigned_uadkmut(t203);
                                    gm_t9qkh0rsooc8d t206 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                    gm_t9qkh0rsooc8d t207 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                    uint32_t t208 = gm_l18;
                                    gm_tv02ib90236ti t209;
                                    GM_ST(uint8_t, (uint8_t *)&t209 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t209 + 6, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t209 + 28, 0);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t209 + 0), t204);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t209 + 1), t205);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t209 + 2), t206);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t209 + 3), t207);
                                    GM_ST(uint8_t, ((uint8_t *)&t209 + 4), ((uint8_t)1ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 8), t208);
                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 12), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 16), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 20), ((uint32_t)0ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 24), ((uint32_t)0ULL));
                                    GM_ST(int64_t, ((uint8_t *)&t209 + 32), ((int64_t)0LL));
                                    uint32_t t210 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t202, &t209);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l20 = t210;
                                }
                                uint32_t t211 = gm_l20;
                                gm_b0_1 t212 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t195, t197, t198, t211, ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb29;
                            }
gm_lb30:;
                            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 193, 5);
                        }
gm_lb29:;
                    }
gm_lb28:;
                    uint64_t t213 = gm_l15;
                    uint64_t t214 = (uint64_t)((uint64_t)t213 + (uint64_t)((uint64_t)1ULL));
                    gm_l15 = t214;
                }
            }
gm_lb27:;
            for (;;) {
                uint64_t t215 = gm_l15;
                uint64_t t216 = gm_l14;
                uint8_t t217 = (t215 < t216);
                if (!t217) {
                    goto gm_lb13;
                }
                {
                    {
                        {
                            uint64_t t218 = gm_l15;
                            gm_l16 = t218;
                            void * t219 = gm_l0;
                            void * t220 = gm_l0;
                            uint32_t t221 = gm_f_vzero_rh25odi_s8bq5vr((void *)NULL, cx, NULL, t220);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t222 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t224 = gm_l16;
                            if ((uintptr_t)t224 >= (uintptr_t)(t223)) gm_trap_index((uintptr_t)t224, t223, gm_srcpup0bch340j5, 194, 38);
                            uint32_t t225 = GM_LD(uint32_t, (((uint8_t *)t222) + (uintptr_t)t224 * 4));
                            uint32_t t226 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t219, ((uint32_t)26360ULL), t221, t225);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l17 = t226;
                            uint64_t t227 = gm_l2;
                            uint8_t t228 = (t227 >= ((uint64_t)16ULL));
                            if (t228) {
                                void * t229 = gm_l0;
                                uint32_t t230 = gm_l13;
                                uint32_t t231 = gm_l17;
                                uint64_t t232 = gm_l16;
                                gm_t9qkh0rsooc8d t233;
                                GM_ST(uint8_t, ((uint8_t *)&t233 + 0), ((uint8_t)10ULL));
                                uint64_t t234 = (uint64_t)t232;
                                uint64_t r235; bool o236 = __builtin_mul_overflow(t234, ((uint64_t)16ULL), &r235);
                                if (o236) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 196, 38);
                                uint64_t t237 = r235;
                                gm_b0_1 t238 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t229, t233, t230, t231, t237);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb15;
                            }
                            void * t239 = gm_l0;
                            gm_t9qkh0rsooc8d t240 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t241 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            uint32_t t242 = gm_l17;
                            gm_t9qkh0rsooc8d t243;
                            GM_ST(uint8_t, ((uint8_t *)&t243 + 0), ((uint8_t)60ULL));
                            gm_t9qkh0rsooc8d t244;
                            GM_ST(uint8_t, ((uint8_t *)&t244 + 0), ((uint8_t)9ULL));
                            gm_tv02ib90236ti t245;
                            GM_ST(uint8_t, (uint8_t *)&t245 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t245 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t245 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t245 + 0), t243);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t245 + 1), t244);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t245 + 2), t240);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t245 + 3), t241);
                            GM_ST(uint8_t, ((uint8_t *)&t245 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t245 + 8), t242);
                            GM_ST(uint32_t, ((uint8_t *)&t245 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t245 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t245 + 20), ((uint32_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t245 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t245 + 32), ((int64_t)0LL));
                            uint32_t t246 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t239, &t245);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t246;
                            void * t247 = gm_l0;
                            uint64_t t248 = gm_l2;
                            gm_t9qkh0rsooc8d t249 = gm_f_unsigned_uadkmut(t248);
                            uint32_t t250 = gm_l13;
                            uint64_t t251 = gm_l2;
                            uint8_t t252 = ((t251 == ((uint64_t)8ULL)));
                            if (t252) {
                                uint32_t t253 = gm_l18;
                                gm_l20 = t253;
                            } else {
                                void * t254 = gm_l0;
                                uint64_t t255 = gm_l2;
                                gm_t9qkh0rsooc8d t256;
                                GM_ST(uint8_t, ((uint8_t *)&t256 + 0), ((uint8_t)29ULL));
                                gm_t9qkh0rsooc8d t257 = gm_f_unsigned_uadkmut(t255);
                                gm_t9qkh0rsooc8d t258 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t259 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t260 = gm_l18;
                                gm_tv02ib90236ti t261;
                                GM_ST(uint8_t, (uint8_t *)&t261 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t261 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t261 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t261 + 0), t256);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t261 + 1), t257);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t261 + 2), t258);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t261 + 3), t259);
                                GM_ST(uint8_t, ((uint8_t *)&t261 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t261 + 8), t260);
                                GM_ST(uint32_t, ((uint8_t *)&t261 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t261 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t261 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t261 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t261 + 32), ((int64_t)0LL));
                                uint32_t t262 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t254, &t261);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l20 = t262;
                            }
                            uint32_t t263 = gm_l20;
                            gm_b0_1 t264 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t247, t249, t250, t263, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 193, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t265 = gm_l15;
                uint64_t t266 = (uint64_t)((uint64_t)t265 + (uint64_t)((uint64_t)1ULL));
                gm_l15 = t266;
            }
        }
gm_lb13:;
    }
    {
        uint32_t t267 = gm_l13;
        gm_tj2m9dbh1ekv6 t268;
        GM_ST(uint8_t, (uint8_t *)&t268 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t268 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t268 + 0), ((uint8_t)2ULL));
        GM_ST(uint32_t, ((uint8_t *)&t268 + 4), t267);
        F.ret = t268;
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
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_pack_mask_94qkj7p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, uint64_t a3, gm_b16_8 a4) {
    struct gm_fr_pack_mask_94qkj7p F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* n */
    uint64_t gm_l3; /* size */
    gm_b16_8 gm_l4; /* ms */
    uint64_t gm_l5; /* count */
    uint64_t gm_l6; /* s */
    uint64_t gm_l7; /* half */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* k */
    uint32_t gm_l11; /* x */
    uint32_t gm_l12; /* y */
    uint32_t gm_l13; /* res */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* k */
    uint32_t gm_l17; /* v */
    uint32_t gm_l18; /* x */
    GM_STACK_CHECK(&F, 1510u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint32_t gm_l19;
    uint32_t gm_l20;
    {
        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_l5 = t33;
        uint64_t t34 = gm_l3;
        gm_l6 = t34;
        {
            for (;;) {
                uint64_t t35 = gm_l6;
                uint8_t t36 = (t35 > ((uint64_t)1ULL));
                if (!t36) {
                    goto gm_lb1;
                }
                {
                    uint64_t t37 = gm_l5;
                    uint64_t r38; bool o39 = __builtin_add_overflow(t37, ((uint64_t)1ULL), &r38);
                    if (o39) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 177, 18);
                    uint64_t t40 = r38;
                    if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 177, 17);
                    uint64_t t41 = (uint64_t)(t40 / ((uint64_t)2ULL));
                    gm_l7 = t41;
                    gm_l9 = ((uint64_t)0ULL);
                    uint64_t t42 = gm_l7;
                    gm_l8 = t42;
                    {
                        {
                            uint64_t t43 = gm_l9;
                            uint64_t t44 = gm_l8;
                            uint8_t t45 = (t43 < t44);
                            if (!t45) {
                                goto gm_lb18;
                            }
                            uint64_t t46 = (uint64_t)((uint64_t)t44 - (uint64_t)((uint64_t)1ULL));
                            uint8_t t47 = (t46 <= ((uint64_t)9223372036854775807ULL));
                            if (!t47) {
                                goto gm_lb18;
                            }
                            uint64_t t48 = (uint64_t)((uint64_t)((uint64_t)2ULL) * (uint64_t)t46);
                            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint8_t t50 = (t48 < t49);
                            if (!t50) {
                                goto gm_lb18;
                            }
                            uint64_t t51 = (uint64_t)((uint64_t)t48 + (uint64_t)((uint64_t)1ULL));
                            uint8_t t52 = (t51 >= t48);
                            if (!t52) {
                                goto gm_lb18;
                            }
                            uint8_t t53 = (t46 < t49);
                            if (!t53) {
                                goto gm_lb18;
                            }
                            for (;;) {
                                uint64_t t54 = gm_l9;
                                uint64_t t55 = gm_l8;
                                uint8_t t56 = (t54 < t55);
                                if (!t56) {
                                    goto gm_lb4;
                                }
                                {
                                    {
                                        {
                                            uint64_t t57 = gm_l9;
                                            gm_l10 = t57;
                                            void * t58 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t60 = gm_l10;
                                            uint64_t t61 = (uint64_t)((uint64_t)((uint64_t)2ULL) * (uint64_t)t60);
                                            uint32_t t62 = GM_LD(uint32_t, (((uint8_t *)t58) + (uintptr_t)t61 * 4));
                                            gm_l11 = t62;
                                            uint64_t t63 = gm_l10;
                                            uint64_t t64 = (uint64_t)((uint64_t)((uint64_t)2ULL) * (uint64_t)t63);
                                            uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                                            uint64_t t66 = gm_l5;
                                            uint8_t t67 = (t65 < t66);
                                            if (t67) {
                                                void * t68 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                uint64_t t70 = gm_l10;
                                                uint64_t t71 = (uint64_t)((uint64_t)((uint64_t)2ULL) * (uint64_t)t70);
                                                uint64_t t72 = (uint64_t)((uint64_t)t71 + (uint64_t)((uint64_t)1ULL));
                                                if ((uintptr_t)t72 >= (uintptr_t)(t69)) gm_trap_index((uintptr_t)t72, t69, gm_srcpup0bch340j5, 180, 42);
                                                uint32_t t73 = GM_LD(uint32_t, (((uint8_t *)t68) + (uintptr_t)t72 * 4));
                                                gm_l12 = t73;
                                            } else {
                                                uint32_t t74 = gm_l11;
                                                gm_l12 = t74;
                                            }
                                            void * t75 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t77 = gm_l10;
                                            {
                                                {
                                                    uint64_t t78 = gm_l6;
                                                    uint8_t t79 = ((t78 == ((uint64_t)8ULL)));
                                                    if (!t79) {
                                                        goto gm_lb23;
                                                    }
                                                    void * t80 = gm_l0;
                                                    uint32_t t81 = gm_l11;
                                                    uint32_t t82 = gm_l12;
                                                    uint32_t t83 = gm_f_vop_imm_9tpp4vg_sso7d0d((void *)NULL, cx, NULL, t80, ((uint32_t)198ULL), t81, t82, ((int64_t)136LL));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l19 = t83;
                                                    goto gm_lb22;
                                                }
gm_lb23:;
                                                {
                                                    uint64_t t84 = gm_l6;
                                                    uint8_t t85 = ((t84 == ((uint64_t)4ULL)));
                                                    if (!t85) {
                                                        goto gm_lb24;
                                                    }
                                                    void * t86 = gm_l0;
                                                    uint32_t t87 = gm_l11;
                                                    uint32_t t88 = gm_l12;
                                                    uint32_t t89 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t86, ((uint32_t)26219ULL), t87, t88);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l19 = t89;
                                                    goto gm_lb22;
                                                }
gm_lb24:;
                                                {
                                                    void * t90 = gm_l0;
                                                    uint32_t t91 = gm_l11;
                                                    uint32_t t92 = gm_l12;
                                                    uint32_t t93 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t90, ((uint32_t)26211ULL), t91, t92);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l19 = t93;
                                                    goto gm_lb22;
                                                }
gm_lb25:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 183, 21);
                                            }
gm_lb22:;
                                            uint32_t t94 = gm_l19;
                                            GM_ST(uint32_t, (((uint8_t *)t75) + (uintptr_t)t77 * 4), t94);
                                            goto gm_lb20;
                                        }
gm_lb21:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 178, 9);
                                    }
gm_lb20:;
                                }
gm_lb19:;
                                uint64_t t95 = gm_l9;
                                uint64_t t96 = (uint64_t)((uint64_t)t95 + (uint64_t)((uint64_t)1ULL));
                                gm_l9 = t96;
                            }
                        }
gm_lb18:;
                        for (;;) {
                            uint64_t t97 = gm_l9;
                            uint64_t t98 = gm_l8;
                            uint8_t t99 = (t97 < t98);
                            if (!t99) {
                                goto gm_lb4;
                            }
                            {
                                {
                                    {
                                        uint64_t t100 = gm_l9;
                                        gm_l10 = t100;
                                        void * t101 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                        uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint64_t t103 = gm_l10;
                                        uint64_t r104; bool o105 = __builtin_mul_overflow(((uint64_t)2ULL), t103, &r104);
                                        if (o105) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 179, 21);
                                        uint64_t t106 = r104;
                                        if ((uintptr_t)t106 >= (uintptr_t)(t102)) gm_trap_index((uintptr_t)t106, t102, gm_srcpup0bch340j5, 179, 18);
                                        uint32_t t107 = GM_LD(uint32_t, (((uint8_t *)t101) + (uintptr_t)t106 * 4));
                                        gm_l11 = t107;
                                        uint64_t t108 = gm_l10;
                                        uint64_t r109; bool o110 = __builtin_mul_overflow(((uint64_t)2ULL), t108, &r109);
                                        if (o110) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 180, 21);
                                        uint64_t t111 = r109;
                                        uint64_t r112; bool o113 = __builtin_add_overflow(t111, ((uint64_t)1ULL), &r112);
                                        if (o113) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 180, 21);
                                        uint64_t t114 = r112;
                                        uint64_t t115 = gm_l5;
                                        uint8_t t116 = (t114 < t115);
                                        if (t116) {
                                            void * t117 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                            uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t119 = gm_l10;
                                            uint64_t r120; bool o121 = __builtin_mul_overflow(((uint64_t)2ULL), t119, &r120);
                                            if (o121) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 180, 45);
                                            uint64_t t122 = r120;
                                            uint64_t r123; bool o124 = __builtin_add_overflow(t122, ((uint64_t)1ULL), &r123);
                                            if (o124) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 180, 45);
                                            uint64_t t125 = r123;
                                            if ((uintptr_t)t125 >= (uintptr_t)(t118)) gm_trap_index((uintptr_t)t125, t118, gm_srcpup0bch340j5, 180, 42);
                                            uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)t117) + (uintptr_t)t125 * 4));
                                            gm_l12 = t126;
                                        } else {
                                            uint32_t t127 = gm_l11;
                                            gm_l12 = t127;
                                        }
                                        void * t128 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint64_t t130 = gm_l10;
                                        if ((uintptr_t)t130 >= (uintptr_t)(t129)) gm_trap_index((uintptr_t)t130, t129, gm_srcpup0bch340j5, 183, 13);
                                        {
                                            {
                                                uint64_t t131 = gm_l6;
                                                uint8_t t132 = ((t131 == ((uint64_t)8ULL)));
                                                if (!t132) {
                                                    goto gm_lb10;
                                                }
                                                void * t133 = gm_l0;
                                                uint32_t t134 = gm_l11;
                                                uint32_t t135 = gm_l12;
                                                uint32_t t136 = gm_f_vop_imm_9tpp4vg_sso7d0d((void *)NULL, cx, NULL, t133, ((uint32_t)198ULL), t134, t135, ((int64_t)136LL));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l19 = t136;
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            {
                                                uint64_t t137 = gm_l6;
                                                uint8_t t138 = ((t137 == ((uint64_t)4ULL)));
                                                if (!t138) {
                                                    goto gm_lb11;
                                                }
                                                void * t139 = gm_l0;
                                                uint32_t t140 = gm_l11;
                                                uint32_t t141 = gm_l12;
                                                uint32_t t142 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t139, ((uint32_t)26219ULL), t140, t141);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l19 = t142;
                                                goto gm_lb9;
                                            }
gm_lb11:;
                                            {
                                                void * t143 = gm_l0;
                                                uint32_t t144 = gm_l11;
                                                uint32_t t145 = gm_l12;
                                                uint32_t t146 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t143, ((uint32_t)26211ULL), t144, t145);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l19 = t146;
                                                goto gm_lb9;
                                            }
gm_lb12:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 183, 21);
                                        }
gm_lb9:;
                                        uint32_t t147 = gm_l19;
                                        GM_ST(uint32_t, (((uint8_t *)t128) + (uintptr_t)t130 * 4), t147);
                                        goto gm_lb7;
                                    }
gm_lb8:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 178, 9);
                                }
gm_lb7:;
                            }
gm_lb6:;
                            uint64_t t148 = gm_l9;
                            uint64_t t149 = (uint64_t)((uint64_t)t148 + (uint64_t)((uint64_t)1ULL));
                            gm_l9 = t149;
                        }
                    }
gm_lb4:;
                    uint64_t t150 = gm_l7;
                    gm_l5 = t150;
                    uint64_t t151 = gm_l6;
                    if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 190, 13);
                    uint64_t t152 = (uint64_t)(t151 / ((uint64_t)2ULL));
                    gm_l6 = t152;
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    {
        void * t153 = gm_l0;
        gm_t88rcucg1b7uk t154 = gm_l1;
        uint32_t t155 = gm_f_temp_slot_3guqtdo_sso7d0d((void *)NULL, cx, NULL, t153, t154);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t155;
        gm_l15 = ((uint64_t)0ULL);
        uint64_t t156 = gm_l5;
        gm_l14 = t156;
        {
            {
                uint64_t t157 = gm_l15;
                uint64_t t158 = gm_l14;
                uint8_t t159 = (t157 < t158);
                if (!t159) {
                    goto gm_lb27;
                }
                uint64_t t160 = (uint64_t)((uint64_t)t158 - (uint64_t)((uint64_t)1ULL));
                uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t162 = (t160 < t161);
                if (!t162) {
                    goto gm_lb27;
                }
                for (;;) {
                    uint64_t t163 = gm_l15;
                    uint64_t t164 = gm_l14;
                    uint8_t t165 = (t163 < t164);
                    if (!t165) {
                        goto gm_lb13;
                    }
                    {
                        {
                            {
                                uint64_t t166 = gm_l15;
                                gm_l16 = t166;
                                void * t167 = gm_l0;
                                void * t168 = gm_l0;
                                uint32_t t169 = gm_f_vzero_rh25odi_sso7d0d((void *)NULL, cx, NULL, t168);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t170 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t172 = gm_l16;
                                uint32_t t173 = GM_LD(uint32_t, (((uint8_t *)t170) + (uintptr_t)t172 * 4));
                                uint32_t t174 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t167, ((uint32_t)26360ULL), t169, t173);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l17 = t174;
                                uint64_t t175 = gm_l2;
                                uint8_t t176 = (t175 >= ((uint64_t)16ULL));
                                if (t176) {
                                    void * t177 = gm_l0;
                                    uint32_t t178 = gm_l13;
                                    uint32_t t179 = gm_l17;
                                    uint64_t t180 = gm_l16;
                                    gm_t9qkh0rsooc8d t181;
                                    GM_ST(uint8_t, ((uint8_t *)&t181 + 0), ((uint8_t)10ULL));
                                    uint64_t t182 = (uint64_t)t180;
                                    uint64_t r183; bool o184 = __builtin_mul_overflow(t182, ((uint64_t)16ULL), &r183);
                                    if (o184) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 196, 38);
                                    uint64_t t185 = r183;
                                    gm_b0_1 t186 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t177, t181, t178, t179, t185);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb28;
                                }
                                void * t187 = gm_l0;
                                gm_t9qkh0rsooc8d t188 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t189 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t190 = gm_l17;
                                gm_t9qkh0rsooc8d t191;
                                GM_ST(uint8_t, ((uint8_t *)&t191 + 0), ((uint8_t)60ULL));
                                gm_t9qkh0rsooc8d t192;
                                GM_ST(uint8_t, ((uint8_t *)&t192 + 0), ((uint8_t)9ULL));
                                gm_tv02ib90236ti t193;
                                GM_ST(uint8_t, (uint8_t *)&t193 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t193 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t193 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t193 + 0), t191);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t193 + 1), t192);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t193 + 2), t188);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t193 + 3), t189);
                                GM_ST(uint8_t, ((uint8_t *)&t193 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t193 + 8), t190);
                                GM_ST(uint32_t, ((uint8_t *)&t193 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t193 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t193 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t193 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t193 + 32), ((int64_t)0LL));
                                uint32_t t194 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t187, &t193);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l18 = t194;
                                void * t195 = gm_l0;
                                uint64_t t196 = gm_l2;
                                gm_t9qkh0rsooc8d t197 = gm_f_unsigned_uadkmut(t196);
                                uint32_t t198 = gm_l13;
                                uint64_t t199 = gm_l2;
                                uint8_t t200 = ((t199 == ((uint64_t)8ULL)));
                                if (t200) {
                                    uint32_t t201 = gm_l18;
                                    gm_l20 = t201;
                                } else {
                                    void * t202 = gm_l0;
                                    uint64_t t203 = gm_l2;
                                    gm_t9qkh0rsooc8d t204;
                                    GM_ST(uint8_t, ((uint8_t *)&t204 + 0), ((uint8_t)29ULL));
                                    gm_t9qkh0rsooc8d t205 = gm_f_unsigned_uadkmut(t203);
                                    gm_t9qkh0rsooc8d t206 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                    gm_t9qkh0rsooc8d t207 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                    uint32_t t208 = gm_l18;
                                    gm_tv02ib90236ti t209;
                                    GM_ST(uint8_t, (uint8_t *)&t209 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t209 + 6, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t209 + 28, 0);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t209 + 0), t204);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t209 + 1), t205);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t209 + 2), t206);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t209 + 3), t207);
                                    GM_ST(uint8_t, ((uint8_t *)&t209 + 4), ((uint8_t)1ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 8), t208);
                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 12), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 16), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 20), ((uint32_t)0ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t209 + 24), ((uint32_t)0ULL));
                                    GM_ST(int64_t, ((uint8_t *)&t209 + 32), ((int64_t)0LL));
                                    uint32_t t210 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t202, &t209);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l20 = t210;
                                }
                                uint32_t t211 = gm_l20;
                                gm_b0_1 t212 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t195, t197, t198, t211, ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb29;
                            }
gm_lb30:;
                            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 193, 5);
                        }
gm_lb29:;
                    }
gm_lb28:;
                    uint64_t t213 = gm_l15;
                    uint64_t t214 = (uint64_t)((uint64_t)t213 + (uint64_t)((uint64_t)1ULL));
                    gm_l15 = t214;
                }
            }
gm_lb27:;
            for (;;) {
                uint64_t t215 = gm_l15;
                uint64_t t216 = gm_l14;
                uint8_t t217 = (t215 < t216);
                if (!t217) {
                    goto gm_lb13;
                }
                {
                    {
                        {
                            uint64_t t218 = gm_l15;
                            gm_l16 = t218;
                            void * t219 = gm_l0;
                            void * t220 = gm_l0;
                            uint32_t t221 = gm_f_vzero_rh25odi_sso7d0d((void *)NULL, cx, NULL, t220);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t222 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t224 = gm_l16;
                            if ((uintptr_t)t224 >= (uintptr_t)(t223)) gm_trap_index((uintptr_t)t224, t223, gm_srcpup0bch340j5, 194, 38);
                            uint32_t t225 = GM_LD(uint32_t, (((uint8_t *)t222) + (uintptr_t)t224 * 4));
                            uint32_t t226 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t219, ((uint32_t)26360ULL), t221, t225);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l17 = t226;
                            uint64_t t227 = gm_l2;
                            uint8_t t228 = (t227 >= ((uint64_t)16ULL));
                            if (t228) {
                                void * t229 = gm_l0;
                                uint32_t t230 = gm_l13;
                                uint32_t t231 = gm_l17;
                                uint64_t t232 = gm_l16;
                                gm_t9qkh0rsooc8d t233;
                                GM_ST(uint8_t, ((uint8_t *)&t233 + 0), ((uint8_t)10ULL));
                                uint64_t t234 = (uint64_t)t232;
                                uint64_t r235; bool o236 = __builtin_mul_overflow(t234, ((uint64_t)16ULL), &r235);
                                if (o236) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 196, 38);
                                uint64_t t237 = r235;
                                gm_b0_1 t238 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t229, t233, t230, t231, t237);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb15;
                            }
                            void * t239 = gm_l0;
                            gm_t9qkh0rsooc8d t240 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t241 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            uint32_t t242 = gm_l17;
                            gm_t9qkh0rsooc8d t243;
                            GM_ST(uint8_t, ((uint8_t *)&t243 + 0), ((uint8_t)60ULL));
                            gm_t9qkh0rsooc8d t244;
                            GM_ST(uint8_t, ((uint8_t *)&t244 + 0), ((uint8_t)9ULL));
                            gm_tv02ib90236ti t245;
                            GM_ST(uint8_t, (uint8_t *)&t245 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t245 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t245 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t245 + 0), t243);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t245 + 1), t244);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t245 + 2), t240);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t245 + 3), t241);
                            GM_ST(uint8_t, ((uint8_t *)&t245 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t245 + 8), t242);
                            GM_ST(uint32_t, ((uint8_t *)&t245 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t245 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t245 + 20), ((uint32_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t245 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t245 + 32), ((int64_t)0LL));
                            uint32_t t246 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t239, &t245);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t246;
                            void * t247 = gm_l0;
                            uint64_t t248 = gm_l2;
                            gm_t9qkh0rsooc8d t249 = gm_f_unsigned_uadkmut(t248);
                            uint32_t t250 = gm_l13;
                            uint64_t t251 = gm_l2;
                            uint8_t t252 = ((t251 == ((uint64_t)8ULL)));
                            if (t252) {
                                uint32_t t253 = gm_l18;
                                gm_l20 = t253;
                            } else {
                                void * t254 = gm_l0;
                                uint64_t t255 = gm_l2;
                                gm_t9qkh0rsooc8d t256;
                                GM_ST(uint8_t, ((uint8_t *)&t256 + 0), ((uint8_t)29ULL));
                                gm_t9qkh0rsooc8d t257 = gm_f_unsigned_uadkmut(t255);
                                gm_t9qkh0rsooc8d t258 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t259 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t260 = gm_l18;
                                gm_tv02ib90236ti t261;
                                GM_ST(uint8_t, (uint8_t *)&t261 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t261 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t261 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t261 + 0), t256);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t261 + 1), t257);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t261 + 2), t258);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t261 + 3), t259);
                                GM_ST(uint8_t, ((uint8_t *)&t261 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t261 + 8), t260);
                                GM_ST(uint32_t, ((uint8_t *)&t261 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t261 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t261 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t261 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t261 + 32), ((int64_t)0LL));
                                uint32_t t262 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t254, &t261);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l20 = t262;
                            }
                            uint32_t t263 = gm_l20;
                            gm_b0_1 t264 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t247, t249, t250, t263, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 193, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t265 = gm_l15;
                uint64_t t266 = (uint64_t)((uint64_t)t265 + (uint64_t)((uint64_t)1ULL));
                gm_l15 = t266;
            }
        }
gm_lb13:;
    }
    {
        uint32_t t267 = gm_l13;
        gm_tj2m9dbh1ekv6 t268;
        GM_ST(uint8_t, (uint8_t *)&t268 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t268 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t268 + 0), ((uint8_t)2ULL));
        GM_ST(uint32_t, ((uint8_t *)&t268 + 4), t267);
        F.ret = t268;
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
extern __attribute__((aligned(4))) uint32_t gm_f_part_h2lj4gp(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
extern __attribute__((aligned(4))) uint32_t gm_f_part_h2lj4gp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
extern __attribute__((aligned(4))) uint32_t gm_f_part_h2lj4gp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_parts_of_a7b164m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_parts_of_a7b164m F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tismvprs8r13f gm_l2; /* l */
    uint64_t gm_l3; /* n */
    GM_STACK_CHECK(&F, 243u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    void * t4 = gm_l0;
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_f_lanes_of_g09btv8((void *)&gm_l2, (void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 16));
    uint64_t r8; bool o9 = __builtin_mul_overflow(t6, t7, &r8);
    if (o9) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 14, 10);
    uint64_t t10 = r8;
    gm_l3 = t10;
    {
        {
            uint64_t t11 = gm_l3;
            if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 15, 8);
            uint64_t t12 = (uint64_t)(t11 % ((uint64_t)16ULL));
            uint8_t t13 = ((t12 == ((uint64_t)0ULL)));
            if (!t13) {
                goto gm_lb2;
            }
            uint64_t t14 = gm_l3;
            if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 15, 24);
            uint64_t t15 = (uint64_t)(t14 / ((uint64_t)16ULL));
            uint8_t t16 = (t15 >= ((uint64_t)1ULL));
            if (!t16) {
                goto gm_lb2;
            }
            uint64_t t17 = gm_l3;
            if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 15, 40);
            uint64_t t18 = (uint64_t)(t17 / ((uint64_t)16ULL));
            uint8_t t19 = (t18 <= ((uint64_t)8ULL));
            if (!t19) {
                goto gm_lb2;
            }
            uint64_t t20 = gm_l3;
            if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 15, 63);
            uint64_t t21 = (uint64_t)(t20 / ((uint64_t)16ULL));
            gm_tf5srh4mp4b3i t22;
            GM_ST(uint8_t, (uint8_t *)&t22 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t22 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t22 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t22), t21);
            ((uint8_t *)&t22)[8] = 1;
            gm_l4 = t22;
            goto gm_lb1;
        }
gm_lb2:;
        gm_tf5srh4mp4b3i t23;
        memset(&t23, 0, sizeof t23);
        gm_l4 = t23;
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t24 = gm_l4;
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_parts_of_a7b164m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_parts_of_a7b164m F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tismvprs8r13f gm_l2; /* l */
    uint64_t gm_l3; /* n */
    GM_STACK_CHECK(&F, 243u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    void * t4 = gm_l0;
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_f_lanes_of_g09btv8_s8bq5vr((void *)&gm_l2, (void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 16));
    uint64_t r8; bool o9 = __builtin_mul_overflow(t6, t7, &r8);
    if (o9) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 14, 10);
    uint64_t t10 = r8;
    gm_l3 = t10;
    {
        {
            uint64_t t11 = gm_l3;
            if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 15, 8);
            uint64_t t12 = (uint64_t)(t11 % ((uint64_t)16ULL));
            uint8_t t13 = ((t12 == ((uint64_t)0ULL)));
            if (!t13) {
                goto gm_lb2;
            }
            uint64_t t14 = gm_l3;
            if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 15, 24);
            uint64_t t15 = (uint64_t)(t14 / ((uint64_t)16ULL));
            uint8_t t16 = (t15 >= ((uint64_t)1ULL));
            if (!t16) {
                goto gm_lb2;
            }
            uint64_t t17 = gm_l3;
            if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 15, 40);
            uint64_t t18 = (uint64_t)(t17 / ((uint64_t)16ULL));
            uint8_t t19 = (t18 <= ((uint64_t)8ULL));
            if (!t19) {
                goto gm_lb2;
            }
            uint64_t t20 = gm_l3;
            if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 15, 63);
            uint64_t t21 = (uint64_t)(t20 / ((uint64_t)16ULL));
            gm_tf5srh4mp4b3i t22;
            GM_ST(uint8_t, (uint8_t *)&t22 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t22 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t22 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t22), t21);
            ((uint8_t *)&t22)[8] = 1;
            gm_l4 = t22;
            goto gm_lb1;
        }
gm_lb2:;
        gm_tf5srh4mp4b3i t23;
        memset(&t23, 0, sizeof t23);
        gm_l4 = t23;
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t24 = gm_l4;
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_parts_of_a7b164m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_parts_of_a7b164m F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tismvprs8r13f gm_l2; /* l */
    uint64_t gm_l3; /* n */
    GM_STACK_CHECK(&F, 243u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    void * t4 = gm_l0;
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_f_lanes_of_g09btv8_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 16));
    uint64_t r8; bool o9 = __builtin_mul_overflow(t6, t7, &r8);
    if (o9) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 14, 10);
    uint64_t t10 = r8;
    gm_l3 = t10;
    {
        {
            uint64_t t11 = gm_l3;
            if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 15, 8);
            uint64_t t12 = (uint64_t)(t11 % ((uint64_t)16ULL));
            uint8_t t13 = ((t12 == ((uint64_t)0ULL)));
            if (!t13) {
                goto gm_lb2;
            }
            uint64_t t14 = gm_l3;
            if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 15, 24);
            uint64_t t15 = (uint64_t)(t14 / ((uint64_t)16ULL));
            uint8_t t16 = (t15 >= ((uint64_t)1ULL));
            if (!t16) {
                goto gm_lb2;
            }
            uint64_t t17 = gm_l3;
            if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 15, 40);
            uint64_t t18 = (uint64_t)(t17 / ((uint64_t)16ULL));
            uint8_t t19 = (t18 <= ((uint64_t)8ULL));
            if (!t19) {
                goto gm_lb2;
            }
            uint64_t t20 = gm_l3;
            if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 15, 63);
            uint64_t t21 = (uint64_t)(t20 / ((uint64_t)16ULL));
            gm_tf5srh4mp4b3i t22;
            GM_ST(uint8_t, (uint8_t *)&t22 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t22 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t22 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t22), t21);
            ((uint8_t *)&t22)[8] = 1;
            gm_l4 = t22;
            goto gm_lb1;
        }
gm_lb2:;
        gm_tf5srh4mp4b3i t23;
        memset(&t23, 0, sizeof t23);
        gm_l4 = t23;
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t24 = gm_l4;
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
inline __attribute__((aligned(4))) uint32_t gm_f_reg_of_p4jsgjl(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_reg_of_p4jsgjl F;
    uint64_t gm_l0; /* j */
    GM_STACK_CHECK(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t gm_l1;
    uint64_t t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l7));
    uint8_t t4 = (t2 < t3);
    if (t4) {
        void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l0));
        uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l3));
        uint64_t t7 = gm_l0;
        uint64_t t8 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l9));
        if (t8 == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 311, 75);
        uint64_t t9 = (uint64_t)(t7 / t8);
        uint32_t t10 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t5, t6, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l1 = t10;
    } else {
        void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l0));
        uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l4));
        uint64_t t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l7));
        uint64_t x17 = t13;
        uint64_t r15 = (uint64_t)(x17 - t14); bool o16 = r15 > x17;
        if (o16) gm_trap("integer overflow in `-`", gm_srcpup0bch340j5, 311, 100);
        uint64_t t18 = r15;
        uint64_t t19 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_shuffle_simd_cok22be *)((&F.h)->up))->l9));
        if (t19 == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 311, 99);
        uint64_t t20 = (uint64_t)(t18 / t19);
        uint32_t t21 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t11, t12, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l1 = t21;
    }
    uint32_t t22 = gm_l1;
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
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_select_simd_k0r1eov(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_select_simd_k0r1eov F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* m */
    gm_tismvprs8r13f gm_l5; /* lanes */
    uint64_t gm_l6; /* n */
    gm_tgfvecdm744qn gm_l7; /* l */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* k */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    uint64_t gm_l15; /* s */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* v */
    GM_STACK_CHECK(&F, 1104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    F.l4 = a4;
    gm_tf5srh4mp4b3i gm_l20;
    gm_t71g51ji7lh3m gm_l21;
    {
        void * t20 = F.l0;
        void * t21 = GM_LD(void *, ((uint8_t *)t20));
        gm_t88rcucg1b7uk t22 = gm_l1;
        gm_f_lanes_of_g09btv8((void *)&gm_l5, (void *)NULL, cx, NULL, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t23 = F.l0;
    void * t24 = GM_LD(void *, ((uint8_t *)t23));
    gm_t88rcucg1b7uk t25 = gm_l1;
    gm_tf5srh4mp4b3i t26 = gm_f_parts_of_a7b164m((void *)NULL, cx, NULL, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l20 = t26;
    uint8_t t27 = (uint8_t)((((uint8_t *)&gm_l20))[8] != 0);
    if (t27) {
        uint64_t t28 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
        gm_l6 = t28;
    } else {
        gm_t46lmulm8gaj3 t29;
        memset(&t29, 0, sizeof t29);
        F.ret = t29;
        goto gm_fret;
    }
    {
        void * t30 = F.l0;
        void * t31 = GM_LD(void *, ((uint8_t *)t30));
        gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
        gm_f_lane_kind_1v1s1u3((void *)&gm_l21, (void *)NULL, cx, NULL, t31, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t33 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
    if (t33) {
        gm_tgfvecdm744qn t34 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l21));
        gm_l7 = t34;
    } else {
        gm_t46lmulm8gaj3 t35;
        memset(&t35, 0, sizeof t35);
        F.ret = t35;
        goto gm_fret;
    }
    {
        uint64_t t36 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        gm_tksdpd0j2e9hn t37;
        GM_ST(uint64_t, ((uint8_t *)&t37 + 0), ((uint64_t)2ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 8), ((uint64_t)4ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 16), ((uint64_t)8ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 24), ((uint64_t)16ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 32), ((uint64_t)32ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 40), ((uint64_t)64ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 48), ((uint64_t)128ULL));
        uint8_t t38 = 0;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 0, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 8, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 16, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 24, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 32, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 40, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 48, ((uint8_t *)&t36))) t38 = 1;
        uint8_t t39 = (uint8_t)(!t38);
        if (t39) {
            gm_t46lmulm8gaj3 t40;
            memset(&t40, 0, sizeof t40);
            F.ret = t40;
            goto gm_fret;
        }
    }
    {
        gm_trqfvmjtt4sij t41;
        gm_f_list_go2qg0b((void *)&t41, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t41;
    }
    uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    uint8_t t43 = (t42 >= ((uint64_t)16ULL));
    if (t43) {
        gm_l10 = ((uint64_t)0ULL);
        uint64_t t44 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 240, 36);
        uint64_t t45 = (uint64_t)(t44 / ((uint64_t)16ULL));
        gm_l9 = t45;
        {
            for (;;) {
                uint64_t t47 = gm_l10;
                uint64_t t48 = gm_l9;
                uint8_t t49 = (t47 < t48);
                if (!t49) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t50 = gm_l10;
                            gm_l11 = t50;
                            void * t51 = (void *)((uint8_t *)&F.l8);
                            void * t52 = F.l0;
                            uint32_t t53 = gm_l2;
                            uint64_t t54 = gm_l11;
                            uint32_t t55 = gm_f_part_h2lj4gp((void *)NULL, cx, NULL, t52, t53, t54);
                            if (gm_unw.kind) {
                                goto gm_ll46;
                            }
                            gm_b0_1 t56 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t51, t55);
                            if (gm_unw.kind) {
                                goto gm_ll46;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 240, 24);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t57 = gm_l10;
                uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
                gm_l10 = t58;
            }
        }
        goto gm_ls59;
gm_ll46:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls59:;
gm_lb1:;
    } else {
        void * t60 = (void *)((uint8_t *)&F.l8);
        void * t61 = F.l0;
        gm_t9qkh0rsooc8d t62 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t63 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        void * t64 = F.l0;
        uint64_t t65 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        gm_t9qkh0rsooc8d t66;
        GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)59ULL));
        gm_t9qkh0rsooc8d t67;
        GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)9ULL));
        gm_t9qkh0rsooc8d t68 = gm_f_unsigned_uadkmut(t65);
        uint32_t t69 = gm_l2;
        uint32_t t70 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t64, t68, t69, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tv02ib90236ti t71;
        GM_ST(uint8_t, (uint8_t *)&t71 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t71 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t71 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t71 + 0), t66);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t71 + 1), t67);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t71 + 2), t62);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t71 + 3), t63);
        GM_ST(uint8_t, ((uint8_t *)&t71 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t71 + 8), t70);
        GM_ST(uint32_t, ((uint8_t *)&t71 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t71 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t71 + 20), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t71 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t71 + 32), ((int64_t)0LL));
        uint32_t t72 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t61, &t71);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t73 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t60, t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l13 = ((uint64_t)0ULL);
    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    gm_l12 = t74;
    {
        for (;;) {
            uint64_t t76 = gm_l13;
            uint64_t t77 = gm_l12;
            uint8_t t78 = (t76 < t77);
            if (!t78) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t79 = gm_l13;
                        gm_l14 = t79;
                        void * t80 = GM_LD(void *, ((uint8_t *)&F.l8));
                        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
                        uint64_t t82 = gm_l14;
                        if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_srcpup0bch340j5, 241, 26);
                        void * t83 = F.l0;
                        void * t84 = F.l0;
                        uint32_t t85 = gm_f_vzero_rh25odi((void *)NULL, cx, NULL, t84);
                        if (gm_unw.kind) {
                            goto gm_ll75;
                        }
                        void * t86 = GM_LD(void *, ((uint8_t *)&F.l8));
                        uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
                        uint64_t t88 = gm_l14;
                        if ((uintptr_t)t88 >= (uintptr_t)(t87)) gm_trap_index((uintptr_t)t88, t87, gm_srcpup0bch340j5, 241, 58);
                        uint32_t t89 = GM_LD(uint32_t, (((uint8_t *)t86) + (uintptr_t)t88 * 4));
                        uint32_t t90 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t83, ((uint32_t)26360ULL), t85, t89);
                        if (gm_unw.kind) {
                            goto gm_ll75;
                        }
                        GM_ST(uint32_t, (((uint8_t *)t80) + (uintptr_t)t82 * 4), t90);
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 241, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t91 = gm_l13;
            uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
            gm_l13 = t92;
        }
    }
    goto gm_ls93;
gm_ll75:;
    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb6; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb8; }
    }
    goto gm_lad;
gm_ls93:;
gm_lb6:;
    gm_l15 = ((uint64_t)1ULL);
    {
        for (;;) {
            uint64_t t95 = gm_l15;
            uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t97 = (t95 < t96);
            if (!t97) {
                goto gm_lb11;
            }
            {
                {
                    gm_trqfvmjtt4sij t98;
                    gm_f_list_go2qg0b((void *)&t98, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_ll94;
                    }
                    F.l16 = t98;
                }
                gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                gm_l17 = t99;
                gm_l18 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t101 = gm_l18;
                        uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                        uint8_t t103 = (t101 < t102);
                        if (!t103) {
                            goto gm_lb14;
                        }
                        {
                            void * t104 = GM_LD(void *, ((uint8_t *)&gm_l17));
                            uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint64_t t106 = gm_l18;
                            {
                                {
                                    uint32_t t107 = GM_LD(uint32_t, (((uint8_t *)t104) + (uintptr_t)t106 * 4));
                                    gm_l19 = t107;
                                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                    uint64_t t109 = (uint64_t)t108;
                                    uint64_t t110 = gm_l6;
                                    uint8_t t111 = (t109 < t110);
                                    if (t111) {
                                        void * t112 = (void *)((uint8_t *)&F.l16);
                                        void * t113 = F.l0;
                                        uint64_t t114 = gm_l15;
                                        uint32_t t115 = gm_f_by_size_c3ckrn6(((uint32_t)26208ULL), t114);
                                        uint32_t t116 = gm_l19;
                                        uint32_t t117 = gm_l19;
                                        uint32_t t118 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t113, t115, t116, t117);
                                        if (gm_unw.kind) {
                                            goto gm_ll100;
                                        }
                                        gm_b0_1 t119 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t112, t118);
                                        if (gm_unw.kind) {
                                            goto gm_ll100;
                                        }
                                    }
                                    uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                    uint64_t t121 = (uint64_t)t120;
                                    uint64_t t122 = gm_l6;
                                    uint8_t t123 = (t121 < t122);
                                    if (t123) {
                                        void * t124 = (void *)((uint8_t *)&F.l16);
                                        void * t125 = F.l0;
                                        uint64_t t126 = gm_l15;
                                        uint32_t t127 = gm_f_by_size_c3ckrn6(((uint32_t)26216ULL), t126);
                                        uint32_t t128 = gm_l19;
                                        uint32_t t129 = gm_l19;
                                        uint32_t t130 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t125, t127, t128, t129);
                                        if (gm_unw.kind) {
                                            goto gm_ll100;
                                        }
                                        gm_b0_1 t131 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t124, t130);
                                        if (gm_unw.kind) {
                                            goto gm_ll100;
                                        }
                                    }
                                    goto gm_lb17;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 245, 9);
                            }
gm_lb17:;
                        }
gm_lb16:;
                        uint64_t t132 = gm_l18;
                        uint64_t t133 = (uint64_t)((uint64_t)t132 + (uint64_t)((uint64_t)1ULL));
                        gm_l18 = t133;
                    }
                }
                goto gm_ls134;
gm_ll100:;
                if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb14; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb16; }
                }
                goto gm_ll94;
gm_ls134:;
gm_lb14:;
                {
                    memmove(((uint8_t *)&F.l8), ((uint8_t *)&F.l16), 40);
                }
                uint64_t t135 = gm_l15;
                uint64_t r136; bool o137 = __builtin_mul_overflow(t135, ((uint64_t)2ULL), &r136);
                if (o137) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 250, 13);
                uint64_t t138 = r136;
                gm_l15 = t138;
            }
gm_lb13:;
        }
    }
    goto gm_ls139;
gm_ll94:;
    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb11; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb13; }
    }
    goto gm_lad;
gm_ls139:;
gm_lb11:;
    void * t140 = F.l0;
    gm_t88rcucg1b7uk t141 = gm_l1;
    uint64_t t142 = gm_l6;
    gm_closure t143 = ((gm_closure){(void *)gm_f_fn_530nk6r, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t144 = gm_f_make_parts_of_q6qd71g((void *)NULL, cx, NULL, t140, t141, t142, t143);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t145;
    GM_ST(uint8_t, (uint8_t *)&t145 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t145 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t145), t144);
    ((uint8_t *)&t145)[8] = 1;
    F.ret = t145;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_select_simd_k0r1eov_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_select_simd_k0r1eov F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* m */
    gm_tismvprs8r13f gm_l5; /* lanes */
    uint64_t gm_l6; /* n */
    gm_tgfvecdm744qn gm_l7; /* l */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* k */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    uint64_t gm_l15; /* s */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* v */
    GM_STACK_CHECK(&F, 1104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    F.l4 = a4;
    gm_tf5srh4mp4b3i gm_l20;
    gm_t71g51ji7lh3m gm_l21;
    {
        void * t20 = F.l0;
        void * t21 = GM_LD(void *, ((uint8_t *)t20));
        gm_t88rcucg1b7uk t22 = gm_l1;
        gm_f_lanes_of_g09btv8_s8bq5vr((void *)&gm_l5, (void *)NULL, cx, NULL, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t23 = F.l0;
    void * t24 = GM_LD(void *, ((uint8_t *)t23));
    gm_t88rcucg1b7uk t25 = gm_l1;
    gm_tf5srh4mp4b3i t26 = gm_f_parts_of_a7b164m_s8bq5vr((void *)NULL, cx, NULL, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l20 = t26;
    uint8_t t27 = (uint8_t)((((uint8_t *)&gm_l20))[8] != 0);
    if (t27) {
        uint64_t t28 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
        gm_l6 = t28;
    } else {
        gm_t46lmulm8gaj3 t29;
        memset(&t29, 0, sizeof t29);
        F.ret = t29;
        goto gm_fret;
    }
    {
        void * t30 = F.l0;
        void * t31 = GM_LD(void *, ((uint8_t *)t30));
        gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
        gm_f_lane_kind_1v1s1u3_s8bq5vr((void *)&gm_l21, (void *)NULL, cx, NULL, t31, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t33 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
    if (t33) {
        gm_tgfvecdm744qn t34 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l21));
        gm_l7 = t34;
    } else {
        gm_t46lmulm8gaj3 t35;
        memset(&t35, 0, sizeof t35);
        F.ret = t35;
        goto gm_fret;
    }
    {
        uint64_t t36 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        gm_tksdpd0j2e9hn t37;
        GM_ST(uint64_t, ((uint8_t *)&t37 + 0), ((uint64_t)2ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 8), ((uint64_t)4ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 16), ((uint64_t)8ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 24), ((uint64_t)16ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 32), ((uint64_t)32ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 40), ((uint64_t)64ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 48), ((uint64_t)128ULL));
        uint8_t t38 = 0;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 0, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 8, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 16, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 24, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 32, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 40, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 48, ((uint8_t *)&t36))) t38 = 1;
        uint8_t t39 = (uint8_t)(!t38);
        if (t39) {
            gm_t46lmulm8gaj3 t40;
            memset(&t40, 0, sizeof t40);
            F.ret = t40;
            goto gm_fret;
        }
    }
    {
        gm_trqfvmjtt4sij t41;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t41, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t41;
    }
    uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    uint8_t t43 = (t42 >= ((uint64_t)16ULL));
    if (t43) {
        gm_l10 = ((uint64_t)0ULL);
        uint64_t t44 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 240, 36);
        uint64_t t45 = (uint64_t)(t44 / ((uint64_t)16ULL));
        gm_l9 = t45;
        {
            for (;;) {
                uint64_t t47 = gm_l10;
                uint64_t t48 = gm_l9;
                uint8_t t49 = (t47 < t48);
                if (!t49) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t50 = gm_l10;
                            gm_l11 = t50;
                            void * t51 = (void *)((uint8_t *)&F.l8);
                            void * t52 = F.l0;
                            uint32_t t53 = gm_l2;
                            uint64_t t54 = gm_l11;
                            uint32_t t55 = gm_f_part_h2lj4gp_s8bq5vr((void *)NULL, cx, NULL, t52, t53, t54);
                            if (gm_unw.kind) {
                                goto gm_ll46;
                            }
                            gm_b0_1 t56 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t51, t55);
                            if (gm_unw.kind) {
                                goto gm_ll46;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 240, 24);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t57 = gm_l10;
                uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
                gm_l10 = t58;
            }
        }
        goto gm_ls59;
gm_ll46:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls59:;
gm_lb1:;
    } else {
        void * t60 = (void *)((uint8_t *)&F.l8);
        void * t61 = F.l0;
        gm_t9qkh0rsooc8d t62 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t63 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        void * t64 = F.l0;
        uint64_t t65 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        gm_t9qkh0rsooc8d t66;
        GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)59ULL));
        gm_t9qkh0rsooc8d t67;
        GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)9ULL));
        gm_t9qkh0rsooc8d t68 = gm_f_unsigned_uadkmut(t65);
        uint32_t t69 = gm_l2;
        uint32_t t70 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t64, t68, t69, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tv02ib90236ti t71;
        GM_ST(uint8_t, (uint8_t *)&t71 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t71 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t71 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t71 + 0), t66);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t71 + 1), t67);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t71 + 2), t62);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t71 + 3), t63);
        GM_ST(uint8_t, ((uint8_t *)&t71 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t71 + 8), t70);
        GM_ST(uint32_t, ((uint8_t *)&t71 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t71 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t71 + 20), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t71 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t71 + 32), ((int64_t)0LL));
        uint32_t t72 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t61, &t71);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t73 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t60, t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l13 = ((uint64_t)0ULL);
    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    gm_l12 = t74;
    {
        for (;;) {
            uint64_t t76 = gm_l13;
            uint64_t t77 = gm_l12;
            uint8_t t78 = (t76 < t77);
            if (!t78) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t79 = gm_l13;
                        gm_l14 = t79;
                        void * t80 = GM_LD(void *, ((uint8_t *)&F.l8));
                        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
                        uint64_t t82 = gm_l14;
                        if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_srcpup0bch340j5, 241, 26);
                        void * t83 = F.l0;
                        void * t84 = F.l0;
                        uint32_t t85 = gm_f_vzero_rh25odi_s8bq5vr((void *)NULL, cx, NULL, t84);
                        if (gm_unw.kind) {
                            goto gm_ll75;
                        }
                        void * t86 = GM_LD(void *, ((uint8_t *)&F.l8));
                        uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
                        uint64_t t88 = gm_l14;
                        if ((uintptr_t)t88 >= (uintptr_t)(t87)) gm_trap_index((uintptr_t)t88, t87, gm_srcpup0bch340j5, 241, 58);
                        uint32_t t89 = GM_LD(uint32_t, (((uint8_t *)t86) + (uintptr_t)t88 * 4));
                        uint32_t t90 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t83, ((uint32_t)26360ULL), t85, t89);
                        if (gm_unw.kind) {
                            goto gm_ll75;
                        }
                        GM_ST(uint32_t, (((uint8_t *)t80) + (uintptr_t)t82 * 4), t90);
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 241, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t91 = gm_l13;
            uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
            gm_l13 = t92;
        }
    }
    goto gm_ls93;
gm_ll75:;
    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb6; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb8; }
    }
    goto gm_lad;
gm_ls93:;
gm_lb6:;
    gm_l15 = ((uint64_t)1ULL);
    {
        for (;;) {
            uint64_t t95 = gm_l15;
            uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t97 = (t95 < t96);
            if (!t97) {
                goto gm_lb11;
            }
            {
                {
                    gm_trqfvmjtt4sij t98;
                    gm_f_list_go2qg0b_s8bq5vr((void *)&t98, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_ll94;
                    }
                    F.l16 = t98;
                }
                gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                gm_l17 = t99;
                gm_l18 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t101 = gm_l18;
                        uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                        uint8_t t103 = (t101 < t102);
                        if (!t103) {
                            goto gm_lb14;
                        }
                        {
                            void * t104 = GM_LD(void *, ((uint8_t *)&gm_l17));
                            uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint64_t t106 = gm_l18;
                            {
                                {
                                    uint32_t t107 = GM_LD(uint32_t, (((uint8_t *)t104) + (uintptr_t)t106 * 4));
                                    gm_l19 = t107;
                                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                    uint64_t t109 = (uint64_t)t108;
                                    uint64_t t110 = gm_l6;
                                    uint8_t t111 = (t109 < t110);
                                    if (t111) {
                                        void * t112 = (void *)((uint8_t *)&F.l16);
                                        void * t113 = F.l0;
                                        uint64_t t114 = gm_l15;
                                        uint32_t t115 = gm_f_by_size_c3ckrn6(((uint32_t)26208ULL), t114);
                                        uint32_t t116 = gm_l19;
                                        uint32_t t117 = gm_l19;
                                        uint32_t t118 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t113, t115, t116, t117);
                                        if (gm_unw.kind) {
                                            goto gm_ll100;
                                        }
                                        gm_b0_1 t119 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t112, t118);
                                        if (gm_unw.kind) {
                                            goto gm_ll100;
                                        }
                                    }
                                    uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                    uint64_t t121 = (uint64_t)t120;
                                    uint64_t t122 = gm_l6;
                                    uint8_t t123 = (t121 < t122);
                                    if (t123) {
                                        void * t124 = (void *)((uint8_t *)&F.l16);
                                        void * t125 = F.l0;
                                        uint64_t t126 = gm_l15;
                                        uint32_t t127 = gm_f_by_size_c3ckrn6(((uint32_t)26216ULL), t126);
                                        uint32_t t128 = gm_l19;
                                        uint32_t t129 = gm_l19;
                                        uint32_t t130 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t125, t127, t128, t129);
                                        if (gm_unw.kind) {
                                            goto gm_ll100;
                                        }
                                        gm_b0_1 t131 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t124, t130);
                                        if (gm_unw.kind) {
                                            goto gm_ll100;
                                        }
                                    }
                                    goto gm_lb17;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 245, 9);
                            }
gm_lb17:;
                        }
gm_lb16:;
                        uint64_t t132 = gm_l18;
                        uint64_t t133 = (uint64_t)((uint64_t)t132 + (uint64_t)((uint64_t)1ULL));
                        gm_l18 = t133;
                    }
                }
                goto gm_ls134;
gm_ll100:;
                if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb14; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb16; }
                }
                goto gm_ll94;
gm_ls134:;
gm_lb14:;
                {
                    memmove(((uint8_t *)&F.l8), ((uint8_t *)&F.l16), 40);
                }
                uint64_t t135 = gm_l15;
                uint64_t r136; bool o137 = __builtin_mul_overflow(t135, ((uint64_t)2ULL), &r136);
                if (o137) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 250, 13);
                uint64_t t138 = r136;
                gm_l15 = t138;
            }
gm_lb13:;
        }
    }
    goto gm_ls139;
gm_ll94:;
    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb11; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb13; }
    }
    goto gm_lad;
gm_ls139:;
gm_lb11:;
    void * t140 = F.l0;
    gm_t88rcucg1b7uk t141 = gm_l1;
    uint64_t t142 = gm_l6;
    gm_closure t143 = ((gm_closure){(void *)gm_f_fn_530nk6r, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t144 = gm_f_make_parts_of_q6qd71g_s8bq5vr((void *)NULL, cx, NULL, t140, t141, t142, t143);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t145;
    GM_ST(uint8_t, (uint8_t *)&t145 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t145 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t145), t144);
    ((uint8_t *)&t145)[8] = 1;
    F.ret = t145;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_select_simd_k0r1eov_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_select_simd_k0r1eov F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* m */
    gm_tismvprs8r13f gm_l5; /* lanes */
    uint64_t gm_l6; /* n */
    gm_tgfvecdm744qn gm_l7; /* l */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* k */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    uint64_t gm_l15; /* s */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* v */
    GM_STACK_CHECK(&F, 1104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    F.l4 = a4;
    gm_tf5srh4mp4b3i gm_l20;
    gm_t71g51ji7lh3m gm_l21;
    {
        void * t20 = F.l0;
        void * t21 = GM_LD(void *, ((uint8_t *)t20));
        gm_t88rcucg1b7uk t22 = gm_l1;
        gm_f_lanes_of_g09btv8_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t23 = F.l0;
    void * t24 = GM_LD(void *, ((uint8_t *)t23));
    gm_t88rcucg1b7uk t25 = gm_l1;
    gm_tf5srh4mp4b3i t26 = gm_f_parts_of_a7b164m_sso7d0d((void *)NULL, cx, NULL, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l20 = t26;
    uint8_t t27 = (uint8_t)((((uint8_t *)&gm_l20))[8] != 0);
    if (t27) {
        uint64_t t28 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
        gm_l6 = t28;
    } else {
        gm_t46lmulm8gaj3 t29;
        memset(&t29, 0, sizeof t29);
        F.ret = t29;
        goto gm_fret;
    }
    {
        void * t30 = F.l0;
        void * t31 = GM_LD(void *, ((uint8_t *)t30));
        gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
        gm_f_lane_kind_1v1s1u3_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t31, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t33 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
    if (t33) {
        gm_tgfvecdm744qn t34 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l21));
        gm_l7 = t34;
    } else {
        gm_t46lmulm8gaj3 t35;
        memset(&t35, 0, sizeof t35);
        F.ret = t35;
        goto gm_fret;
    }
    {
        uint64_t t36 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        gm_tksdpd0j2e9hn t37;
        GM_ST(uint64_t, ((uint8_t *)&t37 + 0), ((uint64_t)2ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 8), ((uint64_t)4ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 16), ((uint64_t)8ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 24), ((uint64_t)16ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 32), ((uint64_t)32ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 40), ((uint64_t)64ULL));
        GM_ST(uint64_t, ((uint8_t *)&t37 + 48), ((uint64_t)128ULL));
        uint8_t t38 = 0;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 0, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 8, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 16, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 24, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 32, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 40, ((uint8_t *)&t36))) t38 = 1;
        if (gm_eqb2nno7n67r(((uint8_t *)&t37) + 48, ((uint8_t *)&t36))) t38 = 1;
        uint8_t t39 = (uint8_t)(!t38);
        if (t39) {
            gm_t46lmulm8gaj3 t40;
            memset(&t40, 0, sizeof t40);
            F.ret = t40;
            goto gm_fret;
        }
    }
    {
        gm_trqfvmjtt4sij t41;
        gm_f_list_go2qg0b_sso7d0d((void *)&t41, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t41;
    }
    uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    uint8_t t43 = (t42 >= ((uint64_t)16ULL));
    if (t43) {
        gm_l10 = ((uint64_t)0ULL);
        uint64_t t44 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 240, 36);
        uint64_t t45 = (uint64_t)(t44 / ((uint64_t)16ULL));
        gm_l9 = t45;
        {
            for (;;) {
                uint64_t t47 = gm_l10;
                uint64_t t48 = gm_l9;
                uint8_t t49 = (t47 < t48);
                if (!t49) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t50 = gm_l10;
                            gm_l11 = t50;
                            void * t51 = (void *)((uint8_t *)&F.l8);
                            void * t52 = F.l0;
                            uint32_t t53 = gm_l2;
                            uint64_t t54 = gm_l11;
                            uint32_t t55 = gm_f_part_h2lj4gp_sso7d0d((void *)NULL, cx, NULL, t52, t53, t54);
                            if (gm_unw.kind) {
                                goto gm_ll46;
                            }
                            gm_b0_1 t56 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t51, t55);
                            if (gm_unw.kind) {
                                goto gm_ll46;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 240, 24);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t57 = gm_l10;
                uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
                gm_l10 = t58;
            }
        }
        goto gm_ls59;
gm_ll46:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls59:;
gm_lb1:;
    } else {
        void * t60 = (void *)((uint8_t *)&F.l8);
        void * t61 = F.l0;
        gm_t9qkh0rsooc8d t62 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t63 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        void * t64 = F.l0;
        uint64_t t65 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        gm_t9qkh0rsooc8d t66;
        GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)59ULL));
        gm_t9qkh0rsooc8d t67;
        GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)9ULL));
        gm_t9qkh0rsooc8d t68 = gm_f_unsigned_uadkmut(t65);
        uint32_t t69 = gm_l2;
        uint32_t t70 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t64, t68, t69, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tv02ib90236ti t71;
        GM_ST(uint8_t, (uint8_t *)&t71 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t71 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t71 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t71 + 0), t66);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t71 + 1), t67);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t71 + 2), t62);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t71 + 3), t63);
        GM_ST(uint8_t, ((uint8_t *)&t71 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t71 + 8), t70);
        GM_ST(uint32_t, ((uint8_t *)&t71 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t71 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t71 + 20), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t71 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t71 + 32), ((int64_t)0LL));
        uint32_t t72 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t61, &t71);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t73 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t60, t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l13 = ((uint64_t)0ULL);
    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    gm_l12 = t74;
    {
        for (;;) {
            uint64_t t76 = gm_l13;
            uint64_t t77 = gm_l12;
            uint8_t t78 = (t76 < t77);
            if (!t78) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t79 = gm_l13;
                        gm_l14 = t79;
                        void * t80 = GM_LD(void *, ((uint8_t *)&F.l8));
                        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
                        uint64_t t82 = gm_l14;
                        if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_srcpup0bch340j5, 241, 26);
                        void * t83 = F.l0;
                        void * t84 = F.l0;
                        uint32_t t85 = gm_f_vzero_rh25odi_sso7d0d((void *)NULL, cx, NULL, t84);
                        if (gm_unw.kind) {
                            goto gm_ll75;
                        }
                        void * t86 = GM_LD(void *, ((uint8_t *)&F.l8));
                        uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
                        uint64_t t88 = gm_l14;
                        if ((uintptr_t)t88 >= (uintptr_t)(t87)) gm_trap_index((uintptr_t)t88, t87, gm_srcpup0bch340j5, 241, 58);
                        uint32_t t89 = GM_LD(uint32_t, (((uint8_t *)t86) + (uintptr_t)t88 * 4));
                        uint32_t t90 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t83, ((uint32_t)26360ULL), t85, t89);
                        if (gm_unw.kind) {
                            goto gm_ll75;
                        }
                        GM_ST(uint32_t, (((uint8_t *)t80) + (uintptr_t)t82 * 4), t90);
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 241, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t91 = gm_l13;
            uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
            gm_l13 = t92;
        }
    }
    goto gm_ls93;
gm_ll75:;
    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb6; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb8; }
    }
    goto gm_lad;
gm_ls93:;
gm_lb6:;
    gm_l15 = ((uint64_t)1ULL);
    {
        for (;;) {
            uint64_t t95 = gm_l15;
            uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t97 = (t95 < t96);
            if (!t97) {
                goto gm_lb11;
            }
            {
                {
                    gm_trqfvmjtt4sij t98;
                    gm_f_list_go2qg0b_sso7d0d((void *)&t98, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_ll94;
                    }
                    F.l16 = t98;
                }
                gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                gm_l17 = t99;
                gm_l18 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t101 = gm_l18;
                        uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                        uint8_t t103 = (t101 < t102);
                        if (!t103) {
                            goto gm_lb14;
                        }
                        {
                            void * t104 = GM_LD(void *, ((uint8_t *)&gm_l17));
                            uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint64_t t106 = gm_l18;
                            {
                                {
                                    uint32_t t107 = GM_LD(uint32_t, (((uint8_t *)t104) + (uintptr_t)t106 * 4));
                                    gm_l19 = t107;
                                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                    uint64_t t109 = (uint64_t)t108;
                                    uint64_t t110 = gm_l6;
                                    uint8_t t111 = (t109 < t110);
                                    if (t111) {
                                        void * t112 = (void *)((uint8_t *)&F.l16);
                                        void * t113 = F.l0;
                                        uint64_t t114 = gm_l15;
                                        uint32_t t115 = gm_f_by_size_c3ckrn6(((uint32_t)26208ULL), t114);
                                        uint32_t t116 = gm_l19;
                                        uint32_t t117 = gm_l19;
                                        uint32_t t118 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t113, t115, t116, t117);
                                        if (gm_unw.kind) {
                                            goto gm_ll100;
                                        }
                                        gm_b0_1 t119 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t112, t118);
                                        if (gm_unw.kind) {
                                            goto gm_ll100;
                                        }
                                    }
                                    uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                    uint64_t t121 = (uint64_t)t120;
                                    uint64_t t122 = gm_l6;
                                    uint8_t t123 = (t121 < t122);
                                    if (t123) {
                                        void * t124 = (void *)((uint8_t *)&F.l16);
                                        void * t125 = F.l0;
                                        uint64_t t126 = gm_l15;
                                        uint32_t t127 = gm_f_by_size_c3ckrn6(((uint32_t)26216ULL), t126);
                                        uint32_t t128 = gm_l19;
                                        uint32_t t129 = gm_l19;
                                        uint32_t t130 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t125, t127, t128, t129);
                                        if (gm_unw.kind) {
                                            goto gm_ll100;
                                        }
                                        gm_b0_1 t131 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t124, t130);
                                        if (gm_unw.kind) {
                                            goto gm_ll100;
                                        }
                                    }
                                    goto gm_lb17;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 245, 9);
                            }
gm_lb17:;
                        }
gm_lb16:;
                        uint64_t t132 = gm_l18;
                        uint64_t t133 = (uint64_t)((uint64_t)t132 + (uint64_t)((uint64_t)1ULL));
                        gm_l18 = t133;
                    }
                }
                goto gm_ls134;
gm_ll100:;
                if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb14; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb16; }
                }
                goto gm_ll94;
gm_ls134:;
gm_lb14:;
                {
                    memmove(((uint8_t *)&F.l8), ((uint8_t *)&F.l16), 40);
                }
                uint64_t t135 = gm_l15;
                uint64_t r136; bool o137 = __builtin_mul_overflow(t135, ((uint64_t)2ULL), &r136);
                if (o137) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 250, 13);
                uint64_t t138 = r136;
                gm_l15 = t138;
            }
gm_lb13:;
        }
    }
    goto gm_ls139;
gm_ll94:;
    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb11; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb13; }
    }
    goto gm_lad;
gm_ls139:;
gm_lb11:;
    void * t140 = F.l0;
    gm_t88rcucg1b7uk t141 = gm_l1;
    uint64_t t142 = gm_l6;
    gm_closure t143 = ((gm_closure){(void *)gm_f_fn_530nk6r, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t144 = gm_f_make_parts_of_q6qd71g_sso7d0d((void *)NULL, cx, NULL, t140, t141, t142, t143);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t145;
    GM_ST(uint8_t, (uint8_t *)&t145 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t145 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t145), t144);
    ((uint8_t *)&t145)[8] = 1;
    F.ret = t145;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shift_simd_vv0btg0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_shift_simd_vv0btg0 F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* left */
    uint32_t gm_l4; /* by */
    uint64_t gm_l5; /* n */
    gm_tgfvecdm744qn gm_l6; /* l */
    uint32_t gm_l7; /* base */
    GM_STACK_CHECK(&F, 444u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_tf5srh4mp4b3i gm_l10;
    gm_tismvprs8r13f gm_l11;
    gm_t71g51ji7lh3m gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint32_t gm_l16;
    void * t2 = F.l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tf5srh4mp4b3i t5 = gm_f_parts_of_a7b164m((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t5;
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
        gm_l5 = t7;
    } else {
        gm_t46lmulm8gaj3 t8;
        memset(&t8, 0, sizeof t8);
        F.ret = t8;
        goto gm_fret;
    }
    {
        void * t9 = F.l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        void * t11 = F.l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        gm_t88rcucg1b7uk t13 = gm_l1;
        gm_f_lanes_of_g09btv8((void *)&gm_l11, (void *)NULL, cx, NULL, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l11) + 8));
        gm_f_lane_kind_1v1s1u3((void *)&gm_l12, (void *)NULL, cx, NULL, t10, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
    if (t15) {
        gm_tgfvecdm744qn t16 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l12));
        gm_l6 = t16;
    } else {
        gm_t46lmulm8gaj3 t17;
        memset(&t17, 0, sizeof t17);
        F.ret = t17;
        goto gm_fret;
    }
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint8_t t19 = ((t18 == ((uint64_t)1ULL)));
    if (t19) {
        gm_l13 = ((uint8_t)1);
    } else {
        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint8_t t21 = ((t20 == ((uint64_t)8ULL)));
        if (t21) {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 1));
            gm_l15 = t22;
        } else {
            gm_l15 = ((uint8_t)0);
        }
        uint8_t t23 = gm_l15;
        if (t23) {
            uint8_t t24 = gm_l2;
            uint8_t t25 = (uint8_t)!t24;
            gm_l14 = t25;
        } else {
            gm_l14 = ((uint8_t)0);
        }
        uint8_t t26 = gm_l14;
        gm_l13 = t26;
    }
    uint8_t t27 = gm_l13;
    if (t27) {
        gm_t46lmulm8gaj3 t28;
        memset(&t28, 0, sizeof t28);
        F.ret = t28;
        goto gm_fret;
    }
    uint8_t t29 = gm_l2;
    if (t29) {
        gm_l7 = ((uint32_t)26353ULL);
    } else {
        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 1));
        if (t30) {
            gm_l16 = ((uint32_t)26337ULL);
        } else {
            gm_l16 = ((uint32_t)26321ULL);
        }
        uint32_t t31 = gm_l16;
        gm_l7 = t31;
    }
    uint32_t t32 = gm_l7;
    uint32_t x35 = t32;
    uint32_t r33 = (uint32_t)(x35 - ((uint32_t)1ULL)); bool o34 = r33 > x35;
    if (o34) gm_trap("integer overflow in `-`", gm_srcpup0bch340j5, 123, 21);
    uint32_t t36 = r33;
    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint32_t t38 = gm_f_by_size_c3ckrn6(t36, t37);
    F.l8 = t38;
    {
        void * t39 = F.l0;
        gm_t9qkh0rsooc8d t40 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t41 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t42 = gm_l4;
        gm_t9qkh0rsooc8d t43;
        GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)59ULL));
        gm_t9qkh0rsooc8d t44;
        GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)9ULL));
        gm_tv02ib90236ti t45;
        GM_ST(uint8_t, (uint8_t *)&t45 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t45 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t45 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 0), t43);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 1), t44);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 2), t40);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 3), t41);
        GM_ST(uint8_t, ((uint8_t *)&t45 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t45 + 8), t42);
        GM_ST(uint32_t, ((uint8_t *)&t45 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t45 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t45 + 20), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t45 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t45 + 32), ((int64_t)0LL));
        uint32_t t46 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t39, &t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t46;
    }
    void * t47 = F.l0;
    gm_t88rcucg1b7uk t48 = gm_l1;
    uint64_t t49 = gm_l5;
    gm_closure t50 = ((gm_closure){(void *)gm_f_fn_18ntaic, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t51 = gm_f_make_parts_of_q6qd71g((void *)NULL, cx, NULL, t47, t48, t49, t50);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t52;
    GM_ST(uint8_t, (uint8_t *)&t52 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t52 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t52), t51);
    ((uint8_t *)&t52)[8] = 1;
    F.ret = t52;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shift_simd_vv0btg0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_shift_simd_vv0btg0 F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* left */
    uint32_t gm_l4; /* by */
    uint64_t gm_l5; /* n */
    gm_tgfvecdm744qn gm_l6; /* l */
    uint32_t gm_l7; /* base */
    GM_STACK_CHECK(&F, 444u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_tf5srh4mp4b3i gm_l10;
    gm_tismvprs8r13f gm_l11;
    gm_t71g51ji7lh3m gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint32_t gm_l16;
    void * t2 = F.l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tf5srh4mp4b3i t5 = gm_f_parts_of_a7b164m_s8bq5vr((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t5;
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
        gm_l5 = t7;
    } else {
        gm_t46lmulm8gaj3 t8;
        memset(&t8, 0, sizeof t8);
        F.ret = t8;
        goto gm_fret;
    }
    {
        void * t9 = F.l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        void * t11 = F.l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        gm_t88rcucg1b7uk t13 = gm_l1;
        gm_f_lanes_of_g09btv8_s8bq5vr((void *)&gm_l11, (void *)NULL, cx, NULL, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l11) + 8));
        gm_f_lane_kind_1v1s1u3_s8bq5vr((void *)&gm_l12, (void *)NULL, cx, NULL, t10, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
    if (t15) {
        gm_tgfvecdm744qn t16 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l12));
        gm_l6 = t16;
    } else {
        gm_t46lmulm8gaj3 t17;
        memset(&t17, 0, sizeof t17);
        F.ret = t17;
        goto gm_fret;
    }
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint8_t t19 = ((t18 == ((uint64_t)1ULL)));
    if (t19) {
        gm_l13 = ((uint8_t)1);
    } else {
        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint8_t t21 = ((t20 == ((uint64_t)8ULL)));
        if (t21) {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 1));
            gm_l15 = t22;
        } else {
            gm_l15 = ((uint8_t)0);
        }
        uint8_t t23 = gm_l15;
        if (t23) {
            uint8_t t24 = gm_l2;
            uint8_t t25 = (uint8_t)!t24;
            gm_l14 = t25;
        } else {
            gm_l14 = ((uint8_t)0);
        }
        uint8_t t26 = gm_l14;
        gm_l13 = t26;
    }
    uint8_t t27 = gm_l13;
    if (t27) {
        gm_t46lmulm8gaj3 t28;
        memset(&t28, 0, sizeof t28);
        F.ret = t28;
        goto gm_fret;
    }
    uint8_t t29 = gm_l2;
    if (t29) {
        gm_l7 = ((uint32_t)26353ULL);
    } else {
        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 1));
        if (t30) {
            gm_l16 = ((uint32_t)26337ULL);
        } else {
            gm_l16 = ((uint32_t)26321ULL);
        }
        uint32_t t31 = gm_l16;
        gm_l7 = t31;
    }
    uint32_t t32 = gm_l7;
    uint32_t x35 = t32;
    uint32_t r33 = (uint32_t)(x35 - ((uint32_t)1ULL)); bool o34 = r33 > x35;
    if (o34) gm_trap("integer overflow in `-`", gm_srcpup0bch340j5, 123, 21);
    uint32_t t36 = r33;
    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint32_t t38 = gm_f_by_size_c3ckrn6(t36, t37);
    F.l8 = t38;
    {
        void * t39 = F.l0;
        gm_t9qkh0rsooc8d t40 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t41 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t42 = gm_l4;
        gm_t9qkh0rsooc8d t43;
        GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)59ULL));
        gm_t9qkh0rsooc8d t44;
        GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)9ULL));
        gm_tv02ib90236ti t45;
        GM_ST(uint8_t, (uint8_t *)&t45 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t45 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t45 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 0), t43);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 1), t44);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 2), t40);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 3), t41);
        GM_ST(uint8_t, ((uint8_t *)&t45 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t45 + 8), t42);
        GM_ST(uint32_t, ((uint8_t *)&t45 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t45 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t45 + 20), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t45 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t45 + 32), ((int64_t)0LL));
        uint32_t t46 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t39, &t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t46;
    }
    void * t47 = F.l0;
    gm_t88rcucg1b7uk t48 = gm_l1;
    uint64_t t49 = gm_l5;
    gm_closure t50 = ((gm_closure){(void *)gm_f_fn_18ntaic, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t51 = gm_f_make_parts_of_q6qd71g_s8bq5vr((void *)NULL, cx, NULL, t47, t48, t49, t50);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t52;
    GM_ST(uint8_t, (uint8_t *)&t52 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t52 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t52), t51);
    ((uint8_t *)&t52)[8] = 1;
    F.ret = t52;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shift_simd_vv0btg0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_shift_simd_vv0btg0 F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* left */
    uint32_t gm_l4; /* by */
    uint64_t gm_l5; /* n */
    gm_tgfvecdm744qn gm_l6; /* l */
    uint32_t gm_l7; /* base */
    GM_STACK_CHECK(&F, 444u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    gm_tf5srh4mp4b3i gm_l10;
    gm_tismvprs8r13f gm_l11;
    gm_t71g51ji7lh3m gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint32_t gm_l16;
    void * t2 = F.l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tf5srh4mp4b3i t5 = gm_f_parts_of_a7b164m_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t5;
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
        gm_l5 = t7;
    } else {
        gm_t46lmulm8gaj3 t8;
        memset(&t8, 0, sizeof t8);
        F.ret = t8;
        goto gm_fret;
    }
    {
        void * t9 = F.l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        void * t11 = F.l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        gm_t88rcucg1b7uk t13 = gm_l1;
        gm_f_lanes_of_g09btv8_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l11) + 8));
        gm_f_lane_kind_1v1s1u3_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t10, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
    if (t15) {
        gm_tgfvecdm744qn t16 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l12));
        gm_l6 = t16;
    } else {
        gm_t46lmulm8gaj3 t17;
        memset(&t17, 0, sizeof t17);
        F.ret = t17;
        goto gm_fret;
    }
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint8_t t19 = ((t18 == ((uint64_t)1ULL)));
    if (t19) {
        gm_l13 = ((uint8_t)1);
    } else {
        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint8_t t21 = ((t20 == ((uint64_t)8ULL)));
        if (t21) {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 1));
            gm_l15 = t22;
        } else {
            gm_l15 = ((uint8_t)0);
        }
        uint8_t t23 = gm_l15;
        if (t23) {
            uint8_t t24 = gm_l2;
            uint8_t t25 = (uint8_t)!t24;
            gm_l14 = t25;
        } else {
            gm_l14 = ((uint8_t)0);
        }
        uint8_t t26 = gm_l14;
        gm_l13 = t26;
    }
    uint8_t t27 = gm_l13;
    if (t27) {
        gm_t46lmulm8gaj3 t28;
        memset(&t28, 0, sizeof t28);
        F.ret = t28;
        goto gm_fret;
    }
    uint8_t t29 = gm_l2;
    if (t29) {
        gm_l7 = ((uint32_t)26353ULL);
    } else {
        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 1));
        if (t30) {
            gm_l16 = ((uint32_t)26337ULL);
        } else {
            gm_l16 = ((uint32_t)26321ULL);
        }
        uint32_t t31 = gm_l16;
        gm_l7 = t31;
    }
    uint32_t t32 = gm_l7;
    uint32_t x35 = t32;
    uint32_t r33 = (uint32_t)(x35 - ((uint32_t)1ULL)); bool o34 = r33 > x35;
    if (o34) gm_trap("integer overflow in `-`", gm_srcpup0bch340j5, 123, 21);
    uint32_t t36 = r33;
    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint32_t t38 = gm_f_by_size_c3ckrn6(t36, t37);
    F.l8 = t38;
    {
        void * t39 = F.l0;
        gm_t9qkh0rsooc8d t40 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t41 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t42 = gm_l4;
        gm_t9qkh0rsooc8d t43;
        GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)59ULL));
        gm_t9qkh0rsooc8d t44;
        GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)9ULL));
        gm_tv02ib90236ti t45;
        GM_ST(uint8_t, (uint8_t *)&t45 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t45 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t45 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 0), t43);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 1), t44);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 2), t40);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 3), t41);
        GM_ST(uint8_t, ((uint8_t *)&t45 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t45 + 8), t42);
        GM_ST(uint32_t, ((uint8_t *)&t45 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t45 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t45 + 20), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t45 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t45 + 32), ((int64_t)0LL));
        uint32_t t46 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t39, &t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t46;
    }
    void * t47 = F.l0;
    gm_t88rcucg1b7uk t48 = gm_l1;
    uint64_t t49 = gm_l5;
    gm_closure t50 = ((gm_closure){(void *)gm_f_fn_18ntaic, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t51 = gm_f_make_parts_of_q6qd71g_sso7d0d((void *)NULL, cx, NULL, t47, t48, t49, t50);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t52;
    GM_ST(uint8_t, (uint8_t *)&t52 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t52 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t52), t51);
    ((uint8_t *)&t52)[8] = 1;
    F.ret = t52;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shuffle_simd_cok22be(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint32_t a3, uint32_t a4, gm_b16_8 a5) {
    struct gm_fr_shuffle_simd_cok22be F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    uint64_t gm_l6; /* n */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    GM_STACK_CHECK(&F, 662u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    F.l4 = a4;
    F.l5 = a5;
    gm_tf5srh4mp4b3i gm_l14;
    uint8_t gm_l15;
    gm_tf5srh4mp4b3i gm_l16;
    gm_t71g51ji7lh3m gm_l17;
    void * t10 = F.l0;
    void * t11 = GM_LD(void *, ((uint8_t *)t10));
    gm_t88rcucg1b7uk t12 = gm_l1;
    gm_tf5srh4mp4b3i t13 = gm_f_parts_of_a7b164m((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t13;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
        gm_l6 = t15;
    } else {
        gm_t46lmulm8gaj3 t16;
        memset(&t16, 0, sizeof t16);
        F.ret = t16;
        goto gm_fret;
    }
    {
        void * t17 = F.l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        gm_t88rcucg1b7uk t19 = gm_l2;
        gm_tismvprs8r13f t20;
        gm_f_lanes_of_g09btv8((void *)&t20, (void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t20;
    }
    void * t21 = F.l0;
    void * t22 = GM_LD(void *, ((uint8_t *)t21));
    gm_t88rcucg1b7uk t23 = gm_l2;
    gm_tf5srh4mp4b3i t24 = gm_f_parts_of_a7b164m((void *)NULL, cx, NULL, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t24;
    {
        {
            uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
            if (t25) {
                goto gm_lb2;
            }
            gm_l15 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l15 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 304, 8);
    }
gm_lb1:;
    uint8_t t26 = gm_l15;
    if (t26) {
        gm_t46lmulm8gaj3 t27;
        memset(&t27, 0, sizeof t27);
        F.ret = t27;
        goto gm_fret;
    }
    {
        void * t28 = F.l0;
        void * t29 = GM_LD(void *, ((uint8_t *)t28));
        gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 8));
        gm_f_lane_kind_1v1s1u3((void *)&gm_l17, (void *)NULL, cx, NULL, t29, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
    if (t31) {
        gm_tgfvecdm744qn t32 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l17));
        F.l8 = t32;
    } else {
        gm_t46lmulm8gaj3 t33;
        memset(&t33, 0, sizeof t33);
        F.ret = t33;
        goto gm_fret;
    }
    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    gm_t2lqu8jsj511d t35;
    GM_ST(uint64_t, ((uint8_t *)&t35 + 0), ((uint64_t)4ULL));
    GM_ST(uint64_t, ((uint8_t *)&t35 + 8), ((uint64_t)8ULL));
    uint8_t t36 = 0;
    if (gm_eqb2nno7n67r(((uint8_t *)&t35) + 0, ((uint8_t *)&t34))) t36 = 1;
    if (gm_eqb2nno7n67r(((uint8_t *)&t35) + 8, ((uint8_t *)&t34))) t36 = 1;
    uint8_t t37 = (uint8_t)(!t36);
    if (t37) {
        gm_t46lmulm8gaj3 t38;
        memset(&t38, 0, sizeof t38);
        F.ret = t38;
        goto gm_fret;
    }
    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    if (t39 == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 307, 12);
    uint64_t t40 = (uint64_t)(((uint64_t)16ULL) / t39);
    F.l9 = t40;
    uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    uint8_t t42 = ((t41 == ((uint64_t)4ULL)));
    if (t42) {
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t43 = gm_l6;
        uint64_t r44; bool o45 = __builtin_mul_overflow(t43, ((uint64_t)2ULL), &r44);
        if (o45) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 309, 21);
        uint64_t t46 = r44;
        gm_l10 = t46;
        {
            for (;;) {
                uint64_t t48 = gm_l11;
                uint64_t t49 = gm_l10;
                uint8_t t50 = (t48 < t49);
                if (!t50) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t51 = gm_l11;
                            gm_l12 = t51;
                            void * t52 = GM_LD(void *, ((uint8_t *)&F.l5));
                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                            uint64_t t54 = gm_l12;
                            uint64_t r55; bool o56 = __builtin_mul_overflow(((uint64_t)2ULL), t54, &r55);
                            if (o56) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 309, 39);
                            uint64_t t57 = r55;
                            uint64_t t58 = (uint64_t)t57;
                            if ((uintptr_t)t58 >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)t58, t53, gm_srcpup0bch340j5, 309, 32);
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t52) + (uintptr_t)t58 * 8));
                            if (((uint64_t)4ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 309, 32);
                            uint64_t t60 = (uint64_t)(t59 / ((uint64_t)4ULL));
                            void * t61 = GM_LD(void *, ((uint8_t *)&F.l5));
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                            uint64_t t63 = gm_l12;
                            uint64_t r64; bool o65 = __builtin_mul_overflow(((uint64_t)2ULL), t63, &r64);
                            if (o65) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 309, 75);
                            uint64_t t66 = r64;
                            uint64_t r67; bool o68 = __builtin_add_overflow(t66, ((uint64_t)1ULL), &r67);
                            if (o68) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 309, 75);
                            uint64_t t69 = r67;
                            uint64_t t70 = (uint64_t)t69;
                            if ((uintptr_t)t70 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t70, t62, gm_srcpup0bch340j5, 309, 68);
                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)t61) + (uintptr_t)t70 * 8));
                            if (((uint64_t)4ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 309, 68);
                            uint64_t t72 = (uint64_t)(t71 / ((uint64_t)4ULL));
                            uint8_t t73 = (!(t60 == t72));
                            if (t73) {
                                gm_t46lmulm8gaj3 t74;
                                memset(&t74, 0, sizeof t74);
                                F.ret = t74;
                                goto gm_fret;
                            }
                            goto gm_lb7;
                        }
gm_lb8:;
                        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 309, 9);
                    }
gm_lb7:;
                }
gm_lb6:;
                uint64_t t75 = gm_l11;
                uint64_t t76 = (uint64_t)((uint64_t)t75 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t76;
            }
        }
gm_lb4:;
    }
    gm_closure t77 = ((gm_closure){(void *)gm_f_reg_of_p4jsgjl, (void *)&F.h, cx});
    F.l13 = t77;
    void * t78 = F.l0;
    gm_t88rcucg1b7uk t79 = gm_l1;
    uint64_t t80 = gm_l6;
    gm_closure t81 = ((gm_closure){(void *)gm_f_fn_47pprca, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t82 = gm_f_make_parts_of_q6qd71g((void *)NULL, cx, NULL, t78, t79, t80, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t83;
    GM_ST(uint8_t, (uint8_t *)&t83 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t83 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t83), t82);
    ((uint8_t *)&t83)[8] = 1;
    F.ret = t83;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shuffle_simd_cok22be_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint32_t a3, uint32_t a4, gm_b16_8 a5) {
    struct gm_fr_shuffle_simd_cok22be F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    uint64_t gm_l6; /* n */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    GM_STACK_CHECK(&F, 662u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    F.l4 = a4;
    F.l5 = a5;
    gm_tf5srh4mp4b3i gm_l14;
    uint8_t gm_l15;
    gm_tf5srh4mp4b3i gm_l16;
    gm_t71g51ji7lh3m gm_l17;
    void * t10 = F.l0;
    void * t11 = GM_LD(void *, ((uint8_t *)t10));
    gm_t88rcucg1b7uk t12 = gm_l1;
    gm_tf5srh4mp4b3i t13 = gm_f_parts_of_a7b164m_s8bq5vr((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t13;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
        gm_l6 = t15;
    } else {
        gm_t46lmulm8gaj3 t16;
        memset(&t16, 0, sizeof t16);
        F.ret = t16;
        goto gm_fret;
    }
    {
        void * t17 = F.l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        gm_t88rcucg1b7uk t19 = gm_l2;
        gm_tismvprs8r13f t20;
        gm_f_lanes_of_g09btv8_s8bq5vr((void *)&t20, (void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t20;
    }
    void * t21 = F.l0;
    void * t22 = GM_LD(void *, ((uint8_t *)t21));
    gm_t88rcucg1b7uk t23 = gm_l2;
    gm_tf5srh4mp4b3i t24 = gm_f_parts_of_a7b164m_s8bq5vr((void *)NULL, cx, NULL, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t24;
    {
        {
            uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
            if (t25) {
                goto gm_lb2;
            }
            gm_l15 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l15 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 304, 8);
    }
gm_lb1:;
    uint8_t t26 = gm_l15;
    if (t26) {
        gm_t46lmulm8gaj3 t27;
        memset(&t27, 0, sizeof t27);
        F.ret = t27;
        goto gm_fret;
    }
    {
        void * t28 = F.l0;
        void * t29 = GM_LD(void *, ((uint8_t *)t28));
        gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 8));
        gm_f_lane_kind_1v1s1u3_s8bq5vr((void *)&gm_l17, (void *)NULL, cx, NULL, t29, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
    if (t31) {
        gm_tgfvecdm744qn t32 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l17));
        F.l8 = t32;
    } else {
        gm_t46lmulm8gaj3 t33;
        memset(&t33, 0, sizeof t33);
        F.ret = t33;
        goto gm_fret;
    }
    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    gm_t2lqu8jsj511d t35;
    GM_ST(uint64_t, ((uint8_t *)&t35 + 0), ((uint64_t)4ULL));
    GM_ST(uint64_t, ((uint8_t *)&t35 + 8), ((uint64_t)8ULL));
    uint8_t t36 = 0;
    if (gm_eqb2nno7n67r(((uint8_t *)&t35) + 0, ((uint8_t *)&t34))) t36 = 1;
    if (gm_eqb2nno7n67r(((uint8_t *)&t35) + 8, ((uint8_t *)&t34))) t36 = 1;
    uint8_t t37 = (uint8_t)(!t36);
    if (t37) {
        gm_t46lmulm8gaj3 t38;
        memset(&t38, 0, sizeof t38);
        F.ret = t38;
        goto gm_fret;
    }
    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    if (t39 == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 307, 12);
    uint64_t t40 = (uint64_t)(((uint64_t)16ULL) / t39);
    F.l9 = t40;
    uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    uint8_t t42 = ((t41 == ((uint64_t)4ULL)));
    if (t42) {
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t43 = gm_l6;
        uint64_t r44; bool o45 = __builtin_mul_overflow(t43, ((uint64_t)2ULL), &r44);
        if (o45) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 309, 21);
        uint64_t t46 = r44;
        gm_l10 = t46;
        {
            for (;;) {
                uint64_t t48 = gm_l11;
                uint64_t t49 = gm_l10;
                uint8_t t50 = (t48 < t49);
                if (!t50) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t51 = gm_l11;
                            gm_l12 = t51;
                            void * t52 = GM_LD(void *, ((uint8_t *)&F.l5));
                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                            uint64_t t54 = gm_l12;
                            uint64_t r55; bool o56 = __builtin_mul_overflow(((uint64_t)2ULL), t54, &r55);
                            if (o56) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 309, 39);
                            uint64_t t57 = r55;
                            uint64_t t58 = (uint64_t)t57;
                            if ((uintptr_t)t58 >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)t58, t53, gm_srcpup0bch340j5, 309, 32);
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t52) + (uintptr_t)t58 * 8));
                            if (((uint64_t)4ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 309, 32);
                            uint64_t t60 = (uint64_t)(t59 / ((uint64_t)4ULL));
                            void * t61 = GM_LD(void *, ((uint8_t *)&F.l5));
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                            uint64_t t63 = gm_l12;
                            uint64_t r64; bool o65 = __builtin_mul_overflow(((uint64_t)2ULL), t63, &r64);
                            if (o65) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 309, 75);
                            uint64_t t66 = r64;
                            uint64_t r67; bool o68 = __builtin_add_overflow(t66, ((uint64_t)1ULL), &r67);
                            if (o68) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 309, 75);
                            uint64_t t69 = r67;
                            uint64_t t70 = (uint64_t)t69;
                            if ((uintptr_t)t70 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t70, t62, gm_srcpup0bch340j5, 309, 68);
                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)t61) + (uintptr_t)t70 * 8));
                            if (((uint64_t)4ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 309, 68);
                            uint64_t t72 = (uint64_t)(t71 / ((uint64_t)4ULL));
                            uint8_t t73 = (!(t60 == t72));
                            if (t73) {
                                gm_t46lmulm8gaj3 t74;
                                memset(&t74, 0, sizeof t74);
                                F.ret = t74;
                                goto gm_fret;
                            }
                            goto gm_lb7;
                        }
gm_lb8:;
                        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 309, 9);
                    }
gm_lb7:;
                }
gm_lb6:;
                uint64_t t75 = gm_l11;
                uint64_t t76 = (uint64_t)((uint64_t)t75 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t76;
            }
        }
gm_lb4:;
    }
    gm_closure t77 = ((gm_closure){(void *)gm_f_reg_of_p4jsgjl, (void *)&F.h, cx});
    F.l13 = t77;
    void * t78 = F.l0;
    gm_t88rcucg1b7uk t79 = gm_l1;
    uint64_t t80 = gm_l6;
    gm_closure t81 = ((gm_closure){(void *)gm_f_fn_47pprca, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t82 = gm_f_make_parts_of_q6qd71g_s8bq5vr((void *)NULL, cx, NULL, t78, t79, t80, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t83;
    GM_ST(uint8_t, (uint8_t *)&t83 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t83 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t83), t82);
    ((uint8_t *)&t83)[8] = 1;
    F.ret = t83;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_shuffle_simd_cok22be_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint32_t a3, uint32_t a4, gm_b16_8 a5) {
    struct gm_fr_shuffle_simd_cok22be F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    uint64_t gm_l6; /* n */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    GM_STACK_CHECK(&F, 662u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    F.l4 = a4;
    F.l5 = a5;
    gm_tf5srh4mp4b3i gm_l14;
    uint8_t gm_l15;
    gm_tf5srh4mp4b3i gm_l16;
    gm_t71g51ji7lh3m gm_l17;
    void * t10 = F.l0;
    void * t11 = GM_LD(void *, ((uint8_t *)t10));
    gm_t88rcucg1b7uk t12 = gm_l1;
    gm_tf5srh4mp4b3i t13 = gm_f_parts_of_a7b164m_sso7d0d((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t13;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
        gm_l6 = t15;
    } else {
        gm_t46lmulm8gaj3 t16;
        memset(&t16, 0, sizeof t16);
        F.ret = t16;
        goto gm_fret;
    }
    {
        void * t17 = F.l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        gm_t88rcucg1b7uk t19 = gm_l2;
        gm_tismvprs8r13f t20;
        gm_f_lanes_of_g09btv8_sso7d0d((void *)&t20, (void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t20;
    }
    void * t21 = F.l0;
    void * t22 = GM_LD(void *, ((uint8_t *)t21));
    gm_t88rcucg1b7uk t23 = gm_l2;
    gm_tf5srh4mp4b3i t24 = gm_f_parts_of_a7b164m_sso7d0d((void *)NULL, cx, NULL, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t24;
    {
        {
            uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
            if (t25) {
                goto gm_lb2;
            }
            gm_l15 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l15 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 304, 8);
    }
gm_lb1:;
    uint8_t t26 = gm_l15;
    if (t26) {
        gm_t46lmulm8gaj3 t27;
        memset(&t27, 0, sizeof t27);
        F.ret = t27;
        goto gm_fret;
    }
    {
        void * t28 = F.l0;
        void * t29 = GM_LD(void *, ((uint8_t *)t28));
        gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 8));
        gm_f_lane_kind_1v1s1u3_sso7d0d((void *)&gm_l17, (void *)NULL, cx, NULL, t29, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
    if (t31) {
        gm_tgfvecdm744qn t32 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l17));
        F.l8 = t32;
    } else {
        gm_t46lmulm8gaj3 t33;
        memset(&t33, 0, sizeof t33);
        F.ret = t33;
        goto gm_fret;
    }
    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    gm_t2lqu8jsj511d t35;
    GM_ST(uint64_t, ((uint8_t *)&t35 + 0), ((uint64_t)4ULL));
    GM_ST(uint64_t, ((uint8_t *)&t35 + 8), ((uint64_t)8ULL));
    uint8_t t36 = 0;
    if (gm_eqb2nno7n67r(((uint8_t *)&t35) + 0, ((uint8_t *)&t34))) t36 = 1;
    if (gm_eqb2nno7n67r(((uint8_t *)&t35) + 8, ((uint8_t *)&t34))) t36 = 1;
    uint8_t t37 = (uint8_t)(!t36);
    if (t37) {
        gm_t46lmulm8gaj3 t38;
        memset(&t38, 0, sizeof t38);
        F.ret = t38;
        goto gm_fret;
    }
    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    if (t39 == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 307, 12);
    uint64_t t40 = (uint64_t)(((uint64_t)16ULL) / t39);
    F.l9 = t40;
    uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
    uint8_t t42 = ((t41 == ((uint64_t)4ULL)));
    if (t42) {
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t43 = gm_l6;
        uint64_t r44; bool o45 = __builtin_mul_overflow(t43, ((uint64_t)2ULL), &r44);
        if (o45) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 309, 21);
        uint64_t t46 = r44;
        gm_l10 = t46;
        {
            for (;;) {
                uint64_t t48 = gm_l11;
                uint64_t t49 = gm_l10;
                uint8_t t50 = (t48 < t49);
                if (!t50) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            uint64_t t51 = gm_l11;
                            gm_l12 = t51;
                            void * t52 = GM_LD(void *, ((uint8_t *)&F.l5));
                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                            uint64_t t54 = gm_l12;
                            uint64_t r55; bool o56 = __builtin_mul_overflow(((uint64_t)2ULL), t54, &r55);
                            if (o56) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 309, 39);
                            uint64_t t57 = r55;
                            uint64_t t58 = (uint64_t)t57;
                            if ((uintptr_t)t58 >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)t58, t53, gm_srcpup0bch340j5, 309, 32);
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t52) + (uintptr_t)t58 * 8));
                            if (((uint64_t)4ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 309, 32);
                            uint64_t t60 = (uint64_t)(t59 / ((uint64_t)4ULL));
                            void * t61 = GM_LD(void *, ((uint8_t *)&F.l5));
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                            uint64_t t63 = gm_l12;
                            uint64_t r64; bool o65 = __builtin_mul_overflow(((uint64_t)2ULL), t63, &r64);
                            if (o65) gm_trap("integer overflow in `*`", gm_srcpup0bch340j5, 309, 75);
                            uint64_t t66 = r64;
                            uint64_t r67; bool o68 = __builtin_add_overflow(t66, ((uint64_t)1ULL), &r67);
                            if (o68) gm_trap("integer overflow in `+`", gm_srcpup0bch340j5, 309, 75);
                            uint64_t t69 = r67;
                            uint64_t t70 = (uint64_t)t69;
                            if ((uintptr_t)t70 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t70, t62, gm_srcpup0bch340j5, 309, 68);
                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)t61) + (uintptr_t)t70 * 8));
                            if (((uint64_t)4ULL) == 0) gm_trap("division by zero", gm_srcpup0bch340j5, 309, 68);
                            uint64_t t72 = (uint64_t)(t71 / ((uint64_t)4ULL));
                            uint8_t t73 = (!(t60 == t72));
                            if (t73) {
                                gm_t46lmulm8gaj3 t74;
                                memset(&t74, 0, sizeof t74);
                                F.ret = t74;
                                goto gm_fret;
                            }
                            goto gm_lb7;
                        }
gm_lb8:;
                        gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 309, 9);
                    }
gm_lb7:;
                }
gm_lb6:;
                uint64_t t75 = gm_l11;
                uint64_t t76 = (uint64_t)((uint64_t)t75 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t76;
            }
        }
gm_lb4:;
    }
    gm_closure t77 = ((gm_closure){(void *)gm_f_reg_of_p4jsgjl, (void *)&F.h, cx});
    F.l13 = t77;
    void * t78 = F.l0;
    gm_t88rcucg1b7uk t79 = gm_l1;
    uint64_t t80 = gm_l6;
    gm_closure t81 = ((gm_closure){(void *)gm_f_fn_47pprca, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t82 = gm_f_make_parts_of_q6qd71g_sso7d0d((void *)NULL, cx, NULL, t78, t79, t80, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t83;
    GM_ST(uint8_t, (uint8_t *)&t83 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t83 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t83), t82);
    ((uint8_t *)&t83)[8] = 1;
    F.ret = t83;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_sign_bits_gm40g62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1) {
    struct gm_fr_sign_bits_gm40g62 F;
    void * gm_l0; /* b */
    gm_tgfvecdm744qn gm_l1; /* l */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t gm_l3;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t4 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t6 = ((t5 == ((uint64_t)8ULL)));
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)2ULL));
    gm_t9qkh0rsooc8d t8;
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)9ULL));
    if (t6) {
        gm_l3 = ((int64_t)(-9223372036854775807LL - 1));
    } else {
        int64_t t9 = (int64_t)(((int64_t)(-9223372036854775807LL - 1)) | ((int64_t)2147483648LL));
        gm_l3 = t9;
    }
    int64_t t10 = gm_l3;
    gm_tv02ib90236ti t11;
    GM_ST(uint8_t, (uint8_t *)&t11 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t11 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t11 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11 + 0), t7);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11 + 1), t8);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11 + 2), t3);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11 + 3), t4);
    GM_ST(uint8_t, ((uint8_t *)&t11 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t11 + 8), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t11 + 12), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t11 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t11 + 20), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t11 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t11 + 32), t10);
    uint32_t t12 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t2, &t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t12;
    void * t13 = gm_l0;
    uint32_t t14 = gm_l2;
    uint32_t t15 = gm_l2;
    uint32_t t16 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t13, ((uint32_t)26132ULL), t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t16;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_sign_bits_gm40g62_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1) {
    struct gm_fr_sign_bits_gm40g62 F;
    void * gm_l0; /* b */
    gm_tgfvecdm744qn gm_l1; /* l */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t gm_l3;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t4 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t6 = ((t5 == ((uint64_t)8ULL)));
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)2ULL));
    gm_t9qkh0rsooc8d t8;
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)9ULL));
    if (t6) {
        gm_l3 = ((int64_t)(-9223372036854775807LL - 1));
    } else {
        int64_t t9 = (int64_t)(((int64_t)(-9223372036854775807LL - 1)) | ((int64_t)2147483648LL));
        gm_l3 = t9;
    }
    int64_t t10 = gm_l3;
    gm_tv02ib90236ti t11;
    GM_ST(uint8_t, (uint8_t *)&t11 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t11 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t11 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11 + 0), t7);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11 + 1), t8);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11 + 2), t3);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11 + 3), t4);
    GM_ST(uint8_t, ((uint8_t *)&t11 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t11 + 8), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t11 + 12), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t11 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t11 + 20), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t11 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t11 + 32), t10);
    uint32_t t12 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t2, &t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t12;
    void * t13 = gm_l0;
    uint32_t t14 = gm_l2;
    uint32_t t15 = gm_l2;
    uint32_t t16 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t13, ((uint32_t)26132ULL), t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t16;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_sign_bits_gm40g62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1) {
    struct gm_fr_sign_bits_gm40g62 F;
    void * gm_l0; /* b */
    gm_tgfvecdm744qn gm_l1; /* l */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t gm_l3;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t4 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t6 = ((t5 == ((uint64_t)8ULL)));
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)2ULL));
    gm_t9qkh0rsooc8d t8;
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)9ULL));
    if (t6) {
        gm_l3 = ((int64_t)(-9223372036854775807LL - 1));
    } else {
        int64_t t9 = (int64_t)(((int64_t)(-9223372036854775807LL - 1)) | ((int64_t)2147483648LL));
        gm_l3 = t9;
    }
    int64_t t10 = gm_l3;
    gm_tv02ib90236ti t11;
    GM_ST(uint8_t, (uint8_t *)&t11 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t11 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t11 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11 + 0), t7);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11 + 1), t8);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11 + 2), t3);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11 + 3), t4);
    GM_ST(uint8_t, ((uint8_t *)&t11 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t11 + 8), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t11 + 12), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t11 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t11 + 20), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t11 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t11 + 32), t10);
    uint32_t t12 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t2, &t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t12;
    void * t13 = gm_l0;
    uint32_t t14 = gm_l2;
    uint32_t t15 = gm_l2;
    uint32_t t16 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t13, ((uint32_t)26132ULL), t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t16;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_splat_dokflbk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1, uint32_t a2) {
    struct gm_fr_splat_dokflbk F;
    void * gm_l0; /* b */
    gm_tgfvecdm744qn gm_l1; /* l */
    uint32_t gm_l2; /* v */
    uint32_t gm_l3; /* x */
    gm_t9qkh0rsooc8d gm_l4; /* mt */
    int64_t gm_l5; /* ones */
    uint32_t gm_l6; /* y */
    GM_STACK_CHECK(&F, 324u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l7;
    uint8_t t6 = GM_LD(uint8_t, ((uint8_t *)&gm_l1));
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t8 = ((t7 == ((uint64_t)8ULL)));
        if (t8) {
            void * t9 = gm_l0;
            uint32_t t10 = gm_l2;
            uint32_t t11 = gm_l2;
            uint32_t t12 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t9, ((uint32_t)26132ULL), t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t12;
        } else {
            void * t13 = gm_l0;
            uint32_t t14 = gm_l2;
            uint32_t t15 = gm_l2;
            uint32_t t16 = gm_f_vop_imm_9tpp4vg((void *)NULL, cx, NULL, t13, ((uint32_t)198ULL), t14, t15, ((int64_t)0LL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t16;
        }
        uint32_t t17 = gm_l7;
        F.ret = t17;
        goto gm_fret;
    }
    uint32_t t18 = gm_l2;
    gm_l3 = t18;
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t20 = (t19 < ((uint64_t)8ULL));
    if (t20) {
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_t9qkh0rsooc8d t22 = gm_f_unsigned_uadkmut(t21);
        gm_l4 = t22;
        {
            {
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t24 = ((t23 == ((uint64_t)1ULL)));
                if (!t24) {
                    goto gm_lb2;
                }
                gm_l5 = ((int64_t)72340172838076673LL);
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t26 = ((t25 == ((uint64_t)2ULL)));
                if (!t26) {
                    goto gm_lb3;
                }
                gm_l5 = ((int64_t)281479271743489LL);
                goto gm_lb1;
            }
gm_lb3:;
            {
                gm_l5 = ((int64_t)4294967297LL);
                goto gm_lb1;
            }
gm_lb4:;
            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 65, 21);
        }
gm_lb1:;
        void * t27 = gm_l0;
        void * t28 = gm_l0;
        gm_t9qkh0rsooc8d t29 = gm_l4;
        gm_t9qkh0rsooc8d t30 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t31 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t32 = gm_l2;
        gm_t9qkh0rsooc8d t33;
        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)29ULL));
        gm_tv02ib90236ti t34;
        GM_ST(uint8_t, (uint8_t *)&t34 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t34 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t34 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 0), t33);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 1), t29);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 2), t30);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 3), t31);
        GM_ST(uint8_t, ((uint8_t *)&t34 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t34 + 8), t32);
        GM_ST(uint32_t, ((uint8_t *)&t34 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t34 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t34 + 20), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t34 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t34 + 32), ((int64_t)0LL));
        gm_t9qkh0rsooc8d t35;
        GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)11ULL));
        uint32_t t36 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t28, &t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t37 = gm_l0;
        int64_t t38 = gm_l5;
        uint32_t t39 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t40 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t27, t35, t36, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t40;
    }
    void * t41 = gm_l0;
    gm_t9qkh0rsooc8d t42 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t43 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    uint32_t t44 = gm_l3;
    gm_t9qkh0rsooc8d t45;
    GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)59ULL));
    gm_t9qkh0rsooc8d t46;
    GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)9ULL));
    gm_tv02ib90236ti t47;
    GM_ST(uint8_t, (uint8_t *)&t47 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t47 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t47 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 0), t45);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 1), t46);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 2), t42);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 3), t43);
    GM_ST(uint8_t, ((uint8_t *)&t47 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t47 + 8), t44);
    GM_ST(uint32_t, ((uint8_t *)&t47 + 12), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t47 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t47 + 20), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t47 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t47 + 32), ((int64_t)0LL));
    uint32_t t48 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t41, &t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t48;
    void * t49 = gm_l0;
    uint32_t t50 = gm_l6;
    uint32_t t51 = gm_l6;
    uint32_t t52 = gm_f_vop_34593hm((void *)NULL, cx, NULL, t49, ((uint32_t)26132ULL), t50, t51);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t52;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_splat_dokflbk_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1, uint32_t a2) {
    struct gm_fr_splat_dokflbk F;
    void * gm_l0; /* b */
    gm_tgfvecdm744qn gm_l1; /* l */
    uint32_t gm_l2; /* v */
    uint32_t gm_l3; /* x */
    gm_t9qkh0rsooc8d gm_l4; /* mt */
    int64_t gm_l5; /* ones */
    uint32_t gm_l6; /* y */
    GM_STACK_CHECK(&F, 324u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l7;
    uint8_t t6 = GM_LD(uint8_t, ((uint8_t *)&gm_l1));
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t8 = ((t7 == ((uint64_t)8ULL)));
        if (t8) {
            void * t9 = gm_l0;
            uint32_t t10 = gm_l2;
            uint32_t t11 = gm_l2;
            uint32_t t12 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t9, ((uint32_t)26132ULL), t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t12;
        } else {
            void * t13 = gm_l0;
            uint32_t t14 = gm_l2;
            uint32_t t15 = gm_l2;
            uint32_t t16 = gm_f_vop_imm_9tpp4vg_s8bq5vr((void *)NULL, cx, NULL, t13, ((uint32_t)198ULL), t14, t15, ((int64_t)0LL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t16;
        }
        uint32_t t17 = gm_l7;
        F.ret = t17;
        goto gm_fret;
    }
    uint32_t t18 = gm_l2;
    gm_l3 = t18;
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t20 = (t19 < ((uint64_t)8ULL));
    if (t20) {
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_t9qkh0rsooc8d t22 = gm_f_unsigned_uadkmut(t21);
        gm_l4 = t22;
        {
            {
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t24 = ((t23 == ((uint64_t)1ULL)));
                if (!t24) {
                    goto gm_lb2;
                }
                gm_l5 = ((int64_t)72340172838076673LL);
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t26 = ((t25 == ((uint64_t)2ULL)));
                if (!t26) {
                    goto gm_lb3;
                }
                gm_l5 = ((int64_t)281479271743489LL);
                goto gm_lb1;
            }
gm_lb3:;
            {
                gm_l5 = ((int64_t)4294967297LL);
                goto gm_lb1;
            }
gm_lb4:;
            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 65, 21);
        }
gm_lb1:;
        void * t27 = gm_l0;
        void * t28 = gm_l0;
        gm_t9qkh0rsooc8d t29 = gm_l4;
        gm_t9qkh0rsooc8d t30 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t31 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t32 = gm_l2;
        gm_t9qkh0rsooc8d t33;
        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)29ULL));
        gm_tv02ib90236ti t34;
        GM_ST(uint8_t, (uint8_t *)&t34 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t34 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t34 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 0), t33);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 1), t29);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 2), t30);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 3), t31);
        GM_ST(uint8_t, ((uint8_t *)&t34 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t34 + 8), t32);
        GM_ST(uint32_t, ((uint8_t *)&t34 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t34 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t34 + 20), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t34 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t34 + 32), ((int64_t)0LL));
        gm_t9qkh0rsooc8d t35;
        GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)11ULL));
        uint32_t t36 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t28, &t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t37 = gm_l0;
        int64_t t38 = gm_l5;
        uint32_t t39 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t40 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t27, t35, t36, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t40;
    }
    void * t41 = gm_l0;
    gm_t9qkh0rsooc8d t42 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t43 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    uint32_t t44 = gm_l3;
    gm_t9qkh0rsooc8d t45;
    GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)59ULL));
    gm_t9qkh0rsooc8d t46;
    GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)9ULL));
    gm_tv02ib90236ti t47;
    GM_ST(uint8_t, (uint8_t *)&t47 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t47 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t47 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 0), t45);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 1), t46);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 2), t42);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 3), t43);
    GM_ST(uint8_t, ((uint8_t *)&t47 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t47 + 8), t44);
    GM_ST(uint32_t, ((uint8_t *)&t47 + 12), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t47 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t47 + 20), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t47 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t47 + 32), ((int64_t)0LL));
    uint32_t t48 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t41, &t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t48;
    void * t49 = gm_l0;
    uint32_t t50 = gm_l6;
    uint32_t t51 = gm_l6;
    uint32_t t52 = gm_f_vop_34593hm_s8bq5vr((void *)NULL, cx, NULL, t49, ((uint32_t)26132ULL), t50, t51);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t52;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_splat_dokflbk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgfvecdm744qn a1, uint32_t a2) {
    struct gm_fr_splat_dokflbk F;
    void * gm_l0; /* b */
    gm_tgfvecdm744qn gm_l1; /* l */
    uint32_t gm_l2; /* v */
    uint32_t gm_l3; /* x */
    gm_t9qkh0rsooc8d gm_l4; /* mt */
    int64_t gm_l5; /* ones */
    uint32_t gm_l6; /* y */
    GM_STACK_CHECK(&F, 324u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l7;
    uint8_t t6 = GM_LD(uint8_t, ((uint8_t *)&gm_l1));
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t8 = ((t7 == ((uint64_t)8ULL)));
        if (t8) {
            void * t9 = gm_l0;
            uint32_t t10 = gm_l2;
            uint32_t t11 = gm_l2;
            uint32_t t12 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t9, ((uint32_t)26132ULL), t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t12;
        } else {
            void * t13 = gm_l0;
            uint32_t t14 = gm_l2;
            uint32_t t15 = gm_l2;
            uint32_t t16 = gm_f_vop_imm_9tpp4vg_sso7d0d((void *)NULL, cx, NULL, t13, ((uint32_t)198ULL), t14, t15, ((int64_t)0LL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t16;
        }
        uint32_t t17 = gm_l7;
        F.ret = t17;
        goto gm_fret;
    }
    uint32_t t18 = gm_l2;
    gm_l3 = t18;
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t20 = (t19 < ((uint64_t)8ULL));
    if (t20) {
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_t9qkh0rsooc8d t22 = gm_f_unsigned_uadkmut(t21);
        gm_l4 = t22;
        {
            {
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t24 = ((t23 == ((uint64_t)1ULL)));
                if (!t24) {
                    goto gm_lb2;
                }
                gm_l5 = ((int64_t)72340172838076673LL);
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t26 = ((t25 == ((uint64_t)2ULL)));
                if (!t26) {
                    goto gm_lb3;
                }
                gm_l5 = ((int64_t)281479271743489LL);
                goto gm_lb1;
            }
gm_lb3:;
            {
                gm_l5 = ((int64_t)4294967297LL);
                goto gm_lb1;
            }
gm_lb4:;
            gm_trap("no match arm matched the scrutinee", gm_srcpup0bch340j5, 65, 21);
        }
gm_lb1:;
        void * t27 = gm_l0;
        void * t28 = gm_l0;
        gm_t9qkh0rsooc8d t29 = gm_l4;
        gm_t9qkh0rsooc8d t30 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t31 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t32 = gm_l2;
        gm_t9qkh0rsooc8d t33;
        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)29ULL));
        gm_tv02ib90236ti t34;
        GM_ST(uint8_t, (uint8_t *)&t34 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t34 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t34 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 0), t33);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 1), t29);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 2), t30);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 3), t31);
        GM_ST(uint8_t, ((uint8_t *)&t34 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t34 + 8), t32);
        GM_ST(uint32_t, ((uint8_t *)&t34 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t34 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t34 + 20), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t34 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t34 + 32), ((int64_t)0LL));
        gm_t9qkh0rsooc8d t35;
        GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)11ULL));
        uint32_t t36 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t28, &t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t37 = gm_l0;
        int64_t t38 = gm_l5;
        uint32_t t39 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t40 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t27, t35, t36, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t40;
    }
    void * t41 = gm_l0;
    gm_t9qkh0rsooc8d t42 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t43 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    uint32_t t44 = gm_l3;
    gm_t9qkh0rsooc8d t45;
    GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)59ULL));
    gm_t9qkh0rsooc8d t46;
    GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)9ULL));
    gm_tv02ib90236ti t47;
    GM_ST(uint8_t, (uint8_t *)&t47 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t47 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t47 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 0), t45);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 1), t46);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 2), t42);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 3), t43);
    GM_ST(uint8_t, ((uint8_t *)&t47 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t47 + 8), t44);
    GM_ST(uint32_t, ((uint8_t *)&t47 + 12), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t47 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t47 + 20), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t47 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t47 + 32), ((int64_t)0LL));
    uint32_t t48 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t41, &t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t48;
    void * t49 = gm_l0;
    uint32_t t50 = gm_l6;
    uint32_t t51 = gm_l6;
    uint32_t t52 = gm_f_vop_34593hm_sso7d0d((void *)NULL, cx, NULL, t49, ((uint32_t)26132ULL), t50, t51);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t52;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_splat_simd_3r2j2ma(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2) {
    struct gm_fr_splat_simd_3r2j2ma F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* v */
    uint64_t gm_l3; /* n */
    gm_tgfvecdm744qn gm_l4; /* l */
    GM_STACK_CHECK(&F, 384u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l6;
    gm_tismvprs8r13f gm_l7;
    gm_t71g51ji7lh3m gm_l8;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint8_t t5 = gm_f_is_vector_qcuk36d(t3, GM_CONV(gm_csguankko4lmhd, t4));
    uint8_t t6 = (uint8_t)!t5;
    if (t6) {
        gm_t46lmulm8gaj3 t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_tf5srh4mp4b3i t11 = gm_f_parts_of_a7b164m((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t11;
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
    if (t12) {
        uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_l3 = t13;
    } else {
        gm_t46lmulm8gaj3 t14;
        memset(&t14, 0, sizeof t14);
        F.ret = t14;
        goto gm_fret;
    }
    {
        void * t15 = gm_l0;
        void * t16 = GM_LD(void *, ((uint8_t *)t15));
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        gm_t88rcucg1b7uk t19 = gm_l1;
        gm_f_lanes_of_g09btv8((void *)&gm_l7, (void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
        gm_f_lane_kind_1v1s1u3((void *)&gm_l8, (void *)NULL, cx, NULL, t16, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
    if (t21) {
        gm_tgfvecdm744qn t22 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l8));
        gm_l4 = t22;
    } else {
        gm_t46lmulm8gaj3 t23;
        memset(&t23, 0, sizeof t23);
        F.ret = t23;
        goto gm_fret;
    }
    void * t24 = gm_l0;
    gm_tgfvecdm744qn t25 = gm_l4;
    uint32_t t26 = gm_l2;
    uint32_t t27 = gm_f_splat_dokflbk((void *)NULL, cx, NULL, t24, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t27;
    void * t28 = gm_l0;
    gm_t88rcucg1b7uk t29 = gm_l1;
    uint64_t t30 = gm_l3;
    gm_closure t31 = ((gm_closure){(void *)gm_f_fn_soujdjj, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t32 = gm_f_make_parts_of_q6qd71g((void *)NULL, cx, NULL, t28, t29, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t33;
    GM_ST(uint8_t, (uint8_t *)&t33 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t33 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t33), t32);
    ((uint8_t *)&t33)[8] = 1;
    F.ret = t33;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_splat_simd_3r2j2ma_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2) {
    struct gm_fr_splat_simd_3r2j2ma F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* v */
    uint64_t gm_l3; /* n */
    gm_tgfvecdm744qn gm_l4; /* l */
    GM_STACK_CHECK(&F, 384u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l6;
    gm_tismvprs8r13f gm_l7;
    gm_t71g51ji7lh3m gm_l8;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint8_t t5 = gm_f_is_vector_qcuk36d(t3, GM_CONV(gm_csguankko4lmhd, t4));
    uint8_t t6 = (uint8_t)!t5;
    if (t6) {
        gm_t46lmulm8gaj3 t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_tf5srh4mp4b3i t11 = gm_f_parts_of_a7b164m_s8bq5vr((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t11;
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
    if (t12) {
        uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_l3 = t13;
    } else {
        gm_t46lmulm8gaj3 t14;
        memset(&t14, 0, sizeof t14);
        F.ret = t14;
        goto gm_fret;
    }
    {
        void * t15 = gm_l0;
        void * t16 = GM_LD(void *, ((uint8_t *)t15));
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        gm_t88rcucg1b7uk t19 = gm_l1;
        gm_f_lanes_of_g09btv8_s8bq5vr((void *)&gm_l7, (void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
        gm_f_lane_kind_1v1s1u3_s8bq5vr((void *)&gm_l8, (void *)NULL, cx, NULL, t16, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
    if (t21) {
        gm_tgfvecdm744qn t22 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l8));
        gm_l4 = t22;
    } else {
        gm_t46lmulm8gaj3 t23;
        memset(&t23, 0, sizeof t23);
        F.ret = t23;
        goto gm_fret;
    }
    void * t24 = gm_l0;
    gm_tgfvecdm744qn t25 = gm_l4;
    uint32_t t26 = gm_l2;
    uint32_t t27 = gm_f_splat_dokflbk_s8bq5vr((void *)NULL, cx, NULL, t24, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t27;
    void * t28 = gm_l0;
    gm_t88rcucg1b7uk t29 = gm_l1;
    uint64_t t30 = gm_l3;
    gm_closure t31 = ((gm_closure){(void *)gm_f_fn_soujdjj, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t32 = gm_f_make_parts_of_q6qd71g_s8bq5vr((void *)NULL, cx, NULL, t28, t29, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t33;
    GM_ST(uint8_t, (uint8_t *)&t33 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t33 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t33), t32);
    ((uint8_t *)&t33)[8] = 1;
    F.ret = t33;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_splat_simd_3r2j2ma_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2) {
    struct gm_fr_splat_simd_3r2j2ma F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* v */
    uint64_t gm_l3; /* n */
    gm_tgfvecdm744qn gm_l4; /* l */
    GM_STACK_CHECK(&F, 384u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l6;
    gm_tismvprs8r13f gm_l7;
    gm_t71g51ji7lh3m gm_l8;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint8_t t5 = gm_f_is_vector_qcuk36d(t3, GM_CONV(gm_csguankko4lmhd, t4));
    uint8_t t6 = (uint8_t)!t5;
    if (t6) {
        gm_t46lmulm8gaj3 t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_tf5srh4mp4b3i t11 = gm_f_parts_of_a7b164m_sso7d0d((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t11;
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
    if (t12) {
        uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_l3 = t13;
    } else {
        gm_t46lmulm8gaj3 t14;
        memset(&t14, 0, sizeof t14);
        F.ret = t14;
        goto gm_fret;
    }
    {
        void * t15 = gm_l0;
        void * t16 = GM_LD(void *, ((uint8_t *)t15));
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        gm_t88rcucg1b7uk t19 = gm_l1;
        gm_f_lanes_of_g09btv8_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
        gm_f_lane_kind_1v1s1u3_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t16, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
    if (t21) {
        gm_tgfvecdm744qn t22 = GM_LD(gm_tgfvecdm744qn, ((uint8_t *)&gm_l8));
        gm_l4 = t22;
    } else {
        gm_t46lmulm8gaj3 t23;
        memset(&t23, 0, sizeof t23);
        F.ret = t23;
        goto gm_fret;
    }
    void * t24 = gm_l0;
    gm_tgfvecdm744qn t25 = gm_l4;
    uint32_t t26 = gm_l2;
    uint32_t t27 = gm_f_splat_dokflbk_sso7d0d((void *)NULL, cx, NULL, t24, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t27;
    void * t28 = gm_l0;
    gm_t88rcucg1b7uk t29 = gm_l1;
    uint64_t t30 = gm_l3;
    gm_closure t31 = ((gm_closure){(void *)gm_f_fn_soujdjj, (void *)&F.h, cx});
    gm_tj2m9dbh1ekv6 t32 = gm_f_make_parts_of_q6qd71g_sso7d0d((void *)NULL, cx, NULL, t28, t29, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t46lmulm8gaj3 t33;
    GM_ST(uint8_t, (uint8_t *)&t33 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t33 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t33), t32);
    ((uint8_t *)&t33)[8] = 1;
    F.ret = t33;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_vop_34593hm(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_vop_34593hm F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* code */
    uint32_t gm_l2; /* x */
    uint32_t gm_l3; /* y */
    gm_t9qkh0rsooc8d gm_l4; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l5; /* <tmp> */
    uint32_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 124u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)61ULL));
    gm_l4 = t3;
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)10ULL));
    gm_l5 = t4;
    uint32_t t5 = gm_l1;
    gm_l6 = t5;
    uint32_t t6 = gm_l2;
    gm_l7 = t6;
    uint32_t t7 = gm_l3;
    gm_l8 = t7;
    gm_t9qkh0rsooc8d t8 = gm_l4;
    gm_t9qkh0rsooc8d t9 = gm_l5;
    gm_t9qkh0rsooc8d t10 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t11 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    uint32_t t12 = gm_l7;
    uint32_t t13 = gm_l8;
    uint32_t t14 = gm_l6;
    gm_tv02ib90236ti t15;
    GM_ST(uint8_t, (uint8_t *)&t15 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t15 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t15 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 0), t8);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 1), t9);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 2), t10);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 3), t11);
    GM_ST(uint8_t, ((uint8_t *)&t15 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t15 + 8), t12);
    GM_ST(uint32_t, ((uint8_t *)&t15 + 12), t13);
    GM_ST(uint32_t, ((uint8_t *)&t15 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t15 + 20), t14);
    GM_ST(uint32_t, ((uint8_t *)&t15 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t15 + 32), ((int64_t)0LL));
    uint32_t t16 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t2, &t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t16;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_vop_34593hm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_vop_34593hm F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* code */
    uint32_t gm_l2; /* x */
    uint32_t gm_l3; /* y */
    gm_t9qkh0rsooc8d gm_l4; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l5; /* <tmp> */
    uint32_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 124u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)61ULL));
    gm_l4 = t3;
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)10ULL));
    gm_l5 = t4;
    uint32_t t5 = gm_l1;
    gm_l6 = t5;
    uint32_t t6 = gm_l2;
    gm_l7 = t6;
    uint32_t t7 = gm_l3;
    gm_l8 = t7;
    gm_t9qkh0rsooc8d t8 = gm_l4;
    gm_t9qkh0rsooc8d t9 = gm_l5;
    gm_t9qkh0rsooc8d t10 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t11 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    uint32_t t12 = gm_l7;
    uint32_t t13 = gm_l8;
    uint32_t t14 = gm_l6;
    gm_tv02ib90236ti t15;
    GM_ST(uint8_t, (uint8_t *)&t15 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t15 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t15 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 0), t8);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 1), t9);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 2), t10);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 3), t11);
    GM_ST(uint8_t, ((uint8_t *)&t15 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t15 + 8), t12);
    GM_ST(uint32_t, ((uint8_t *)&t15 + 12), t13);
    GM_ST(uint32_t, ((uint8_t *)&t15 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t15 + 20), t14);
    GM_ST(uint32_t, ((uint8_t *)&t15 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t15 + 32), ((int64_t)0LL));
    uint32_t t16 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t2, &t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t16;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_vop_34593hm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_vop_34593hm F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* code */
    uint32_t gm_l2; /* x */
    uint32_t gm_l3; /* y */
    gm_t9qkh0rsooc8d gm_l4; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l5; /* <tmp> */
    uint32_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 124u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)61ULL));
    gm_l4 = t3;
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)10ULL));
    gm_l5 = t4;
    uint32_t t5 = gm_l1;
    gm_l6 = t5;
    uint32_t t6 = gm_l2;
    gm_l7 = t6;
    uint32_t t7 = gm_l3;
    gm_l8 = t7;
    gm_t9qkh0rsooc8d t8 = gm_l4;
    gm_t9qkh0rsooc8d t9 = gm_l5;
    gm_t9qkh0rsooc8d t10 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t11 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    uint32_t t12 = gm_l7;
    uint32_t t13 = gm_l8;
    uint32_t t14 = gm_l6;
    gm_tv02ib90236ti t15;
    GM_ST(uint8_t, (uint8_t *)&t15 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t15 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t15 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 0), t8);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 1), t9);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 2), t10);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 3), t11);
    GM_ST(uint8_t, ((uint8_t *)&t15 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t15 + 8), t12);
    GM_ST(uint32_t, ((uint8_t *)&t15 + 12), t13);
    GM_ST(uint32_t, ((uint8_t *)&t15 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t15 + 20), t14);
    GM_ST(uint32_t, ((uint8_t *)&t15 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t15 + 32), ((int64_t)0LL));
    uint32_t t16 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t2, &t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t16;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_vop_imm_9tpp4vg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3, int64_t a4) {
    struct gm_fr_vop_imm_9tpp4vg F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* code */
    uint32_t gm_l2; /* x */
    uint32_t gm_l3; /* y */
    int64_t gm_l4; /* imm */
    gm_t9qkh0rsooc8d gm_l5; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l6; /* <tmp> */
    uint32_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* <tmp> */
    uint32_t gm_l10; /* <tmp> */
    int64_t gm_l11; /* <tmp> */
    GM_STACK_CHECK(&F, 164u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)61ULL));
    gm_l5 = t3;
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)10ULL));
    gm_l6 = t4;
    uint32_t t5 = gm_l1;
    gm_l7 = t5;
    uint32_t t6 = gm_l2;
    gm_l8 = t6;
    uint32_t t7 = gm_l3;
    gm_l9 = t7;
    gm_l10 = ((uint32_t)1ULL);
    int64_t t8 = gm_l4;
    gm_l11 = t8;
    gm_t9qkh0rsooc8d t9 = gm_l5;
    gm_t9qkh0rsooc8d t10 = gm_l6;
    gm_t9qkh0rsooc8d t11 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t12 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    uint32_t t13 = gm_l8;
    uint32_t t14 = gm_l9;
    uint32_t t15 = gm_l7;
    uint32_t t16 = gm_l10;
    int64_t t17 = gm_l11;
    gm_tv02ib90236ti t18;
    GM_ST(uint8_t, (uint8_t *)&t18 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t18 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t18 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 0), t9);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 1), t10);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 2), t11);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 3), t12);
    GM_ST(uint8_t, ((uint8_t *)&t18 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t18 + 8), t13);
    GM_ST(uint32_t, ((uint8_t *)&t18 + 12), t14);
    GM_ST(uint32_t, ((uint8_t *)&t18 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t18 + 20), t15);
    GM_ST(uint32_t, ((uint8_t *)&t18 + 24), t16);
    GM_ST(int64_t, ((uint8_t *)&t18 + 32), t17);
    uint32_t t19 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t2, &t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t19;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_vop_imm_9tpp4vg_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3, int64_t a4) {
    struct gm_fr_vop_imm_9tpp4vg F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* code */
    uint32_t gm_l2; /* x */
    uint32_t gm_l3; /* y */
    int64_t gm_l4; /* imm */
    gm_t9qkh0rsooc8d gm_l5; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l6; /* <tmp> */
    uint32_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* <tmp> */
    uint32_t gm_l10; /* <tmp> */
    int64_t gm_l11; /* <tmp> */
    GM_STACK_CHECK(&F, 164u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)61ULL));
    gm_l5 = t3;
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)10ULL));
    gm_l6 = t4;
    uint32_t t5 = gm_l1;
    gm_l7 = t5;
    uint32_t t6 = gm_l2;
    gm_l8 = t6;
    uint32_t t7 = gm_l3;
    gm_l9 = t7;
    gm_l10 = ((uint32_t)1ULL);
    int64_t t8 = gm_l4;
    gm_l11 = t8;
    gm_t9qkh0rsooc8d t9 = gm_l5;
    gm_t9qkh0rsooc8d t10 = gm_l6;
    gm_t9qkh0rsooc8d t11 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t12 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    uint32_t t13 = gm_l8;
    uint32_t t14 = gm_l9;
    uint32_t t15 = gm_l7;
    uint32_t t16 = gm_l10;
    int64_t t17 = gm_l11;
    gm_tv02ib90236ti t18;
    GM_ST(uint8_t, (uint8_t *)&t18 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t18 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t18 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 0), t9);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 1), t10);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 2), t11);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 3), t12);
    GM_ST(uint8_t, ((uint8_t *)&t18 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t18 + 8), t13);
    GM_ST(uint32_t, ((uint8_t *)&t18 + 12), t14);
    GM_ST(uint32_t, ((uint8_t *)&t18 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t18 + 20), t15);
    GM_ST(uint32_t, ((uint8_t *)&t18 + 24), t16);
    GM_ST(int64_t, ((uint8_t *)&t18 + 32), t17);
    uint32_t t19 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t2, &t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t19;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_vop_imm_9tpp4vg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3, int64_t a4) {
    struct gm_fr_vop_imm_9tpp4vg F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* code */
    uint32_t gm_l2; /* x */
    uint32_t gm_l3; /* y */
    int64_t gm_l4; /* imm */
    gm_t9qkh0rsooc8d gm_l5; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l6; /* <tmp> */
    uint32_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* <tmp> */
    uint32_t gm_l10; /* <tmp> */
    int64_t gm_l11; /* <tmp> */
    GM_STACK_CHECK(&F, 164u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)61ULL));
    gm_l5 = t3;
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)10ULL));
    gm_l6 = t4;
    uint32_t t5 = gm_l1;
    gm_l7 = t5;
    uint32_t t6 = gm_l2;
    gm_l8 = t6;
    uint32_t t7 = gm_l3;
    gm_l9 = t7;
    gm_l10 = ((uint32_t)1ULL);
    int64_t t8 = gm_l4;
    gm_l11 = t8;
    gm_t9qkh0rsooc8d t9 = gm_l5;
    gm_t9qkh0rsooc8d t10 = gm_l6;
    gm_t9qkh0rsooc8d t11 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t12 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    uint32_t t13 = gm_l8;
    uint32_t t14 = gm_l9;
    uint32_t t15 = gm_l7;
    uint32_t t16 = gm_l10;
    int64_t t17 = gm_l11;
    gm_tv02ib90236ti t18;
    GM_ST(uint8_t, (uint8_t *)&t18 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t18 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t18 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 0), t9);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 1), t10);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 2), t11);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 3), t12);
    GM_ST(uint8_t, ((uint8_t *)&t18 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t18 + 8), t13);
    GM_ST(uint32_t, ((uint8_t *)&t18 + 12), t14);
    GM_ST(uint32_t, ((uint8_t *)&t18 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t18 + 20), t15);
    GM_ST(uint32_t, ((uint8_t *)&t18 + 24), t16);
    GM_ST(int64_t, ((uint8_t *)&t18 + 32), t17);
    uint32_t t19 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t2, &t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t19;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_vzero_rh25odi(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_vzero_rh25odi F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t4 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)2ULL));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)10ULL));
    gm_tv02ib90236ti t7;
    GM_ST(uint8_t, (uint8_t *)&t7 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t7 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t7 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t7 + 0), t5);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t7 + 1), t6);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t7 + 2), t3);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t7 + 3), t4);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t7 + 8), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t7 + 12), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t7 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t7 + 20), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t7 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t7 + 32), ((int64_t)0LL));
    uint32_t t8 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t2, &t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_vzero_rh25odi_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_vzero_rh25odi F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t4 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)2ULL));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)10ULL));
    gm_tv02ib90236ti t7;
    GM_ST(uint8_t, (uint8_t *)&t7 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t7 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t7 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t7 + 0), t5);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t7 + 1), t6);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t7 + 2), t3);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t7 + 3), t4);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t7 + 8), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t7 + 12), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t7 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t7 + 20), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t7 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t7 + 32), ((int64_t)0LL));
    uint32_t t8 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t2, &t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_vzero_rh25odi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_vzero_rh25odi F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t4 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)2ULL));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)10ULL));
    gm_tv02ib90236ti t7;
    GM_ST(uint8_t, (uint8_t *)&t7 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t7 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t7 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t7 + 0), t5);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t7 + 1), t6);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t7 + 2), t3);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t7 + 3), t4);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t7 + 8), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t7 + 12), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t7 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t7 + 20), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t7 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t7 + 32), ((int64_t)0LL));
    uint32_t t8 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t2, &t7);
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
extern __attribute__((aligned(4))) uint8_t gm_f_wraps_3ckur9c(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
