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
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; } gm_t0am46iohlpol;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t f2; uint8_t pe[3]; } gm_t16on0i8enr1i;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t f2; uint8_t p3[6]; void * f3; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tf2orqcrphmek;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { gm_b16_8 f0; void * f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tndsf0a4f4lj0;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t pe[3]; } gm_toceffb697p0u;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0am46iohlpol) == 2 && _Alignof(gm_t0am46iohlpol) == 1 && offsetof(gm_t0am46iohlpol, f0) == 0 && offsetof(gm_t0am46iohlpol, f1) == 1, "layout of `(Command, Command)`");
_Static_assert(sizeof(gm_t16on0i8enr1i) == 32 && _Alignof(gm_t16on0i8enr1i) == 8 && offsetof(gm_t16on0i8enr1i, f0) == 0 && offsetof(gm_t16on0i8enr1i, f1) == 16 && offsetof(gm_t16on0i8enr1i, f2) == 28, "layout of `LabelUse`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t9qkh0rsooc8d v1; void * v2; void * v3; gm_tibupt4dmcqai v4; gm_b16_8 v5; gm_b16_8 v6; gm_t9qkh0rsooc8d v7; } f1; } gm_t3fcbuehh3bs2;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
typedef struct { void * f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t7bjbmukv26e7;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
typedef struct { gm_t08olq97rscn3 f0; gm_b16_8 f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t99vmhfllumbh;
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; } gm_t9ldr1q5hn9fq;
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v0; void * v1; } f1; } gm_tapdr2ag17fh7;
typedef struct { uint8_t f0; uint8_t f1; uint8_t p2[2]; gm_toceffb697p0u f2; uint8_t f3; uint8_t f4; uint8_t f5; uint8_t pe[1]; } gm_tb9j2bleq9j8f;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
typedef struct { gm_tibupt4dmcqai f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; gm_t79rbdv4rafe5 f2; uint8_t f3; uint8_t pe[7]; } gm_tcfiotghd1s5k;
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tf2orqcrphmek) == 56 && _Alignof(gm_tf2orqcrphmek) == 8 && offsetof(gm_tf2orqcrphmek, f0) == 0 && offsetof(gm_tf2orqcrphmek, f1) == 16 && offsetof(gm_tf2orqcrphmek, f2) == 17 && offsetof(gm_tf2orqcrphmek, f3) == 24 && offsetof(gm_tf2orqcrphmek, f4) == 32 && offsetof(gm_tf2orqcrphmek, f5) == 40, "layout of `Param`");
typedef struct { gm_t16on0i8enr1i f0; uint8_t f1; uint8_t pe[7]; } gm_tgqc207d6ne28;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
typedef struct { uint8_t f0; union { gm_ts6oqppjh0ba3 v0; } f1; } gm_tjsp7bhdn2e8j;
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tkacitepg5fk0;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tndsf0a4f4lj0) == 48 && _Alignof(gm_tndsf0a4f4lj0) == 8 && offsetof(gm_tndsf0a4f4lj0, f0) == 0 && offsetof(gm_tndsf0a4f4lj0, f1) == 16 && offsetof(gm_tndsf0a4f4lj0, f2) == 24 && offsetof(gm_tndsf0a4f4lj0, f3) == 32, "layout of `Arm`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_tbgd14esf0jvi f0; uint8_t f1; uint8_t pe[7]; } gm_tnvnsr1bfvtbd;
_Static_assert(sizeof(gm_toceffb697p0u) == 16 && _Alignof(gm_toceffb697p0u) == 4 && offsetof(gm_toceffb697p0u, f0) == 0 && offsetof(gm_toceffb697p0u, f1) == 12, "layout of `?Span`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { gm_trqfvmjtt4sij f0; gm_ti1pf1a08scv7 f1; gm_trqfvmjtt4sij f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; } gm_tsh0kt6bu03r6;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_trqfvmjtt4sij f1; } gm_tsu0mic7gtnv6;
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; gm_ts6oqppjh0ba3 f2; gm_ts6oqppjh0ba3 f3; gm_ts6oqppjh0ba3 f4; gm_ts6oqppjh0ba3 f5; gm_ts6oqppjh0ba3 f6; gm_ts6oqppjh0ba3 f7; } gm_tv78bma7gi894;
typedef struct { void * f0; gm_tsh0kt6bu03r6 f1; gm_trqfvmjtt4sij f2; gm_b16_8 f3; uint32_t f4; uint8_t pe[4]; } gm_t1hm18no97bu5;
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t3fcbuehh3bs2) == 32 && _Alignof(gm_t3fcbuehh3bs2) == 8 && offsetof(gm_t3fcbuehh3bs2, f0) == 0 && offsetof(gm_t3fcbuehh3bs2, f1) == 8, "layout of `TokenKind`");
typedef struct { gm_t1s75i08qtptd f0; gm_t08olq97rscn3 f1; gm_t79rbdv4rafe5 f2; } gm_t43d6nbdfap6p;
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { gm_tnvnsr1bfvtbd f0; } gm_t5jnq73fben73;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; void * v1; gm_tlcl4u558l6p5 v2; void * v3; void * v4; void * v5; gm_tagc77imt2chm v6; gm_b16_8 v7; } f1; } gm_t672h5ilhuiqu;
_Static_assert(sizeof(gm_t7bjbmukv26e7) == 64 && _Alignof(gm_t7bjbmukv26e7) == 8 && offsetof(gm_t7bjbmukv26e7, f0) == 0 && offsetof(gm_t7bjbmukv26e7, f1) == 8 && offsetof(gm_t7bjbmukv26e7, f2) == 24 && offsetof(gm_t7bjbmukv26e7, f3) == 48, "layout of `WhenItems`");
_Static_assert(sizeof(gm_t99vmhfllumbh) == 72 && _Alignof(gm_t99vmhfllumbh) == 8 && offsetof(gm_t99vmhfllumbh, f0) == 0 && offsetof(gm_t99vmhfllumbh, f1) == 32 && offsetof(gm_t99vmhfllumbh, f2) == 48 && offsetof(gm_t99vmhfllumbh, f3) == 56, "layout of `Clause`");
_Static_assert(sizeof(gm_t9ldr1q5hn9fq) == 4 && _Alignof(gm_t9ldr1q5hn9fq) == 1 && offsetof(gm_t9ldr1q5hn9fq, f0) == 0 && offsetof(gm_t9ldr1q5hn9fq, f1) == 2, "layout of `(BinOp, BinOp)`");
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_tapdr2ag17fh7) == 48 && _Alignof(gm_tapdr2ag17fh7) == 8 && offsetof(gm_tapdr2ag17fh7, f0) == 0 && offsetof(gm_tapdr2ag17fh7, f1) == 8, "layout of `WhenElse`");
_Static_assert(sizeof(gm_tb9j2bleq9j8f) == 24 && _Alignof(gm_tb9j2bleq9j8f) == 4 && offsetof(gm_tb9j2bleq9j8f, f0) == 0 && offsetof(gm_tb9j2bleq9j8f, f1) == 1 && offsetof(gm_tb9j2bleq9j8f, f2) == 4 && offsetof(gm_tb9j2bleq9j8f, f3) == 20 && offsetof(gm_tb9j2bleq9j8f, f4) == 21 && offsetof(gm_tb9j2bleq9j8f, f5) == 22, "layout of `(mutable: bool, typed: bool, op: ?Span, keep_mutable: bool, fn_lit: bool, uninit: bool)`");
_Static_assert(sizeof(gm_tcfiotghd1s5k) == 88 && _Alignof(gm_tcfiotghd1s5k) == 8 && offsetof(gm_tcfiotghd1s5k, f0) == 0 && offsetof(gm_tcfiotghd1s5k, f1) == 24 && offsetof(gm_tcfiotghd1s5k, f2) == 40 && offsetof(gm_tcfiotghd1s5k, f3) == 80, "layout of `TestDecl`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_tgqc207d6ne28) == 40 && _Alignof(gm_tgqc207d6ne28) == 8 && offsetof(gm_tgqc207d6ne28, f0) == 0 && offsetof(gm_tgqc207d6ne28, f1) == 32, "layout of `?LabelUse`");
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
_Static_assert(sizeof(gm_tjsp7bhdn2e8j) == 3 && _Alignof(gm_tjsp7bhdn2e8j) == 1 && offsetof(gm_tjsp7bhdn2e8j, f0) == 0 && offsetof(gm_tjsp7bhdn2e8j, f1) == 1, "layout of `AssignOp`");
_Static_assert(sizeof(gm_tkacitepg5fk0) == 72 && _Alignof(gm_tkacitepg5fk0) == 8 && offsetof(gm_tkacitepg5fk0, f0) == 0 && offsetof(gm_tkacitepg5fk0, f1) == 32 && offsetof(gm_tkacitepg5fk0, f2) == 56, "layout of `Attribute`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tm4pc0emhrv1g;
_Static_assert(sizeof(gm_tnvnsr1bfvtbd) == 40 && _Alignof(gm_tnvnsr1bfvtbd) == 8 && offsetof(gm_tnvnsr1bfvtbd, f0) == 0 && offsetof(gm_tnvnsr1bfvtbd, f1) == 32, "layout of `?(span: Span, text: string)`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_tsh0kt6bu03r6) == 224 && _Alignof(gm_tsh0kt6bu03r6) == 8 && offsetof(gm_tsh0kt6bu03r6, f0) == 0 && offsetof(gm_tsh0kt6bu03r6, f1) == 40 && offsetof(gm_tsh0kt6bu03r6, f2) == 104 && offsetof(gm_tsh0kt6bu03r6, f3) == 144 && offsetof(gm_tsh0kt6bu03r6, f4) == 184, "layout of `FileFacts`");
_Static_assert(sizeof(gm_tsu0mic7gtnv6) == 56 && _Alignof(gm_tsu0mic7gtnv6) == 8 && offsetof(gm_tsu0mic7gtnv6, f0) == 0 && offsetof(gm_tsu0mic7gtnv6, f1) == 16, "layout of `Allow`");
_Static_assert(sizeof(gm_tv78bma7gi894) == 16 && _Alignof(gm_tv78bma7gi894) == 1 && offsetof(gm_tv78bma7gi894, f0) == 0 && offsetof(gm_tv78bma7gi894, f1) == 2 && offsetof(gm_tv78bma7gi894, f2) == 4 && offsetof(gm_tv78bma7gi894, f3) == 6 && offsetof(gm_tv78bma7gi894, f4) == 8 && offsetof(gm_tv78bma7gi894, f5) == 10 && offsetof(gm_tv78bma7gi894, f6) == 12 && offsetof(gm_tv78bma7gi894, f7) == 14, "layout of `(BinOp, BinOp, BinOp, BinOp, BinOp, BinOp, BinOp, BinOp)`");
_Static_assert(sizeof(gm_t1hm18no97bu5) == 296 && _Alignof(gm_t1hm18no97bu5) == 8 && offsetof(gm_t1hm18no97bu5, f0) == 0 && offsetof(gm_t1hm18no97bu5, f1) == 8 && offsetof(gm_t1hm18no97bu5, f2) == 232 && offsetof(gm_t1hm18no97bu5, f3) == 272 && offsetof(gm_t1hm18no97bu5, f4) == 288, "layout of `Walk`");
_Static_assert(sizeof(gm_t43d6nbdfap6p) == 112 && _Alignof(gm_t43d6nbdfap6p) == 8 && offsetof(gm_t43d6nbdfap6p, f0) == 0 && offsetof(gm_t43d6nbdfap6p, f1) == 40 && offsetof(gm_t43d6nbdfap6p, f2) == 72, "layout of `WhileStmt`");
_Static_assert(sizeof(gm_t5jnq73fben73) == 40 && _Alignof(gm_t5jnq73fben73) == 8 && offsetof(gm_t5jnq73fben73, f0) == 0, "layout of `(fix: ?(at: Span, to: string))`");
_Static_assert(sizeof(gm_t672h5ilhuiqu) == 40 && _Alignof(gm_t672h5ilhuiqu) == 8 && offsetof(gm_t672h5ilhuiqu, f0) == 0 && offsetof(gm_t672h5ilhuiqu, f1) == 8, "layout of `PatternKind`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t672h5ilhuiqu f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tchftectkig9o;
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tb9j2bleq9j8f v0; gm_tbgd14esf0jvi v1; gm_t5jnq73fben73 v2; } f1; } gm_tl5vm0tcqvdvb;
_Static_assert(sizeof(gm_tm4pc0emhrv1g) == 48 && _Alignof(gm_tm4pc0emhrv1g) == 8 && offsetof(gm_tm4pc0emhrv1g, f0) == 0 && offsetof(gm_tm4pc0emhrv1g, f1) == 32, "layout of `Token`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_tl5vm0tcqvdvb f1; } gm_t6f8pitfstc4f;
_Static_assert(sizeof(gm_tchftectkig9o) == 64 && _Alignof(gm_tchftectkig9o) == 8 && offsetof(gm_tchftectkig9o, f0) == 0 && offsetof(gm_tchftectkig9o, f1) == 8 && offsetof(gm_tchftectkig9o, f2) == 48, "layout of `Pattern`");
typedef struct { gm_tchftectkig9o f0; void * f1; } gm_tcjm0mtpapvvu;
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
typedef struct { gm_tchftectkig9o f0; void * f1; gm_t9qkh0rsooc8d f2; uint8_t p3[7]; void * f3; } gm_tjq46te6nlq77;
_Static_assert(sizeof(gm_tl5vm0tcqvdvb) == 48 && _Alignof(gm_tl5vm0tcqvdvb) == 8 && offsetof(gm_tl5vm0tcqvdvb, f0) == 0 && offsetof(gm_tl5vm0tcqvdvb, f1) == 8, "layout of `Site`");
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
_Static_assert(sizeof(gm_t6f8pitfstc4f) == 64 && _Alignof(gm_t6f8pitfstc4f) == 8 && offsetof(gm_t6f8pitfstc4f, f0) == 0 && offsetof(gm_t6f8pitfstc4f, f1) == 16, "layout of `Slot(Span, Site)`");
typedef struct { gm_t1s75i08qtptd f0; gm_t5si4verbkncp f1; uint8_t f2; uint8_t pe[7]; } gm_t73fjcitlc1g0;
_Static_assert(sizeof(gm_tcjm0mtpapvvu) == 72 && _Alignof(gm_tcjm0mtpapvvu) == 8 && offsetof(gm_tcjm0mtpapvvu, f0) == 0 && offsetof(gm_tcjm0mtpapvvu, f1) == 64, "layout of `(pat: Pattern, value: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcjm0mtpapvvu v0; void * v1; } f1; } gm_tdbtfpmsagqs6;
_Static_assert(sizeof(gm_tjq46te6nlq77) == 88 && _Alignof(gm_tjq46te6nlq77) == 8 && offsetof(gm_tjq46te6nlq77, f0) == 0 && offsetof(gm_tjq46te6nlq77, f1) == 64 && offsetof(gm_tjq46te6nlq77, f2) == 72 && offsetof(gm_tjq46te6nlq77, f3) == 80, "layout of `PatBinding`");
typedef struct { gm_t08olq97rscn3 f0; gm_t5si4verbkncp f1; } gm_tjtk8h3nu7tan;
_Static_assert(sizeof(gm_t73fjcitlc1g0) == 144 && _Alignof(gm_t73fjcitlc1g0) == 8 && offsetof(gm_t73fjcitlc1g0, f0) == 0 && offsetof(gm_t73fjcitlc1g0, f1) == 40 && offsetof(gm_t73fjcitlc1g0, f2) == 136, "layout of `TupleElem`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v0; gm_tjtk8h3nu7tan v1; gm_t5si4verbkncp v2; } f1; } gm_t7gks08e82ne4;
_Static_assert(sizeof(gm_tdbtfpmsagqs6) == 80 && _Alignof(gm_tdbtfpmsagqs6) == 8 && offsetof(gm_tdbtfpmsagqs6, f0) == 0 && offsetof(gm_tdbtfpmsagqs6, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tjtk8h3nu7tan) == 128 && _Alignof(gm_tjtk8h3nu7tan) == 8 && offsetof(gm_tjtk8h3nu7tan, f0) == 0 && offsetof(gm_tjtk8h3nu7tan, f1) == 32, "layout of `(name: Ident, value: Expr)`");
_Static_assert(sizeof(gm_t7gks08e82ne4) == 136 && _Alignof(gm_t7gks08e82ne4) == 8 && offsetof(gm_t7gks08e82ne4, f0) == 0 && offsetof(gm_t7gks08e82ne4, f1) == 8, "layout of `ArgKind`");
typedef struct { gm_t7gks08e82ne4 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tghiimnea794m;
_Static_assert(sizeof(gm_tghiimnea794m) == 152 && _Alignof(gm_tghiimnea794m) == 8 && offsetof(gm_tghiimnea794m, f0) == 0 && offsetof(gm_tghiimnea794m, f1) == 136, "layout of `Arg`");
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_binding_op_gcp8f8i {
    gm_frame h;
    gm_toceffb697p0u ret;
};
struct gm_fr_binding_stmt_80l1chq {
    gm_frame h;
    gm_tl5vm0tcqvdvb l10; /* site */
    gm_b0_1 ret;
};
struct gm_fr_block_btrailr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_capture_abs7k4r {
    gm_frame h;
    gm_tnvnsr1bfvtbd l4; /* fix */
    gm_b0_1 ret;
};
struct gm_fr_cond_e0272rd {
    gm_frame h;
    gm_tdbtfpmsagqs6 l5; /* part */
    gm_tchftectkig9o l6; /* pat */
    gm_b0_1 ret;
};
struct gm_fr_contains_57n7jqd {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_declared_kind_4vgnqmf {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_dedent_aa5vbel {
    gm_frame h;
    uint64_t l3; /* shift */
    gm_trqfvmjtt4sij l4; /* out */
    uint8_t l5; /* first */
    gm_b16_8 ret;
    gm_b0_1 w0;
};
struct gm_fr_empty_slice_1th396a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_9f3suev {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_kqiv2v5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_n5n7pq1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qbupbr6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r81t436 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r9g5q6n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_2955pua {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_7vhp3qo {
    gm_frame h;
    gm_tl5vm0tcqvdvb l2; /* default */
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_expr_3limf78 {
    gm_frame h;
    void * l0; /* w */
    gm_t4gut2c9fj1kt l9; /* d */
    gm_tjmgfr376jbv2 l10; /* x */
    gm_t99vmhfllumbh l17; /* c */
    gm_tndsf0a4f4lj0 l22; /* arm */
    gm_t79rbdv4rafe5 l36; /* b */
    gm_t4gut2c9fj1kt l40; /* d */
    gm_tchr52g0ema53 l41; /* b */
    gm_t1s75i08qtptd l43; /* label */
    gm_b0_1 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_file_facts_tdo30n8 {
    gm_frame h;
    gm_tsh0kt6bu03r6 ret;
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
struct gm_fr_find_hashed_67304ti {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_b1hf3tu_4 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_63 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_lit_hd5tsqt {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* labels */
    gm_t79rbdv4rafe5 l3; /* b */
    gm_b0_1 ret;
};
struct gm_fr_fn_njv9bd1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_gc90qnl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_1vkmnih {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h13dbf2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jm2cnr1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_uiq3pfi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_81srcpr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_ffgu6bs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hash_map_2auo7cg {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_is_constant_call_vj2jgti {
    gm_frame h;
    gm_tghiimnea794m l4; /* a */
    gm_t5si4verbkncp l5; /* x */
    gm_t5si4verbkncp l6; /* x */
    gm_t73fjcitlc1g0 l10; /* el */
    uint8_t ret;
};
struct gm_fr_is_literal_9ac2fdt {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_space_uen38t5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_item_a3ennq0 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* allowed */
    gm_tkacitepg5fk0 l5; /* a */
    gm_t5si4verbkncp l9; /* e */
    gm_tkacitepg5fk0 l13; /* a */
    gm_t5si4verbkncp l17; /* e */
    gm_t4gut2c9fj1kt l20; /* d */
    gm_tv2uf4leil5hq l21; /* b */
    gm_t7bjbmukv26e7 l24; /* wh */
    gm_t99vmhfllumbh l35; /* c */
    gm_tcfiotghd1s5k l36; /* t */
    gm_b0_1 ret;
};
struct gm_fr_key_eq_7nhp7gb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_d5vn1ip {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_hj5j24t {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_odgtuo9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_lint_diag_4vra4qu {
    gm_frame h;
    gm_t4gut2c9fj1kt ret;
};
struct gm_fr_lint_eo1tub5 {
    gm_frame h;
    gm_t4gut2c9fj1kt l3; /* d */
    gm_t4gut2c9fj1kt ret;
};
struct gm_fr_list_7s4om10 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_fu17r8d {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_prbqo9j {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uaa66su {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_mentions_4p99unq {
    gm_frame h;
    gm_tm4pc0emhrv1g l9; /* t */
    uint8_t ret;
};
struct gm_fr_names_in_1jbgo4k {
    gm_frame h;
    gm_tm4pc0emhrv1g l5; /* t */
    gm_b0_1 ret;
};
struct gm_fr_paren_unless_simple_mhajkgl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_pattern_8qtr7os {
    gm_frame h;
    gm_tl5vm0tcqvdvb l4; /* site */
    gm_b0_1 ret;
};
struct gm_fr_pop_h4mkmpb {
    gm_frame h;
    gm_tgqc207d6ne28 ret;
};
struct gm_fr_pop_label_0jfjsf5 {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* label */
    gm_t4gut2c9fj1kt l9; /* d */
    gm_b0_1 ret;
};
struct gm_fr_push_0mk7udh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_amge2t0 {
    gm_frame h;
    gm_tsu0mic7gtnv6 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_em9e1kh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_l0e5v4c {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_push_l0rgbjf {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_label_hn6s4vp {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* label */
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
struct gm_fr_put_amueool {
    gm_frame h;
    gm_tl5vm0tcqvdvb l2; /* v */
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
struct gm_fr_regrow_kfs9rll {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_r8ccoha {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_usnqfd3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_v0p8ic9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rule_scmud9h {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_shrink_to_hi_5bdve33 {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_sig_fn4opan {
    gm_frame h;
    gm_tf2orqcrphmek l5; /* p */
    gm_b0_1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_stmt_j3ls0p3 {
    gm_frame h;
    gm_tv2uf4leil5hq l2; /* binding */
    gm_t43d6nbdfap6p l12; /* wl */
    gm_tdbtfpmsagqs6 l15; /* part */
    gm_tjq46te6nlq77 l17; /* b */
    gm_tchftectkig9o l19; /* pat */
    gm_t79rbdv4rafe5 l22; /* b */
    gm_b0_1 ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_text_kspioh6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_unused_local_decl_2l8feim {
    gm_frame h;
    gm_tv2uf4leil5hq l3; /* b */
    gm_t4gut2c9fj1kt l6; /* d */
    gm_b0_1 ret;
};
struct gm_fr_use_label_8j0qqam {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* label */
    gm_b0_1 ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_walk_file_do4uq8b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_walk_tech5q5 {
    gm_frame h;
    gm_t1hm18no97bu5 ret;
};
struct gm_fr_warning_q0m5jjs {
    gm_frame h;
    gm_t4gut2c9fj1kt l2; /* d */
    gm_t4gut2c9fj1kt ret;
};
struct gm_fr_when_stmt_qbi9l8v {
    gm_frame h;
    gm_tapdr2ag17fh7 l2; /* els */
    gm_t79rbdv4rafe5 l3; /* b */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbqb4gb1d92(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
inline bool gm_eqlv5i3f25jk(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_toceffb697p0u gm_f_binding_op_gcp8f8i(void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_binding_stmt_80l1chq(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_binding_stmt_80l1chq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_btrailr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_btrailr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_capture_abs7k4r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_capture_abs7k4r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_name_hf7dide(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_name_hf7dide_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_cond_e0272rd(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_cond_e0272rd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_57n7jqd(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) void gm_f_declared_kind_4vgnqmf(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_declared_kind_4vgnqmf_c(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_dedent_aa5vbel(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_dedent_aa5vbel_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1th396a(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_9f3suev(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_kqiv2v5(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n5n7pq1(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qbupbr6(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r9g5q6n(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_2955pua(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_2955pua_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_7vhp3qo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_7vhp3qo_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_expr_3limf78(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_expr_3limf78_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_file_facts_tdo30n8(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_file_facts_tdo30n8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_722uua4(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_2buf226(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_67304ti(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_4(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_63(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_lit_hd5tsqt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_lit_hd5tsqt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_njv9bd1(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_gc90qnl(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_gc90qnl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_for_each_child_tkrfoqu(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1vkmnih(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1vkmnih_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h13dbf2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h13dbf2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jm2cnr1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jm2cnr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uiq3pfi(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uiq3pfi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_81srcpr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_81srcpr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ffgu6bs(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ffgu6bs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) void gm_f_hash_map_2auo7cg(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_2auo7cg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_if_expr_k16f2n5(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_if_expr_k16f2n5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_hdeg351(gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_builtin_type_name_v5ttoka(gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_is_constant_call_vj2jgti(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_literal_9ac2fdt(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_space_uen38t5(uint8_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_item_a3ennq0(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_item_a3ennq0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_d5vn1ip(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_hj5j24t(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_lint_diag_4vra4qu(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_lint_diag_4vra4qu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_lint_eo1tub5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_lint_eo1tub5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lint_rule_o3ccae1(gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_list_7s4om10(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7s4om10_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fu17r8d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fu17r8d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uaa66su(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uaa66su_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) uint8_t gm_f_mentions_4p99unq(void * a0, gm_b16_8 a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_names_in_1jbgo4k(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_names_in_1jbgo4k_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_paren_at_av727r5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, uint8_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_paren_at_av727r5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, uint8_t a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_paren_unless_simple_mhajkgl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_paren_unless_simple_mhajkgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_pattern_8qtr7os(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_pattern_8qtr7os_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_h4mkmpb(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_pop_label_0jfjsf5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_pop_label_0jfjsf5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_amge2t0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_amge2t0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_em9e1kh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_em9e1kh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_l0e5v4c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_l0e5v4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l0rgbjf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l0rgbjf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_label_hn6s4vp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_label_hn6s4vp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_amueool(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_amueool_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kfs9rll(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kfs9rll_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r8ccoha(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r8ccoha_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_usnqfd3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_usnqfd3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_rule_scmud9h(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_shrink_to_hi_5bdve33(gm_cseahvg8v7p0vs a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_sig_fn4opan(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_sig_fn4opan_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s6d4v7m(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_smivkkg(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_stmt_j3ls0p3(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_stmt_j3ls0p3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_style_fn_s0c9kjv(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_style_fn_s0c9kjv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_text_kspioh6(void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_top_level_name_dv4kpc9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_top_level_name_dv4kpc9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_179crak(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_typed_constant_uh2iipn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_typed_constant_uh2iipn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_unused_local_decl_2l8feim(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_unused_local_decl_2l8feim_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_use_label_8j0qqam(void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_use_label_8j0qqam_c(void * a0, gm_t1s75i08qtptd a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_walk_file_do4uq8b(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_walk_file_do4uq8b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_walk_tech5q5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_walk_tech5q5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_warning_q0m5jjs(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_warning_q0m5jjs_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_stmt_qbi9l8v(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_stmt_qbi9l8v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashff85ac10o3(const uint8_t *v, uint64_t h);
extern void *const gm_hllmhv56ppkl[];
extern void *const gm_hllmhv56ppkl_sso7d0d[];
extern const uint8_t gm_s0mchol17raon[21];
extern const uint8_t gm_s0nf1rg04f3m5[4];
extern const uint8_t gm_s1o0cl13ab3oc[18];
extern const uint8_t gm_s2737i1iq57nf[5];
extern const uint8_t gm_s277jq8ulrihr[7];
extern const uint8_t gm_s2kg2oqqdqf2r[23];
extern const uint8_t gm_s3i3n5bvpvmmi[16];
extern const uint8_t gm_s5cr5924ev095[65];
extern const uint8_t gm_s5gkblcfbl1mv[121];
extern const uint8_t gm_s6vg88ce880ha[13];
extern const uint8_t gm_s71j6n6s8up14[17];
extern const uint8_t gm_s91c3em0lmpov[37];
extern const uint8_t gm_s9ln4rnb6talr[4];
extern const uint8_t gm_sc06resjcdhg4[19];
extern const uint8_t gm_sci6hkonrjrne[19];
extern const uint8_t gm_seqndsmrihepc[10];
extern const uint8_t gm_setf6r1vff4qq[15];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfqk3rro4g7t0[2];
extern const uint8_t gm_sfr3tv65k63d4[16];
extern const uint8_t gm_sgbumttiou4de[8];
extern const uint8_t gm_sgrap32255cto[47];
extern const uint8_t gm_shfvspt8ngibo[19];
extern const uint8_t gm_shge5n743ua4h[3];
extern const uint8_t gm_sium1s93t7o1a[19];
extern const uint8_t gm_sjg1ri23hm753[6];
extern const uint8_t gm_sjuj50mlj6mg0[14];
extern const uint8_t gm_sk754mj3p1el6[2];
extern const uint8_t gm_skr6p9lfc5ftp[11];
extern const uint8_t gm_slb6cj7ndgvdm[6];
extern const uint8_t gm_sm8obe455p2d9[3];
extern const uint8_t gm_smh4q1ndijmcf[39];
extern const uint8_t gm_snh86nvrv0us3[19];
extern const uint8_t gm_snvqfpv571j0h[32];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_sob1n7uh7kpps[14];
extern const uint8_t gm_spic2fa42u00e[19];
extern const uint8_t gm_spn8bpm132g2m[19];
extern const uint8_t gm_sq0dqiq83b924[9];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src10tru552hn49[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_srs1vrn2uaams[2];
extern const uint8_t gm_ss67f0gmfen1m[3];
extern const uint8_t gm_ssa2crodel6ih[29];
extern const uint8_t gm_suftpl3n8736g[5];
extern const uint8_t gm_sv7dgo8dqnob9[24];
extern const gm_tmpl gm_tplld0dt78h0tum;
extern const gm_tmpl gm_tplm16s64mnihe4;
extern const gm_tmpl gm_tplnh359qrng71h;
extern const gm_tmpl gm_tplqfu63ajpo70a;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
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
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline bool gm_eqlv5i3f25jk(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1th396a(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_1th396a F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 184)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_9f3suev(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_9f3suev F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_kqiv2v5(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_kqiv2v5 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 64)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n5n7pq1(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_n5n7pq1 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qbupbr6(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qbupbr6 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_r81t436 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 12)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r9g5q6n(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_r9g5q6n F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 120)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_2955pua_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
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
        gm_b0_1 t29 = gm_f_grow_ffgu6bs_sso7d0d((void *)NULL, cx, NULL, t28);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_7vhp3qo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2) {
    struct gm_fr_entry_7vhp3qo F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 629u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_hj5j24t(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_67304ti(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 64);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 64) + 16);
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
        gm_b0_1 t29 = gm_f_grow_81srcpr((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 64);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        gm_tl874t2atnlh3 t63 = gm_l1;
        gm_tl5vm0tcqvdvb t64 = GM_LD(gm_tl5vm0tcqvdvb, ((uint8_t *)a2));
        gm_t6f8pitfstc4f t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_tl5vm0tcqvdvb, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_t6f8pitfstc4f, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_7vhp3qo_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2) {
    struct gm_fr_entry_7vhp3qo F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 629u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_hj5j24t(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_67304ti(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 64);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 64) + 16);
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
        gm_b0_1 t29 = gm_f_grow_81srcpr_sso7d0d((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 64);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        gm_tl874t2atnlh3 t63 = gm_l1;
        gm_tl5vm0tcqvdvb t64 = GM_LD(gm_tl5vm0tcqvdvb, ((uint8_t *)a2));
        gm_t6f8pitfstc4f t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_tl5vm0tcqvdvb, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_t6f8pitfstc4f, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_67304ti(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_67304ti F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 64);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_d5vn1ip(t60, t61);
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_63(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_63 F;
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
    uint64_t t6 = gm_f_key_hash_hj5j24t(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_njv9bd1(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_njv9bd1 F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_expr_3limf78 *)((&F.h)->up))->l0));
    void * t3 = gm_l0;
    gm_b0_1 t4 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1vkmnih(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_1vkmnih F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_suftpl3n8736g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqfu63ajpo70a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1vkmnih_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_1vkmnih F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_suftpl3n8736g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqfu63ajpo70a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h13dbf2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h13dbf2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2kg2oqqdqf2r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplm16s64mnihe4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h13dbf2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h13dbf2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2kg2oqqdqf2r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplm16s64mnihe4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jm2cnr1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jm2cnr1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssa2crodel6ih));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplld0dt78h0tum), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jm2cnr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jm2cnr1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssa2crodel6ih));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplld0dt78h0tum), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uiq3pfi(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_uiq3pfi F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_snvqfpv571j0h));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(31));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnh359qrng71h), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uiq3pfi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_uiq3pfi F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_snvqfpv571j0h));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(31));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnh359qrng71h), t2);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_81srcpr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_81srcpr F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)64ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_63));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_81srcpr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_81srcpr F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)64ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_63));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ffgu6bs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_ffgu6bs F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_4));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_2auo7cg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_2auo7cg F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_kqiv2v5();
    gm_b16_8 t3 = gm_f_empty_slice_ijtp9lo();
    gm_l1 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    void * t5 = t4;
    uint64_t t6 = gm_l0;
    gm_t3mf58gv9kf3n t7 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 0), t2);
    GM_ST(void *, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 16), t5);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 32), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 40), t6);
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 48), t7);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_d5vn1ip(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_d5vn1ip F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 117u);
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
    gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)t11));
    void * t13 = gm_l1;
    gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)t13));
    uint8_t t15 = (gm_eqff85ac10o3(((uint8_t *)&t12), ((uint8_t *)&t14)));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_hj5j24t(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_hj5j24t F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 133u);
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
    gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hashff85ac10o3(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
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
inline __attribute__((aligned(4))) void gm_f_lint_diag_4vra4qu(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_lint_diag_4vra4qu F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* code */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tl874t2atnlh3 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_f_lint_eo1tub5((void *)&(*(gm_t4gut2c9fj1kt *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_lint_diag_4vra4qu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_lint_diag_4vra4qu F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* code */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tl874t2atnlh3 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_f_lint_eo1tub5_sso7d0d((void *)&(*(gm_t4gut2c9fj1kt *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_lint_eo1tub5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_lint_eo1tub5 F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* code */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_tl874t2atnlh3 t2 = gm_l0;
        gm_b16_8 t3 = gm_l2;
        gm_f_warning_q0m5jjs((void *)&F.l3, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t4 = gm_l1;
        gm_th2lqbo77pvsc t5;
        GM_ST(uint8_t, (uint8_t *)&t5 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t5 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t5 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t5), t4);
        ((uint8_t *)&t5)[16] = 1;
        GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 160), t5);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l3), 184);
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
inline __attribute__((aligned(4))) void gm_f_lint_eo1tub5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_lint_eo1tub5 F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* code */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_tl874t2atnlh3 t2 = gm_l0;
        gm_b16_8 t3 = gm_l2;
        gm_f_warning_q0m5jjs_sso7d0d((void *)&F.l3, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t4 = gm_l1;
        gm_th2lqbo77pvsc t5;
        GM_ST(uint8_t, (uint8_t *)&t5 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t5 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t5 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t5), t4);
        ((uint8_t *)&t5)[16] = 1;
        GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 160), t5);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l3), 184);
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
inline __attribute__((aligned(4))) void gm_f_list_7s4om10(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7s4om10 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r81t436();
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
inline __attribute__((aligned(4))) void gm_f_list_7s4om10_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7s4om10 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r81t436();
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
inline __attribute__((aligned(4))) void gm_f_list_fu17r8d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fu17r8d F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_9f3suev();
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
inline __attribute__((aligned(4))) void gm_f_list_fu17r8d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fu17r8d F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_9f3suev();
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
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_prbqo9j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_1th396a();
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
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_prbqo9j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_1th396a();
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
inline __attribute__((aligned(4))) void gm_f_list_uaa66su(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uaa66su F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_n5n7pq1();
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
inline __attribute__((aligned(4))) void gm_f_list_uaa66su_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uaa66su F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_n5n7pq1();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_h4mkmpb(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_h4mkmpb F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    gm_t16on0i8enr1i gm_l2; /* x */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l1 = t3;
    uint64_t t4 = gm_l1;
    uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
    if (t5) {
        memset(&(*(gm_tgqc207d6ne28 *)gm_out), 0, sizeof (*(gm_tgqc207d6ne28 *)gm_out));
        goto gm_fdone;
    }
    {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
        uint64_t t9 = gm_l1;
        uint64_t x12 = t9;
        uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
        uint64_t t13 = r10;
        if ((uintptr_t)t13 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t13, t8, gm_srcrgc9bkquf6nr, 148, 10);
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)t7) + (uintptr_t)t13 * 32), 32);
    }
    void * t14 = gm_l0;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t15) + 8));
    uint64_t t18 = gm_l1;
    uint64_t x21 = t18;
    uint64_t r19 = (uint64_t)(x21 - ((uint64_t)1ULL)); bool o20 = r19 > x21;
    if (o20) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t22 = r19;
    uint64_t t23 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t24 = (uintptr_t)t22;
    if (t23 > t24 || t24 > (uintptr_t)t17) gm_trap_slice(t23, t24, t17, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t25 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_t16on0i8enr1i t27 = GM_LD(gm_t16on0i8enr1i, ((uint8_t *)&gm_l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tgqc207d6ne28 *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tgqc207d6ne28 *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tgqc207d6ne28 *)gm_out) + 36, 0);
        GM_ST(gm_t16on0i8enr1i, ((uint8_t *)&(*(gm_tgqc207d6ne28 *)gm_out)), t27);
        ((uint8_t *)&(*(gm_tgqc207d6ne28 *)gm_out))[32] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_0mk7udh F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_r81t436();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_v0p8ic9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_0mk7udh F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_r81t436();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_v0p8ic9_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_amge2t0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_amge2t0 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_9f3suev();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_usnqfd3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)a1), 56);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_amge2t0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_amge2t0 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_9f3suev();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_usnqfd3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)a1), 56);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_em9e1kh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_em9e1kh F;
    void * gm_l0; /* l */
    gm_t16on0i8enr1i gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_n5n7pq1();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_r8ccoha((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)a1), 32);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_em9e1kh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_em9e1kh F;
    void * gm_l0; /* l */
    gm_t16on0i8enr1i gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_n5n7pq1();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_r8ccoha_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)a1), 32);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_l0e5v4c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l0e5v4c F;
    void * gm_l0; /* w */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_l0rgbjf((void *)NULL, cx, NULL, t3, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_l0e5v4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l0e5v4c F;
    void * gm_l0; /* w */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_l0rgbjf_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l0rgbjf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l0rgbjf F;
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
        gm_b16_8 t9 = gm_f_empty_slice_1th396a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_kfs9rll((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 184), ((uint8_t *)&F.l1), 184);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 184)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l0rgbjf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l0rgbjf F;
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
        gm_b16_8 t9 = gm_f_empty_slice_1th396a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_kfs9rll_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 184), ((uint8_t *)&F.l1), 184);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 184)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_label_hn6s4vp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_label_hn6s4vp F;
    void * gm_l0; /* w */
    gm_t08olq97rscn3 gm_l2; /* l */
    GM_STACK_CHECK(&F, 117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    uint8_t t2 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
    if (t2) {
        memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 32);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t3 = gm_l0;
    void * t4 = (void *)(((uint8_t *)t3) + 232);
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
    gm_tl874t2atnlh3 t6 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
    gm_t16on0i8enr1i t7;
    GM_ST(uint8_t, (uint8_t *)&t7 + 29, 0);
    GM_ST(uint16_t, (uint8_t *)&t7 + 30, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t5);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t7 + 16), t6);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 28), ((uint8_t)0));
    gm_b0_1 t8 = gm_f_push_em9e1kh((void *)NULL, cx, NULL, t4, &t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_label_hn6s4vp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_label_hn6s4vp F;
    void * gm_l0; /* w */
    gm_t08olq97rscn3 gm_l2; /* l */
    GM_STACK_CHECK(&F, 117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    uint8_t t2 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
    if (t2) {
        memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 32);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t3 = gm_l0;
    void * t4 = (void *)(((uint8_t *)t3) + 232);
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
    gm_tl874t2atnlh3 t6 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
    gm_t16on0i8enr1i t7;
    GM_ST(uint8_t, (uint8_t *)&t7 + 29, 0);
    GM_ST(uint16_t, (uint8_t *)&t7 + 30, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t5);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t7 + 16), t6);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 28), ((uint8_t)0));
    gm_b0_1 t8 = gm_f_push_em9e1kh_sso7d0d((void *)NULL, cx, NULL, t4, &t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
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
    gm_f_entry_2955pua_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_amueool(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2) {
    struct gm_fr_put_amueool F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    {
        void * t2 = gm_l0;
        gm_tl874t2atnlh3 t3 = gm_l1;
        gm_tl5vm0tcqvdvb t4 = GM_LD(gm_tl5vm0tcqvdvb, ((uint8_t *)&F.l2));
        gm_f_entry_7vhp3qo((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        memmove(((uint8_t *)t6), ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_amueool_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2) {
    struct gm_fr_put_amueool F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    {
        void * t2 = gm_l0;
        gm_tl874t2atnlh3 t3 = gm_l1;
        gm_tl5vm0tcqvdvb t4 = GM_LD(gm_tl5vm0tcqvdvb, ((uint8_t *)&F.l2));
        gm_f_entry_7vhp3qo_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        memmove(((uint8_t *)t6), ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kfs9rll(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_kfs9rll F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)184ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kfs9rll_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_kfs9rll F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)184ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r8ccoha(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_r8ccoha F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r8ccoha_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_r8ccoha F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_usnqfd3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_usnqfd3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)56ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_usnqfd3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_usnqfd3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)56ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_v0p8ic9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_v0p8ic9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_rule_scmud9h(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_rule_scmud9h F;
    gm_b16_8 gm_l0; /* name */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_tf5srh4mp4b3i t3 = gm_f_lint_rule_o3ccae1(t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_shrink_to_hi_5bdve33(gm_cseahvg8v7p0vs a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_shrink_to_hi_5bdve33 F;
    gm_tl874t2atnlh3 gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_tl874t2atnlh3, a0);
    uint32_t t2 = GM_LD(uint32_t, ((uint8_t *)&gm_l0));
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 8));
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 8));
    gm_tl874t2atnlh3 t5;
    GM_ST(uint32_t, ((uint8_t *)&t5 + 0), t2);
    GM_ST(uint32_t, ((uint8_t *)&t5 + 4), t3);
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_text_kspioh6(void * a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_text_kspioh6 F;
    void * gm_l0; /* w */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK_SHALLOW(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint32_t t4 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t5 = gm_f_file_o15fqku(t3, t4);
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 16));
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 16) + 8));
    uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t10 = (uintptr_t)t8;
    uint64_t t11 = (uintptr_t)t9;
    if (t10 > t11 || t11 > (uintptr_t)t7) gm_trap_slice(t10, t11, t7, gm_src10tru552hn49, 72, 60);
    uint64_t t12 = ((uintptr_t)t9) - (uintptr_t)t8;
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(((uint8_t *)t6 + (uintptr_t)t8 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(t12));
    F.ret = t13;
    goto gm_fret;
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
inline __attribute__((aligned(4))) void gm_f_walk_tech5q5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_walk_tech5q5 F;
    void * gm_l0; /* sm */
    GM_STACK_CHECK(&F, 312u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tsh0kt6bu03r6 t3;
    gm_f_file_facts_tdo30n8((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t4;
    gm_f_list_uaa66su((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_f_empty_slice_qbupbr6();
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1hm18no97bu5 *)gm_out) + 292, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_t1hm18no97bu5 *)gm_out) + 0), t2);
    GM_ST(gm_tsh0kt6bu03r6, ((uint8_t *)&(*(gm_t1hm18no97bu5 *)gm_out) + 8), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t1hm18no97bu5 *)gm_out) + 232), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t1hm18no97bu5 *)gm_out) + 272), t6);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t1hm18no97bu5 *)gm_out) + 288), ((uint32_t)4294967295ULL));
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
inline __attribute__((aligned(4))) void gm_f_walk_tech5q5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_walk_tech5q5 F;
    void * gm_l0; /* sm */
    GM_STACK_CHECK(&F, 312u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tsh0kt6bu03r6 t3;
    gm_f_file_facts_tdo30n8_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t4;
    gm_f_list_uaa66su_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_f_empty_slice_qbupbr6();
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1hm18no97bu5 *)gm_out) + 292, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_t1hm18no97bu5 *)gm_out) + 0), t2);
    GM_ST(gm_tsh0kt6bu03r6, ((uint8_t *)&(*(gm_t1hm18no97bu5 *)gm_out) + 8), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t1hm18no97bu5 *)gm_out) + 232), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t1hm18no97bu5 *)gm_out) + 272), t6);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t1hm18no97bu5 *)gm_out) + 288), ((uint32_t)4294967295ULL));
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
inline __attribute__((aligned(4))) void gm_f_warning_q0m5jjs(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_warning_q0m5jjs F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* message */
    GM_STACK_CHECK(&F, 57u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_tl874t2atnlh3 t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        gm_f_error_s6hn871((void *)&F.l2, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)1ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2), t4);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 184);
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
inline __attribute__((aligned(4))) void gm_f_warning_q0m5jjs_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_warning_q0m5jjs F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* message */
    GM_STACK_CHECK(&F, 57u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_tl874t2atnlh3 t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        gm_f_error_s6hn871_sso7d0d((void *)&F.l2, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)1ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2), t4);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 184);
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
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h) {
    uint64_t n = GM_LD(uintptr_t, v + 8); const uint8_t *d = GM_LD(void *, v);
    h = gm_mix64(h, n);
    h = gm_mix_bytes(h, d, n);
    return h;
}
inline uint64_t gm_hashff85ac10o3(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 4));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 8));
    return h;
}
inline __attribute__((aligned(4))) gm_toceffb697p0u gm_f_binding_op_gcp8f8i(void * a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_binding_op_gcp8f8i F;
    void * gm_l0; /* w */
    gm_tl874t2atnlh3 gm_l1; /* between */
    gm_b16_8 gm_l2; /* t */
    uint64_t gm_l3; /* off */
    uint32_t gm_l4; /* len */
    uint32_t gm_l5; /* lo */
    GM_STACK_CHECK_SHALLOW(&F, 412u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    uint8_t gm_l6;
    void * t5 = gm_l0;
    gm_tl874t2atnlh3 t6 = gm_l1;
    gm_b16_8 t7 = gm_f_text_kspioh6(t5, GM_CONV(gm_cseahvg8v7p0vs, t6));
    gm_l2 = t7;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t8 = gm_l3;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            void * t11 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint64_t t13 = gm_l3;
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t11) + (uintptr_t)t13 * 1));
            uint8_t t15 = gm_f_is_space_uen38t5(t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                uint64_t t16 = gm_l3;
                uint64_t r17; bool o18 = __builtin_add_overflow(t16, ((uint64_t)1ULL), &r17);
                if (o18) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 178, 52);
                uint64_t t19 = r17;
                gm_l3 = t19;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t20 = gm_l3;
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t22 = (t20 >= t21);
    if (t22) {
        gm_toceffb697p0u t23;
        memset(&t23, 0, sizeof t23);
        F.ret = t23;
        goto gm_fret;
    }
    void * t24 = GM_LD(void *, ((uint8_t *)&gm_l2));
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t26 = gm_l3;
    uint64_t t27 = ((uintptr_t)t25) - (uintptr_t)t26;
    gm_b16_8 t28;
    GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t24 + (uintptr_t)t26 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
    gm_b16_8 t29;
    GM_ST(void *, (uint8_t *)&t29, (void *)(gm_shge5n743ua4h));
    GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(2));
    uint8_t t30 = gm_f_starts_with_6vvt01e(t28, t29);
    if (t30) {
        gm_l6 = ((uint8_t)1);
    } else {
        void * t31 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t33 = gm_l3;
        uint64_t t34 = ((uintptr_t)t32) - (uintptr_t)t33;
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(((uint8_t *)t31 + (uintptr_t)t33 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(t34));
        gm_b16_8 t36;
        GM_ST(void *, (uint8_t *)&t36, (void *)(gm_ss67f0gmfen1m));
        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(2));
        uint8_t t37 = gm_f_starts_with_6vvt01e(t35, t36);
        gm_l6 = t37;
    }
    uint8_t t38 = gm_l6;
    if (t38) {
        gm_l4 = ((uint32_t)2ULL);
    } else {
        gm_l4 = ((uint32_t)1ULL);
    }
    uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    uint64_t t40 = gm_l3;
    if (!((uint64_t)(t40) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src10tru552hn49, 181, 24);
    uint32_t t41 = (uint32_t)t40;
    uint32_t r42; bool o43 = __builtin_add_overflow(t39, t41, &r42);
    if (o43) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 181, 11);
    uint32_t t44 = r42;
    gm_l5 = t44;
    uint32_t t45 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    uint32_t t46 = gm_l5;
    uint32_t t47 = gm_l5;
    uint32_t t48 = gm_l4;
    uint32_t r49; bool o50 = __builtin_add_overflow(t47, t48, &r49);
    if (o50) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 182, 49);
    uint32_t t51 = r49;
    gm_tl874t2atnlh3 t52;
    GM_ST(uint32_t, ((uint8_t *)&t52 + 0), t45);
    GM_ST(uint32_t, ((uint8_t *)&t52 + 4), t46);
    GM_ST(uint32_t, ((uint8_t *)&t52 + 8), t51);
    gm_toceffb697p0u t53;
    GM_ST(uint8_t, (uint8_t *)&t53 + 13, 0);
    GM_ST(uint16_t, (uint8_t *)&t53 + 14, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t53), t52);
    ((uint8_t *)&t53)[12] = 1;
    F.ret = t53;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_binding_stmt_80l1chq(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_binding_stmt_80l1chq F;
    void * gm_l0; /* w */
    void * gm_l1; /* b */
    gm_t08olq97rscn3 gm_l2; /* name */
    void * gm_l3; /* inner */
    void * gm_l4; /* i */
    gm_t9qkh0rsooc8d gm_l5; /* case */
    uint32_t gm_l6; /* from */
    void * gm_l7; /* t */
    gm_toceffb697p0u gm_l8; /* op */
    gm_b16_8 gm_l9; /* init_text */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_t08olq97rscn3 gm_l13; /* n */
    void * gm_l14; /* t */
    GM_STACK_CHECK(&F, 1309u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    void * t26 = gm_l1;
    uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t26) + 8) + 8));
    uint8_t t28 = ((t27 == ((uint64_t)1ULL)));
    if (t28) {
        {
            void * t29 = gm_l1;
            void * t30 = GM_LD(void *, (((uint8_t *)t29) + 8));
            uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t29) + 8) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t31, gm_src10tru552hn49, 135, 17);
            memmove(((uint8_t *)&gm_l2), (((uint8_t *)t30) + (uintptr_t)((uint64_t)0ULL) * 32), 32);
        }
        void * t32 = gm_l1;
        void * t33 = GM_LD(void *, (((uint8_t *)t32) + 40));
        gm_l3 = t33;
        {
            {
                void * t34 = gm_l3;
                uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t34) + 8) + 0));
                uint8_t t36 = (uint8_t)(t35 == ((uint8_t)34ULL));
                if (!t36) {
                    goto gm_lb2;
                }
                void * t37 = GM_LD(void *, (((((uint8_t *)t34) + 8) + 8) + 16));
                gm_l4 = t37;
                void * t38 = gm_l4;
                gm_l3 = t38;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t39 = gm_l1;
        void * t40 = GM_LD(void *, (((uint8_t *)t39) + 40));
        {
            {
                uint8_t t41 = GM_LD(uint8_t, ((((uint8_t *)t40) + 8) + 0));
                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)35ULL));
                if (!t42) {
                    goto gm_lb4;
                }
                gm_l15 = ((uint8_t)1);
                goto gm_lb3;
            }
gm_lb4:;
            {
                gm_l15 = ((uint8_t)0);
                goto gm_lb3;
            }
gm_lb5:;
            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 138, 12);
        }
gm_lb3:;
        uint8_t t43 = gm_l15;
        if (t43) {
            void * t44 = gm_l0;
            gm_b16_8 t45;
            GM_ST(void *, (uint8_t *)&t45, (void *)(gm_sq0dqiq83b924));
            GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(8));
            gm_t9qkh0rsooc8d t46;
            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)1ULL));
            gm_b0_1 t47 = gm_f_check_name_hf7dide((void *)NULL, cx, NULL, t44, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)), t46, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t48 = gm_l3;
            {
                {
                    uint8_t t49 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)31ULL));
                    if (!t50) {
                        goto gm_lb7;
                    }
                    gm_l16 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    uint8_t t51 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)32ULL));
                    if (!t52) {
                        goto gm_lb8;
                    }
                    gm_l16 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    gm_l16 = ((uint8_t)0);
                    goto gm_lb6;
                }
gm_lb9:;
                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 140, 19);
            }
gm_lb6:;
            uint8_t t53 = gm_l16;
            if (t53) {
                void * t54 = gm_l0;
                void * t55 = gm_l1;
                gm_b0_1 t56 = gm_f_top_level_name_dv4kpc9((void *)NULL, cx, NULL, t54, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)), t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            } else {
                void * t57 = gm_l1;
                gm_t9qkh0rsooc8d t58 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t57) + 32));
                uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&t58) + 0));
                uint8_t t60 = (uint8_t)((t59 == ((uint8_t)0ULL)));
                gm_t9qkh0rsooc8d t61;
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)0ULL));
                if (t60) {
                    gm_t9qkh0rsooc8d t62;
                    GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)2ULL));
                    gm_l5 = t62;
                } else {
                    gm_t9qkh0rsooc8d t63;
                    GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)1ULL));
                    gm_l5 = t63;
                }
                void * t64 = gm_l0;
                gm_t9qkh0rsooc8d t65 = gm_l5;
                gm_b16_8 t66;
                GM_ST(void *, (uint8_t *)&t66, (void *)(gm_sjg1ri23hm753));
                GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(5));
                gm_b0_1 t67 = gm_f_check_name_hf7dide((void *)NULL, cx, NULL, t64, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)), t65, t66);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
        uint32_t t68 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 8));
        gm_l6 = t68;
        {
            {
                void * t69 = gm_l1;
                uint8_t t70 = (uint8_t)(GM_LD(void *, (((uint8_t *)t69) + 24)) != 0);
                if (!t70) {
                    goto gm_lb11;
                }
                void * t71 = GM_LD(void *, (((uint8_t *)t69) + 24));
                gm_l7 = t71;
                void * t72 = gm_l7;
                uint32_t t73 = GM_LD(uint32_t, ((((uint8_t *)t72) + 80) + 8));
                gm_l6 = t73;
                goto gm_lb10;
            }
gm_lb11:;
        }
gm_lb10:;
        void * t74 = gm_l0;
        uint32_t t75 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 16));
        uint32_t t76 = gm_l6;
        void * t77 = gm_l1;
        void * t78 = GM_LD(void *, (((uint8_t *)t77) + 40));
        uint32_t t79 = GM_LD(uint32_t, ((((uint8_t *)t78) + 80) + 4));
        gm_tl874t2atnlh3 t80;
        GM_ST(uint32_t, ((uint8_t *)&t80 + 0), t75);
        GM_ST(uint32_t, ((uint8_t *)&t80 + 4), t76);
        GM_ST(uint32_t, ((uint8_t *)&t80 + 8), t79);
        gm_toceffb697p0u t81 = gm_f_binding_op_gcp8f8i(t74, GM_CONV(gm_cseahvg8v7p0vs, t80));
        gm_l8 = t81;
        void * t82 = gm_l0;
        void * t83 = gm_l1;
        void * t84 = GM_LD(void *, (((uint8_t *)t83) + 40));
        gm_tl874t2atnlh3 t85 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t84) + 80));
        gm_b16_8 t86 = gm_f_text_kspioh6(t82, GM_CONV(gm_cseahvg8v7p0vs, t85));
        gm_l9 = t86;
        {
            void * t87 = gm_l1;
            gm_t9qkh0rsooc8d t88 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t87) + 32));
            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&t88) + 0));
            uint8_t t90 = (uint8_t)((t89 == ((uint8_t)1ULL)));
            void * t91 = gm_l1;
            gm_t9qkh0rsooc8d t92;
            GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)1ULL));
            {
                {
                    uint8_t t93 = (uint8_t)(GM_LD(void *, (((uint8_t *)t91) + 24)) != 0);
                    if (t93) {
                        goto gm_lb13;
                    }
                    gm_l17 = ((uint8_t)0);
                    goto gm_lb12;
                }
gm_lb13:;
                {
                    gm_l17 = ((uint8_t)1);
                    goto gm_lb12;
                }
gm_lb14:;
                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 155, 20);
            }
gm_lb12:;
            uint8_t t94 = gm_l17;
            gm_toceffb697p0u t95 = gm_l8;
            void * t96 = gm_l1;
            void * t97 = GM_LD(void *, (((uint8_t *)t96) + 40));
            uint8_t t98 = gm_f_is_literal_9ac2fdt(t97);
            if (t98) {
                gm_l22 = ((uint8_t)1);
            } else {
                void * t99 = gm_l1;
                void * t100 = GM_LD(void *, (((uint8_t *)t99) + 40));
                uint8_t t101 = gm_f_is_constant_call_vj2jgti(t100);
                gm_l22 = t101;
            }
            uint8_t t102 = gm_l22;
            if (t102) {
                gm_l21 = ((uint8_t)1);
            } else {
                gm_b16_8 t103 = gm_l9;
                uint8_t t104 = 0;
                uint8_t t105 = ((uint8_t)64ULL);
                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t103) + 8)); i++) if (gm_eqjmccqdb90f(((uint8_t *)GM_LD(void *, ((uint8_t *)&t103))) + i * 1, ((uint8_t *)&t105))) { t104 = 1; break; }
                uint8_t t106 = (uint8_t)(t104);
                gm_l21 = t106;
            }
            uint8_t t107 = gm_l21;
            if (t107) {
                gm_l20 = ((uint8_t)1);
            } else {
                gm_b16_8 t108 = gm_l9;
                gm_b16_8 t109;
                GM_ST(void *, (uint8_t *)&t109, (void *)(gm_sk754mj3p1el6));
                GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(1));
                uint8_t t110 = gm_f_starts_with_6vvt01e(t108, t109);
                gm_l20 = t110;
            }
            uint8_t t111 = gm_l20;
            if (t111) {
                gm_l19 = ((uint8_t)1);
            } else {
                gm_b16_8 t112 = gm_l9;
                gm_b16_8 t113;
                GM_ST(void *, (uint8_t *)&t113, (void *)(gm_srs1vrn2uaams));
                GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(1));
                uint8_t t114 = gm_f_starts_with_6vvt01e(t112, t113);
                gm_l19 = t114;
            }
            uint8_t t115 = gm_l19;
            if (t115) {
                gm_l18 = ((uint8_t)1);
            } else {
                gm_b16_8 t116 = gm_l9;
                gm_b16_8 t117;
                GM_ST(void *, (uint8_t *)&t117, (void *)(gm_sfqk3rro4g7t0));
                GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(1));
                uint8_t t118 = gm_f_starts_with_6vvt01e(t116, t117);
                gm_l18 = t118;
            }
            uint8_t t119 = gm_l18;
            void * t120 = gm_l1;
            void * t121 = GM_LD(void *, (((uint8_t *)t120) + 40));
            {
                {
                    uint8_t t122 = GM_LD(uint8_t, ((((uint8_t *)t121) + 8) + 0));
                    uint8_t t123 = (uint8_t)(t122 == ((uint8_t)35ULL));
                    if (!t123) {
                        goto gm_lb16;
                    }
                    gm_l23 = ((uint8_t)1);
                    goto gm_lb15;
                }
gm_lb16:;
                {
                    gm_l23 = ((uint8_t)0);
                    goto gm_lb15;
                }
gm_lb17:;
                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 158, 21);
            }
gm_lb15:;
            uint8_t t124 = gm_l23;
            void * t125 = gm_l1;
            void * t126 = GM_LD(void *, (((uint8_t *)t125) + 40));
            gm_tgred596vnmpr t127 = GM_LD(gm_tgred596vnmpr, (((uint8_t *)t126) + 8));
            uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)&t127) + 0));
            uint8_t t129 = (uint8_t)((t128 == ((uint8_t)5ULL)));
            gm_tb9j2bleq9j8f t130;
            GM_ST(uint16_t, (uint8_t *)&t130 + 2, 0);
            GM_ST(uint8_t, (uint8_t *)&t130 + 23, 0);
            GM_ST(uint8_t, ((uint8_t *)&t130 + 0), t90);
            GM_ST(uint8_t, ((uint8_t *)&t130 + 1), t94);
            GM_ST(gm_toceffb697p0u, ((uint8_t *)&t130 + 4), t95);
            GM_ST(uint8_t, ((uint8_t *)&t130 + 20), t119);
            GM_ST(uint8_t, ((uint8_t *)&t130 + 21), t124);
            GM_ST(uint8_t, ((uint8_t *)&t130 + 22), t129);
            gm_tgred596vnmpr t131;
            memset(&t131, 0, sizeof t131);
            GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)5ULL));
            GM_ST(uint8_t, (uint8_t *)&F.l10 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.l10 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.l10 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&F.l10 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&F.l10 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&F.l10 + 0), ((uint8_t)0ULL));
            GM_ST(gm_tb9j2bleq9j8f, ((uint8_t *)&F.l10 + 8), t130);
        }
        {
            void * t132 = gm_l0;
            void * t133 = (void *)((((uint8_t *)t132) + 8) + 40);
            gm_tl874t2atnlh3 t134 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
            gm_b0_1 t135 = gm_f_put_amueool((void *)NULL, cx, NULL, t133, t134, &(*(gm_tl5vm0tcqvdvb *)((uint8_t *)&F.l10)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    } else {
        void * t136 = gm_l1;
        gm_b16_8 t137 = GM_LD(gm_b16_8, (((uint8_t *)t136) + 8));
        gm_l11 = t137;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t138 = gm_l12;
                uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t140 = (t138 < t139);
                if (!t140) {
                    goto gm_lb18;
                }
                {
                    void * t141 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t143 = gm_l12;
                    {
                        {
                            {
                                memmove(((uint8_t *)&gm_l13), (((uint8_t *)t141) + (uintptr_t)t143 * 32), 32);
                            }
                            {
                                void * t144 = gm_l0;
                                gm_b16_8 t145;
                                GM_ST(void *, (uint8_t *)&t145, (void *)(gm_sjg1ri23hm753));
                                GM_ST(uintptr_t, (uint8_t *)&t145 + 8, (uintptr_t)(5));
                                gm_t9qkh0rsooc8d t146;
                                GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)1ULL));
                                gm_b0_1 t147 = gm_f_check_name_hf7dide((void *)NULL, cx, NULL, t144, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l13)), t146, t145);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t148 = gm_l0;
                                void * t149 = (void *)((((uint8_t *)t148) + 8) + 40);
                                gm_tl874t2atnlh3 t150 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 16));
                                gm_tl874t2atnlh3 t151 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 16));
                                gm_b16_8 t152;
                                GM_ST(void *, (uint8_t *)&t152, (void *)(gm_sfdbfrv46lihd));
                                GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(1));
                                gm_tbgd14esf0jvi t153;
                                GM_ST(uint32_t, (uint8_t *)&t153 + 12, 0);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t153 + 0), t151);
                                GM_ST(gm_b16_8, ((uint8_t *)&t153 + 16), t152);
                                gm_tl5vm0tcqvdvb t154;
                                GM_ST(uint8_t, (uint8_t *)&t154 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t154 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t154 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t154 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t154 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t154 + 8), t153);
                                gm_b0_1 t155 = gm_f_put_amueool((void *)NULL, cx, NULL, t149, t150, &t154);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb21;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 163, 9);
                    }
gm_lb21:;
                }
gm_lb20:;
                uint64_t t156 = gm_l12;
                uint64_t t157 = (uint64_t)((uint64_t)t156 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t157;
            }
        }
gm_lb18:;
    }
    {
        {
            void * t158 = gm_l1;
            uint8_t t159 = (uint8_t)(GM_LD(void *, (((uint8_t *)t158) + 24)) != 0);
            if (!t159) {
                goto gm_lb24;
            }
            void * t160 = GM_LD(void *, (((uint8_t *)t158) + 24));
            gm_l14 = t160;
            void * t161 = gm_l0;
            void * t162 = gm_l14;
            gm_b0_1 t163 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t161, t162);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb23;
        }
gm_lb24:;
    }
gm_lb23:;
    void * t164 = gm_l0;
    void * t165 = gm_l1;
    gm_b0_1 t166 = gm_f_typed_constant_uh2iipn((void *)NULL, cx, NULL, t164, t165);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t167 = gm_l0;
    gm_b16_8 t168;
    GM_ST(void *, (uint8_t *)&t168, (void *)(gm_s3i3n5bvpvmmi));
    GM_ST(uintptr_t, (uint8_t *)&t168 + 8, (uintptr_t)(15));
    void * t169 = gm_l1;
    void * t170 = GM_LD(void *, (((uint8_t *)t169) + 40));
    gm_b0_1 t171 = gm_f_paren_at_av727r5((void *)NULL, cx, NULL, t167, t168, t170, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t172 = gm_l0;
    void * t173 = gm_l1;
    void * t174 = GM_LD(void *, (((uint8_t *)t173) + 40));
    gm_b0_1 t175 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t172, t174);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_binding_stmt_80l1chq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_binding_stmt_80l1chq F;
    void * gm_l0; /* w */
    void * gm_l1; /* b */
    gm_t08olq97rscn3 gm_l2; /* name */
    void * gm_l3; /* inner */
    void * gm_l4; /* i */
    gm_t9qkh0rsooc8d gm_l5; /* case */
    uint32_t gm_l6; /* from */
    void * gm_l7; /* t */
    gm_toceffb697p0u gm_l8; /* op */
    gm_b16_8 gm_l9; /* init_text */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_t08olq97rscn3 gm_l13; /* n */
    void * gm_l14; /* t */
    GM_STACK_CHECK(&F, 1309u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    void * t26 = gm_l1;
    uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t26) + 8) + 8));
    uint8_t t28 = ((t27 == ((uint64_t)1ULL)));
    if (t28) {
        {
            void * t29 = gm_l1;
            void * t30 = GM_LD(void *, (((uint8_t *)t29) + 8));
            uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t29) + 8) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t31, gm_src10tru552hn49, 135, 17);
            memmove(((uint8_t *)&gm_l2), (((uint8_t *)t30) + (uintptr_t)((uint64_t)0ULL) * 32), 32);
        }
        void * t32 = gm_l1;
        void * t33 = GM_LD(void *, (((uint8_t *)t32) + 40));
        gm_l3 = t33;
        {
            {
                void * t34 = gm_l3;
                uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t34) + 8) + 0));
                uint8_t t36 = (uint8_t)(t35 == ((uint8_t)34ULL));
                if (!t36) {
                    goto gm_lb2;
                }
                void * t37 = GM_LD(void *, (((((uint8_t *)t34) + 8) + 8) + 16));
                gm_l4 = t37;
                void * t38 = gm_l4;
                gm_l3 = t38;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t39 = gm_l1;
        void * t40 = GM_LD(void *, (((uint8_t *)t39) + 40));
        {
            {
                uint8_t t41 = GM_LD(uint8_t, ((((uint8_t *)t40) + 8) + 0));
                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)35ULL));
                if (!t42) {
                    goto gm_lb4;
                }
                gm_l15 = ((uint8_t)1);
                goto gm_lb3;
            }
gm_lb4:;
            {
                gm_l15 = ((uint8_t)0);
                goto gm_lb3;
            }
gm_lb5:;
            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 138, 12);
        }
gm_lb3:;
        uint8_t t43 = gm_l15;
        if (t43) {
            void * t44 = gm_l0;
            gm_b16_8 t45;
            GM_ST(void *, (uint8_t *)&t45, (void *)(gm_sq0dqiq83b924));
            GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(8));
            gm_t9qkh0rsooc8d t46;
            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)1ULL));
            gm_b0_1 t47 = gm_f_check_name_hf7dide_sso7d0d((void *)NULL, cx, NULL, t44, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)), t46, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t48 = gm_l3;
            {
                {
                    uint8_t t49 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)31ULL));
                    if (!t50) {
                        goto gm_lb7;
                    }
                    gm_l16 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    uint8_t t51 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)32ULL));
                    if (!t52) {
                        goto gm_lb8;
                    }
                    gm_l16 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    gm_l16 = ((uint8_t)0);
                    goto gm_lb6;
                }
gm_lb9:;
                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 140, 19);
            }
gm_lb6:;
            uint8_t t53 = gm_l16;
            if (t53) {
                void * t54 = gm_l0;
                void * t55 = gm_l1;
                gm_b0_1 t56 = gm_f_top_level_name_dv4kpc9_sso7d0d((void *)NULL, cx, NULL, t54, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)), t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            } else {
                void * t57 = gm_l1;
                gm_t9qkh0rsooc8d t58 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t57) + 32));
                uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&t58) + 0));
                uint8_t t60 = (uint8_t)((t59 == ((uint8_t)0ULL)));
                gm_t9qkh0rsooc8d t61;
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)0ULL));
                if (t60) {
                    gm_t9qkh0rsooc8d t62;
                    GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)2ULL));
                    gm_l5 = t62;
                } else {
                    gm_t9qkh0rsooc8d t63;
                    GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)1ULL));
                    gm_l5 = t63;
                }
                void * t64 = gm_l0;
                gm_t9qkh0rsooc8d t65 = gm_l5;
                gm_b16_8 t66;
                GM_ST(void *, (uint8_t *)&t66, (void *)(gm_sjg1ri23hm753));
                GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(5));
                gm_b0_1 t67 = gm_f_check_name_hf7dide_sso7d0d((void *)NULL, cx, NULL, t64, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)), t65, t66);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
        uint32_t t68 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 8));
        gm_l6 = t68;
        {
            {
                void * t69 = gm_l1;
                uint8_t t70 = (uint8_t)(GM_LD(void *, (((uint8_t *)t69) + 24)) != 0);
                if (!t70) {
                    goto gm_lb11;
                }
                void * t71 = GM_LD(void *, (((uint8_t *)t69) + 24));
                gm_l7 = t71;
                void * t72 = gm_l7;
                uint32_t t73 = GM_LD(uint32_t, ((((uint8_t *)t72) + 80) + 8));
                gm_l6 = t73;
                goto gm_lb10;
            }
gm_lb11:;
        }
gm_lb10:;
        void * t74 = gm_l0;
        uint32_t t75 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 16));
        uint32_t t76 = gm_l6;
        void * t77 = gm_l1;
        void * t78 = GM_LD(void *, (((uint8_t *)t77) + 40));
        uint32_t t79 = GM_LD(uint32_t, ((((uint8_t *)t78) + 80) + 4));
        gm_tl874t2atnlh3 t80;
        GM_ST(uint32_t, ((uint8_t *)&t80 + 0), t75);
        GM_ST(uint32_t, ((uint8_t *)&t80 + 4), t76);
        GM_ST(uint32_t, ((uint8_t *)&t80 + 8), t79);
        gm_toceffb697p0u t81 = gm_f_binding_op_gcp8f8i(t74, GM_CONV(gm_cseahvg8v7p0vs, t80));
        gm_l8 = t81;
        void * t82 = gm_l0;
        void * t83 = gm_l1;
        void * t84 = GM_LD(void *, (((uint8_t *)t83) + 40));
        gm_tl874t2atnlh3 t85 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t84) + 80));
        gm_b16_8 t86 = gm_f_text_kspioh6(t82, GM_CONV(gm_cseahvg8v7p0vs, t85));
        gm_l9 = t86;
        {
            void * t87 = gm_l1;
            gm_t9qkh0rsooc8d t88 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t87) + 32));
            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&t88) + 0));
            uint8_t t90 = (uint8_t)((t89 == ((uint8_t)1ULL)));
            void * t91 = gm_l1;
            gm_t9qkh0rsooc8d t92;
            GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)1ULL));
            {
                {
                    uint8_t t93 = (uint8_t)(GM_LD(void *, (((uint8_t *)t91) + 24)) != 0);
                    if (t93) {
                        goto gm_lb13;
                    }
                    gm_l17 = ((uint8_t)0);
                    goto gm_lb12;
                }
gm_lb13:;
                {
                    gm_l17 = ((uint8_t)1);
                    goto gm_lb12;
                }
gm_lb14:;
                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 155, 20);
            }
gm_lb12:;
            uint8_t t94 = gm_l17;
            gm_toceffb697p0u t95 = gm_l8;
            void * t96 = gm_l1;
            void * t97 = GM_LD(void *, (((uint8_t *)t96) + 40));
            uint8_t t98 = gm_f_is_literal_9ac2fdt(t97);
            if (t98) {
                gm_l22 = ((uint8_t)1);
            } else {
                void * t99 = gm_l1;
                void * t100 = GM_LD(void *, (((uint8_t *)t99) + 40));
                uint8_t t101 = gm_f_is_constant_call_vj2jgti(t100);
                gm_l22 = t101;
            }
            uint8_t t102 = gm_l22;
            if (t102) {
                gm_l21 = ((uint8_t)1);
            } else {
                gm_b16_8 t103 = gm_l9;
                uint8_t t104 = 0;
                uint8_t t105 = ((uint8_t)64ULL);
                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t103) + 8)); i++) if (gm_eqjmccqdb90f(((uint8_t *)GM_LD(void *, ((uint8_t *)&t103))) + i * 1, ((uint8_t *)&t105))) { t104 = 1; break; }
                uint8_t t106 = (uint8_t)(t104);
                gm_l21 = t106;
            }
            uint8_t t107 = gm_l21;
            if (t107) {
                gm_l20 = ((uint8_t)1);
            } else {
                gm_b16_8 t108 = gm_l9;
                gm_b16_8 t109;
                GM_ST(void *, (uint8_t *)&t109, (void *)(gm_sk754mj3p1el6));
                GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(1));
                uint8_t t110 = gm_f_starts_with_6vvt01e(t108, t109);
                gm_l20 = t110;
            }
            uint8_t t111 = gm_l20;
            if (t111) {
                gm_l19 = ((uint8_t)1);
            } else {
                gm_b16_8 t112 = gm_l9;
                gm_b16_8 t113;
                GM_ST(void *, (uint8_t *)&t113, (void *)(gm_srs1vrn2uaams));
                GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(1));
                uint8_t t114 = gm_f_starts_with_6vvt01e(t112, t113);
                gm_l19 = t114;
            }
            uint8_t t115 = gm_l19;
            if (t115) {
                gm_l18 = ((uint8_t)1);
            } else {
                gm_b16_8 t116 = gm_l9;
                gm_b16_8 t117;
                GM_ST(void *, (uint8_t *)&t117, (void *)(gm_sfqk3rro4g7t0));
                GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(1));
                uint8_t t118 = gm_f_starts_with_6vvt01e(t116, t117);
                gm_l18 = t118;
            }
            uint8_t t119 = gm_l18;
            void * t120 = gm_l1;
            void * t121 = GM_LD(void *, (((uint8_t *)t120) + 40));
            {
                {
                    uint8_t t122 = GM_LD(uint8_t, ((((uint8_t *)t121) + 8) + 0));
                    uint8_t t123 = (uint8_t)(t122 == ((uint8_t)35ULL));
                    if (!t123) {
                        goto gm_lb16;
                    }
                    gm_l23 = ((uint8_t)1);
                    goto gm_lb15;
                }
gm_lb16:;
                {
                    gm_l23 = ((uint8_t)0);
                    goto gm_lb15;
                }
gm_lb17:;
                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 158, 21);
            }
gm_lb15:;
            uint8_t t124 = gm_l23;
            void * t125 = gm_l1;
            void * t126 = GM_LD(void *, (((uint8_t *)t125) + 40));
            gm_tgred596vnmpr t127 = GM_LD(gm_tgred596vnmpr, (((uint8_t *)t126) + 8));
            uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)&t127) + 0));
            uint8_t t129 = (uint8_t)((t128 == ((uint8_t)5ULL)));
            gm_tb9j2bleq9j8f t130;
            GM_ST(uint16_t, (uint8_t *)&t130 + 2, 0);
            GM_ST(uint8_t, (uint8_t *)&t130 + 23, 0);
            GM_ST(uint8_t, ((uint8_t *)&t130 + 0), t90);
            GM_ST(uint8_t, ((uint8_t *)&t130 + 1), t94);
            GM_ST(gm_toceffb697p0u, ((uint8_t *)&t130 + 4), t95);
            GM_ST(uint8_t, ((uint8_t *)&t130 + 20), t119);
            GM_ST(uint8_t, ((uint8_t *)&t130 + 21), t124);
            GM_ST(uint8_t, ((uint8_t *)&t130 + 22), t129);
            gm_tgred596vnmpr t131;
            memset(&t131, 0, sizeof t131);
            GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)5ULL));
            GM_ST(uint8_t, (uint8_t *)&F.l10 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.l10 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.l10 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&F.l10 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&F.l10 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&F.l10 + 0), ((uint8_t)0ULL));
            GM_ST(gm_tb9j2bleq9j8f, ((uint8_t *)&F.l10 + 8), t130);
        }
        {
            void * t132 = gm_l0;
            void * t133 = (void *)((((uint8_t *)t132) + 8) + 40);
            gm_tl874t2atnlh3 t134 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
            gm_b0_1 t135 = gm_f_put_amueool_sso7d0d((void *)NULL, cx, NULL, t133, t134, &(*(gm_tl5vm0tcqvdvb *)((uint8_t *)&F.l10)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    } else {
        void * t136 = gm_l1;
        gm_b16_8 t137 = GM_LD(gm_b16_8, (((uint8_t *)t136) + 8));
        gm_l11 = t137;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t138 = gm_l12;
                uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t140 = (t138 < t139);
                if (!t140) {
                    goto gm_lb18;
                }
                {
                    void * t141 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t143 = gm_l12;
                    {
                        {
                            {
                                memmove(((uint8_t *)&gm_l13), (((uint8_t *)t141) + (uintptr_t)t143 * 32), 32);
                            }
                            {
                                void * t144 = gm_l0;
                                gm_b16_8 t145;
                                GM_ST(void *, (uint8_t *)&t145, (void *)(gm_sjg1ri23hm753));
                                GM_ST(uintptr_t, (uint8_t *)&t145 + 8, (uintptr_t)(5));
                                gm_t9qkh0rsooc8d t146;
                                GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)1ULL));
                                gm_b0_1 t147 = gm_f_check_name_hf7dide_sso7d0d((void *)NULL, cx, NULL, t144, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l13)), t146, t145);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t148 = gm_l0;
                                void * t149 = (void *)((((uint8_t *)t148) + 8) + 40);
                                gm_tl874t2atnlh3 t150 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 16));
                                gm_tl874t2atnlh3 t151 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 16));
                                gm_b16_8 t152;
                                GM_ST(void *, (uint8_t *)&t152, (void *)(gm_sfdbfrv46lihd));
                                GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(1));
                                gm_tbgd14esf0jvi t153;
                                GM_ST(uint32_t, (uint8_t *)&t153 + 12, 0);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t153 + 0), t151);
                                GM_ST(gm_b16_8, ((uint8_t *)&t153 + 16), t152);
                                gm_tl5vm0tcqvdvb t154;
                                GM_ST(uint8_t, (uint8_t *)&t154 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t154 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t154 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t154 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t154 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t154 + 8), t153);
                                gm_b0_1 t155 = gm_f_put_amueool_sso7d0d((void *)NULL, cx, NULL, t149, t150, &t154);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb21;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 163, 9);
                    }
gm_lb21:;
                }
gm_lb20:;
                uint64_t t156 = gm_l12;
                uint64_t t157 = (uint64_t)((uint64_t)t156 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t157;
            }
        }
gm_lb18:;
    }
    {
        {
            void * t158 = gm_l1;
            uint8_t t159 = (uint8_t)(GM_LD(void *, (((uint8_t *)t158) + 24)) != 0);
            if (!t159) {
                goto gm_lb24;
            }
            void * t160 = GM_LD(void *, (((uint8_t *)t158) + 24));
            gm_l14 = t160;
            void * t161 = gm_l0;
            void * t162 = gm_l14;
            gm_b0_1 t163 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t161, t162);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb23;
        }
gm_lb24:;
    }
gm_lb23:;
    void * t164 = gm_l0;
    void * t165 = gm_l1;
    gm_b0_1 t166 = gm_f_typed_constant_uh2iipn_sso7d0d((void *)NULL, cx, NULL, t164, t165);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t167 = gm_l0;
    gm_b16_8 t168;
    GM_ST(void *, (uint8_t *)&t168, (void *)(gm_s3i3n5bvpvmmi));
    GM_ST(uintptr_t, (uint8_t *)&t168 + 8, (uintptr_t)(15));
    void * t169 = gm_l1;
    void * t170 = GM_LD(void *, (((uint8_t *)t169) + 40));
    gm_b0_1 t171 = gm_f_paren_at_av727r5_sso7d0d((void *)NULL, cx, NULL, t167, t168, t170, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t172 = gm_l0;
    void * t173 = gm_l1;
    void * t174 = GM_LD(void *, (((uint8_t *)t173) + 40));
    gm_b0_1 t175 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t172, t174);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_block_btrailr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_block_btrailr F;
    void * gm_l0; /* w */
    void * gm_l1; /* b */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    void * gm_l5; /* x */
    void * gm_l6; /* last */
    uint8_t gm_l7; /* is_err */
    gm_b16_8 gm_l8; /* msg */
    GM_STACK_CHECK(&F, 661u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = ((uint64_t)0ULL);
    void * t11 = gm_l1;
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t11) + 8) + 8));
    gm_l2 = t12;
    {
        for (;;) {
            uint64_t t13 = gm_l3;
            uint64_t t14 = gm_l2;
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t16 = gm_l3;
                        gm_l4 = t16;
                        {
                            {
                                void * t17 = gm_l1;
                                void * t18 = GM_LD(void *, (((uint8_t *)t17) + 8));
                                uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 8) + 8));
                                uint64_t t20 = gm_l4;
                                if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_src10tru552hn49, 239, 23);
                                uint8_t t21 = GM_LD(uint8_t, (((((uint8_t *)t18) + (uintptr_t)t20 * 144) + 8) + 0));
                                uint8_t t22 = (uint8_t)(t21 == ((uint8_t)2ULL));
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                void * t23 = GM_LD(void *, (((((uint8_t *)t18) + (uintptr_t)t20 * 144) + 8) + 8));
                                gm_l5 = t23;
                                void * t24 = gm_l0;
                                void * t25 = gm_l5;
                                uint32_t t26 = GM_LD(uint32_t, ((((uint8_t *)t25) + 80) + 4));
                                GM_ST(uint32_t, (((uint8_t *)t24) + 288), t26);
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t27 = gm_l0;
                        void * t28 = gm_l1;
                        void * t29 = GM_LD(void *, (((uint8_t *)t28) + 8));
                        uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 8) + 8));
                        uint64_t t31 = gm_l4;
                        if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_src10tru552hn49, 240, 17);
                        void * t32 = (void *)(((uint8_t *)t29) + (uintptr_t)t31 * 144);
                        gm_b0_1 t33 = gm_f_stmt_j3ls0p3((void *)NULL, cx, NULL, t27, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t34 = gm_l0;
                        void * t35 = gm_l1;
                        void * t36 = GM_LD(void *, (((uint8_t *)t35) + 8));
                        uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t35) + 8) + 8));
                        uint64_t t38 = gm_l4;
                        if ((uintptr_t)t38 >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)t38, t37, gm_src10tru552hn49, 241, 30);
                        void * t39 = (void *)(((uint8_t *)t36) + (uintptr_t)t38 * 144);
                        void * t40 = gm_l1;
                        uint32_t t41 = GM_LD(uint32_t, ((((uint8_t *)t40) + 24) + 8));
                        gm_b0_1 t42 = gm_f_unused_local_decl_2l8feim((void *)NULL, cx, NULL, t34, t39, t41);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 238, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t43 = gm_l3;
            uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t44;
        }
    }
gm_lb1:;
    void * t45 = gm_l1;
    uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 8) + 8));
    uint8_t t47 = (t46 > ((uint64_t)0ULL));
    if (t47) {
        void * t48 = gm_l1;
        void * t49 = GM_LD(void *, (((uint8_t *)t48) + 8));
        uint64_t t50 = GM_LD(uint64_t, ((((uint8_t *)t48) + 8) + 8));
        void * t51 = gm_l1;
        uint64_t t52 = GM_LD(uint64_t, ((((uint8_t *)t51) + 8) + 8));
        uint64_t x55 = t52;
        uint64_t r53 = (uint64_t)(x55 - ((uint64_t)1ULL)); bool o54 = r53 > x55;
        if (o54) gm_trap("integer overflow in `-`", gm_src10tru552hn49, 244, 26);
        uint64_t t56 = r53;
        if ((uintptr_t)t56 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t56, t50, gm_src10tru552hn49, 244, 18);
        void * t57 = (void *)(((uint8_t *)t49) + (uintptr_t)t56 * 144);
        gm_l6 = t57;
        {
            {
                void * t58 = gm_l6;
                uint8_t t59 = GM_LD(uint8_t, ((((uint8_t *)t58) + 8) + 0));
                uint8_t t60 = (uint8_t)(t59 == ((uint8_t)3ULL));
                if (!t60) {
                    goto gm_lb9;
                }
                uint8_t t61 = GM_LD(uint8_t, ((((uint8_t *)t58) + 8) + 8));
                gm_l7 = t61;
                uint8_t t62 = gm_l7;
                if (t62) {
                    gm_b16_8 t63;
                    GM_ST(void *, (uint8_t *)&t63, (void *)(gm_s5gkblcfbl1mv));
                    GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(120));
                    gm_l8 = t63;
                } else {
                    gm_b16_8 t64;
                    GM_ST(void *, (uint8_t *)&t64, (void *)(gm_s5cr5924ev095));
                    GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(64));
                    gm_l8 = t64;
                }
                void * t65 = gm_l0;
                void * t66 = gm_l6;
                gm_tl874t2atnlh3 t67 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t66) + 128));
                gm_b16_8 t68;
                GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sob1n7uh7kpps));
                GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(13));
                gm_b16_8 t69 = gm_l8;
                gm_t4gut2c9fj1kt t70;
                gm_f_lint_diag_4vra4qu((void *)&t70, (void *)NULL, cx, NULL, t67, t68, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t71 = gm_f_push_l0e5v4c((void *)NULL, cx, NULL, t65, &t70);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb8;
            }
gm_lb9:;
        }
gm_lb8:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_block_btrailr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_block_btrailr F;
    void * gm_l0; /* w */
    void * gm_l1; /* b */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    void * gm_l5; /* x */
    void * gm_l6; /* last */
    uint8_t gm_l7; /* is_err */
    gm_b16_8 gm_l8; /* msg */
    GM_STACK_CHECK(&F, 661u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = ((uint64_t)0ULL);
    void * t11 = gm_l1;
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t11) + 8) + 8));
    gm_l2 = t12;
    {
        for (;;) {
            uint64_t t13 = gm_l3;
            uint64_t t14 = gm_l2;
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t16 = gm_l3;
                        gm_l4 = t16;
                        {
                            {
                                void * t17 = gm_l1;
                                void * t18 = GM_LD(void *, (((uint8_t *)t17) + 8));
                                uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 8) + 8));
                                uint64_t t20 = gm_l4;
                                if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_src10tru552hn49, 239, 23);
                                uint8_t t21 = GM_LD(uint8_t, (((((uint8_t *)t18) + (uintptr_t)t20 * 144) + 8) + 0));
                                uint8_t t22 = (uint8_t)(t21 == ((uint8_t)2ULL));
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                void * t23 = GM_LD(void *, (((((uint8_t *)t18) + (uintptr_t)t20 * 144) + 8) + 8));
                                gm_l5 = t23;
                                void * t24 = gm_l0;
                                void * t25 = gm_l5;
                                uint32_t t26 = GM_LD(uint32_t, ((((uint8_t *)t25) + 80) + 4));
                                GM_ST(uint32_t, (((uint8_t *)t24) + 288), t26);
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t27 = gm_l0;
                        void * t28 = gm_l1;
                        void * t29 = GM_LD(void *, (((uint8_t *)t28) + 8));
                        uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 8) + 8));
                        uint64_t t31 = gm_l4;
                        if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_src10tru552hn49, 240, 17);
                        void * t32 = (void *)(((uint8_t *)t29) + (uintptr_t)t31 * 144);
                        gm_b0_1 t33 = gm_f_stmt_j3ls0p3_sso7d0d((void *)NULL, cx, NULL, t27, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t34 = gm_l0;
                        void * t35 = gm_l1;
                        void * t36 = GM_LD(void *, (((uint8_t *)t35) + 8));
                        uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t35) + 8) + 8));
                        uint64_t t38 = gm_l4;
                        if ((uintptr_t)t38 >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)t38, t37, gm_src10tru552hn49, 241, 30);
                        void * t39 = (void *)(((uint8_t *)t36) + (uintptr_t)t38 * 144);
                        void * t40 = gm_l1;
                        uint32_t t41 = GM_LD(uint32_t, ((((uint8_t *)t40) + 24) + 8));
                        gm_b0_1 t42 = gm_f_unused_local_decl_2l8feim_sso7d0d((void *)NULL, cx, NULL, t34, t39, t41);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 238, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t43 = gm_l3;
            uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t44;
        }
    }
gm_lb1:;
    void * t45 = gm_l1;
    uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 8) + 8));
    uint8_t t47 = (t46 > ((uint64_t)0ULL));
    if (t47) {
        void * t48 = gm_l1;
        void * t49 = GM_LD(void *, (((uint8_t *)t48) + 8));
        uint64_t t50 = GM_LD(uint64_t, ((((uint8_t *)t48) + 8) + 8));
        void * t51 = gm_l1;
        uint64_t t52 = GM_LD(uint64_t, ((((uint8_t *)t51) + 8) + 8));
        uint64_t x55 = t52;
        uint64_t r53 = (uint64_t)(x55 - ((uint64_t)1ULL)); bool o54 = r53 > x55;
        if (o54) gm_trap("integer overflow in `-`", gm_src10tru552hn49, 244, 26);
        uint64_t t56 = r53;
        if ((uintptr_t)t56 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t56, t50, gm_src10tru552hn49, 244, 18);
        void * t57 = (void *)(((uint8_t *)t49) + (uintptr_t)t56 * 144);
        gm_l6 = t57;
        {
            {
                void * t58 = gm_l6;
                uint8_t t59 = GM_LD(uint8_t, ((((uint8_t *)t58) + 8) + 0));
                uint8_t t60 = (uint8_t)(t59 == ((uint8_t)3ULL));
                if (!t60) {
                    goto gm_lb9;
                }
                uint8_t t61 = GM_LD(uint8_t, ((((uint8_t *)t58) + 8) + 8));
                gm_l7 = t61;
                uint8_t t62 = gm_l7;
                if (t62) {
                    gm_b16_8 t63;
                    GM_ST(void *, (uint8_t *)&t63, (void *)(gm_s5gkblcfbl1mv));
                    GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(120));
                    gm_l8 = t63;
                } else {
                    gm_b16_8 t64;
                    GM_ST(void *, (uint8_t *)&t64, (void *)(gm_s5cr5924ev095));
                    GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(64));
                    gm_l8 = t64;
                }
                void * t65 = gm_l0;
                void * t66 = gm_l6;
                gm_tl874t2atnlh3 t67 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t66) + 128));
                gm_b16_8 t68;
                GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sob1n7uh7kpps));
                GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(13));
                gm_b16_8 t69 = gm_l8;
                gm_t4gut2c9fj1kt t70;
                gm_f_lint_diag_4vra4qu_sso7d0d((void *)&t70, (void *)NULL, cx, NULL, t67, t68, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t71 = gm_f_push_l0e5v4c_sso7d0d((void *)NULL, cx, NULL, t65, &t70);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb8;
            }
gm_lb9:;
        }
gm_lb8:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_capture_abs7k4r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2) {
    struct gm_fr_capture_abs7k4r F;
    void * gm_l0; /* w */
    gm_t08olq97rscn3 gm_l1; /* name */
    uint8_t gm_l2; /* removable */
    gm_b16_8 gm_l3; /* src */
    gm_b16_8 gm_l5; /* trimmed */
    gm_b16_8 gm_l6; /* rest */
    uint64_t gm_l7; /* k */
    uint64_t gm_l8; /* end */
    GM_STACK_CHECK(&F, 686u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        void * t7 = gm_l0;
        gm_b16_8 t8;
        GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sjg1ri23hm753));
        GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(5));
        gm_t9qkh0rsooc8d t9;
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)1ULL));
        gm_b0_1 t10 = gm_f_check_name_hf7dide((void *)NULL, cx, NULL, t7, &(*(gm_t08olq97rscn3 *)((uint8_t *)a1)), t9, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
    void * t14 = gm_f_file_o15fqku(t12, t13);
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 16));
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 16) + 8));
    uint32_t t17 = GM_LD(uint32_t, ((((uint8_t *)a1) + 16) + 8));
    uint64_t t18 = (uintptr_t)t17;
    uint64_t t19 = (uintptr_t)t16;
    if (t18 > t19 || t19 > (uintptr_t)t16) gm_trap_slice(t18, t19, t16, gm_src10tru552hn49, 222, 12);
    uint64_t t20 = ((uintptr_t)t16) - (uintptr_t)t17;
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t15 + (uintptr_t)t17 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    gm_l3 = t21;
    {
        memset(&F.l4, 0, sizeof F.l4);
    }
    gm_b16_8 t22 = gm_l3;
    gm_b16_8 t23 = gm_f_trim_start_179crak(t22);
    gm_l5 = t23;
    {
        {
            uint8_t t24 = gm_l2;
            if (!t24) {
                goto gm_lb2;
            }
            gm_b16_8 t25 = gm_l5;
            gm_b16_8 t26;
            GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sm8obe455p2d9));
            GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(2));
            uint8_t t27 = gm_f_starts_with_6vvt01e(t25, t26);
            if (!t27) {
                goto gm_lb2;
            }
            void * t28 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint64_t t30 = (uintptr_t)((uint64_t)2ULL);
            uint64_t t31 = (uintptr_t)t29;
            if (t30 > t31 || t31 > (uintptr_t)t29) gm_trap_slice(t30, t31, t29, gm_src10tru552hn49, 226, 17);
            uint64_t t32 = ((uintptr_t)t29) - (uintptr_t)((uint64_t)2ULL);
            gm_b16_8 t33;
            GM_ST(void *, (uint8_t *)&t33, (void *)(((uint8_t *)t28 + (uintptr_t)((uint64_t)2ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(t32));
            gm_l6 = t33;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t34 = gm_l7;
                    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t36 = (t34 < t35);
                    if (!t36) {
                        goto gm_lb3;
                    }
                    void * t37 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t39 = gm_l7;
                    uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t37) + (uintptr_t)t39 * 1));
                    gm_tqs5p4n2tq19v t41;
                    GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)32ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t41 + 1), ((uint8_t)9ULL));
                    uint8_t t42 = 0;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t41) + 0, ((uint8_t *)&t40))) t42 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t41) + 1, ((uint8_t *)&t40))) t42 = 1;
                    uint8_t t43 = (uint8_t)(t42);
                    if (!t43) {
                        goto gm_lb3;
                    }
                    {
                        uint64_t t44 = gm_l7;
                        uint64_t r45; bool o46 = __builtin_add_overflow(t44, ((uint64_t)1ULL), &r45);
                        if (o46) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 228, 57);
                        uint64_t t47 = r45;
                        gm_l7 = t47;
                    }
gm_lb5:;
                }
            }
gm_lb3:;
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint64_t t50 = gm_l7;
            uint64_t x53 = t49;
            uint64_t r51 = (uint64_t)(x53 - t50); bool o52 = r51 > x53;
            if (o52) gm_trap("integer overflow in `-`", gm_src10tru552hn49, 229, 27);
            uint64_t t54 = r51;
            uint64_t x57 = t48;
            uint64_t r55 = (uint64_t)(x57 - t54); bool o56 = r55 > x57;
            if (o56) gm_trap("integer overflow in `-`", gm_src10tru552hn49, 229, 16);
            uint64_t t58 = r55;
            gm_l8 = t58;
            {
                uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
                uint32_t t60 = GM_LD(uint32_t, ((((uint8_t *)a1) + 16) + 4));
                uint32_t t61 = GM_LD(uint32_t, ((((uint8_t *)a1) + 16) + 8));
                uint64_t t62 = gm_l8;
                if (!((uint64_t)(t62) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src10tru552hn49, 230, 91);
                uint32_t t63 = (uint32_t)t62;
                uint32_t r64; bool o65 = __builtin_add_overflow(t61, t63, &r64);
                if (o65) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 230, 76);
                uint32_t t66 = r64;
                gm_tl874t2atnlh3 t67;
                GM_ST(uint32_t, ((uint8_t *)&t67 + 0), t59);
                GM_ST(uint32_t, ((uint8_t *)&t67 + 4), t60);
                GM_ST(uint32_t, ((uint8_t *)&t67 + 8), t66);
                gm_b16_8 t68;
                GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(0));
                gm_tbgd14esf0jvi t69;
                GM_ST(uint32_t, (uint8_t *)&t69 + 12, 0);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t69 + 0), t67);
                GM_ST(gm_b16_8, ((uint8_t *)&t69 + 16), t68);
                GM_ST(uint8_t, (uint8_t *)&F.l4 + 33, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l4 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l4 + 36, 0);
                GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&F.l4), t69);
                ((uint8_t *)&F.l4)[32] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t70 = gm_l0;
        void * t71 = (void *)((((uint8_t *)t70) + 8) + 40);
        gm_tl874t2atnlh3 t72 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 16));
        gm_tnvnsr1bfvtbd t73 = GM_LD(gm_tnvnsr1bfvtbd, ((uint8_t *)&F.l4));
        gm_t5jnq73fben73 t74;
        GM_ST(gm_tnvnsr1bfvtbd, ((uint8_t *)&t74 + 0), t73);
        gm_tl5vm0tcqvdvb t75;
        GM_ST(uint8_t, (uint8_t *)&t75 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t75 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t75 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t5jnq73fben73, ((uint8_t *)&t75 + 8), t74);
        gm_b0_1 t76 = gm_f_put_amueool((void *)NULL, cx, NULL, t71, t72, &t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_capture_abs7k4r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2) {
    struct gm_fr_capture_abs7k4r F;
    void * gm_l0; /* w */
    gm_t08olq97rscn3 gm_l1; /* name */
    uint8_t gm_l2; /* removable */
    gm_b16_8 gm_l3; /* src */
    gm_b16_8 gm_l5; /* trimmed */
    gm_b16_8 gm_l6; /* rest */
    uint64_t gm_l7; /* k */
    uint64_t gm_l8; /* end */
    GM_STACK_CHECK(&F, 686u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        void * t7 = gm_l0;
        gm_b16_8 t8;
        GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sjg1ri23hm753));
        GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(5));
        gm_t9qkh0rsooc8d t9;
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)1ULL));
        gm_b0_1 t10 = gm_f_check_name_hf7dide_sso7d0d((void *)NULL, cx, NULL, t7, &(*(gm_t08olq97rscn3 *)((uint8_t *)a1)), t9, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
    void * t14 = gm_f_file_o15fqku(t12, t13);
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 16));
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 16) + 8));
    uint32_t t17 = GM_LD(uint32_t, ((((uint8_t *)a1) + 16) + 8));
    uint64_t t18 = (uintptr_t)t17;
    uint64_t t19 = (uintptr_t)t16;
    if (t18 > t19 || t19 > (uintptr_t)t16) gm_trap_slice(t18, t19, t16, gm_src10tru552hn49, 222, 12);
    uint64_t t20 = ((uintptr_t)t16) - (uintptr_t)t17;
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t15 + (uintptr_t)t17 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    gm_l3 = t21;
    {
        memset(&F.l4, 0, sizeof F.l4);
    }
    gm_b16_8 t22 = gm_l3;
    gm_b16_8 t23 = gm_f_trim_start_179crak(t22);
    gm_l5 = t23;
    {
        {
            uint8_t t24 = gm_l2;
            if (!t24) {
                goto gm_lb2;
            }
            gm_b16_8 t25 = gm_l5;
            gm_b16_8 t26;
            GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sm8obe455p2d9));
            GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(2));
            uint8_t t27 = gm_f_starts_with_6vvt01e(t25, t26);
            if (!t27) {
                goto gm_lb2;
            }
            void * t28 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint64_t t30 = (uintptr_t)((uint64_t)2ULL);
            uint64_t t31 = (uintptr_t)t29;
            if (t30 > t31 || t31 > (uintptr_t)t29) gm_trap_slice(t30, t31, t29, gm_src10tru552hn49, 226, 17);
            uint64_t t32 = ((uintptr_t)t29) - (uintptr_t)((uint64_t)2ULL);
            gm_b16_8 t33;
            GM_ST(void *, (uint8_t *)&t33, (void *)(((uint8_t *)t28 + (uintptr_t)((uint64_t)2ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(t32));
            gm_l6 = t33;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t34 = gm_l7;
                    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t36 = (t34 < t35);
                    if (!t36) {
                        goto gm_lb3;
                    }
                    void * t37 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t39 = gm_l7;
                    uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t37) + (uintptr_t)t39 * 1));
                    gm_tqs5p4n2tq19v t41;
                    GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)32ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t41 + 1), ((uint8_t)9ULL));
                    uint8_t t42 = 0;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t41) + 0, ((uint8_t *)&t40))) t42 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t41) + 1, ((uint8_t *)&t40))) t42 = 1;
                    uint8_t t43 = (uint8_t)(t42);
                    if (!t43) {
                        goto gm_lb3;
                    }
                    {
                        uint64_t t44 = gm_l7;
                        uint64_t r45; bool o46 = __builtin_add_overflow(t44, ((uint64_t)1ULL), &r45);
                        if (o46) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 228, 57);
                        uint64_t t47 = r45;
                        gm_l7 = t47;
                    }
gm_lb5:;
                }
            }
gm_lb3:;
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint64_t t50 = gm_l7;
            uint64_t x53 = t49;
            uint64_t r51 = (uint64_t)(x53 - t50); bool o52 = r51 > x53;
            if (o52) gm_trap("integer overflow in `-`", gm_src10tru552hn49, 229, 27);
            uint64_t t54 = r51;
            uint64_t x57 = t48;
            uint64_t r55 = (uint64_t)(x57 - t54); bool o56 = r55 > x57;
            if (o56) gm_trap("integer overflow in `-`", gm_src10tru552hn49, 229, 16);
            uint64_t t58 = r55;
            gm_l8 = t58;
            {
                uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
                uint32_t t60 = GM_LD(uint32_t, ((((uint8_t *)a1) + 16) + 4));
                uint32_t t61 = GM_LD(uint32_t, ((((uint8_t *)a1) + 16) + 8));
                uint64_t t62 = gm_l8;
                if (!((uint64_t)(t62) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src10tru552hn49, 230, 91);
                uint32_t t63 = (uint32_t)t62;
                uint32_t r64; bool o65 = __builtin_add_overflow(t61, t63, &r64);
                if (o65) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 230, 76);
                uint32_t t66 = r64;
                gm_tl874t2atnlh3 t67;
                GM_ST(uint32_t, ((uint8_t *)&t67 + 0), t59);
                GM_ST(uint32_t, ((uint8_t *)&t67 + 4), t60);
                GM_ST(uint32_t, ((uint8_t *)&t67 + 8), t66);
                gm_b16_8 t68;
                GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(0));
                gm_tbgd14esf0jvi t69;
                GM_ST(uint32_t, (uint8_t *)&t69 + 12, 0);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t69 + 0), t67);
                GM_ST(gm_b16_8, ((uint8_t *)&t69 + 16), t68);
                GM_ST(uint8_t, (uint8_t *)&F.l4 + 33, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l4 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l4 + 36, 0);
                GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&F.l4), t69);
                ((uint8_t *)&F.l4)[32] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t70 = gm_l0;
        void * t71 = (void *)((((uint8_t *)t70) + 8) + 40);
        gm_tl874t2atnlh3 t72 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 16));
        gm_tnvnsr1bfvtbd t73 = GM_LD(gm_tnvnsr1bfvtbd, ((uint8_t *)&F.l4));
        gm_t5jnq73fben73 t74;
        GM_ST(gm_tnvnsr1bfvtbd, ((uint8_t *)&t74 + 0), t73);
        gm_tl5vm0tcqvdvb t75;
        GM_ST(uint8_t, (uint8_t *)&t75 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t75 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t75 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t5jnq73fben73, ((uint8_t *)&t75 + 8), t74);
        gm_b0_1 t76 = gm_f_put_amueool_sso7d0d((void *)NULL, cx, NULL, t71, t72, &t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_cond_e0272rd(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_cond_e0272rd F;
    void * gm_l0; /* w */
    void * gm_l1; /* c */
    uint8_t gm_l2; /* head */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    void * gm_l7; /* value */
    void * gm_l8; /* e */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t10 = gm_l1;
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)t10));
    gm_l3 = t11;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l4;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t17 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t15) + (uintptr_t)t17 * 80), 80);
                        {
                            {
                                uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t19 = (uint8_t)(t18 == ((uint8_t)0ULL));
                                if (!t19) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l6), (((uint8_t *)&F.l5) + 8), 64);
                                void * t20 = GM_LD(void *, ((((uint8_t *)&F.l5) + 8) + 64));
                                gm_l7 = t20;
                                void * t21 = gm_l0;
                                void * t22 = (void *)((uint8_t *)&F.l6);
                                gm_t9qkh0rsooc8d t23;
                                GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)0ULL));
                                gm_b0_1 t24 = gm_f_pattern_8qtr7os((void *)NULL, cx, NULL, t21, t22, t23);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t25 = gm_l0;
                                void * t26 = gm_l7;
                                gm_b0_1 t27 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t25, t26);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
                                if (!t29) {
                                    goto gm_lb8;
                                }
                                void * t30 = GM_LD(void *, (((uint8_t *)&F.l5) + 8));
                                gm_l8 = t30;
                                void * t31 = gm_l1;
                                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 8));
                                uint8_t t33 = ((t32 == ((uint64_t)1ULL)));
                                if (t33) {
                                    void * t34 = gm_l0;
                                    gm_b16_8 t35;
                                    GM_ST(void *, (uint8_t *)&t35, (void *)(gm_sjuj50mlj6mg0));
                                    GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(13));
                                    void * t36 = gm_l8;
                                    uint8_t t37 = gm_l2;
                                    gm_b0_1 t38 = gm_f_paren_at_av727r5((void *)NULL, cx, NULL, t34, t35, t36, t37);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t39 = gm_l0;
                                void * t40 = gm_l8;
                                gm_b0_1 t41 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t39, t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 355, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 354, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t42 = gm_l4;
            uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t43;
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_cond_e0272rd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_cond_e0272rd F;
    void * gm_l0; /* w */
    void * gm_l1; /* c */
    uint8_t gm_l2; /* head */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    void * gm_l7; /* value */
    void * gm_l8; /* e */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t10 = gm_l1;
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)t10));
    gm_l3 = t11;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l4;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t17 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t15) + (uintptr_t)t17 * 80), 80);
                        {
                            {
                                uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t19 = (uint8_t)(t18 == ((uint8_t)0ULL));
                                if (!t19) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l6), (((uint8_t *)&F.l5) + 8), 64);
                                void * t20 = GM_LD(void *, ((((uint8_t *)&F.l5) + 8) + 64));
                                gm_l7 = t20;
                                void * t21 = gm_l0;
                                void * t22 = (void *)((uint8_t *)&F.l6);
                                gm_t9qkh0rsooc8d t23;
                                GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)0ULL));
                                gm_b0_1 t24 = gm_f_pattern_8qtr7os_sso7d0d((void *)NULL, cx, NULL, t21, t22, t23);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t25 = gm_l0;
                                void * t26 = gm_l7;
                                gm_b0_1 t27 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t25, t26);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
                                if (!t29) {
                                    goto gm_lb8;
                                }
                                void * t30 = GM_LD(void *, (((uint8_t *)&F.l5) + 8));
                                gm_l8 = t30;
                                void * t31 = gm_l1;
                                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 8));
                                uint8_t t33 = ((t32 == ((uint64_t)1ULL)));
                                if (t33) {
                                    void * t34 = gm_l0;
                                    gm_b16_8 t35;
                                    GM_ST(void *, (uint8_t *)&t35, (void *)(gm_sjuj50mlj6mg0));
                                    GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(13));
                                    void * t36 = gm_l8;
                                    uint8_t t37 = gm_l2;
                                    gm_b0_1 t38 = gm_f_paren_at_av727r5_sso7d0d((void *)NULL, cx, NULL, t34, t35, t36, t37);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t39 = gm_l0;
                                void * t40 = gm_l8;
                                gm_b0_1 t41 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t39, t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 355, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 354, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t42 = gm_l4;
            uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t43;
        }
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
inline __attribute__((aligned(4))) void gm_f_declared_kind_4vgnqmf(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_declared_kind_4vgnqmf F;
    void * gm_l0; /* e */
    void * gm_l1; /* inner */
    void * gm_l2; /* i */
    gm_t08olq97rscn3 gm_l3; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 283u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l4;
    gm_th2lqbo77pvsc gm_l5;
    uint8_t gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    void * t23 = gm_l0;
    gm_l1 = t23;
    {
        {
            void * t24 = gm_l1;
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)34ULL));
            if (!t26) {
                goto gm_lb2;
            }
            void * t27 = GM_LD(void *, (((((uint8_t *)t24) + 8) + 8) + 16));
            gm_l2 = t27;
            void * t28 = gm_l2;
            gm_l1 = t28;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t29 = gm_l1;
    {
        {
            {
                {
                    uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                    uint8_t t31 = (uint8_t)(t30 == ((uint8_t)31ULL));
                    if (!t31) {
                        goto gm_lb6;
                    }
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)32ULL));
                    if (!t33) {
                        goto gm_lb7;
                    }
                    goto gm_lb5;
                }
gm_lb7:;
                goto gm_lb4;
            }
gm_lb5:;
            gm_b16_8 t34;
            GM_ST(void *, (uint8_t *)&t34, (void *)(gm_s2737i1iq57nf));
            GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(4));
            GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l4), t34);
            ((uint8_t *)&gm_l4)[16] = 1;
            goto gm_lb3;
        }
gm_lb4:;
        {
            uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)35ULL));
            if (!t36) {
                goto gm_lb8;
            }
            void * t37 = gm_l0;
            {
                {
                    uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t37) + 8) + 0));
                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)35ULL));
                    if (!t39) {
                        goto gm_lb10;
                    }
                    gm_l6 = ((uint8_t)1);
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    gm_l6 = ((uint8_t)0);
                    goto gm_lb9;
                }
gm_lb11:;
                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 280, 22);
            }
gm_lb9:;
            uint8_t t40 = gm_l6;
            if (t40) {
                gm_b16_8 t41;
                GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sq0dqiq83b924));
                GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(8));
                GM_ST(uint8_t, (uint8_t *)&gm_l5 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l5 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l5 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l5), t41);
                ((uint8_t *)&gm_l5)[16] = 1;
            } else {
                memset(&gm_l5, 0, sizeof gm_l5);
            }
            memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l5), 24);
            goto gm_lb3;
        }
gm_lb8:;
        {
            {
                {
                    uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                    uint8_t t43 = (uint8_t)(t42 == ((uint8_t)24ULL));
                    if (!t43) {
                        goto gm_lb14;
                    }
                    goto gm_lb13;
                }
gm_lb14:;
                {
                    uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)25ULL));
                    if (!t45) {
                        goto gm_lb15;
                    }
                    goto gm_lb13;
                }
gm_lb15:;
                {
                    uint8_t t46 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                    uint8_t t47 = (uint8_t)(t46 == ((uint8_t)26ULL));
                    if (!t47) {
                        goto gm_lb16;
                    }
                    goto gm_lb13;
                }
gm_lb16:;
                {
                    uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                    uint8_t t49 = (uint8_t)(t48 == ((uint8_t)28ULL));
                    if (!t49) {
                        goto gm_lb17;
                    }
                    goto gm_lb13;
                }
gm_lb17:;
                {
                    uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)29ULL));
                    if (!t51) {
                        goto gm_lb18;
                    }
                    goto gm_lb13;
                }
gm_lb18:;
                {
                    uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                    uint8_t t53 = (uint8_t)(t52 == ((uint8_t)30ULL));
                    if (!t53) {
                        goto gm_lb19;
                    }
                    goto gm_lb13;
                }
gm_lb19:;
                goto gm_lb12;
            }
gm_lb13:;
            gm_b16_8 t54;
            GM_ST(void *, (uint8_t *)&t54, (void *)(gm_skr6p9lfc5ftp));
            GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(10));
            GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l4), t54);
            ((uint8_t *)&gm_l4)[16] = 1;
            goto gm_lb3;
        }
gm_lb12:;
        {
            uint8_t t55 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
            uint8_t t56 = (uint8_t)(t55 == ((uint8_t)6ULL));
            if (!t56) {
                goto gm_lb20;
            }
            {
                memmove(((uint8_t *)&gm_l3), ((((uint8_t *)t29) + 8) + 8), 32);
            }
            gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            uint8_t t58 = gm_f_is_builtin_type_name_v5ttoka(t57);
            if (t58) {
                gm_b16_8 t59;
                GM_ST(void *, (uint8_t *)&t59, (void *)(gm_skr6p9lfc5ftp));
                GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(10));
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t59);
                ((uint8_t *)&gm_l7)[16] = 1;
            } else {
                memset(&gm_l7, 0, sizeof gm_l7);
            }
            {
                memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l7), 24);
            }
            goto gm_lb3;
        }
gm_lb20:;
        {
            memset(&gm_l4, 0, sizeof gm_l4);
            goto gm_lb3;
        }
gm_lb21:;
        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 278, 5);
    }
gm_lb3:;
    memmove(gm_out, ((uint8_t *)&gm_l4), 24);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_declared_kind_4vgnqmf_c(void * a0) { gm_th2lqbo77pvsc gm_r; gm_f_declared_kind_4vgnqmf(&gm_r, a0); return gm_r; }
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dedent_aa5vbel(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_dedent_aa5vbel F;
    gm_b16_8 gm_l0; /* t */
    uint64_t gm_l1; /* from */
    uint64_t gm_l2; /* to */
    gm_b16_8 gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 224u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t3 = gm_l1;
    uint64_t t4 = gm_l2;
    uint64_t x7 = t3;
    uint64_t r5 = (uint64_t)(x7 - t4); bool o6 = r5 > x7;
    uint64_t t8 = o6 ? (0 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r5;
    F.l3 = t8;
    gm_trqfvmjtt4sij t9;
    gm_f_list_uvfu1k1((void *)&t9, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l4 = t9;
    F.l5 = ((uint8_t)1);
    gm_b16_8 t10 = gm_l0;
    gm_l6 = t10;
    {
        gm_node wn11 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hllmhv56ppkl, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t14 = gm_l6;
        gm_b16_8 t15;
        GM_ST(void *, (uint8_t *)&t15, (void *)(gm_so514oj5nbhcu));
        GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(1));
        gm_b0_1 t16 = gm_f_split_obtinjv_s6d4v7m((void *)NULL, (&wn11), NULL, t14, t15);
        if (gm_unw.kind) {
            goto gm_ll13;
        }
    }
    goto gm_ls17;
gm_ll13:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we12; }
    goto gm_lad;
gm_ls17:;
gm_lb1:;
we12:;
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dedent_aa5vbel_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_dedent_aa5vbel F;
    gm_b16_8 gm_l0; /* t */
    uint64_t gm_l1; /* from */
    uint64_t gm_l2; /* to */
    gm_b16_8 gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 224u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t3 = gm_l1;
    uint64_t t4 = gm_l2;
    uint64_t x7 = t3;
    uint64_t r5 = (uint64_t)(x7 - t4); bool o6 = r5 > x7;
    uint64_t t8 = o6 ? (0 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r5;
    F.l3 = t8;
    gm_trqfvmjtt4sij t9;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t9, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l4 = t9;
    F.l5 = ((uint8_t)1);
    gm_b16_8 t10 = gm_l0;
    gm_l6 = t10;
    {
        gm_node wn11 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hllmhv56ppkl_sso7d0d, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t14 = gm_l6;
        gm_b16_8 t15;
        GM_ST(void *, (uint8_t *)&t15, (void *)(gm_so514oj5nbhcu));
        GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(1));
        gm_b0_1 t16 = gm_f_split_obtinjv_smivkkg((void *)NULL, (&wn11), NULL, t14, t15);
        if (gm_unw.kind) {
            goto gm_ll13;
        }
    }
    goto gm_ls17;
gm_ll13:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we12; }
    goto gm_lad;
gm_ls17:;
gm_lb1:;
we12:;
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_expr_3limf78(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_expr_3limf78 F;
    void * gm_l1; /* e */
    gm_t9qkh0rsooc8d gm_l2; /* op */
    void * gm_l3; /* operand */
    void * gm_l4; /* inner */
    void * gm_l5; /* x */
    gm_t9qkh0rsooc8d gm_l6; /* op2 */
    void * gm_l7; /* x */
    gm_b16_8 gm_l8; /* t */
    gm_t08olq97rscn3 gm_l11; /* c */
    void * gm_l12; /* sig */
    void * gm_l13; /* f */
    void * gm_l14; /* h */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    void * gm_l18; /* i */
    void * gm_l19; /* m */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* i */
    void * gm_l26; /* g */
    void * gm_l27; /* wi */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* i */
    void * gm_l31; /* on */
    void * gm_l32; /* f */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* i */
    void * gm_l37; /* v */
    void * gm_l38; /* x */
    gm_b16_8 gm_l39; /* elems */
    void * gm_l42; /* v */
    GM_STACK_CHECK(&F, 2327u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    {
        void * t103 = gm_l1;
        {
            {
                {
                    {
                        {
                            uint8_t t104 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t105 = (uint8_t)(t104 == ((uint8_t)0ULL));
                            if (!t105) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t106 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t107 = (uint8_t)(t106 == ((uint8_t)1ULL));
                            if (!t107) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t108 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t109 = (uint8_t)(t108 == ((uint8_t)2ULL));
                            if (!t109) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        {
                            uint8_t t110 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t111 = (uint8_t)(t110 == ((uint8_t)3ULL));
                            if (!t111) {
                                goto gm_lb7;
                            }
                            goto gm_lb3;
                        }
gm_lb7:;
                        {
                            uint8_t t112 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t113 = (uint8_t)(t112 == ((uint8_t)4ULL));
                            if (!t113) {
                                goto gm_lb8;
                            }
                            goto gm_lb3;
                        }
gm_lb8:;
                        {
                            uint8_t t114 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t115 = (uint8_t)(t114 == ((uint8_t)5ULL));
                            if (!t115) {
                                goto gm_lb9;
                            }
                            goto gm_lb3;
                        }
gm_lb9:;
                        {
                            uint8_t t116 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t117 = (uint8_t)(t116 == ((uint8_t)6ULL));
                            if (!t117) {
                                goto gm_lb10;
                            }
                            goto gm_lb3;
                        }
gm_lb10:;
                        {
                            uint8_t t118 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t119 = (uint8_t)(t118 == ((uint8_t)7ULL));
                            if (!t119) {
                                goto gm_lb11;
                            }
                            goto gm_lb3;
                        }
gm_lb11:;
                        {
                            uint8_t t120 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t121 = (uint8_t)(t120 == ((uint8_t)8ULL));
                            if (!t121) {
                                goto gm_lb12;
                            }
                            goto gm_lb3;
                        }
gm_lb12:;
                        {
                            uint8_t t122 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t123 = (uint8_t)(t122 == ((uint8_t)37ULL));
                            if (!t123) {
                                goto gm_lb13;
                            }
                            goto gm_lb3;
                        }
gm_lb13:;
                        {
                            uint8_t t124 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t125 = (uint8_t)(t124 == ((uint8_t)49ULL));
                            if (!t125) {
                                goto gm_lb14;
                            }
                            goto gm_lb3;
                        }
gm_lb14:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    {
                        {
                            uint8_t t126 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t127 = (uint8_t)(t126 == ((uint8_t)9ULL));
                            if (!t127) {
                                goto gm_lb17;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            uint8_t t128 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t129 = (uint8_t)(t128 == ((uint8_t)11ULL));
                            if (!t129) {
                                goto gm_lb18;
                            }
                            goto gm_lb16;
                        }
gm_lb18:;
                        {
                            uint8_t t130 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t131 = (uint8_t)(t130 == ((uint8_t)15ULL));
                            if (!t131) {
                                goto gm_lb19;
                            }
                            goto gm_lb16;
                        }
gm_lb19:;
                        {
                            uint8_t t132 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t133 = (uint8_t)(t132 == ((uint8_t)17ULL));
                            if (!t133) {
                                goto gm_lb20;
                            }
                            goto gm_lb16;
                        }
gm_lb20:;
                        {
                            uint8_t t134 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t135 = (uint8_t)(t134 == ((uint8_t)23ULL));
                            if (!t135) {
                                goto gm_lb21;
                            }
                            goto gm_lb16;
                        }
gm_lb21:;
                        {
                            uint8_t t136 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t137 = (uint8_t)(t136 == ((uint8_t)30ULL));
                            if (!t137) {
                                goto gm_lb22;
                            }
                            goto gm_lb16;
                        }
gm_lb22:;
                        {
                            uint8_t t138 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t139 = (uint8_t)(t138 == ((uint8_t)24ULL));
                            if (!t139) {
                                goto gm_lb23;
                            }
                            goto gm_lb16;
                        }
gm_lb23:;
                        {
                            uint8_t t140 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t141 = (uint8_t)(t140 == ((uint8_t)25ULL));
                            if (!t141) {
                                goto gm_lb24;
                            }
                            goto gm_lb16;
                        }
gm_lb24:;
                        {
                            uint8_t t142 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t143 = (uint8_t)(t142 == ((uint8_t)26ULL));
                            if (!t143) {
                                goto gm_lb25;
                            }
                            goto gm_lb16;
                        }
gm_lb25:;
                        {
                            uint8_t t144 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t145 = (uint8_t)(t144 == ((uint8_t)10ULL));
                            if (!t145) {
                                goto gm_lb26;
                            }
                            goto gm_lb16;
                        }
gm_lb26:;
                        {
                            uint8_t t146 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t147 = (uint8_t)(t146 == ((uint8_t)13ULL));
                            if (!t147) {
                                goto gm_lb27;
                            }
                            goto gm_lb16;
                        }
gm_lb27:;
                        {
                            uint8_t t148 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t149 = (uint8_t)(t148 == ((uint8_t)16ULL));
                            if (!t149) {
                                goto gm_lb28;
                            }
                            goto gm_lb16;
                        }
gm_lb28:;
                        {
                            uint8_t t150 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t151 = (uint8_t)(t150 == ((uint8_t)28ULL));
                            if (!t151) {
                                goto gm_lb29;
                            }
                            goto gm_lb16;
                        }
gm_lb29:;
                        {
                            uint8_t t152 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t153 = (uint8_t)(t152 == ((uint8_t)18ULL));
                            if (!t153) {
                                goto gm_lb30;
                            }
                            goto gm_lb16;
                        }
gm_lb30:;
                        {
                            uint8_t t154 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t155 = (uint8_t)(t154 == ((uint8_t)48ULL));
                            if (!t155) {
                                goto gm_lb31;
                            }
                            goto gm_lb16;
                        }
gm_lb31:;
                        {
                            uint8_t t156 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t157 = (uint8_t)(t156 == ((uint8_t)19ULL));
                            if (!t157) {
                                goto gm_lb32;
                            }
                            goto gm_lb16;
                        }
gm_lb32:;
                        {
                            uint8_t t158 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t159 = (uint8_t)(t158 == ((uint8_t)20ULL));
                            if (!t159) {
                                goto gm_lb33;
                            }
                            goto gm_lb16;
                        }
gm_lb33:;
                        {
                            uint8_t t160 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t161 = (uint8_t)(t160 == ((uint8_t)21ULL));
                            if (!t161) {
                                goto gm_lb34;
                            }
                            goto gm_lb16;
                        }
gm_lb34:;
                        {
                            uint8_t t162 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t163 = (uint8_t)(t162 == ((uint8_t)22ULL));
                            if (!t163) {
                                goto gm_lb35;
                            }
                            goto gm_lb16;
                        }
gm_lb35:;
                        {
                            uint8_t t164 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t165 = (uint8_t)(t164 == ((uint8_t)27ULL));
                            if (!t165) {
                                goto gm_lb36;
                            }
                            goto gm_lb16;
                        }
gm_lb36:;
                        {
                            uint8_t t166 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t167 = (uint8_t)(t166 == ((uint8_t)34ULL));
                            if (!t167) {
                                goto gm_lb37;
                            }
                            goto gm_lb16;
                        }
gm_lb37:;
                        {
                            uint8_t t168 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t169 = (uint8_t)(t168 == ((uint8_t)47ULL));
                            if (!t169) {
                                goto gm_lb38;
                            }
                            goto gm_lb16;
                        }
gm_lb38:;
                        goto gm_lb15;
                    }
gm_lb16:;
                    void * t170 = gm_l1;
                    gm_closure t171 = ((gm_closure){(void *)gm_f_fn_njv9bd1, (void *)&F.h, cx});
                    gm_f_for_each_child_tkrfoqu(t170, t171);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t172 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t173 = (uint8_t)(t172 == ((uint8_t)12ULL));
                    if (!t173) {
                        goto gm_lb39;
                    }
                    gm_t9qkh0rsooc8d t174 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t103) + 8) + 8));
                    gm_l2 = t174;
                    void * t175 = GM_LD(void *, (((((uint8_t *)t103) + 8) + 8) + 8));
                    gm_l3 = t175;
                    gm_t9qkh0rsooc8d t176 = gm_l2;
                    uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&t176) + 0));
                    uint8_t t178 = (uint8_t)((t177 == ((uint8_t)5ULL)));
                    gm_t9qkh0rsooc8d t179;
                    GM_ST(uint8_t, ((uint8_t *)&t179 + 0), ((uint8_t)5ULL));
                    if (t178) {
                        void * t180 = gm_l3;
                        gm_l4 = t180;
                        {
                            for (;;) {
                                if (!((uint8_t)1)) {
                                    goto gm_lb40;
                                }
                                {
                                    {
                                        {
                                            void * t182 = gm_l4;
                                            uint8_t t183 = GM_LD(uint8_t, ((((uint8_t *)t182) + 8) + 0));
                                            uint8_t t184 = (uint8_t)(t183 == ((uint8_t)9ULL));
                                            if (!t184) {
                                                goto gm_lb44;
                                            }
                                            void * t185 = GM_LD(void *, ((((uint8_t *)t182) + 8) + 8));
                                            gm_l5 = t185;
                                            void * t186 = gm_l5;
                                            gm_l4 = t186;
                                            goto gm_lb43;
                                        }
gm_lb44:;
                                        goto gm_lb40;
                                    }
gm_lb43:;
                                }
gm_lb42:;
                            }
                        }
gm_lb40:;
                        {
                            {
                                void * t187 = gm_l4;
                                uint8_t t188 = GM_LD(uint8_t, ((((uint8_t *)t187) + 8) + 0));
                                uint8_t t189 = (uint8_t)(t188 == ((uint8_t)12ULL));
                                if (!t189) {
                                    goto gm_lb46;
                                }
                                gm_t9qkh0rsooc8d t190 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t187) + 8) + 8));
                                gm_l6 = t190;
                                void * t191 = GM_LD(void *, (((((uint8_t *)t187) + 8) + 8) + 8));
                                gm_l7 = t191;
                                gm_t9qkh0rsooc8d t192 = gm_l6;
                                uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&t192) + 0));
                                uint8_t t194 = (uint8_t)((t193 == ((uint8_t)5ULL)));
                                gm_t9qkh0rsooc8d t195;
                                GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)5ULL));
                                if (t194) {
                                    void * t196 = F.l0;
                                    void * t197 = gm_l7;
                                    gm_tl874t2atnlh3 t198 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t197) + 80));
                                    gm_b16_8 t199 = gm_f_text_kspioh6(t196, GM_CONV(gm_cseahvg8v7p0vs, t198));
                                    gm_l8 = t199;
                                    {
                                        void * t200 = gm_l1;
                                        gm_tl874t2atnlh3 t201 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t200) + 80));
                                        gm_b16_8 t202;
                                        GM_ST(void *, (uint8_t *)&t202, (void *)(gm_sfr3tv65k63d4));
                                        GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(15));
                                        gm_b16_8 t203;
                                        GM_ST(void *, (uint8_t *)&t203, (void *)(gm_snh86nvrv0us3));
                                        GM_ST(uintptr_t, (uint8_t *)&t203 + 8, (uintptr_t)(18));
                                        gm_t4gut2c9fj1kt t204;
                                        gm_f_lint_diag_4vra4qu((void *)&t204, (void *)NULL, cx, NULL, t201, t202, t203);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l9 = t204;
                                    }
                                    void * t205 = (void *)((uint8_t *)&F.l9);
                                    gm_b16_8 t206;
                                    GM_ST(void *, (uint8_t *)&t206, (void *)(gm_sci6hkonrjrne));
                                    GM_ST(uintptr_t, (uint8_t *)&t206 + 8, (uintptr_t)(18));
                                    void * t207 = gm_l1;
                                    gm_tl874t2atnlh3 t208 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t207) + 80));
                                    void * t209 = gm_l7;
                                    gm_b16_8 t210 = gm_l8;
                                    gm_b16_8 t211 = gm_f_paren_unless_simple_mhajkgl((void *)NULL, cx, NULL, t209, t210, ((uint8_t)0));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t212 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t205, t206, t208, t211);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    {
                                        void * t213 = F.l0;
                                        gm_b0_1 t214 = gm_f_push_l0e5v4c((void *)NULL, cx, NULL, t213, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l9)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                }
                                goto gm_lb45;
                            }
gm_lb46:;
                        }
gm_lb45:;
                    }
                    void * t215 = F.l0;
                    void * t216 = gm_l3;
                    gm_b0_1 t217 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t215, t216);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb39:;
            }
            {
                {
                    uint8_t t218 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t219 = (uint8_t)(t218 == ((uint8_t)14ULL));
                    if (!t219) {
                        goto gm_lb47;
                    }
                    memmove(((uint8_t *)&F.l10), ((((uint8_t *)t103) + 8) + 8), 64);
                    {
                        {
                            uint8_t t220 = (uint8_t)(((((uint8_t *)&F.l10) + 8))[32] != 0);
                            if (!t220) {
                                goto gm_lb49;
                            }
                            {
                                memmove(((uint8_t *)&gm_l11), (((uint8_t *)&F.l10) + 8), 32);
                            }
                            {
                                void * t221 = F.l0;
                                gm_b0_1 t222 = gm_f_capture_abs7k4r((void *)NULL, cx, NULL, t221, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l11)), ((uint8_t)1));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb48;
                        }
gm_lb49:;
                    }
gm_lb48:;
                    void * t223 = F.l0;
                    void * t224 = GM_LD(void *, ((uint8_t *)&F.l10));
                    gm_b0_1 t225 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t223, t224);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t226 = F.l0;
                    void * t227 = GM_LD(void *, (((uint8_t *)&F.l10) + 48));
                    gm_b0_1 t228 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t226, t227);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb47:;
                {
                    uint8_t t229 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t230 = (uint8_t)(t229 == ((uint8_t)29ULL));
                    if (!t230) {
                        goto gm_lb50;
                    }
                    void * t231 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l12 = t231;
                    void * t232 = F.l0;
                    void * t233 = gm_l12;
                    gm_b0_1 t234 = gm_f_sig_fn4opan((void *)NULL, cx, NULL, t232, t233, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb50:;
                {
                    {
                        {
                            uint8_t t235 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t236 = (uint8_t)(t235 == ((uint8_t)31ULL));
                            if (!t236) {
                                goto gm_lb53;
                            }
                            goto gm_lb52;
                        }
gm_lb53:;
                        {
                            uint8_t t237 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t238 = (uint8_t)(t237 == ((uint8_t)32ULL));
                            if (!t238) {
                                goto gm_lb54;
                            }
                            goto gm_lb52;
                        }
gm_lb54:;
                        {
                            uint8_t t239 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t240 = (uint8_t)(t239 == ((uint8_t)33ULL));
                            if (!t240) {
                                goto gm_lb55;
                            }
                            goto gm_lb52;
                        }
gm_lb55:;
                        {
                            uint8_t t241 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t242 = (uint8_t)(t241 == ((uint8_t)38ULL));
                            if (!t242) {
                                goto gm_lb56;
                            }
                            goto gm_lb52;
                        }
gm_lb56:;
                        goto gm_lb51;
                    }
gm_lb52:;
                    goto gm_lb1;
                }
gm_lb51:;
                {
                    uint8_t t243 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t244 = (uint8_t)(t243 == ((uint8_t)35ULL));
                    if (!t244) {
                        goto gm_lb57;
                    }
                    void * t245 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l13 = t245;
                    void * t246 = F.l0;
                    void * t247 = gm_l13;
                    gm_b0_1 t248 = gm_f_fn_lit_hd5tsqt((void *)NULL, cx, NULL, t246, t247);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb57:;
            }
            {
                {
                    uint8_t t249 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t250 = (uint8_t)(t249 == ((uint8_t)36ULL));
                    if (!t250) {
                        goto gm_lb58;
                    }
                    void * t251 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l14 = t251;
                    void * t252 = gm_l14;
                    gm_b16_8 t253 = GM_LD(gm_b16_8, (((uint8_t *)t252) + 8));
                    gm_l15 = t253;
                    gm_l16 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t255 = gm_l16;
                            uint64_t t256 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint8_t t257 = (t255 < t256);
                            if (!t257) {
                                goto gm_lb59;
                            }
                            {
                                void * t258 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t260 = gm_l16;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l17), (((uint8_t *)t258) + (uintptr_t)t260 * 72), 72);
                                        void * t261 = F.l0;
                                        void * t262 = GM_LD(void *, (((uint8_t *)&F.l17) + 48));
                                        gm_b0_1 t263 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t261, t262);
                                        if (gm_unw.kind) {
                                            goto gm_ll254;
                                        }
                                        goto gm_lb62;
                                    }
gm_lb63:;
                                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 439, 13);
                                }
gm_lb62:;
                            }
gm_lb61:;
                            uint64_t t264 = gm_l16;
                            uint64_t t265 = (uint64_t)((uint64_t)t264 + (uint64_t)((uint64_t)1ULL));
                            gm_l16 = t265;
                        }
                    }
                    goto gm_ls266;
gm_ll254:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb59; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb61; }
                    }
                    goto gm_lad;
gm_ls266:;
gm_lb59:;
                    goto gm_lb1;
                }
gm_lb58:;
                {
                    uint8_t t267 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t268 = (uint8_t)(t267 == ((uint8_t)39ULL));
                    if (!t268) {
                        goto gm_lb64;
                    }
                    void * t269 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l18 = t269;
                    void * t270 = F.l0;
                    void * t271 = gm_l1;
                    void * t272 = gm_l18;
                    gm_b0_1 t273 = gm_f_if_expr_k16f2n5((void *)NULL, cx, NULL, t270, t271, t272);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb64:;
                {
                    uint8_t t274 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t275 = (uint8_t)(t274 == ((uint8_t)40ULL));
                    if (!t275) {
                        goto gm_lb65;
                    }
                    void * t276 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l19 = t276;
                    void * t277 = F.l0;
                    gm_b16_8 t278;
                    GM_ST(void *, (uint8_t *)&t278, (void *)(gm_s1o0cl13ab3oc));
                    GM_ST(uintptr_t, (uint8_t *)&t278 + 8, (uintptr_t)(17));
                    void * t279 = gm_l19;
                    void * t280 = GM_LD(void *, ((uint8_t *)t279));
                    gm_b0_1 t281 = gm_f_paren_at_av727r5((void *)NULL, cx, NULL, t277, t278, t280, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t282 = F.l0;
                    void * t283 = gm_l19;
                    void * t284 = GM_LD(void *, ((uint8_t *)t283));
                    gm_b0_1 t285 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t282, t284);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t286 = gm_l19;
                    gm_b16_8 t287 = GM_LD(gm_b16_8, (((uint8_t *)t286) + 8));
                    gm_l20 = t287;
                    gm_l21 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t289 = gm_l21;
                            uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                            uint8_t t291 = (t289 < t290);
                            if (!t291) {
                                goto gm_lb66;
                            }
                            {
                                void * t292 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                uint64_t t293 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                uint64_t t294 = gm_l21;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l22), (((uint8_t *)t292) + (uintptr_t)t294 * 48), 48);
                                        gm_l24 = ((uint64_t)0ULL);
                                        uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 8));
                                        gm_l23 = t295;
                                        {
                                            for (;;) {
                                                uint64_t t297 = gm_l24;
                                                uint64_t t298 = gm_l23;
                                                uint8_t t299 = (t297 < t298);
                                                if (!t299) {
                                                    goto gm_lb71;
                                                }
                                                {
                                                    {
                                                        {
                                                            uint64_t t300 = gm_l24;
                                                            gm_l25 = t300;
                                                            void * t301 = F.l0;
                                                            void * t302 = GM_LD(void *, ((uint8_t *)&F.l22));
                                                            uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 8));
                                                            uint64_t t304 = gm_l25;
                                                            void * t305 = (void *)(((uint8_t *)t302) + (uintptr_t)t304 * 64);
                                                            gm_t9qkh0rsooc8d t306;
                                                            GM_ST(uint8_t, ((uint8_t *)&t306 + 0), ((uint8_t)1ULL));
                                                            gm_b0_1 t307 = gm_f_pattern_8qtr7os((void *)NULL, cx, NULL, t301, t305, t306);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll296;
                                                            }
                                                            goto gm_lb74;
                                                        }
gm_lb75:;
                                                        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 446, 17);
                                                    }
gm_lb74:;
                                                }
gm_lb73:;
                                                uint64_t t308 = gm_l24;
                                                uint64_t t309 = (uint64_t)((uint64_t)t308 + (uint64_t)((uint64_t)1ULL));
                                                gm_l24 = t309;
                                            }
                                        }
                                        goto gm_ls310;
gm_ll296:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                        if (gm_unw.kind == GM_BREAK) {
                                        gm_unw.kind = GM_NONE; goto gm_lb71; }
                                        if (gm_unw.kind == GM_CONTINUE) {
                                        gm_unw.kind = GM_NONE; goto gm_lb73; }
                                        }
                                        goto gm_ll288;
gm_ls310:;
gm_lb71:;
                                        {
                                            {
                                                uint8_t t311 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l22) + 16)) != 0);
                                                if (!t311) {
                                                    goto gm_lb77;
                                                }
                                                void * t312 = GM_LD(void *, (((uint8_t *)&F.l22) + 16));
                                                gm_l26 = t312;
                                                void * t313 = F.l0;
                                                void * t314 = gm_l26;
                                                gm_b0_1 t315 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t313, t314);
                                                if (gm_unw.kind) {
                                                    goto gm_ll288;
                                                }
                                                goto gm_lb76;
                                            }
gm_lb77:;
                                        }
gm_lb76:;
                                        void * t316 = F.l0;
                                        void * t317 = GM_LD(void *, (((uint8_t *)&F.l22) + 24));
                                        gm_b0_1 t318 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t316, t317);
                                        if (gm_unw.kind) {
                                            goto gm_ll288;
                                        }
                                        goto gm_lb69;
                                    }
gm_lb70:;
                                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 445, 13);
                                }
gm_lb69:;
                            }
gm_lb68:;
                            uint64_t t319 = gm_l21;
                            uint64_t t320 = (uint64_t)((uint64_t)t319 + (uint64_t)((uint64_t)1ULL));
                            gm_l21 = t320;
                        }
                    }
                    goto gm_ls321;
gm_ll288:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb66; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb68; }
                    }
                    goto gm_lad;
gm_ls321:;
gm_lb66:;
                    goto gm_lb1;
                }
gm_lb65:;
            }
            {
                {
                    uint8_t t322 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t323 = (uint8_t)(t322 == ((uint8_t)41ULL));
                    if (!t323) {
                        goto gm_lb78;
                    }
                    void * t324 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l27 = t324;
                    gm_l29 = ((uint64_t)0ULL);
                    void * t325 = gm_l27;
                    uint64_t t326 = GM_LD(uint64_t, ((((uint8_t *)t325) + 40) + 8));
                    gm_l28 = t326;
                    {
                        for (;;) {
                            uint64_t t328 = gm_l29;
                            uint64_t t329 = gm_l28;
                            uint8_t t330 = (t328 < t329);
                            if (!t330) {
                                goto gm_lb79;
                            }
                            {
                                {
                                    {
                                        uint64_t t331 = gm_l29;
                                        gm_l30 = t331;
                                        void * t332 = F.l0;
                                        void * t333 = gm_l27;
                                        void * t334 = GM_LD(void *, (((uint8_t *)t333) + 40));
                                        uint64_t t335 = GM_LD(uint64_t, ((((uint8_t *)t333) + 40) + 8));
                                        uint64_t t336 = gm_l30;
                                        if ((uintptr_t)t336 >= (uintptr_t)(t335)) gm_trap_index((uintptr_t)t336, t335, gm_src10tru552hn49, 452, 51);
                                        void * t337 = (void *)(((uint8_t *)t334) + (uintptr_t)t336 * 96);
                                        gm_b0_1 t338 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t332, t337);
                                        if (gm_unw.kind) {
                                            goto gm_ll327;
                                        }
                                        goto gm_lb82;
                                    }
gm_lb83:;
                                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 452, 13);
                                }
gm_lb82:;
                            }
gm_lb81:;
                            uint64_t t339 = gm_l29;
                            uint64_t t340 = (uint64_t)((uint64_t)t339 + (uint64_t)((uint64_t)1ULL));
                            gm_l29 = t340;
                        }
                    }
                    goto gm_ls341;
gm_ll327:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb79; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb81; }
                    }
                    goto gm_lad;
gm_ls341:;
gm_lb79:;
                    {
                        {
                            void * t342 = gm_l27;
                            uint8_t t343 = (uint8_t)(GM_LD(void *, (((uint8_t *)t342) + 72)) != 0);
                            if (!t343) {
                                goto gm_lb85;
                            }
                            void * t344 = GM_LD(void *, (((uint8_t *)t342) + 72));
                            gm_l31 = t344;
                            void * t345 = F.l0;
                            void * t346 = gm_l31;
                            gm_b0_1 t347 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t345, t346);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb84;
                        }
gm_lb85:;
                    }
gm_lb84:;
                    {
                        void * t348 = F.l0;
                        void * t349 = gm_l27;
                        gm_b0_1 t350 = gm_f_push_label_hn6s4vp((void *)NULL, cx, NULL, t348, &(*(gm_t1s75i08qtptd *)((uint8_t *)t349)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t351 = F.l0;
                    void * t352 = gm_l27;
                    void * t353 = (void *)(((uint8_t *)t352) + 80);
                    gm_b0_1 t354 = gm_f_block_btrailr((void *)NULL, cx, NULL, t351, t353);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t355 = F.l0;
                        void * t356 = gm_l27;
                        gm_b0_1 t357 = gm_f_pop_label_0jfjsf5((void *)NULL, cx, NULL, t355, &(*(gm_t1s75i08qtptd *)((uint8_t *)t356)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb78:;
                {
                    uint8_t t358 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t359 = (uint8_t)(t358 == ((uint8_t)42ULL));
                    if (!t359) {
                        goto gm_lb86;
                    }
                    void * t360 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l32 = t360;
                    gm_l34 = ((uint64_t)0ULL);
                    void * t361 = gm_l32;
                    uint64_t t362 = GM_LD(uint64_t, ((((uint8_t *)t361) + 40) + 8));
                    gm_l33 = t362;
                    {
                        for (;;) {
                            uint64_t t364 = gm_l34;
                            uint64_t t365 = gm_l33;
                            uint8_t t366 = (t364 < t365);
                            if (!t366) {
                                goto gm_lb87;
                            }
                            {
                                {
                                    {
                                        uint64_t t367 = gm_l34;
                                        gm_l35 = t367;
                                        void * t368 = F.l0;
                                        void * t369 = gm_l32;
                                        void * t370 = GM_LD(void *, (((uint8_t *)t369) + 40));
                                        uint64_t t371 = GM_LD(uint64_t, ((((uint8_t *)t369) + 40) + 8));
                                        uint64_t t372 = gm_l35;
                                        if ((uintptr_t)t372 >= (uintptr_t)(t371)) gm_trap_index((uintptr_t)t372, t371, gm_src10tru552hn49, 459, 49);
                                        void * t373 = (void *)(((uint8_t *)t370) + (uintptr_t)t372 * 64);
                                        gm_t9qkh0rsooc8d t374;
                                        GM_ST(uint8_t, ((uint8_t *)&t374 + 0), ((uint8_t)1ULL));
                                        gm_b0_1 t375 = gm_f_pattern_8qtr7os((void *)NULL, cx, NULL, t368, t373, t374);
                                        if (gm_unw.kind) {
                                            goto gm_ll363;
                                        }
                                        goto gm_lb90;
                                    }
gm_lb91:;
                                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 459, 13);
                                }
gm_lb90:;
                            }
gm_lb89:;
                            uint64_t t376 = gm_l34;
                            uint64_t t377 = (uint64_t)((uint64_t)t376 + (uint64_t)((uint64_t)1ULL));
                            gm_l34 = t377;
                        }
                    }
                    goto gm_ls378;
gm_ll363:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb87; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb89; }
                    }
                    goto gm_lad;
gm_ls378:;
gm_lb87:;
                    void * t379 = F.l0;
                    gm_b16_8 t380;
                    GM_ST(void *, (uint8_t *)&t380, (void *)(gm_shfvspt8ngibo));
                    GM_ST(uintptr_t, (uint8_t *)&t380 + 8, (uintptr_t)(18));
                    void * t381 = gm_l32;
                    void * t382 = GM_LD(void *, (((uint8_t *)t381) + 56));
                    gm_b0_1 t383 = gm_f_paren_at_av727r5((void *)NULL, cx, NULL, t379, t380, t382, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t384 = F.l0;
                    void * t385 = gm_l32;
                    void * t386 = GM_LD(void *, (((uint8_t *)t385) + 56));
                    gm_b0_1 t387 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t384, t386);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t388 = F.l0;
                        void * t389 = gm_l32;
                        gm_b0_1 t390 = gm_f_push_label_hn6s4vp((void *)NULL, cx, NULL, t388, &(*(gm_t1s75i08qtptd *)((uint8_t *)t389)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t391 = F.l0;
                    void * t392 = gm_l32;
                    void * t393 = (void *)(((uint8_t *)t392) + 64);
                    gm_b0_1 t394 = gm_f_block_btrailr((void *)NULL, cx, NULL, t391, t393);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t395 = F.l0;
                        void * t396 = gm_l32;
                        gm_b0_1 t397 = gm_f_pop_label_0jfjsf5((void *)NULL, cx, NULL, t395, &(*(gm_t1s75i08qtptd *)((uint8_t *)t396)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb86:;
            }
            {
                {
                    uint8_t t398 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t399 = (uint8_t)(t398 == ((uint8_t)43ULL));
                    if (!t399) {
                        goto gm_lb92;
                    }
                    memmove(((uint8_t *)&F.l36), ((((uint8_t *)t103) + 8) + 8), 40);
                    void * t400 = F.l0;
                    void * t401 = (void *)((uint8_t *)&F.l36);
                    gm_b0_1 t402 = gm_f_block_btrailr((void *)NULL, cx, NULL, t400, t401);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb92:;
                {
                    uint8_t t403 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t404 = (uint8_t)(t403 == ((uint8_t)44ULL));
                    if (!t404) {
                        goto gm_lb93;
                    }
                    void * t405 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l37 = t405;
                    {
                        {
                            uint8_t t406 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l37)) != 0);
                            if (!t406) {
                                goto gm_lb95;
                            }
                            void * t407 = GM_LD(void *, ((uint8_t *)&gm_l37));
                            gm_l38 = t407;
                            {
                                {
                                    void * t408 = gm_l38;
                                    uint8_t t409 = GM_LD(uint8_t, ((((uint8_t *)t408) + 8) + 0));
                                    uint8_t t410 = (uint8_t)(t409 == ((uint8_t)10ULL));
                                    if (!t410) {
                                        goto gm_lb97;
                                    }
                                    gm_b16_8 t411 = GM_LD(gm_b16_8, ((((uint8_t *)t408) + 8) + 8));
                                    gm_l39 = t411;
                                    uint64_t t412 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                    uint8_t t413 = ((t412 == ((uint64_t)0ULL)));
                                    if (!t413) {
                                        goto gm_lb97;
                                    }
                                    {
                                        void * t414 = gm_l1;
                                        gm_tl874t2atnlh3 t415 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t414) + 80));
                                        gm_b16_8 t416;
                                        GM_ST(void *, (uint8_t *)&t416, (void *)(gm_s0mchol17raon));
                                        GM_ST(uintptr_t, (uint8_t *)&t416 + 8, (uintptr_t)(20));
                                        gm_b16_8 t417;
                                        GM_ST(void *, (uint8_t *)&t417, (void *)(gm_sv7dgo8dqnob9));
                                        GM_ST(uintptr_t, (uint8_t *)&t417 + 8, (uintptr_t)(23));
                                        gm_t4gut2c9fj1kt t418;
                                        gm_f_lint_diag_4vra4qu((void *)&t418, (void *)NULL, cx, NULL, t415, t416, t417);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l40 = t418;
                                    }
                                    void * t419 = (void *)((uint8_t *)&F.l40);
                                    gm_b16_8 t420;
                                    GM_ST(void *, (uint8_t *)&t420, (void *)(gm_setf6r1vff4qq));
                                    GM_ST(uintptr_t, (uint8_t *)&t420 + 8, (uintptr_t)(14));
                                    void * t421 = gm_l1;
                                    gm_tl874t2atnlh3 t422 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t421) + 80));
                                    gm_b16_8 t423;
                                    GM_ST(void *, (uint8_t *)&t423, (void *)(gm_s277jq8ulrihr));
                                    GM_ST(uintptr_t, (uint8_t *)&t423 + 8, (uintptr_t)(6));
                                    gm_b0_1 t424 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t419, t420, t422, t423);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    {
                                        void * t425 = F.l0;
                                        gm_b0_1 t426 = gm_f_push_l0e5v4c((void *)NULL, cx, NULL, t425, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l40)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb96;
                                }
gm_lb97:;
                            }
gm_lb96:;
                            void * t427 = F.l0;
                            gm_b16_8 t428;
                            GM_ST(void *, (uint8_t *)&t428, (void *)(gm_sc06resjcdhg4));
                            GM_ST(uintptr_t, (uint8_t *)&t428 + 8, (uintptr_t)(18));
                            void * t429 = gm_l38;
                            gm_b0_1 t430 = gm_f_paren_at_av727r5((void *)NULL, cx, NULL, t427, t428, t429, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t431 = F.l0;
                            void * t432 = gm_l38;
                            gm_b0_1 t433 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t431, t432);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb94;
                        }
gm_lb95:;
                    }
gm_lb94:;
                    goto gm_lb1;
                }
gm_lb93:;
                {
                    uint8_t t434 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t435 = (uint8_t)(t434 == ((uint8_t)45ULL));
                    if (!t435) {
                        goto gm_lb98;
                    }
                    {
                        memmove(((uint8_t *)&F.l41), ((((uint8_t *)t103) + 8) + 8), 48);
                    }
                    {
                        void * t436 = F.l0;
                        gm_f_use_label_8j0qqam(t436, &(*(gm_t1s75i08qtptd *)((uint8_t *)&F.l41)));
                    }
                    {
                        {
                            uint8_t t437 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l41) + 40)) != 0);
                            if (!t437) {
                                goto gm_lb100;
                            }
                            void * t438 = GM_LD(void *, (((uint8_t *)&F.l41) + 40));
                            gm_l42 = t438;
                            void * t439 = F.l0;
                            void * t440 = gm_l42;
                            gm_b0_1 t441 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t439, t440);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb99;
                        }
gm_lb100:;
                    }
gm_lb99:;
                    goto gm_lb1;
                }
gm_lb98:;
            }
            {
                {
                    uint8_t t442 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t443 = (uint8_t)(t442 == ((uint8_t)46ULL));
                    if (!t443) {
                        goto gm_lb101;
                    }
                    {
                        memmove(((uint8_t *)&F.l43), ((((uint8_t *)t103) + 8) + 8), 40);
                    }
                    {
                        void * t444 = F.l0;
                        gm_f_use_label_8j0qqam(t444, &(*(gm_t1s75i08qtptd *)((uint8_t *)&F.l43)));
                    }
                    goto gm_lb1;
                }
gm_lb101:;
                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 406, 5);
            }
        }
gm_lb1:;
    }
    {
        F.ret = GM_ZERO(gm_b0_1);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_expr_3limf78_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_expr_3limf78 F;
    void * gm_l1; /* e */
    gm_t9qkh0rsooc8d gm_l2; /* op */
    void * gm_l3; /* operand */
    void * gm_l4; /* inner */
    void * gm_l5; /* x */
    gm_t9qkh0rsooc8d gm_l6; /* op2 */
    void * gm_l7; /* x */
    gm_b16_8 gm_l8; /* t */
    gm_t08olq97rscn3 gm_l11; /* c */
    void * gm_l12; /* sig */
    void * gm_l13; /* f */
    void * gm_l14; /* h */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    void * gm_l18; /* i */
    void * gm_l19; /* m */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* i */
    void * gm_l26; /* g */
    void * gm_l27; /* wi */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* i */
    void * gm_l31; /* on */
    void * gm_l32; /* f */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* i */
    void * gm_l37; /* v */
    void * gm_l38; /* x */
    gm_b16_8 gm_l39; /* elems */
    void * gm_l42; /* v */
    GM_STACK_CHECK(&F, 2327u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    {
        void * t103 = gm_l1;
        {
            {
                {
                    {
                        {
                            uint8_t t104 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t105 = (uint8_t)(t104 == ((uint8_t)0ULL));
                            if (!t105) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t106 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t107 = (uint8_t)(t106 == ((uint8_t)1ULL));
                            if (!t107) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t108 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t109 = (uint8_t)(t108 == ((uint8_t)2ULL));
                            if (!t109) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        {
                            uint8_t t110 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t111 = (uint8_t)(t110 == ((uint8_t)3ULL));
                            if (!t111) {
                                goto gm_lb7;
                            }
                            goto gm_lb3;
                        }
gm_lb7:;
                        {
                            uint8_t t112 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t113 = (uint8_t)(t112 == ((uint8_t)4ULL));
                            if (!t113) {
                                goto gm_lb8;
                            }
                            goto gm_lb3;
                        }
gm_lb8:;
                        {
                            uint8_t t114 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t115 = (uint8_t)(t114 == ((uint8_t)5ULL));
                            if (!t115) {
                                goto gm_lb9;
                            }
                            goto gm_lb3;
                        }
gm_lb9:;
                        {
                            uint8_t t116 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t117 = (uint8_t)(t116 == ((uint8_t)6ULL));
                            if (!t117) {
                                goto gm_lb10;
                            }
                            goto gm_lb3;
                        }
gm_lb10:;
                        {
                            uint8_t t118 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t119 = (uint8_t)(t118 == ((uint8_t)7ULL));
                            if (!t119) {
                                goto gm_lb11;
                            }
                            goto gm_lb3;
                        }
gm_lb11:;
                        {
                            uint8_t t120 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t121 = (uint8_t)(t120 == ((uint8_t)8ULL));
                            if (!t121) {
                                goto gm_lb12;
                            }
                            goto gm_lb3;
                        }
gm_lb12:;
                        {
                            uint8_t t122 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t123 = (uint8_t)(t122 == ((uint8_t)37ULL));
                            if (!t123) {
                                goto gm_lb13;
                            }
                            goto gm_lb3;
                        }
gm_lb13:;
                        {
                            uint8_t t124 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t125 = (uint8_t)(t124 == ((uint8_t)49ULL));
                            if (!t125) {
                                goto gm_lb14;
                            }
                            goto gm_lb3;
                        }
gm_lb14:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    {
                        {
                            uint8_t t126 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t127 = (uint8_t)(t126 == ((uint8_t)9ULL));
                            if (!t127) {
                                goto gm_lb17;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            uint8_t t128 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t129 = (uint8_t)(t128 == ((uint8_t)11ULL));
                            if (!t129) {
                                goto gm_lb18;
                            }
                            goto gm_lb16;
                        }
gm_lb18:;
                        {
                            uint8_t t130 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t131 = (uint8_t)(t130 == ((uint8_t)15ULL));
                            if (!t131) {
                                goto gm_lb19;
                            }
                            goto gm_lb16;
                        }
gm_lb19:;
                        {
                            uint8_t t132 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t133 = (uint8_t)(t132 == ((uint8_t)17ULL));
                            if (!t133) {
                                goto gm_lb20;
                            }
                            goto gm_lb16;
                        }
gm_lb20:;
                        {
                            uint8_t t134 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t135 = (uint8_t)(t134 == ((uint8_t)23ULL));
                            if (!t135) {
                                goto gm_lb21;
                            }
                            goto gm_lb16;
                        }
gm_lb21:;
                        {
                            uint8_t t136 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t137 = (uint8_t)(t136 == ((uint8_t)30ULL));
                            if (!t137) {
                                goto gm_lb22;
                            }
                            goto gm_lb16;
                        }
gm_lb22:;
                        {
                            uint8_t t138 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t139 = (uint8_t)(t138 == ((uint8_t)24ULL));
                            if (!t139) {
                                goto gm_lb23;
                            }
                            goto gm_lb16;
                        }
gm_lb23:;
                        {
                            uint8_t t140 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t141 = (uint8_t)(t140 == ((uint8_t)25ULL));
                            if (!t141) {
                                goto gm_lb24;
                            }
                            goto gm_lb16;
                        }
gm_lb24:;
                        {
                            uint8_t t142 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t143 = (uint8_t)(t142 == ((uint8_t)26ULL));
                            if (!t143) {
                                goto gm_lb25;
                            }
                            goto gm_lb16;
                        }
gm_lb25:;
                        {
                            uint8_t t144 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t145 = (uint8_t)(t144 == ((uint8_t)10ULL));
                            if (!t145) {
                                goto gm_lb26;
                            }
                            goto gm_lb16;
                        }
gm_lb26:;
                        {
                            uint8_t t146 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t147 = (uint8_t)(t146 == ((uint8_t)13ULL));
                            if (!t147) {
                                goto gm_lb27;
                            }
                            goto gm_lb16;
                        }
gm_lb27:;
                        {
                            uint8_t t148 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t149 = (uint8_t)(t148 == ((uint8_t)16ULL));
                            if (!t149) {
                                goto gm_lb28;
                            }
                            goto gm_lb16;
                        }
gm_lb28:;
                        {
                            uint8_t t150 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t151 = (uint8_t)(t150 == ((uint8_t)28ULL));
                            if (!t151) {
                                goto gm_lb29;
                            }
                            goto gm_lb16;
                        }
gm_lb29:;
                        {
                            uint8_t t152 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t153 = (uint8_t)(t152 == ((uint8_t)18ULL));
                            if (!t153) {
                                goto gm_lb30;
                            }
                            goto gm_lb16;
                        }
gm_lb30:;
                        {
                            uint8_t t154 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t155 = (uint8_t)(t154 == ((uint8_t)48ULL));
                            if (!t155) {
                                goto gm_lb31;
                            }
                            goto gm_lb16;
                        }
gm_lb31:;
                        {
                            uint8_t t156 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t157 = (uint8_t)(t156 == ((uint8_t)19ULL));
                            if (!t157) {
                                goto gm_lb32;
                            }
                            goto gm_lb16;
                        }
gm_lb32:;
                        {
                            uint8_t t158 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t159 = (uint8_t)(t158 == ((uint8_t)20ULL));
                            if (!t159) {
                                goto gm_lb33;
                            }
                            goto gm_lb16;
                        }
gm_lb33:;
                        {
                            uint8_t t160 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t161 = (uint8_t)(t160 == ((uint8_t)21ULL));
                            if (!t161) {
                                goto gm_lb34;
                            }
                            goto gm_lb16;
                        }
gm_lb34:;
                        {
                            uint8_t t162 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t163 = (uint8_t)(t162 == ((uint8_t)22ULL));
                            if (!t163) {
                                goto gm_lb35;
                            }
                            goto gm_lb16;
                        }
gm_lb35:;
                        {
                            uint8_t t164 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t165 = (uint8_t)(t164 == ((uint8_t)27ULL));
                            if (!t165) {
                                goto gm_lb36;
                            }
                            goto gm_lb16;
                        }
gm_lb36:;
                        {
                            uint8_t t166 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t167 = (uint8_t)(t166 == ((uint8_t)34ULL));
                            if (!t167) {
                                goto gm_lb37;
                            }
                            goto gm_lb16;
                        }
gm_lb37:;
                        {
                            uint8_t t168 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t169 = (uint8_t)(t168 == ((uint8_t)47ULL));
                            if (!t169) {
                                goto gm_lb38;
                            }
                            goto gm_lb16;
                        }
gm_lb38:;
                        goto gm_lb15;
                    }
gm_lb16:;
                    void * t170 = gm_l1;
                    gm_closure t171 = ((gm_closure){(void *)gm_f_fn_njv9bd1, (void *)&F.h, cx});
                    gm_f_for_each_child_tkrfoqu(t170, t171);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t172 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t173 = (uint8_t)(t172 == ((uint8_t)12ULL));
                    if (!t173) {
                        goto gm_lb39;
                    }
                    gm_t9qkh0rsooc8d t174 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t103) + 8) + 8));
                    gm_l2 = t174;
                    void * t175 = GM_LD(void *, (((((uint8_t *)t103) + 8) + 8) + 8));
                    gm_l3 = t175;
                    gm_t9qkh0rsooc8d t176 = gm_l2;
                    uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&t176) + 0));
                    uint8_t t178 = (uint8_t)((t177 == ((uint8_t)5ULL)));
                    gm_t9qkh0rsooc8d t179;
                    GM_ST(uint8_t, ((uint8_t *)&t179 + 0), ((uint8_t)5ULL));
                    if (t178) {
                        void * t180 = gm_l3;
                        gm_l4 = t180;
                        {
                            for (;;) {
                                if (!((uint8_t)1)) {
                                    goto gm_lb40;
                                }
                                {
                                    {
                                        {
                                            void * t182 = gm_l4;
                                            uint8_t t183 = GM_LD(uint8_t, ((((uint8_t *)t182) + 8) + 0));
                                            uint8_t t184 = (uint8_t)(t183 == ((uint8_t)9ULL));
                                            if (!t184) {
                                                goto gm_lb44;
                                            }
                                            void * t185 = GM_LD(void *, ((((uint8_t *)t182) + 8) + 8));
                                            gm_l5 = t185;
                                            void * t186 = gm_l5;
                                            gm_l4 = t186;
                                            goto gm_lb43;
                                        }
gm_lb44:;
                                        goto gm_lb40;
                                    }
gm_lb43:;
                                }
gm_lb42:;
                            }
                        }
gm_lb40:;
                        {
                            {
                                void * t187 = gm_l4;
                                uint8_t t188 = GM_LD(uint8_t, ((((uint8_t *)t187) + 8) + 0));
                                uint8_t t189 = (uint8_t)(t188 == ((uint8_t)12ULL));
                                if (!t189) {
                                    goto gm_lb46;
                                }
                                gm_t9qkh0rsooc8d t190 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t187) + 8) + 8));
                                gm_l6 = t190;
                                void * t191 = GM_LD(void *, (((((uint8_t *)t187) + 8) + 8) + 8));
                                gm_l7 = t191;
                                gm_t9qkh0rsooc8d t192 = gm_l6;
                                uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&t192) + 0));
                                uint8_t t194 = (uint8_t)((t193 == ((uint8_t)5ULL)));
                                gm_t9qkh0rsooc8d t195;
                                GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)5ULL));
                                if (t194) {
                                    void * t196 = F.l0;
                                    void * t197 = gm_l7;
                                    gm_tl874t2atnlh3 t198 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t197) + 80));
                                    gm_b16_8 t199 = gm_f_text_kspioh6(t196, GM_CONV(gm_cseahvg8v7p0vs, t198));
                                    gm_l8 = t199;
                                    {
                                        void * t200 = gm_l1;
                                        gm_tl874t2atnlh3 t201 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t200) + 80));
                                        gm_b16_8 t202;
                                        GM_ST(void *, (uint8_t *)&t202, (void *)(gm_sfr3tv65k63d4));
                                        GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(15));
                                        gm_b16_8 t203;
                                        GM_ST(void *, (uint8_t *)&t203, (void *)(gm_snh86nvrv0us3));
                                        GM_ST(uintptr_t, (uint8_t *)&t203 + 8, (uintptr_t)(18));
                                        gm_t4gut2c9fj1kt t204;
                                        gm_f_lint_diag_4vra4qu_sso7d0d((void *)&t204, (void *)NULL, cx, NULL, t201, t202, t203);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l9 = t204;
                                    }
                                    void * t205 = (void *)((uint8_t *)&F.l9);
                                    gm_b16_8 t206;
                                    GM_ST(void *, (uint8_t *)&t206, (void *)(gm_sci6hkonrjrne));
                                    GM_ST(uintptr_t, (uint8_t *)&t206 + 8, (uintptr_t)(18));
                                    void * t207 = gm_l1;
                                    gm_tl874t2atnlh3 t208 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t207) + 80));
                                    void * t209 = gm_l7;
                                    gm_b16_8 t210 = gm_l8;
                                    gm_b16_8 t211 = gm_f_paren_unless_simple_mhajkgl_sso7d0d((void *)NULL, cx, NULL, t209, t210, ((uint8_t)0));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t212 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t205, t206, t208, t211);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    {
                                        void * t213 = F.l0;
                                        gm_b0_1 t214 = gm_f_push_l0e5v4c_sso7d0d((void *)NULL, cx, NULL, t213, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l9)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                }
                                goto gm_lb45;
                            }
gm_lb46:;
                        }
gm_lb45:;
                    }
                    void * t215 = F.l0;
                    void * t216 = gm_l3;
                    gm_b0_1 t217 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t215, t216);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb39:;
            }
            {
                {
                    uint8_t t218 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t219 = (uint8_t)(t218 == ((uint8_t)14ULL));
                    if (!t219) {
                        goto gm_lb47;
                    }
                    memmove(((uint8_t *)&F.l10), ((((uint8_t *)t103) + 8) + 8), 64);
                    {
                        {
                            uint8_t t220 = (uint8_t)(((((uint8_t *)&F.l10) + 8))[32] != 0);
                            if (!t220) {
                                goto gm_lb49;
                            }
                            {
                                memmove(((uint8_t *)&gm_l11), (((uint8_t *)&F.l10) + 8), 32);
                            }
                            {
                                void * t221 = F.l0;
                                gm_b0_1 t222 = gm_f_capture_abs7k4r_sso7d0d((void *)NULL, cx, NULL, t221, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l11)), ((uint8_t)1));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb48;
                        }
gm_lb49:;
                    }
gm_lb48:;
                    void * t223 = F.l0;
                    void * t224 = GM_LD(void *, ((uint8_t *)&F.l10));
                    gm_b0_1 t225 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t223, t224);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t226 = F.l0;
                    void * t227 = GM_LD(void *, (((uint8_t *)&F.l10) + 48));
                    gm_b0_1 t228 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t226, t227);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb47:;
                {
                    uint8_t t229 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t230 = (uint8_t)(t229 == ((uint8_t)29ULL));
                    if (!t230) {
                        goto gm_lb50;
                    }
                    void * t231 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l12 = t231;
                    void * t232 = F.l0;
                    void * t233 = gm_l12;
                    gm_b0_1 t234 = gm_f_sig_fn4opan_sso7d0d((void *)NULL, cx, NULL, t232, t233, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb50:;
                {
                    {
                        {
                            uint8_t t235 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t236 = (uint8_t)(t235 == ((uint8_t)31ULL));
                            if (!t236) {
                                goto gm_lb53;
                            }
                            goto gm_lb52;
                        }
gm_lb53:;
                        {
                            uint8_t t237 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t238 = (uint8_t)(t237 == ((uint8_t)32ULL));
                            if (!t238) {
                                goto gm_lb54;
                            }
                            goto gm_lb52;
                        }
gm_lb54:;
                        {
                            uint8_t t239 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t240 = (uint8_t)(t239 == ((uint8_t)33ULL));
                            if (!t240) {
                                goto gm_lb55;
                            }
                            goto gm_lb52;
                        }
gm_lb55:;
                        {
                            uint8_t t241 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                            uint8_t t242 = (uint8_t)(t241 == ((uint8_t)38ULL));
                            if (!t242) {
                                goto gm_lb56;
                            }
                            goto gm_lb52;
                        }
gm_lb56:;
                        goto gm_lb51;
                    }
gm_lb52:;
                    goto gm_lb1;
                }
gm_lb51:;
                {
                    uint8_t t243 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t244 = (uint8_t)(t243 == ((uint8_t)35ULL));
                    if (!t244) {
                        goto gm_lb57;
                    }
                    void * t245 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l13 = t245;
                    void * t246 = F.l0;
                    void * t247 = gm_l13;
                    gm_b0_1 t248 = gm_f_fn_lit_hd5tsqt_sso7d0d((void *)NULL, cx, NULL, t246, t247);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb57:;
            }
            {
                {
                    uint8_t t249 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t250 = (uint8_t)(t249 == ((uint8_t)36ULL));
                    if (!t250) {
                        goto gm_lb58;
                    }
                    void * t251 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l14 = t251;
                    void * t252 = gm_l14;
                    gm_b16_8 t253 = GM_LD(gm_b16_8, (((uint8_t *)t252) + 8));
                    gm_l15 = t253;
                    gm_l16 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t255 = gm_l16;
                            uint64_t t256 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint8_t t257 = (t255 < t256);
                            if (!t257) {
                                goto gm_lb59;
                            }
                            {
                                void * t258 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t260 = gm_l16;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l17), (((uint8_t *)t258) + (uintptr_t)t260 * 72), 72);
                                        void * t261 = F.l0;
                                        void * t262 = GM_LD(void *, (((uint8_t *)&F.l17) + 48));
                                        gm_b0_1 t263 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t261, t262);
                                        if (gm_unw.kind) {
                                            goto gm_ll254;
                                        }
                                        goto gm_lb62;
                                    }
gm_lb63:;
                                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 439, 13);
                                }
gm_lb62:;
                            }
gm_lb61:;
                            uint64_t t264 = gm_l16;
                            uint64_t t265 = (uint64_t)((uint64_t)t264 + (uint64_t)((uint64_t)1ULL));
                            gm_l16 = t265;
                        }
                    }
                    goto gm_ls266;
gm_ll254:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb59; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb61; }
                    }
                    goto gm_lad;
gm_ls266:;
gm_lb59:;
                    goto gm_lb1;
                }
gm_lb58:;
                {
                    uint8_t t267 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t268 = (uint8_t)(t267 == ((uint8_t)39ULL));
                    if (!t268) {
                        goto gm_lb64;
                    }
                    void * t269 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l18 = t269;
                    void * t270 = F.l0;
                    void * t271 = gm_l1;
                    void * t272 = gm_l18;
                    gm_b0_1 t273 = gm_f_if_expr_k16f2n5_sso7d0d((void *)NULL, cx, NULL, t270, t271, t272);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb64:;
                {
                    uint8_t t274 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t275 = (uint8_t)(t274 == ((uint8_t)40ULL));
                    if (!t275) {
                        goto gm_lb65;
                    }
                    void * t276 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l19 = t276;
                    void * t277 = F.l0;
                    gm_b16_8 t278;
                    GM_ST(void *, (uint8_t *)&t278, (void *)(gm_s1o0cl13ab3oc));
                    GM_ST(uintptr_t, (uint8_t *)&t278 + 8, (uintptr_t)(17));
                    void * t279 = gm_l19;
                    void * t280 = GM_LD(void *, ((uint8_t *)t279));
                    gm_b0_1 t281 = gm_f_paren_at_av727r5_sso7d0d((void *)NULL, cx, NULL, t277, t278, t280, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t282 = F.l0;
                    void * t283 = gm_l19;
                    void * t284 = GM_LD(void *, ((uint8_t *)t283));
                    gm_b0_1 t285 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t282, t284);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t286 = gm_l19;
                    gm_b16_8 t287 = GM_LD(gm_b16_8, (((uint8_t *)t286) + 8));
                    gm_l20 = t287;
                    gm_l21 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t289 = gm_l21;
                            uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                            uint8_t t291 = (t289 < t290);
                            if (!t291) {
                                goto gm_lb66;
                            }
                            {
                                void * t292 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                uint64_t t293 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                uint64_t t294 = gm_l21;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l22), (((uint8_t *)t292) + (uintptr_t)t294 * 48), 48);
                                        gm_l24 = ((uint64_t)0ULL);
                                        uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 8));
                                        gm_l23 = t295;
                                        {
                                            for (;;) {
                                                uint64_t t297 = gm_l24;
                                                uint64_t t298 = gm_l23;
                                                uint8_t t299 = (t297 < t298);
                                                if (!t299) {
                                                    goto gm_lb71;
                                                }
                                                {
                                                    {
                                                        {
                                                            uint64_t t300 = gm_l24;
                                                            gm_l25 = t300;
                                                            void * t301 = F.l0;
                                                            void * t302 = GM_LD(void *, ((uint8_t *)&F.l22));
                                                            uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 8));
                                                            uint64_t t304 = gm_l25;
                                                            void * t305 = (void *)(((uint8_t *)t302) + (uintptr_t)t304 * 64);
                                                            gm_t9qkh0rsooc8d t306;
                                                            GM_ST(uint8_t, ((uint8_t *)&t306 + 0), ((uint8_t)1ULL));
                                                            gm_b0_1 t307 = gm_f_pattern_8qtr7os_sso7d0d((void *)NULL, cx, NULL, t301, t305, t306);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll296;
                                                            }
                                                            goto gm_lb74;
                                                        }
gm_lb75:;
                                                        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 446, 17);
                                                    }
gm_lb74:;
                                                }
gm_lb73:;
                                                uint64_t t308 = gm_l24;
                                                uint64_t t309 = (uint64_t)((uint64_t)t308 + (uint64_t)((uint64_t)1ULL));
                                                gm_l24 = t309;
                                            }
                                        }
                                        goto gm_ls310;
gm_ll296:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                        if (gm_unw.kind == GM_BREAK) {
                                        gm_unw.kind = GM_NONE; goto gm_lb71; }
                                        if (gm_unw.kind == GM_CONTINUE) {
                                        gm_unw.kind = GM_NONE; goto gm_lb73; }
                                        }
                                        goto gm_ll288;
gm_ls310:;
gm_lb71:;
                                        {
                                            {
                                                uint8_t t311 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l22) + 16)) != 0);
                                                if (!t311) {
                                                    goto gm_lb77;
                                                }
                                                void * t312 = GM_LD(void *, (((uint8_t *)&F.l22) + 16));
                                                gm_l26 = t312;
                                                void * t313 = F.l0;
                                                void * t314 = gm_l26;
                                                gm_b0_1 t315 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t313, t314);
                                                if (gm_unw.kind) {
                                                    goto gm_ll288;
                                                }
                                                goto gm_lb76;
                                            }
gm_lb77:;
                                        }
gm_lb76:;
                                        void * t316 = F.l0;
                                        void * t317 = GM_LD(void *, (((uint8_t *)&F.l22) + 24));
                                        gm_b0_1 t318 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t316, t317);
                                        if (gm_unw.kind) {
                                            goto gm_ll288;
                                        }
                                        goto gm_lb69;
                                    }
gm_lb70:;
                                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 445, 13);
                                }
gm_lb69:;
                            }
gm_lb68:;
                            uint64_t t319 = gm_l21;
                            uint64_t t320 = (uint64_t)((uint64_t)t319 + (uint64_t)((uint64_t)1ULL));
                            gm_l21 = t320;
                        }
                    }
                    goto gm_ls321;
gm_ll288:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb66; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb68; }
                    }
                    goto gm_lad;
gm_ls321:;
gm_lb66:;
                    goto gm_lb1;
                }
gm_lb65:;
            }
            {
                {
                    uint8_t t322 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t323 = (uint8_t)(t322 == ((uint8_t)41ULL));
                    if (!t323) {
                        goto gm_lb78;
                    }
                    void * t324 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l27 = t324;
                    gm_l29 = ((uint64_t)0ULL);
                    void * t325 = gm_l27;
                    uint64_t t326 = GM_LD(uint64_t, ((((uint8_t *)t325) + 40) + 8));
                    gm_l28 = t326;
                    {
                        for (;;) {
                            uint64_t t328 = gm_l29;
                            uint64_t t329 = gm_l28;
                            uint8_t t330 = (t328 < t329);
                            if (!t330) {
                                goto gm_lb79;
                            }
                            {
                                {
                                    {
                                        uint64_t t331 = gm_l29;
                                        gm_l30 = t331;
                                        void * t332 = F.l0;
                                        void * t333 = gm_l27;
                                        void * t334 = GM_LD(void *, (((uint8_t *)t333) + 40));
                                        uint64_t t335 = GM_LD(uint64_t, ((((uint8_t *)t333) + 40) + 8));
                                        uint64_t t336 = gm_l30;
                                        if ((uintptr_t)t336 >= (uintptr_t)(t335)) gm_trap_index((uintptr_t)t336, t335, gm_src10tru552hn49, 452, 51);
                                        void * t337 = (void *)(((uint8_t *)t334) + (uintptr_t)t336 * 96);
                                        gm_b0_1 t338 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t332, t337);
                                        if (gm_unw.kind) {
                                            goto gm_ll327;
                                        }
                                        goto gm_lb82;
                                    }
gm_lb83:;
                                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 452, 13);
                                }
gm_lb82:;
                            }
gm_lb81:;
                            uint64_t t339 = gm_l29;
                            uint64_t t340 = (uint64_t)((uint64_t)t339 + (uint64_t)((uint64_t)1ULL));
                            gm_l29 = t340;
                        }
                    }
                    goto gm_ls341;
gm_ll327:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb79; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb81; }
                    }
                    goto gm_lad;
gm_ls341:;
gm_lb79:;
                    {
                        {
                            void * t342 = gm_l27;
                            uint8_t t343 = (uint8_t)(GM_LD(void *, (((uint8_t *)t342) + 72)) != 0);
                            if (!t343) {
                                goto gm_lb85;
                            }
                            void * t344 = GM_LD(void *, (((uint8_t *)t342) + 72));
                            gm_l31 = t344;
                            void * t345 = F.l0;
                            void * t346 = gm_l31;
                            gm_b0_1 t347 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t345, t346);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb84;
                        }
gm_lb85:;
                    }
gm_lb84:;
                    {
                        void * t348 = F.l0;
                        void * t349 = gm_l27;
                        gm_b0_1 t350 = gm_f_push_label_hn6s4vp_sso7d0d((void *)NULL, cx, NULL, t348, &(*(gm_t1s75i08qtptd *)((uint8_t *)t349)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t351 = F.l0;
                    void * t352 = gm_l27;
                    void * t353 = (void *)(((uint8_t *)t352) + 80);
                    gm_b0_1 t354 = gm_f_block_btrailr_sso7d0d((void *)NULL, cx, NULL, t351, t353);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t355 = F.l0;
                        void * t356 = gm_l27;
                        gm_b0_1 t357 = gm_f_pop_label_0jfjsf5_sso7d0d((void *)NULL, cx, NULL, t355, &(*(gm_t1s75i08qtptd *)((uint8_t *)t356)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb78:;
                {
                    uint8_t t358 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t359 = (uint8_t)(t358 == ((uint8_t)42ULL));
                    if (!t359) {
                        goto gm_lb86;
                    }
                    void * t360 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l32 = t360;
                    gm_l34 = ((uint64_t)0ULL);
                    void * t361 = gm_l32;
                    uint64_t t362 = GM_LD(uint64_t, ((((uint8_t *)t361) + 40) + 8));
                    gm_l33 = t362;
                    {
                        for (;;) {
                            uint64_t t364 = gm_l34;
                            uint64_t t365 = gm_l33;
                            uint8_t t366 = (t364 < t365);
                            if (!t366) {
                                goto gm_lb87;
                            }
                            {
                                {
                                    {
                                        uint64_t t367 = gm_l34;
                                        gm_l35 = t367;
                                        void * t368 = F.l0;
                                        void * t369 = gm_l32;
                                        void * t370 = GM_LD(void *, (((uint8_t *)t369) + 40));
                                        uint64_t t371 = GM_LD(uint64_t, ((((uint8_t *)t369) + 40) + 8));
                                        uint64_t t372 = gm_l35;
                                        if ((uintptr_t)t372 >= (uintptr_t)(t371)) gm_trap_index((uintptr_t)t372, t371, gm_src10tru552hn49, 459, 49);
                                        void * t373 = (void *)(((uint8_t *)t370) + (uintptr_t)t372 * 64);
                                        gm_t9qkh0rsooc8d t374;
                                        GM_ST(uint8_t, ((uint8_t *)&t374 + 0), ((uint8_t)1ULL));
                                        gm_b0_1 t375 = gm_f_pattern_8qtr7os_sso7d0d((void *)NULL, cx, NULL, t368, t373, t374);
                                        if (gm_unw.kind) {
                                            goto gm_ll363;
                                        }
                                        goto gm_lb90;
                                    }
gm_lb91:;
                                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 459, 13);
                                }
gm_lb90:;
                            }
gm_lb89:;
                            uint64_t t376 = gm_l34;
                            uint64_t t377 = (uint64_t)((uint64_t)t376 + (uint64_t)((uint64_t)1ULL));
                            gm_l34 = t377;
                        }
                    }
                    goto gm_ls378;
gm_ll363:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb87; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb89; }
                    }
                    goto gm_lad;
gm_ls378:;
gm_lb87:;
                    void * t379 = F.l0;
                    gm_b16_8 t380;
                    GM_ST(void *, (uint8_t *)&t380, (void *)(gm_shfvspt8ngibo));
                    GM_ST(uintptr_t, (uint8_t *)&t380 + 8, (uintptr_t)(18));
                    void * t381 = gm_l32;
                    void * t382 = GM_LD(void *, (((uint8_t *)t381) + 56));
                    gm_b0_1 t383 = gm_f_paren_at_av727r5_sso7d0d((void *)NULL, cx, NULL, t379, t380, t382, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t384 = F.l0;
                    void * t385 = gm_l32;
                    void * t386 = GM_LD(void *, (((uint8_t *)t385) + 56));
                    gm_b0_1 t387 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t384, t386);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t388 = F.l0;
                        void * t389 = gm_l32;
                        gm_b0_1 t390 = gm_f_push_label_hn6s4vp_sso7d0d((void *)NULL, cx, NULL, t388, &(*(gm_t1s75i08qtptd *)((uint8_t *)t389)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t391 = F.l0;
                    void * t392 = gm_l32;
                    void * t393 = (void *)(((uint8_t *)t392) + 64);
                    gm_b0_1 t394 = gm_f_block_btrailr_sso7d0d((void *)NULL, cx, NULL, t391, t393);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t395 = F.l0;
                        void * t396 = gm_l32;
                        gm_b0_1 t397 = gm_f_pop_label_0jfjsf5_sso7d0d((void *)NULL, cx, NULL, t395, &(*(gm_t1s75i08qtptd *)((uint8_t *)t396)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb86:;
            }
            {
                {
                    uint8_t t398 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t399 = (uint8_t)(t398 == ((uint8_t)43ULL));
                    if (!t399) {
                        goto gm_lb92;
                    }
                    memmove(((uint8_t *)&F.l36), ((((uint8_t *)t103) + 8) + 8), 40);
                    void * t400 = F.l0;
                    void * t401 = (void *)((uint8_t *)&F.l36);
                    gm_b0_1 t402 = gm_f_block_btrailr_sso7d0d((void *)NULL, cx, NULL, t400, t401);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb92:;
                {
                    uint8_t t403 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t404 = (uint8_t)(t403 == ((uint8_t)44ULL));
                    if (!t404) {
                        goto gm_lb93;
                    }
                    void * t405 = GM_LD(void *, ((((uint8_t *)t103) + 8) + 8));
                    gm_l37 = t405;
                    {
                        {
                            uint8_t t406 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l37)) != 0);
                            if (!t406) {
                                goto gm_lb95;
                            }
                            void * t407 = GM_LD(void *, ((uint8_t *)&gm_l37));
                            gm_l38 = t407;
                            {
                                {
                                    void * t408 = gm_l38;
                                    uint8_t t409 = GM_LD(uint8_t, ((((uint8_t *)t408) + 8) + 0));
                                    uint8_t t410 = (uint8_t)(t409 == ((uint8_t)10ULL));
                                    if (!t410) {
                                        goto gm_lb97;
                                    }
                                    gm_b16_8 t411 = GM_LD(gm_b16_8, ((((uint8_t *)t408) + 8) + 8));
                                    gm_l39 = t411;
                                    uint64_t t412 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                    uint8_t t413 = ((t412 == ((uint64_t)0ULL)));
                                    if (!t413) {
                                        goto gm_lb97;
                                    }
                                    {
                                        void * t414 = gm_l1;
                                        gm_tl874t2atnlh3 t415 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t414) + 80));
                                        gm_b16_8 t416;
                                        GM_ST(void *, (uint8_t *)&t416, (void *)(gm_s0mchol17raon));
                                        GM_ST(uintptr_t, (uint8_t *)&t416 + 8, (uintptr_t)(20));
                                        gm_b16_8 t417;
                                        GM_ST(void *, (uint8_t *)&t417, (void *)(gm_sv7dgo8dqnob9));
                                        GM_ST(uintptr_t, (uint8_t *)&t417 + 8, (uintptr_t)(23));
                                        gm_t4gut2c9fj1kt t418;
                                        gm_f_lint_diag_4vra4qu_sso7d0d((void *)&t418, (void *)NULL, cx, NULL, t415, t416, t417);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l40 = t418;
                                    }
                                    void * t419 = (void *)((uint8_t *)&F.l40);
                                    gm_b16_8 t420;
                                    GM_ST(void *, (uint8_t *)&t420, (void *)(gm_setf6r1vff4qq));
                                    GM_ST(uintptr_t, (uint8_t *)&t420 + 8, (uintptr_t)(14));
                                    void * t421 = gm_l1;
                                    gm_tl874t2atnlh3 t422 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t421) + 80));
                                    gm_b16_8 t423;
                                    GM_ST(void *, (uint8_t *)&t423, (void *)(gm_s277jq8ulrihr));
                                    GM_ST(uintptr_t, (uint8_t *)&t423 + 8, (uintptr_t)(6));
                                    gm_b0_1 t424 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t419, t420, t422, t423);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    {
                                        void * t425 = F.l0;
                                        gm_b0_1 t426 = gm_f_push_l0e5v4c_sso7d0d((void *)NULL, cx, NULL, t425, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l40)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb96;
                                }
gm_lb97:;
                            }
gm_lb96:;
                            void * t427 = F.l0;
                            gm_b16_8 t428;
                            GM_ST(void *, (uint8_t *)&t428, (void *)(gm_sc06resjcdhg4));
                            GM_ST(uintptr_t, (uint8_t *)&t428 + 8, (uintptr_t)(18));
                            void * t429 = gm_l38;
                            gm_b0_1 t430 = gm_f_paren_at_av727r5_sso7d0d((void *)NULL, cx, NULL, t427, t428, t429, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t431 = F.l0;
                            void * t432 = gm_l38;
                            gm_b0_1 t433 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t431, t432);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb94;
                        }
gm_lb95:;
                    }
gm_lb94:;
                    goto gm_lb1;
                }
gm_lb93:;
                {
                    uint8_t t434 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t435 = (uint8_t)(t434 == ((uint8_t)45ULL));
                    if (!t435) {
                        goto gm_lb98;
                    }
                    {
                        memmove(((uint8_t *)&F.l41), ((((uint8_t *)t103) + 8) + 8), 48);
                    }
                    {
                        void * t436 = F.l0;
                        gm_f_use_label_8j0qqam(t436, &(*(gm_t1s75i08qtptd *)((uint8_t *)&F.l41)));
                    }
                    {
                        {
                            uint8_t t437 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l41) + 40)) != 0);
                            if (!t437) {
                                goto gm_lb100;
                            }
                            void * t438 = GM_LD(void *, (((uint8_t *)&F.l41) + 40));
                            gm_l42 = t438;
                            void * t439 = F.l0;
                            void * t440 = gm_l42;
                            gm_b0_1 t441 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t439, t440);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb99;
                        }
gm_lb100:;
                    }
gm_lb99:;
                    goto gm_lb1;
                }
gm_lb98:;
            }
            {
                {
                    uint8_t t442 = GM_LD(uint8_t, ((((uint8_t *)t103) + 8) + 0));
                    uint8_t t443 = (uint8_t)(t442 == ((uint8_t)46ULL));
                    if (!t443) {
                        goto gm_lb101;
                    }
                    {
                        memmove(((uint8_t *)&F.l43), ((((uint8_t *)t103) + 8) + 8), 40);
                    }
                    {
                        void * t444 = F.l0;
                        gm_f_use_label_8j0qqam(t444, &(*(gm_t1s75i08qtptd *)((uint8_t *)&F.l43)));
                    }
                    goto gm_lb1;
                }
gm_lb101:;
                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 406, 5);
            }
        }
gm_lb1:;
    }
    {
        F.ret = GM_ZERO(gm_b0_1);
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
inline __attribute__((aligned(4))) void gm_f_file_facts_tdo30n8(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_file_facts_tdo30n8 F;
    GM_STACK_CHECK(&F, 224u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_prbqo9j((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t3;
    gm_f_hash_map_2auo7cg((void *)&t3, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t4;
    gm_f_list_7s4om10((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t5;
    gm_f_list_fu17r8d((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t6;
    gm_f_list_prbqo9j((void *)&t6, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tsh0kt6bu03r6 *)gm_out) + 0), t2);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tsh0kt6bu03r6 *)gm_out) + 40), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tsh0kt6bu03r6 *)gm_out) + 104), t4);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tsh0kt6bu03r6 *)gm_out) + 144), t5);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tsh0kt6bu03r6 *)gm_out) + 184), t6);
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
inline __attribute__((aligned(4))) void gm_f_file_facts_tdo30n8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_file_facts_tdo30n8 F;
    GM_STACK_CHECK(&F, 224u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_prbqo9j_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t3;
    gm_f_hash_map_2auo7cg_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t4;
    gm_f_list_7s4om10_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t5;
    gm_f_list_fu17r8d_sso7d0d((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t6;
    gm_f_list_prbqo9j_sso7d0d((void *)&t6, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tsh0kt6bu03r6 *)gm_out) + 0), t2);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tsh0kt6bu03r6 *)gm_out) + 40), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tsh0kt6bu03r6 *)gm_out) + 104), t4);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tsh0kt6bu03r6 *)gm_out) + 144), t5);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tsh0kt6bu03r6 *)gm_out) + 184), t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_lit_hd5tsqt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fn_lit_hd5tsqt F;
    void * gm_l0; /* w */
    void * gm_l1; /* f */
    void * gm_l4; /* e */
    GM_STACK_CHECK(&F, 180u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    void * t6 = gm_l1;
    void * t7 = (void *)((uint8_t *)t6);
    gm_b0_1 t8 = gm_f_sig_fn4opan((void *)NULL, cx, NULL, t5, t7, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t9 = gm_l0;
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t9) + 232), 40);
    }
    {
        void * t10 = gm_l0;
        gm_trqfvmjtt4sij t11;
        gm_f_list_uaa66su((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t10) + 232), t11);
    }
    void * t12 = gm_l0;
    void * t13 = gm_l1;
    gm_b0_1 t14 = gm_f_style_fn_s0c9kjv((void *)NULL, cx, NULL, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t15 = gm_l1;
    {
        {
            uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t15) + 88) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)0ULL));
            if (!t17) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t15) + 88) + 8), 40);
            void * t18 = gm_l0;
            void * t19 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t20 = gm_f_block_btrailr((void *)NULL, cx, NULL, t18, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t15) + 88) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)1ULL));
            if (!t22) {
                goto gm_lb3;
            }
            void * t23 = GM_LD(void *, ((((uint8_t *)t15) + 88) + 8));
            gm_l4 = t23;
            void * t24 = gm_l0;
            void * t25 = gm_l4;
            gm_b0_1 t26 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t24, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 512, 5);
    }
gm_lb1:;
    {
        void * t27 = gm_l0;
        memmove((((uint8_t *)t27) + 232), ((uint8_t *)&F.l2), 40);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_lit_hd5tsqt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fn_lit_hd5tsqt F;
    void * gm_l0; /* w */
    void * gm_l1; /* f */
    void * gm_l4; /* e */
    GM_STACK_CHECK(&F, 180u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    void * t6 = gm_l1;
    void * t7 = (void *)((uint8_t *)t6);
    gm_b0_1 t8 = gm_f_sig_fn4opan_sso7d0d((void *)NULL, cx, NULL, t5, t7, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t9 = gm_l0;
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t9) + 232), 40);
    }
    {
        void * t10 = gm_l0;
        gm_trqfvmjtt4sij t11;
        gm_f_list_uaa66su_sso7d0d((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t10) + 232), t11);
    }
    void * t12 = gm_l0;
    void * t13 = gm_l1;
    gm_b0_1 t14 = gm_f_style_fn_s0c9kjv_sso7d0d((void *)NULL, cx, NULL, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t15 = gm_l1;
    {
        {
            uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t15) + 88) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)0ULL));
            if (!t17) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t15) + 88) + 8), 40);
            void * t18 = gm_l0;
            void * t19 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t20 = gm_f_block_btrailr_sso7d0d((void *)NULL, cx, NULL, t18, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t15) + 88) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)1ULL));
            if (!t22) {
                goto gm_lb3;
            }
            void * t23 = GM_LD(void *, ((((uint8_t *)t15) + 88) + 8));
            gm_l4 = t23;
            void * t24 = gm_l0;
            void * t25 = gm_l4;
            gm_b0_1 t26 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t24, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 512, 5);
    }
gm_lb1:;
    {
        void * t27 = gm_l0;
        memmove((((uint8_t *)t27) + 232), ((uint8_t *)&F.l2), 40);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_njv9bd1(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_gc90qnl(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_gc90qnl F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    uint64_t gm_l2; /* blanks */
    GM_STACK_CHECK(&F, 239u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t7 = gm_l0;
            gm_l1 = t7;
            uint8_t t8 = GM_LD(uint8_t, ((uint8_t *)&((struct gm_fr_dedent_aa5vbel *)((&F.h)->up))->l5));
            if (t8) {
                void * t9 = (void *)((uint8_t *)&((struct gm_fr_dedent_aa5vbel *)((&F.h)->up))->l4);
                gm_b16_8 t10 = gm_l1;
                gm_b0_1 t11 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t9, t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_dedent_aa5vbel *)((&F.h)->up))->l5), ((uint8_t)0));
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t12 = (void *)((uint8_t *)&((struct gm_fr_dedent_aa5vbel *)((&F.h)->up))->l4);
            gm_b0_1 t13 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t12, ((uint8_t)10ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l2 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t14 = gm_l2;
                    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint8_t t16 = (t14 < t15);
                    if (!t16) {
                        goto gm_lb3;
                    }
                    void * t17 = GM_LD(void *, ((uint8_t *)&gm_l1));
                    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t19 = gm_l2;
                    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                    gm_tqs5p4n2tq19v t21;
                    GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)32ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t21 + 1), ((uint8_t)9ULL));
                    uint8_t t22 = 0;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t21) + 0, ((uint8_t *)&t20))) t22 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t21) + 1, ((uint8_t *)&t20))) t22 = 1;
                    uint8_t t23 = (uint8_t)(t22);
                    if (!t23) {
                        goto gm_lb3;
                    }
                    {
                        uint64_t t24 = gm_l2;
                        uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
                        if (o26) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 583, 67);
                        uint64_t t27 = r25;
                        gm_l2 = t27;
                    }
gm_lb5:;
                }
            }
gm_lb3:;
            void * t28 = (void *)((uint8_t *)&((struct gm_fr_dedent_aa5vbel *)((&F.h)->up))->l4);
            void * t29 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint64_t t31 = gm_l2;
            uint64_t t32 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_dedent_aa5vbel *)((&F.h)->up))->l3));
            uint64_t t33 = (t31 < t32 ? t31 : t32);
            uint64_t t34 = (uintptr_t)t33;
            uint64_t t35 = (uintptr_t)t30;
            if (t34 > t35 || t35 > (uintptr_t)t30) gm_trap_slice(t34, t35, t30, gm_src10tru552hn49, 584, 20);
            uint64_t t36 = ((uintptr_t)t30) - (uintptr_t)t33;
            gm_b16_8 t37;
            GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t29 + (uintptr_t)t33 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
            gm_b0_1 t38 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t28, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 575, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_gc90qnl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_gc90qnl F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    uint64_t gm_l2; /* blanks */
    GM_STACK_CHECK(&F, 239u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t7 = gm_l0;
            gm_l1 = t7;
            uint8_t t8 = GM_LD(uint8_t, ((uint8_t *)&((struct gm_fr_dedent_aa5vbel *)((&F.h)->up))->l5));
            if (t8) {
                void * t9 = (void *)((uint8_t *)&((struct gm_fr_dedent_aa5vbel *)((&F.h)->up))->l4);
                gm_b16_8 t10 = gm_l1;
                gm_b0_1 t11 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t9, t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_dedent_aa5vbel *)((&F.h)->up))->l5), ((uint8_t)0));
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t12 = (void *)((uint8_t *)&((struct gm_fr_dedent_aa5vbel *)((&F.h)->up))->l4);
            gm_b0_1 t13 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t12, ((uint8_t)10ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l2 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t14 = gm_l2;
                    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint8_t t16 = (t14 < t15);
                    if (!t16) {
                        goto gm_lb3;
                    }
                    void * t17 = GM_LD(void *, ((uint8_t *)&gm_l1));
                    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t19 = gm_l2;
                    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                    gm_tqs5p4n2tq19v t21;
                    GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)32ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t21 + 1), ((uint8_t)9ULL));
                    uint8_t t22 = 0;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t21) + 0, ((uint8_t *)&t20))) t22 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t21) + 1, ((uint8_t *)&t20))) t22 = 1;
                    uint8_t t23 = (uint8_t)(t22);
                    if (!t23) {
                        goto gm_lb3;
                    }
                    {
                        uint64_t t24 = gm_l2;
                        uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
                        if (o26) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 583, 67);
                        uint64_t t27 = r25;
                        gm_l2 = t27;
                    }
gm_lb5:;
                }
            }
gm_lb3:;
            void * t28 = (void *)((uint8_t *)&((struct gm_fr_dedent_aa5vbel *)((&F.h)->up))->l4);
            void * t29 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint64_t t31 = gm_l2;
            uint64_t t32 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_dedent_aa5vbel *)((&F.h)->up))->l3));
            uint64_t t33 = (t31 < t32 ? t31 : t32);
            uint64_t t34 = (uintptr_t)t33;
            uint64_t t35 = (uintptr_t)t30;
            if (t34 > t35 || t35 > (uintptr_t)t30) gm_trap_slice(t34, t35, t30, gm_src10tru552hn49, 584, 20);
            uint64_t t36 = ((uintptr_t)t30) - (uintptr_t)t33;
            gm_b16_8 t37;
            GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t29 + (uintptr_t)t33 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
            gm_b0_1 t38 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t28, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 575, 5);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_constant_call_vj2jgti(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_constant_call_vj2jgti F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* args */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_b16_8 gm_l7; /* elems */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    GM_STACK_CHECK(&F, 308u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l11;
    void * t22 = gm_l0;
    {
        {
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)18ULL));
            if (!t24) {
                goto gm_lb2;
            }
            gm_b16_8 t25 = GM_LD(gm_b16_8, (((((uint8_t *)t22) + 8) + 8) + 8));
            gm_l1 = t25;
            gm_b16_8 t26 = gm_l1;
            gm_l2 = t26;
            gm_l3 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t27 = gm_l3;
                    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint8_t t29 = (t27 < t28);
                    if (!t29) {
                        goto gm_lb3;
                    }
                    {
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t32 = gm_l3;
                        {
                            {
                                memmove(((uint8_t *)&F.l4), (((uint8_t *)t30) + (uintptr_t)t32 * 152), 152);
                                {
                                    {
                                        {
                                            {
                                                uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                                uint8_t t34 = (uint8_t)(t33 == ((uint8_t)0ULL));
                                                if (!t34) {
                                                    goto gm_lb11;
                                                }
                                                memmove(((uint8_t *)&F.l5), (((uint8_t *)&F.l4) + 8), 96);
                                                goto gm_lb10;
                                            }
gm_lb11:;
                                            {
                                                uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                                uint8_t t36 = (uint8_t)(t35 == ((uint8_t)1ULL));
                                                if (!t36) {
                                                    goto gm_lb12;
                                                }
                                                memmove(((uint8_t *)&F.l5), ((((uint8_t *)&F.l4) + 8) + 32), 96);
                                                goto gm_lb10;
                                            }
gm_lb12:;
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        void * t37 = (void *)((uint8_t *)&F.l5);
                                        uint8_t t38 = gm_f_is_literal_9ac2fdt(t37);
                                        uint8_t t39 = (uint8_t)!t38;
                                        if (t39) {
                                            F.ret = ((uint8_t)0);
                                            goto gm_fret;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t41 = (uint8_t)(t40 == ((uint8_t)2ULL));
                                        if (!t41) {
                                            goto gm_lb13;
                                        }
                                        F.ret = ((uint8_t)0);
                                        goto gm_fret;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 535, 13);
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 534, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t42 = gm_l3;
                    uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
                    gm_l3 = t43;
                }
            }
gm_lb3:;
            gm_l11 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)10ULL));
            if (!t45) {
                goto gm_lb14;
            }
            gm_b16_8 t46 = GM_LD(gm_b16_8, ((((uint8_t *)t22) + 8) + 8));
            gm_l7 = t46;
            gm_b16_8 t47 = gm_l7;
            gm_l8 = t47;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t48 = gm_l9;
                    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t50 = (t48 < t49);
                    if (!t50) {
                        goto gm_lb15;
                    }
                    {
                        void * t51 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t53 = gm_l9;
                        {
                            {
                                memmove(((uint8_t *)&F.l10), (((uint8_t *)t51) + (uintptr_t)t53 * 144), 144);
                                void * t54 = (void *)(((uint8_t *)&F.l10) + 40);
                                uint8_t t55 = gm_f_is_literal_9ac2fdt(t54);
                                uint8_t t56 = (uint8_t)!t55;
                                if (t56) {
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
                                goto gm_lb18;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 543, 9);
                        }
gm_lb18:;
                    }
gm_lb17:;
                    uint64_t t57 = gm_l9;
                    uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t58;
                }
            }
gm_lb15:;
            gm_l11 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb14:;
        {
            gm_l11 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb20:;
        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 532, 55);
    }
gm_lb1:;
    uint8_t t59 = gm_l11;
    F.ret = t59;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_literal_9ac2fdt(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_literal_9ac2fdt F;
    void * gm_l0; /* e */
    gm_t9qkh0rsooc8d gm_l1; /* op */
    void * gm_l2; /* operand */
    void * gm_l3; /* operand */
    void * gm_l4; /* lhs */
    void * gm_l5; /* rhs */
    GM_STACK_CHECK(&F, 147u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    void * t13 = gm_l0;
    {
        {
            {
                {
                    uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)0ULL));
                    if (!t15) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
                    uint8_t t17 = (uint8_t)(t16 == ((uint8_t)1ULL));
                    if (!t17) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
                    uint8_t t19 = (uint8_t)(t18 == ((uint8_t)2ULL));
                    if (!t19) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)3ULL));
                    if (!t21) {
                        goto gm_lb7;
                    }
                    goto gm_lb3;
                }
gm_lb7:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)12ULL));
            if (!t23) {
                goto gm_lb8;
            }
            gm_t9qkh0rsooc8d t24 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t13) + 8) + 8));
            gm_l1 = t24;
            void * t25 = GM_LD(void *, (((((uint8_t *)t13) + 8) + 8) + 8));
            gm_l2 = t25;
            gm_t9qkh0rsooc8d t26 = gm_l1;
            gm_t9qkh0rsooc8d t27;
            GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)0ULL));
            gm_t9qkh0rsooc8d t28;
            GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)1ULL));
            gm_t0am46iohlpol t29;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t29 + 0), t27);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t29 + 1), t28);
            uint8_t t30 = 0;
            if (gm_eqlv5i3f25jk(((uint8_t *)&t29) + 0, ((uint8_t *)&t26))) t30 = 1;
            if (gm_eqlv5i3f25jk(((uint8_t *)&t29) + 1, ((uint8_t *)&t26))) t30 = 1;
            uint8_t t31 = (uint8_t)(t30);
            if (t31) {
                void * t32 = gm_l2;
                uint8_t t33 = gm_f_is_literal_9ac2fdt(t32);
                gm_l7 = t33;
            } else {
                gm_l7 = ((uint8_t)0);
            }
            uint8_t t34 = gm_l7;
            gm_l6 = t34;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)9ULL));
            if (!t36) {
                goto gm_lb9;
            }
            void * t37 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
            gm_l3 = t37;
            void * t38 = gm_l3;
            uint8_t t39 = gm_f_is_literal_9ac2fdt(t38);
            gm_l6 = t39;
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)13ULL));
            if (!t41) {
                goto gm_lb10;
            }
            void * t42 = GM_LD(void *, (((((uint8_t *)t13) + 8) + 8) + 8));
            gm_l4 = t42;
            void * t43 = GM_LD(void *, (((((uint8_t *)t13) + 8) + 8) + 16));
            gm_l5 = t43;
            void * t44 = gm_l4;
            uint8_t t45 = gm_f_is_literal_9ac2fdt(t44);
            if (t45) {
                void * t46 = gm_l5;
                uint8_t t47 = gm_f_is_literal_9ac2fdt(t46);
                gm_l8 = t47;
            } else {
                gm_l8 = ((uint8_t)0);
            }
            uint8_t t48 = gm_l8;
            gm_l6 = t48;
            goto gm_lb1;
        }
gm_lb10:;
        {
            gm_l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 521, 49);
    }
gm_lb1:;
    uint8_t t49 = gm_l6;
    F.ret = t49;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_item_a3ennq0(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_item_a3ennq0 F;
    void * gm_l0; /* w */
    void * gm_l1; /* it */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* args */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tibupt4dmcqai gm_l10; /* s */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_b16_8 gm_l14; /* args */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_tibupt4dmcqai gm_l18; /* s */
    gm_b16_8 gm_l19; /* name */
    uint8_t gm_l22; /* foreign_ */
    void * gm_l23; /* t */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* i */
    gm_b16_8 gm_l28; /* els */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* i */
    void * gm_l32; /* h */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    void * gm_l37; /* e */
    GM_STACK_CHECK(&F, 1898u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l38;
    gm_tf5srh4mp4b3i gm_l39;
    {
        gm_trqfvmjtt4sij t61;
        gm_f_list_epvducg((void *)&t61, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t61;
        void * t62 = gm_l1;
        gm_b16_8 t63 = GM_LD(gm_b16_8, (((uint8_t *)t62) + 40));
        gm_l3 = t63;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t64 = gm_l4;
                uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t66 = (t64 < t65);
                if (!t66) {
                    goto gm_lb1;
                }
                {
                    void * t67 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t69 = gm_l4;
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t67) + (uintptr_t)t69 * 72), 72);
                            gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                            gm_b16_8 t71;
                            GM_ST(void *, (uint8_t *)&t71, (void *)(gm_slb6cj7ndgvdm));
                            GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(5));
                            uint8_t t72 = (!gm_eq0iqiubfm7e(((uint8_t *)&t70), ((uint8_t *)&t71)));
                            if (t72) {
                                goto gm_lb3;
                            }
                            uint8_t t73 = (uint8_t)(((((uint8_t *)&F.l5) + 32))[16] != 0);
                            if (t73) {
                                gm_b16_8 t74 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 32));
                                gm_l6 = t74;
                            } else {
                                goto gm_lb3;
                            }
                            gm_b16_8 t75 = gm_l6;
                            gm_l7 = t75;
                            gm_l8 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t76 = gm_l8;
                                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint8_t t78 = (t76 < t77);
                                    if (!t78) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t79 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint64_t t81 = gm_l8;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l9), (((uint8_t *)t79) + (uintptr_t)t81 * 96), 96);
                                                {
                                                    {
                                                        uint8_t t82 = GM_LD(uint8_t, ((((uint8_t *)&F.l9) + 8) + 0));
                                                        uint8_t t83 = (uint8_t)(t82 == ((uint8_t)2ULL));
                                                        if (!t83) {
                                                            goto gm_lb12;
                                                        }
                                                        memmove(((uint8_t *)&gm_l10), ((((uint8_t *)&F.l9) + 8) + 8), 24);
                                                        void * t84 = (void *)((uint8_t *)&F.l2);
                                                        gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                                                        gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
                                                        gm_b0_1 t87 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t84, t86);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb11;
                                                    }
gm_lb12:;
                                                }
gm_lb11:;
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 88, 9);
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    uint64_t t88 = gm_l8;
                                    uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
                                    gm_l8 = t89;
                                }
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 85, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t90 = gm_l4;
                uint64_t t91 = (uint64_t)((uint64_t)t90 + (uint64_t)((uint64_t)1ULL));
                gm_l4 = t91;
            }
        }
gm_lb1:;
    }
    {
        void * t92 = gm_l1;
        gm_b16_8 t93 = GM_LD(gm_b16_8, (((uint8_t *)t92) + 40));
        gm_l11 = t93;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t94 = gm_l12;
                uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t96 = (t94 < t95);
                if (!t96) {
                    goto gm_lb13;
                }
                {
                    void * t97 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t99 = gm_l12;
                    {
                        {
                            memmove(((uint8_t *)&F.l13), (((uint8_t *)t97) + (uintptr_t)t99 * 72), 72);
                            gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                            gm_b16_8 t101;
                            GM_ST(void *, (uint8_t *)&t101, (void *)(gm_slb6cj7ndgvdm));
                            GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(5));
                            uint8_t t102 = (!gm_eq0iqiubfm7e(((uint8_t *)&t100), ((uint8_t *)&t101)));
                            if (t102) {
                                goto gm_lb15;
                            }
                            uint8_t t103 = (uint8_t)(((((uint8_t *)&F.l13) + 32))[16] != 0);
                            if (t103) {
                                gm_b16_8 t104 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 32));
                                gm_l14 = t104;
                            } else {
                                goto gm_lb15;
                            }
                            gm_b16_8 t105 = gm_l14;
                            gm_l15 = t105;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t106 = gm_l16;
                                    uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t108 = (t106 < t107);
                                    if (!t108) {
                                        goto gm_lb18;
                                    }
                                    {
                                        void * t109 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                        uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint64_t t111 = gm_l16;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l17), (((uint8_t *)t109) + (uintptr_t)t111 * 96), 96);
                                                {
                                                    {
                                                        uint8_t t112 = GM_LD(uint8_t, ((((uint8_t *)&F.l17) + 8) + 0));
                                                        uint8_t t113 = (uint8_t)(t112 == ((uint8_t)2ULL));
                                                        if (!t113) {
                                                            goto gm_lb24;
                                                        }
                                                        memmove(((uint8_t *)&gm_l18), ((((uint8_t *)&F.l17) + 8) + 8), 24);
                                                        gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                                                        gm_l19 = t114;
                                                        {
                                                            {
                                                                gm_b16_8 t115 = gm_l19;
                                                                gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
                                                                gm_b16_8 t117;
                                                                GM_ST(void *, (uint8_t *)&t117, (void *)(gm_s0nf1rg04f3m5));
                                                                GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(3));
                                                                uint8_t t118 = (!gm_eq0iqiubfm7e(((uint8_t *)&t116), ((uint8_t *)&t117)));
                                                                if (!t118) {
                                                                    goto gm_lb26;
                                                                }
                                                                gm_b16_8 t119 = gm_l19;
                                                                gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&t119));
                                                                gm_tf5srh4mp4b3i t121 = gm_f_rule_scmud9h(t120);
                                                                gm_l39 = t121;
                                                                {
                                                                    {
                                                                        uint8_t t122 = (uint8_t)((((uint8_t *)&gm_l39))[8] != 0);
                                                                        if (t122) {
                                                                            goto gm_lb28;
                                                                        }
                                                                        gm_l38 = ((uint8_t)1);
                                                                        goto gm_lb27;
                                                                    }
gm_lb28:;
                                                                    {
                                                                        gm_l38 = ((uint8_t)0);
                                                                        goto gm_lb27;
                                                                    }
gm_lb29:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 98, 42);
                                                                }
gm_lb27:;
                                                                uint8_t t123 = gm_l38;
                                                                if (!t123) {
                                                                    goto gm_lb26;
                                                                }
                                                                {
                                                                    gm_tl874t2atnlh3 t124 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l17) + 80));
                                                                    gm_b16_8 t125 = gm_l19;
                                                                    gm_tnpifv20irnph t126;
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t126 + 0), t125);
                                                                    gm_b16_8 t127 = gm_f_format_h13dbf2((void *)NULL, cx, NULL, t126);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
                                                                    gm_t4gut2c9fj1kt t129;
                                                                    gm_f_error_s6hn871((void *)&t129, (void *)NULL, cx, NULL, t124, t128);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    F.l20 = t129;
                                                                }
                                                                void * t130 = (void *)((uint8_t *)&F.l20);
                                                                gm_b16_8 t131;
                                                                GM_ST(void *, (uint8_t *)&t131, (void *)(gm_s91c3em0lmpov));
                                                                GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(36));
                                                                gm_b0_1 t132 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t130, t131);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                {
                                                                    void * t133 = gm_l0;
                                                                    void * t134 = (void *)((((uint8_t *)t133) + 8) + 184);
                                                                    gm_b0_1 t135 = gm_f_push_l0rgbjf((void *)NULL, cx, NULL, t134, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l20)));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                goto gm_lb25;
                                                            }
gm_lb26:;
                                                        }
gm_lb25:;
                                                        goto gm_lb23;
                                                    }
gm_lb24:;
                                                }
gm_lb23:;
                                                goto gm_lb21;
                                            }
gm_lb22:;
                                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 95, 9);
                                        }
gm_lb21:;
                                    }
gm_lb20:;
                                    uint64_t t136 = gm_l16;
                                    uint64_t t137 = (uint64_t)((uint64_t)t136 + (uint64_t)((uint64_t)1ULL));
                                    gm_l16 = t137;
                                }
                            }
gm_lb18:;
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 92, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t138 = gm_l12;
                uint64_t t139 = (uint64_t)((uint64_t)t138 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t139;
            }
        }
gm_lb13:;
    }
    {
        uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        uint8_t t141 = (t140 > ((uint64_t)0ULL));
        if (t141) {
            void * t142 = gm_l0;
            void * t143 = (void *)((((uint8_t *)t142) + 8) + 144);
            void * t144 = gm_l1;
            gm_tl874t2atnlh3 t145 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t144) + 4));
            gm_trqfvmjtt4sij t146 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
            gm_tsu0mic7gtnv6 t147;
            GM_ST(uint32_t, (uint8_t *)&t147 + 12, 0);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t147 + 0), t145);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t147 + 16), t146);
            gm_b0_1 t148 = gm_f_push_amge2t0((void *)NULL, cx, NULL, t143, &t147);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t149 = gm_l1;
        {
            {
                uint8_t t150 = GM_LD(uint8_t, ((((uint8_t *)t149) + 64) + 0));
                uint8_t t151 = (uint8_t)(t150 == ((uint8_t)0ULL));
                if (!t151) {
                    goto gm_lb31;
                }
                memmove(((uint8_t *)&F.l21), ((((uint8_t *)t149) + 64) + 8), 64);
                void * t152 = GM_LD(void *, (((uint8_t *)&F.l21) + 40));
                {
                    {
                        uint8_t t153 = GM_LD(uint8_t, ((((uint8_t *)t152) + 8) + 0));
                        uint8_t t154 = (uint8_t)(t153 == ((uint8_t)38ULL));
                        if (!t154) {
                            goto gm_lb33;
                        }
                        gm_l22 = ((uint8_t)1);
                        goto gm_lb32;
                    }
gm_lb33:;
                    {
                        gm_l22 = ((uint8_t)0);
                        goto gm_lb32;
                    }
gm_lb34:;
                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 109, 25);
                }
gm_lb32:;
                {
                    {
                        uint64_t t155 = GM_LD(uint64_t, ((((uint8_t *)&F.l21) + 8) + 8));
                        uint8_t t156 = (t155 > ((uint64_t)0ULL));
                        if (!t156) {
                            goto gm_lb36;
                        }
                        uint8_t t157 = gm_l22;
                        uint8_t t158 = (uint8_t)!t157;
                        if (!t158) {
                            goto gm_lb36;
                        }
                        void * t159 = gm_l0;
                        void * t160 = GM_LD(void *, (((uint8_t *)&F.l21) + 8));
                        uint64_t t161 = GM_LD(uint64_t, ((((uint8_t *)&F.l21) + 8) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t161)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t161, gm_src10tru552hn49, 110, 68);
                        void * t162 = (void *)((uint8_t *)&F.l21);
                        gm_b0_1 t163 = gm_f_top_level_name_dv4kpc9((void *)NULL, cx, NULL, t159, &(*(gm_t08olq97rscn3 *)(((uint8_t *)t160) + (uintptr_t)((uint64_t)0ULL) * 32)), t162);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb35;
                    }
gm_lb36:;
                }
gm_lb35:;
                {
                    {
                        uint8_t t164 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l21) + 24)) != 0);
                        if (!t164) {
                            goto gm_lb38;
                        }
                        void * t165 = GM_LD(void *, (((uint8_t *)&F.l21) + 24));
                        gm_l23 = t165;
                        void * t166 = gm_l0;
                        void * t167 = gm_l23;
                        gm_b0_1 t168 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t166, t167);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb37;
                    }
gm_lb38:;
                }
gm_lb37:;
                void * t169 = gm_l0;
                void * t170 = (void *)((uint8_t *)&F.l21);
                gm_b0_1 t171 = gm_f_typed_constant_uh2iipn((void *)NULL, cx, NULL, t169, t170);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t172 = gm_l0;
                void * t173 = GM_LD(void *, (((uint8_t *)&F.l21) + 40));
                gm_b0_1 t174 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t172, t173);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb30;
            }
gm_lb31:;
            {
                uint8_t t175 = GM_LD(uint8_t, ((((uint8_t *)t149) + 64) + 0));
                uint8_t t176 = (uint8_t)(t175 == ((uint8_t)1ULL));
                if (!t176) {
                    goto gm_lb39;
                }
                memmove(((uint8_t *)&F.l24), ((((uint8_t *)t149) + 64) + 8), 64);
                void * t177 = gm_l0;
                void * t178 = (void *)((((uint8_t *)t177) + 8) + 104);
                gm_tl874t2atnlh3 t179 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l24) + 48));
                gm_b0_1 t180 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t178, t179);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t181 = gm_l0;
                void * t182 = GM_LD(void *, ((uint8_t *)&F.l24));
                gm_b0_1 t183 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t181, t182);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l26 = ((uint64_t)0ULL);
                uint64_t t184 = GM_LD(uint64_t, ((((uint8_t *)&F.l24) + 8) + 8));
                gm_l25 = t184;
                {
                    for (;;) {
                        uint64_t t185 = gm_l26;
                        uint64_t t186 = gm_l25;
                        uint8_t t187 = (t185 < t186);
                        if (!t187) {
                            goto gm_lb40;
                        }
                        {
                            {
                                {
                                    uint64_t t188 = gm_l26;
                                    gm_l27 = t188;
                                    void * t189 = gm_l0;
                                    void * t190 = GM_LD(void *, (((uint8_t *)&F.l24) + 8));
                                    uint64_t t191 = GM_LD(uint64_t, ((((uint8_t *)&F.l24) + 8) + 8));
                                    uint64_t t192 = gm_l27;
                                    void * t193 = (void *)(((uint8_t *)t190) + (uintptr_t)t192 * 160);
                                    gm_b0_1 t194 = gm_f_item_a3ennq0((void *)NULL, cx, NULL, t189, t193);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb43;
                                }
gm_lb44:;
                                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 118, 13);
                            }
gm_lb43:;
                        }
gm_lb42:;
                        uint64_t t195 = gm_l26;
                        uint64_t t196 = (uint64_t)((uint64_t)t195 + (uint64_t)((uint64_t)1ULL));
                        gm_l26 = t196;
                    }
                }
gm_lb40:;
                {
                    {
                        uint8_t t197 = (uint8_t)(((((uint8_t *)&F.l24) + 24))[16] != 0);
                        if (!t197) {
                            goto gm_lb46;
                        }
                        gm_b16_8 t198 = GM_LD(gm_b16_8, (((uint8_t *)&F.l24) + 24));
                        gm_l28 = t198;
                        gm_l30 = ((uint64_t)0ULL);
                        uint64_t t199 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                        gm_l29 = t199;
                        {
                            for (;;) {
                                uint64_t t200 = gm_l30;
                                uint64_t t201 = gm_l29;
                                uint8_t t202 = (t200 < t201);
                                if (!t202) {
                                    goto gm_lb47;
                                }
                                {
                                    {
                                        {
                                            uint64_t t203 = gm_l30;
                                            gm_l31 = t203;
                                            void * t204 = gm_l0;
                                            void * t205 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                            uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                            uint64_t t207 = gm_l31;
                                            void * t208 = (void *)(((uint8_t *)t205) + (uintptr_t)t207 * 160);
                                            gm_b0_1 t209 = gm_f_item_a3ennq0((void *)NULL, cx, NULL, t204, t208);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb50;
                                        }
gm_lb51:;
                                        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 120, 17);
                                    }
gm_lb50:;
                                }
gm_lb49:;
                                uint64_t t210 = gm_l30;
                                uint64_t t211 = (uint64_t)((uint64_t)t210 + (uint64_t)((uint64_t)1ULL));
                                gm_l30 = t211;
                            }
                        }
gm_lb47:;
                        goto gm_lb45;
                    }
gm_lb46:;
                }
gm_lb45:;
                goto gm_lb30;
            }
gm_lb39:;
            {
                uint8_t t212 = GM_LD(uint8_t, ((((uint8_t *)t149) + 64) + 0));
                uint8_t t213 = (uint8_t)(t212 == ((uint8_t)2ULL));
                if (!t213) {
                    goto gm_lb52;
                }
                void * t214 = GM_LD(void *, ((((uint8_t *)t149) + 64) + 8));
                gm_l32 = t214;
                void * t215 = gm_l32;
                gm_b16_8 t216 = GM_LD(gm_b16_8, (((uint8_t *)t215) + 64));
                gm_l33 = t216;
                gm_l34 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t217 = gm_l34;
                        uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                        uint8_t t219 = (t217 < t218);
                        if (!t219) {
                            goto gm_lb53;
                        }
                        {
                            void * t220 = GM_LD(void *, ((uint8_t *)&gm_l33));
                            uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                            uint64_t t222 = gm_l34;
                            {
                                {
                                    memmove(((uint8_t *)&F.l35), (((uint8_t *)t220) + (uintptr_t)t222 * 72), 72);
                                    void * t223 = gm_l0;
                                    void * t224 = GM_LD(void *, (((uint8_t *)&F.l35) + 48));
                                    gm_b0_1 t225 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t223, t224);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb56;
                                }
gm_lb57:;
                                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 124, 13);
                            }
gm_lb56:;
                        }
gm_lb55:;
                        uint64_t t226 = gm_l34;
                        uint64_t t227 = (uint64_t)((uint64_t)t226 + (uint64_t)((uint64_t)1ULL));
                        gm_l34 = t227;
                    }
                }
gm_lb53:;
                goto gm_lb30;
            }
gm_lb52:;
            {
                uint8_t t228 = GM_LD(uint8_t, ((((uint8_t *)t149) + 64) + 0));
                uint8_t t229 = (uint8_t)(t228 == ((uint8_t)3ULL));
                if (!t229) {
                    goto gm_lb58;
                }
                memmove(((uint8_t *)&F.l36), ((((uint8_t *)t149) + 64) + 8), 88);
                void * t230 = gm_l0;
                void * t231 = (void *)(((uint8_t *)&F.l36) + 40);
                gm_b0_1 t232 = gm_f_block_btrailr((void *)NULL, cx, NULL, t230, t231);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb30;
            }
gm_lb58:;
            {
                uint8_t t233 = GM_LD(uint8_t, ((((uint8_t *)t149) + 64) + 0));
                uint8_t t234 = (uint8_t)(t233 == ((uint8_t)4ULL));
                if (!t234) {
                    goto gm_lb59;
                }
                void * t235 = GM_LD(void *, ((((uint8_t *)t149) + 64) + 8));
                gm_l37 = t235;
                void * t236 = gm_l0;
                void * t237 = gm_l37;
                gm_b0_1 t238 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t236, t237);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb30;
            }
gm_lb59:;
            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 107, 5);
        }
gm_lb30:;
    }
    {
        F.ret = GM_ZERO(gm_b0_1);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_item_a3ennq0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_item_a3ennq0 F;
    void * gm_l0; /* w */
    void * gm_l1; /* it */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* args */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tibupt4dmcqai gm_l10; /* s */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_b16_8 gm_l14; /* args */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_tibupt4dmcqai gm_l18; /* s */
    gm_b16_8 gm_l19; /* name */
    uint8_t gm_l22; /* foreign_ */
    void * gm_l23; /* t */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* i */
    gm_b16_8 gm_l28; /* els */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* i */
    void * gm_l32; /* h */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    void * gm_l37; /* e */
    GM_STACK_CHECK(&F, 1898u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l38;
    gm_tf5srh4mp4b3i gm_l39;
    {
        gm_trqfvmjtt4sij t61;
        gm_f_list_epvducg_sso7d0d((void *)&t61, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t61;
        void * t62 = gm_l1;
        gm_b16_8 t63 = GM_LD(gm_b16_8, (((uint8_t *)t62) + 40));
        gm_l3 = t63;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t64 = gm_l4;
                uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t66 = (t64 < t65);
                if (!t66) {
                    goto gm_lb1;
                }
                {
                    void * t67 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t69 = gm_l4;
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t67) + (uintptr_t)t69 * 72), 72);
                            gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                            gm_b16_8 t71;
                            GM_ST(void *, (uint8_t *)&t71, (void *)(gm_slb6cj7ndgvdm));
                            GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(5));
                            uint8_t t72 = (!gm_eq0iqiubfm7e(((uint8_t *)&t70), ((uint8_t *)&t71)));
                            if (t72) {
                                goto gm_lb3;
                            }
                            uint8_t t73 = (uint8_t)(((((uint8_t *)&F.l5) + 32))[16] != 0);
                            if (t73) {
                                gm_b16_8 t74 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 32));
                                gm_l6 = t74;
                            } else {
                                goto gm_lb3;
                            }
                            gm_b16_8 t75 = gm_l6;
                            gm_l7 = t75;
                            gm_l8 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t76 = gm_l8;
                                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint8_t t78 = (t76 < t77);
                                    if (!t78) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t79 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint64_t t81 = gm_l8;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l9), (((uint8_t *)t79) + (uintptr_t)t81 * 96), 96);
                                                {
                                                    {
                                                        uint8_t t82 = GM_LD(uint8_t, ((((uint8_t *)&F.l9) + 8) + 0));
                                                        uint8_t t83 = (uint8_t)(t82 == ((uint8_t)2ULL));
                                                        if (!t83) {
                                                            goto gm_lb12;
                                                        }
                                                        memmove(((uint8_t *)&gm_l10), ((((uint8_t *)&F.l9) + 8) + 8), 24);
                                                        void * t84 = (void *)((uint8_t *)&F.l2);
                                                        gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                                                        gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
                                                        gm_b0_1 t87 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t84, t86);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb11;
                                                    }
gm_lb12:;
                                                }
gm_lb11:;
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 88, 9);
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    uint64_t t88 = gm_l8;
                                    uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
                                    gm_l8 = t89;
                                }
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 85, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t90 = gm_l4;
                uint64_t t91 = (uint64_t)((uint64_t)t90 + (uint64_t)((uint64_t)1ULL));
                gm_l4 = t91;
            }
        }
gm_lb1:;
    }
    {
        void * t92 = gm_l1;
        gm_b16_8 t93 = GM_LD(gm_b16_8, (((uint8_t *)t92) + 40));
        gm_l11 = t93;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t94 = gm_l12;
                uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t96 = (t94 < t95);
                if (!t96) {
                    goto gm_lb13;
                }
                {
                    void * t97 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t99 = gm_l12;
                    {
                        {
                            memmove(((uint8_t *)&F.l13), (((uint8_t *)t97) + (uintptr_t)t99 * 72), 72);
                            gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                            gm_b16_8 t101;
                            GM_ST(void *, (uint8_t *)&t101, (void *)(gm_slb6cj7ndgvdm));
                            GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(5));
                            uint8_t t102 = (!gm_eq0iqiubfm7e(((uint8_t *)&t100), ((uint8_t *)&t101)));
                            if (t102) {
                                goto gm_lb15;
                            }
                            uint8_t t103 = (uint8_t)(((((uint8_t *)&F.l13) + 32))[16] != 0);
                            if (t103) {
                                gm_b16_8 t104 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 32));
                                gm_l14 = t104;
                            } else {
                                goto gm_lb15;
                            }
                            gm_b16_8 t105 = gm_l14;
                            gm_l15 = t105;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t106 = gm_l16;
                                    uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t108 = (t106 < t107);
                                    if (!t108) {
                                        goto gm_lb18;
                                    }
                                    {
                                        void * t109 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                        uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint64_t t111 = gm_l16;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l17), (((uint8_t *)t109) + (uintptr_t)t111 * 96), 96);
                                                {
                                                    {
                                                        uint8_t t112 = GM_LD(uint8_t, ((((uint8_t *)&F.l17) + 8) + 0));
                                                        uint8_t t113 = (uint8_t)(t112 == ((uint8_t)2ULL));
                                                        if (!t113) {
                                                            goto gm_lb24;
                                                        }
                                                        memmove(((uint8_t *)&gm_l18), ((((uint8_t *)&F.l17) + 8) + 8), 24);
                                                        gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                                                        gm_l19 = t114;
                                                        {
                                                            {
                                                                gm_b16_8 t115 = gm_l19;
                                                                gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
                                                                gm_b16_8 t117;
                                                                GM_ST(void *, (uint8_t *)&t117, (void *)(gm_s0nf1rg04f3m5));
                                                                GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(3));
                                                                uint8_t t118 = (!gm_eq0iqiubfm7e(((uint8_t *)&t116), ((uint8_t *)&t117)));
                                                                if (!t118) {
                                                                    goto gm_lb26;
                                                                }
                                                                gm_b16_8 t119 = gm_l19;
                                                                gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&t119));
                                                                gm_tf5srh4mp4b3i t121 = gm_f_rule_scmud9h(t120);
                                                                gm_l39 = t121;
                                                                {
                                                                    {
                                                                        uint8_t t122 = (uint8_t)((((uint8_t *)&gm_l39))[8] != 0);
                                                                        if (t122) {
                                                                            goto gm_lb28;
                                                                        }
                                                                        gm_l38 = ((uint8_t)1);
                                                                        goto gm_lb27;
                                                                    }
gm_lb28:;
                                                                    {
                                                                        gm_l38 = ((uint8_t)0);
                                                                        goto gm_lb27;
                                                                    }
gm_lb29:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 98, 42);
                                                                }
gm_lb27:;
                                                                uint8_t t123 = gm_l38;
                                                                if (!t123) {
                                                                    goto gm_lb26;
                                                                }
                                                                {
                                                                    gm_tl874t2atnlh3 t124 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l17) + 80));
                                                                    gm_b16_8 t125 = gm_l19;
                                                                    gm_tnpifv20irnph t126;
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t126 + 0), t125);
                                                                    gm_b16_8 t127 = gm_f_format_h13dbf2_sso7d0d((void *)NULL, cx, NULL, t126);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
                                                                    gm_t4gut2c9fj1kt t129;
                                                                    gm_f_error_s6hn871_sso7d0d((void *)&t129, (void *)NULL, cx, NULL, t124, t128);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    F.l20 = t129;
                                                                }
                                                                void * t130 = (void *)((uint8_t *)&F.l20);
                                                                gm_b16_8 t131;
                                                                GM_ST(void *, (uint8_t *)&t131, (void *)(gm_s91c3em0lmpov));
                                                                GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(36));
                                                                gm_b0_1 t132 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t130, t131);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                {
                                                                    void * t133 = gm_l0;
                                                                    void * t134 = (void *)((((uint8_t *)t133) + 8) + 184);
                                                                    gm_b0_1 t135 = gm_f_push_l0rgbjf_sso7d0d((void *)NULL, cx, NULL, t134, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l20)));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                goto gm_lb25;
                                                            }
gm_lb26:;
                                                        }
gm_lb25:;
                                                        goto gm_lb23;
                                                    }
gm_lb24:;
                                                }
gm_lb23:;
                                                goto gm_lb21;
                                            }
gm_lb22:;
                                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 95, 9);
                                        }
gm_lb21:;
                                    }
gm_lb20:;
                                    uint64_t t136 = gm_l16;
                                    uint64_t t137 = (uint64_t)((uint64_t)t136 + (uint64_t)((uint64_t)1ULL));
                                    gm_l16 = t137;
                                }
                            }
gm_lb18:;
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 92, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t138 = gm_l12;
                uint64_t t139 = (uint64_t)((uint64_t)t138 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t139;
            }
        }
gm_lb13:;
    }
    {
        uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        uint8_t t141 = (t140 > ((uint64_t)0ULL));
        if (t141) {
            void * t142 = gm_l0;
            void * t143 = (void *)((((uint8_t *)t142) + 8) + 144);
            void * t144 = gm_l1;
            gm_tl874t2atnlh3 t145 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t144) + 4));
            gm_trqfvmjtt4sij t146 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
            gm_tsu0mic7gtnv6 t147;
            GM_ST(uint32_t, (uint8_t *)&t147 + 12, 0);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t147 + 0), t145);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t147 + 16), t146);
            gm_b0_1 t148 = gm_f_push_amge2t0_sso7d0d((void *)NULL, cx, NULL, t143, &t147);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t149 = gm_l1;
        {
            {
                uint8_t t150 = GM_LD(uint8_t, ((((uint8_t *)t149) + 64) + 0));
                uint8_t t151 = (uint8_t)(t150 == ((uint8_t)0ULL));
                if (!t151) {
                    goto gm_lb31;
                }
                memmove(((uint8_t *)&F.l21), ((((uint8_t *)t149) + 64) + 8), 64);
                void * t152 = GM_LD(void *, (((uint8_t *)&F.l21) + 40));
                {
                    {
                        uint8_t t153 = GM_LD(uint8_t, ((((uint8_t *)t152) + 8) + 0));
                        uint8_t t154 = (uint8_t)(t153 == ((uint8_t)38ULL));
                        if (!t154) {
                            goto gm_lb33;
                        }
                        gm_l22 = ((uint8_t)1);
                        goto gm_lb32;
                    }
gm_lb33:;
                    {
                        gm_l22 = ((uint8_t)0);
                        goto gm_lb32;
                    }
gm_lb34:;
                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 109, 25);
                }
gm_lb32:;
                {
                    {
                        uint64_t t155 = GM_LD(uint64_t, ((((uint8_t *)&F.l21) + 8) + 8));
                        uint8_t t156 = (t155 > ((uint64_t)0ULL));
                        if (!t156) {
                            goto gm_lb36;
                        }
                        uint8_t t157 = gm_l22;
                        uint8_t t158 = (uint8_t)!t157;
                        if (!t158) {
                            goto gm_lb36;
                        }
                        void * t159 = gm_l0;
                        void * t160 = GM_LD(void *, (((uint8_t *)&F.l21) + 8));
                        uint64_t t161 = GM_LD(uint64_t, ((((uint8_t *)&F.l21) + 8) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t161)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t161, gm_src10tru552hn49, 110, 68);
                        void * t162 = (void *)((uint8_t *)&F.l21);
                        gm_b0_1 t163 = gm_f_top_level_name_dv4kpc9_sso7d0d((void *)NULL, cx, NULL, t159, &(*(gm_t08olq97rscn3 *)(((uint8_t *)t160) + (uintptr_t)((uint64_t)0ULL) * 32)), t162);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb35;
                    }
gm_lb36:;
                }
gm_lb35:;
                {
                    {
                        uint8_t t164 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l21) + 24)) != 0);
                        if (!t164) {
                            goto gm_lb38;
                        }
                        void * t165 = GM_LD(void *, (((uint8_t *)&F.l21) + 24));
                        gm_l23 = t165;
                        void * t166 = gm_l0;
                        void * t167 = gm_l23;
                        gm_b0_1 t168 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t166, t167);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb37;
                    }
gm_lb38:;
                }
gm_lb37:;
                void * t169 = gm_l0;
                void * t170 = (void *)((uint8_t *)&F.l21);
                gm_b0_1 t171 = gm_f_typed_constant_uh2iipn_sso7d0d((void *)NULL, cx, NULL, t169, t170);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t172 = gm_l0;
                void * t173 = GM_LD(void *, (((uint8_t *)&F.l21) + 40));
                gm_b0_1 t174 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t172, t173);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb30;
            }
gm_lb31:;
            {
                uint8_t t175 = GM_LD(uint8_t, ((((uint8_t *)t149) + 64) + 0));
                uint8_t t176 = (uint8_t)(t175 == ((uint8_t)1ULL));
                if (!t176) {
                    goto gm_lb39;
                }
                memmove(((uint8_t *)&F.l24), ((((uint8_t *)t149) + 64) + 8), 64);
                void * t177 = gm_l0;
                void * t178 = (void *)((((uint8_t *)t177) + 8) + 104);
                gm_tl874t2atnlh3 t179 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l24) + 48));
                gm_b0_1 t180 = gm_f_push_0mk7udh_sso7d0d((void *)NULL, cx, NULL, t178, t179);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t181 = gm_l0;
                void * t182 = GM_LD(void *, ((uint8_t *)&F.l24));
                gm_b0_1 t183 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t181, t182);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l26 = ((uint64_t)0ULL);
                uint64_t t184 = GM_LD(uint64_t, ((((uint8_t *)&F.l24) + 8) + 8));
                gm_l25 = t184;
                {
                    for (;;) {
                        uint64_t t185 = gm_l26;
                        uint64_t t186 = gm_l25;
                        uint8_t t187 = (t185 < t186);
                        if (!t187) {
                            goto gm_lb40;
                        }
                        {
                            {
                                {
                                    uint64_t t188 = gm_l26;
                                    gm_l27 = t188;
                                    void * t189 = gm_l0;
                                    void * t190 = GM_LD(void *, (((uint8_t *)&F.l24) + 8));
                                    uint64_t t191 = GM_LD(uint64_t, ((((uint8_t *)&F.l24) + 8) + 8));
                                    uint64_t t192 = gm_l27;
                                    void * t193 = (void *)(((uint8_t *)t190) + (uintptr_t)t192 * 160);
                                    gm_b0_1 t194 = gm_f_item_a3ennq0_sso7d0d((void *)NULL, cx, NULL, t189, t193);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb43;
                                }
gm_lb44:;
                                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 118, 13);
                            }
gm_lb43:;
                        }
gm_lb42:;
                        uint64_t t195 = gm_l26;
                        uint64_t t196 = (uint64_t)((uint64_t)t195 + (uint64_t)((uint64_t)1ULL));
                        gm_l26 = t196;
                    }
                }
gm_lb40:;
                {
                    {
                        uint8_t t197 = (uint8_t)(((((uint8_t *)&F.l24) + 24))[16] != 0);
                        if (!t197) {
                            goto gm_lb46;
                        }
                        gm_b16_8 t198 = GM_LD(gm_b16_8, (((uint8_t *)&F.l24) + 24));
                        gm_l28 = t198;
                        gm_l30 = ((uint64_t)0ULL);
                        uint64_t t199 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                        gm_l29 = t199;
                        {
                            for (;;) {
                                uint64_t t200 = gm_l30;
                                uint64_t t201 = gm_l29;
                                uint8_t t202 = (t200 < t201);
                                if (!t202) {
                                    goto gm_lb47;
                                }
                                {
                                    {
                                        {
                                            uint64_t t203 = gm_l30;
                                            gm_l31 = t203;
                                            void * t204 = gm_l0;
                                            void * t205 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                            uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                            uint64_t t207 = gm_l31;
                                            void * t208 = (void *)(((uint8_t *)t205) + (uintptr_t)t207 * 160);
                                            gm_b0_1 t209 = gm_f_item_a3ennq0_sso7d0d((void *)NULL, cx, NULL, t204, t208);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb50;
                                        }
gm_lb51:;
                                        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 120, 17);
                                    }
gm_lb50:;
                                }
gm_lb49:;
                                uint64_t t210 = gm_l30;
                                uint64_t t211 = (uint64_t)((uint64_t)t210 + (uint64_t)((uint64_t)1ULL));
                                gm_l30 = t211;
                            }
                        }
gm_lb47:;
                        goto gm_lb45;
                    }
gm_lb46:;
                }
gm_lb45:;
                goto gm_lb30;
            }
gm_lb39:;
            {
                uint8_t t212 = GM_LD(uint8_t, ((((uint8_t *)t149) + 64) + 0));
                uint8_t t213 = (uint8_t)(t212 == ((uint8_t)2ULL));
                if (!t213) {
                    goto gm_lb52;
                }
                void * t214 = GM_LD(void *, ((((uint8_t *)t149) + 64) + 8));
                gm_l32 = t214;
                void * t215 = gm_l32;
                gm_b16_8 t216 = GM_LD(gm_b16_8, (((uint8_t *)t215) + 64));
                gm_l33 = t216;
                gm_l34 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t217 = gm_l34;
                        uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                        uint8_t t219 = (t217 < t218);
                        if (!t219) {
                            goto gm_lb53;
                        }
                        {
                            void * t220 = GM_LD(void *, ((uint8_t *)&gm_l33));
                            uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                            uint64_t t222 = gm_l34;
                            {
                                {
                                    memmove(((uint8_t *)&F.l35), (((uint8_t *)t220) + (uintptr_t)t222 * 72), 72);
                                    void * t223 = gm_l0;
                                    void * t224 = GM_LD(void *, (((uint8_t *)&F.l35) + 48));
                                    gm_b0_1 t225 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t223, t224);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb56;
                                }
gm_lb57:;
                                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 124, 13);
                            }
gm_lb56:;
                        }
gm_lb55:;
                        uint64_t t226 = gm_l34;
                        uint64_t t227 = (uint64_t)((uint64_t)t226 + (uint64_t)((uint64_t)1ULL));
                        gm_l34 = t227;
                    }
                }
gm_lb53:;
                goto gm_lb30;
            }
gm_lb52:;
            {
                uint8_t t228 = GM_LD(uint8_t, ((((uint8_t *)t149) + 64) + 0));
                uint8_t t229 = (uint8_t)(t228 == ((uint8_t)3ULL));
                if (!t229) {
                    goto gm_lb58;
                }
                memmove(((uint8_t *)&F.l36), ((((uint8_t *)t149) + 64) + 8), 88);
                void * t230 = gm_l0;
                void * t231 = (void *)(((uint8_t *)&F.l36) + 40);
                gm_b0_1 t232 = gm_f_block_btrailr_sso7d0d((void *)NULL, cx, NULL, t230, t231);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb30;
            }
gm_lb58:;
            {
                uint8_t t233 = GM_LD(uint8_t, ((((uint8_t *)t149) + 64) + 0));
                uint8_t t234 = (uint8_t)(t233 == ((uint8_t)4ULL));
                if (!t234) {
                    goto gm_lb59;
                }
                void * t235 = GM_LD(void *, ((((uint8_t *)t149) + 64) + 8));
                gm_l37 = t235;
                void * t236 = gm_l0;
                void * t237 = gm_l37;
                gm_b0_1 t238 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t236, t237);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb30;
            }
gm_lb59:;
            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 107, 5);
        }
gm_lb30:;
    }
    {
        F.ret = GM_ZERO(gm_b0_1);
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
inline __attribute__((aligned(4))) uint8_t gm_f_mentions_4p99unq(void * a0, gm_b16_8 a1, uint32_t a2, uint32_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mentions_4p99unq F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* name */
    uint32_t gm_l2; /* lo */
    uint32_t gm_l3; /* hi */
    uint64_t gm_l4; /* a */
    uint64_t gm_l5; /* b */
    uint64_t gm_l6; /* m */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l10; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 433u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = ((uint64_t)0ULL);
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 272) + 8));
    gm_l5 = t13;
    {
        for (;;) {
            uint64_t t14 = gm_l4;
            uint64_t t15 = gm_l5;
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                uint64_t t17 = gm_l4;
                uint64_t t18 = gm_l5;
                uint64_t t19 = gm_l4;
                uint64_t x22 = t18;
                uint64_t r20 = (uint64_t)(x22 - t19); bool o21 = r20 > x22;
                if (o21) gm_trap("integer overflow in `-`", gm_src10tru552hn49, 293, 19);
                uint64_t t23 = r20;
                if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_src10tru552hn49, 293, 18);
                uint64_t t24 = (uint64_t)(t23 / ((uint64_t)2ULL));
                uint64_t r25; bool o26 = __builtin_add_overflow(t17, t24, &r25);
                if (o26) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 293, 14);
                uint64_t t27 = r25;
                gm_l6 = t27;
                void * t28 = gm_l0;
                void * t29 = GM_LD(void *, (((uint8_t *)t28) + 272));
                uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 272) + 8));
                uint64_t t31 = gm_l6;
                if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_src10tru552hn49, 294, 12);
                uint32_t t32 = GM_LD(uint32_t, (((((uint8_t *)t29) + (uintptr_t)t31 * 48) + 32) + 4));
                uint32_t t33 = gm_l2;
                uint8_t t34 = (t32 < t33);
                if (t34) {
                    uint64_t t35 = gm_l6;
                    uint64_t r36; bool o37 = __builtin_add_overflow(t35, ((uint64_t)1ULL), &r36);
                    if (o37) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 294, 43);
                    uint64_t t38 = r36;
                    gm_l4 = t38;
                } else {
                    uint64_t t39 = gm_l6;
                    gm_l5 = t39;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t40 = gm_l0;
    void * t41 = GM_LD(void *, (((uint8_t *)t40) + 272));
    uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)t40) + 272) + 8));
    uint64_t t43 = gm_l4;
    uint64_t t44 = (uintptr_t)t43;
    uint64_t t45 = (uintptr_t)t42;
    if (t44 > t45 || t45 > (uintptr_t)t42) gm_trap_slice(t44, t45, t42, gm_src10tru552hn49, 296, 14);
    uint64_t t46 = ((uintptr_t)t42) - (uintptr_t)t43;
    gm_b16_8 t47;
    GM_ST(void *, (uint8_t *)&t47, (void *)(((uint8_t *)t41 + (uintptr_t)t43 * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(t46));
    gm_l7 = t47;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t48 = gm_l8;
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t50 = (t48 < t49);
            if (!t50) {
                goto gm_lb4;
            }
            {
                void * t51 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t53 = gm_l8;
                {
                    {
                        memmove(((uint8_t *)&F.l9), (((uint8_t *)t51) + (uintptr_t)t53 * 48), 48);
                        uint32_t t54 = GM_LD(uint32_t, ((((uint8_t *)&F.l9) + 32) + 4));
                        uint32_t t55 = gm_l3;
                        uint8_t t56 = (t54 >= t55);
                        if (t56) {
                            goto gm_lb4;
                        }
                        {
                            {
                                uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + 0));
                                uint8_t t58 = (uint8_t)(t57 == ((uint8_t)0ULL));
                                if (!t58) {
                                    goto gm_lb10;
                                }
                                gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 8));
                                gm_l10 = t59;
                                gm_b16_8 t60 = gm_l10;
                                gm_b16_8 t61 = gm_l1;
                                uint8_t t62 = (gm_eq0iqiubfm7e(((uint8_t *)&t60), ((uint8_t *)&t61)));
                                if (!t62) {
                                    goto gm_lb10;
                                }
                                F.ret = ((uint8_t)1);
                                goto gm_fret;
                            }
gm_lb10:;
                        }
gm_lb9:;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 296, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t63 = gm_l8;
            uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t64;
        }
    }
gm_lb4:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_names_in_1jbgo4k(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_names_in_1jbgo4k F;
    gm_b16_8 gm_l0; /* tokens */
    gm_b16_8 gm_l1; /* spans */
    void * gm_l2; /* out */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* s */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tl874t2atnlh3 gm_l9; /* w */
    GM_STACK_CHECK(&F, 378u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t17 = ((t16 == ((uint64_t)0ULL)));
    if (t17) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t18 = gm_l0;
    gm_l3 = t18;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l4;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t24 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t22) + (uintptr_t)t24 * 48), 48);
                        {
                            {
                                uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t26 = (uint8_t)(t25 == ((uint8_t)0ULL));
                                if (!t26) {
                                    goto gm_lb7;
                                }
                                gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 8));
                                gm_l6 = t27;
                                gm_b16_8 t28 = gm_l1;
                                gm_l7 = t28;
                                gm_l8 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t29 = gm_l8;
                                        uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint8_t t31 = (t29 < t30);
                                        if (!t31) {
                                            goto gm_lb8;
                                        }
                                        {
                                            void * t32 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                            uint64_t t34 = gm_l8;
                                            {
                                                {
                                                    gm_tl874t2atnlh3 t35 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t32) + (uintptr_t)t34 * 12));
                                                    gm_l9 = t35;
                                                    {
                                                        {
                                                            uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                                            uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 32));
                                                            uint8_t t38 = ((t36 == t37));
                                                            if (!t38) {
                                                                goto gm_lb14;
                                                            }
                                                            uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 4));
                                                            uint32_t t40 = GM_LD(uint32_t, ((((uint8_t *)&F.l5) + 32) + 4));
                                                            uint8_t t41 = (t39 <= t40);
                                                            if (!t41) {
                                                                goto gm_lb14;
                                                            }
                                                            uint32_t t42 = GM_LD(uint32_t, ((((uint8_t *)&F.l5) + 32) + 8));
                                                            uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 8));
                                                            uint8_t t44 = (t42 <= t43);
                                                            if (!t44) {
                                                                goto gm_lb14;
                                                            }
                                                            void * t45 = gm_l2;
                                                            gm_b16_8 t46 = gm_l6;
                                                            uint8_t t47 = gm_f_contains_57n7jqd(t45, t46);
                                                            uint8_t t48 = (uint8_t)!t47;
                                                            if (t48) {
                                                                void * t49 = gm_l2;
                                                                gm_b16_8 t50 = gm_l6;
                                                                gm_b0_1 t51 = gm_f_put_5c6qgui((void *)NULL, cx, NULL, t49, t50, ((uint8_t)1));
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            goto gm_lb8;
                                                        }
gm_lb14:;
                                                    }
gm_lb13:;
                                                    goto gm_lb11;
                                                }
gm_lb12:;
                                                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 594, 13);
                                            }
gm_lb11:;
                                        }
gm_lb10:;
                                        uint64_t t52 = gm_l8;
                                        uint64_t t53 = (uint64_t)((uint64_t)t52 + (uint64_t)((uint64_t)1ULL));
                                        gm_l8 = t53;
                                    }
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 592, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t54 = gm_l4;
            uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t55;
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_names_in_1jbgo4k_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_names_in_1jbgo4k F;
    gm_b16_8 gm_l0; /* tokens */
    gm_b16_8 gm_l1; /* spans */
    void * gm_l2; /* out */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* s */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tl874t2atnlh3 gm_l9; /* w */
    GM_STACK_CHECK(&F, 378u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t17 = ((t16 == ((uint64_t)0ULL)));
    if (t17) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t18 = gm_l0;
    gm_l3 = t18;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l4;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t24 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t22) + (uintptr_t)t24 * 48), 48);
                        {
                            {
                                uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t26 = (uint8_t)(t25 == ((uint8_t)0ULL));
                                if (!t26) {
                                    goto gm_lb7;
                                }
                                gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 8));
                                gm_l6 = t27;
                                gm_b16_8 t28 = gm_l1;
                                gm_l7 = t28;
                                gm_l8 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t29 = gm_l8;
                                        uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint8_t t31 = (t29 < t30);
                                        if (!t31) {
                                            goto gm_lb8;
                                        }
                                        {
                                            void * t32 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                            uint64_t t34 = gm_l8;
                                            {
                                                {
                                                    gm_tl874t2atnlh3 t35 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t32) + (uintptr_t)t34 * 12));
                                                    gm_l9 = t35;
                                                    {
                                                        {
                                                            uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                                            uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 32));
                                                            uint8_t t38 = ((t36 == t37));
                                                            if (!t38) {
                                                                goto gm_lb14;
                                                            }
                                                            uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 4));
                                                            uint32_t t40 = GM_LD(uint32_t, ((((uint8_t *)&F.l5) + 32) + 4));
                                                            uint8_t t41 = (t39 <= t40);
                                                            if (!t41) {
                                                                goto gm_lb14;
                                                            }
                                                            uint32_t t42 = GM_LD(uint32_t, ((((uint8_t *)&F.l5) + 32) + 8));
                                                            uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 8));
                                                            uint8_t t44 = (t42 <= t43);
                                                            if (!t44) {
                                                                goto gm_lb14;
                                                            }
                                                            void * t45 = gm_l2;
                                                            gm_b16_8 t46 = gm_l6;
                                                            uint8_t t47 = gm_f_contains_57n7jqd(t45, t46);
                                                            uint8_t t48 = (uint8_t)!t47;
                                                            if (t48) {
                                                                void * t49 = gm_l2;
                                                                gm_b16_8 t50 = gm_l6;
                                                                gm_b0_1 t51 = gm_f_put_5c6qgui_sso7d0d((void *)NULL, cx, NULL, t49, t50, ((uint8_t)1));
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            goto gm_lb8;
                                                        }
gm_lb14:;
                                                    }
gm_lb13:;
                                                    goto gm_lb11;
                                                }
gm_lb12:;
                                                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 594, 13);
                                            }
gm_lb11:;
                                        }
gm_lb10:;
                                        uint64_t t52 = gm_l8;
                                        uint64_t t53 = (uint64_t)((uint64_t)t52 + (uint64_t)((uint64_t)1ULL));
                                        gm_l8 = t53;
                                    }
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 592, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t54 = gm_l4;
            uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t55;
        }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_paren_unless_simple_mhajkgl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_paren_unless_simple_mhajkgl F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* t */
    uint8_t gm_l2; /* comparisons */
    uint8_t gm_l3; /* wrap */
    gm_ts6oqppjh0ba3 gm_l4; /* op */
    GM_STACK_CHECK(&F, 236u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l5;
    gm_l3 = ((uint8_t)0);
    void * t6 = gm_l0;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)13ULL));
            if (!t8) {
                goto gm_lb2;
            }
            gm_ts6oqppjh0ba3 t9 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t6) + 8) + 8));
            gm_l4 = t9;
            gm_ts6oqppjh0ba3 t10 = gm_l4;
            gm_ts6oqppjh0ba3 t11;
            GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)20ULL));
            gm_ts6oqppjh0ba3 t12;
            GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)21ULL));
            gm_t9ldr1q5hn9fq t13;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t13 + 0), t11);
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t13 + 2), t12);
            uint8_t t14 = 0;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t13) + 0, ((uint8_t *)&t10))) t14 = 1;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t13) + 2, ((uint8_t *)&t10))) t14 = 1;
            uint8_t t15 = (uint8_t)(t14);
            if (t15) {
                gm_l3 = ((uint8_t)1);
            } else {
                uint8_t t16 = gm_l2;
                if (t16) {
                    gm_ts6oqppjh0ba3 t17 = gm_l4;
                    gm_ts6oqppjh0ba3 t18;
                    GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)12ULL));
                    gm_ts6oqppjh0ba3 t19;
                    GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)13ULL));
                    gm_ts6oqppjh0ba3 t20;
                    GM_ST(uint8_t, (uint8_t *)&t20 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)14ULL));
                    gm_ts6oqppjh0ba3 t21;
                    GM_ST(uint8_t, (uint8_t *)&t21 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)15ULL));
                    gm_ts6oqppjh0ba3 t22;
                    GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)16ULL));
                    gm_ts6oqppjh0ba3 t23;
                    GM_ST(uint8_t, (uint8_t *)&t23 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)17ULL));
                    gm_ts6oqppjh0ba3 t24;
                    GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)18ULL));
                    gm_ts6oqppjh0ba3 t25;
                    GM_ST(uint8_t, (uint8_t *)&t25 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)19ULL));
                    gm_tv78bma7gi894 t26;
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 0), t18);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 2), t19);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 4), t20);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 6), t21);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 8), t22);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 10), t23);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 12), t24);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 14), t25);
                    uint8_t t27 = 0;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 0, ((uint8_t *)&t17))) t27 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 2, ((uint8_t *)&t17))) t27 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 4, ((uint8_t *)&t17))) t27 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 6, ((uint8_t *)&t17))) t27 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 8, ((uint8_t *)&t17))) t27 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 10, ((uint8_t *)&t17))) t27 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 12, ((uint8_t *)&t17))) t27 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 14, ((uint8_t *)&t17))) t27 = 1;
                    uint8_t t28 = (uint8_t)(t27);
                    gm_l3 = t28;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)14ULL));
            if (!t30) {
                goto gm_lb3;
            }
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 556, 5);
    }
gm_lb1:;
    uint8_t t31 = gm_l3;
    if (t31) {
        gm_b16_8 t32 = gm_l1;
        gm_tnpifv20irnph t33;
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t32);
        gm_b16_8 t34 = gm_f_format_1vkmnih((void *)NULL, cx, NULL, t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
        gm_l5 = t35;
    } else {
        gm_b16_8 t36 = gm_l1;
        gm_l5 = t36;
    }
    gm_b16_8 t37 = gm_l5;
    F.ret = t37;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_paren_unless_simple_mhajkgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_paren_unless_simple_mhajkgl F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* t */
    uint8_t gm_l2; /* comparisons */
    uint8_t gm_l3; /* wrap */
    gm_ts6oqppjh0ba3 gm_l4; /* op */
    GM_STACK_CHECK(&F, 236u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l5;
    gm_l3 = ((uint8_t)0);
    void * t6 = gm_l0;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)13ULL));
            if (!t8) {
                goto gm_lb2;
            }
            gm_ts6oqppjh0ba3 t9 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t6) + 8) + 8));
            gm_l4 = t9;
            gm_ts6oqppjh0ba3 t10 = gm_l4;
            gm_ts6oqppjh0ba3 t11;
            GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)20ULL));
            gm_ts6oqppjh0ba3 t12;
            GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)21ULL));
            gm_t9ldr1q5hn9fq t13;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t13 + 0), t11);
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t13 + 2), t12);
            uint8_t t14 = 0;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t13) + 0, ((uint8_t *)&t10))) t14 = 1;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t13) + 2, ((uint8_t *)&t10))) t14 = 1;
            uint8_t t15 = (uint8_t)(t14);
            if (t15) {
                gm_l3 = ((uint8_t)1);
            } else {
                uint8_t t16 = gm_l2;
                if (t16) {
                    gm_ts6oqppjh0ba3 t17 = gm_l4;
                    gm_ts6oqppjh0ba3 t18;
                    GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)12ULL));
                    gm_ts6oqppjh0ba3 t19;
                    GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)13ULL));
                    gm_ts6oqppjh0ba3 t20;
                    GM_ST(uint8_t, (uint8_t *)&t20 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)14ULL));
                    gm_ts6oqppjh0ba3 t21;
                    GM_ST(uint8_t, (uint8_t *)&t21 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)15ULL));
                    gm_ts6oqppjh0ba3 t22;
                    GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)16ULL));
                    gm_ts6oqppjh0ba3 t23;
                    GM_ST(uint8_t, (uint8_t *)&t23 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)17ULL));
                    gm_ts6oqppjh0ba3 t24;
                    GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)18ULL));
                    gm_ts6oqppjh0ba3 t25;
                    GM_ST(uint8_t, (uint8_t *)&t25 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)19ULL));
                    gm_tv78bma7gi894 t26;
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 0), t18);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 2), t19);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 4), t20);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 6), t21);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 8), t22);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 10), t23);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 12), t24);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t26 + 14), t25);
                    uint8_t t27 = 0;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 0, ((uint8_t *)&t17))) t27 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 2, ((uint8_t *)&t17))) t27 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 4, ((uint8_t *)&t17))) t27 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 6, ((uint8_t *)&t17))) t27 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 8, ((uint8_t *)&t17))) t27 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 10, ((uint8_t *)&t17))) t27 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 12, ((uint8_t *)&t17))) t27 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t26) + 14, ((uint8_t *)&t17))) t27 = 1;
                    uint8_t t28 = (uint8_t)(t27);
                    gm_l3 = t28;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)14ULL));
            if (!t30) {
                goto gm_lb3;
            }
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 556, 5);
    }
gm_lb1:;
    uint8_t t31 = gm_l3;
    if (t31) {
        gm_b16_8 t32 = gm_l1;
        gm_tnpifv20irnph t33;
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t32);
        gm_b16_8 t34 = gm_f_format_1vkmnih_sso7d0d((void *)NULL, cx, NULL, t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
        gm_l5 = t35;
    } else {
        gm_b16_8 t36 = gm_l1;
        gm_l5 = t36;
    }
    gm_b16_8 t37 = gm_l5;
    F.ret = t37;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_pattern_8qtr7os(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_pattern_8qtr7os F;
    void * gm_l0; /* w */
    void * gm_l1; /* p */
    gm_t9qkh0rsooc8d gm_l2; /* ctx */
    gm_t08olq97rscn3 gm_l3; /* id */
    void * gm_l5; /* inner */
    void * gm_l6; /* inner */
    void * gm_l7; /* inner */
    gm_tagc77imt2chm gm_l8; /* pp */
    uint8_t gm_l9; /* structish */
    gm_b16_8 gm_l10; /* args */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    gm_t9qkh0rsooc8d gm_l14; /* ctx2 */
    gm_b16_8 gm_l15; /* args */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* i */
    void * gm_l19; /* e */
    void * gm_l20; /* lo */
    void * gm_l21; /* hi */
    GM_STACK_CHECK(&F, 1069u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l22;
    void * t39 = gm_l1;
    {
        {
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)1ULL));
            if (!t41) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l3), ((((uint8_t *)t39) + 8) + 8), 32);
            }
            {
                void * t42 = gm_l0;
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sjg1ri23hm753));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(5));
                gm_t9qkh0rsooc8d t44;
                GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)1ULL));
                gm_b0_1 t45 = gm_f_check_name_hf7dide((void *)NULL, cx, NULL, t42, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l3)), t44, t43);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t47 = (uint8_t)(t46 == ((uint8_t)0ULL));
                    if (!t47) {
                        goto gm_lb4;
                    }
                    {
                        gm_tnvnsr1bfvtbd t48;
                        memset(&t48, 0, sizeof t48);
                        gm_t5jnq73fben73 t49;
                        GM_ST(gm_tnvnsr1bfvtbd, ((uint8_t *)&t49 + 0), t48);
                        GM_ST(uint8_t, (uint8_t *)&F.l4 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l4 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l4 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&F.l4 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t5jnq73fben73, ((uint8_t *)&F.l4 + 8), t49);
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)1ULL));
                    if (!t51) {
                        goto gm_lb5;
                    }
                    {
                        gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 16));
                        gm_b16_8 t53;
                        GM_ST(void *, (uint8_t *)&t53, (void *)(gm_sfdbfrv46lihd));
                        GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(1));
                        gm_tbgd14esf0jvi t54;
                        GM_ST(uint32_t, (uint8_t *)&t54 + 12, 0);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t54 + 0), t52);
                        GM_ST(gm_b16_8, ((uint8_t *)&t54 + 16), t53);
                        gm_tnvnsr1bfvtbd t55;
                        GM_ST(uint8_t, (uint8_t *)&t55 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&t55 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&t55 + 36, 0);
                        GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t55), t54);
                        ((uint8_t *)&t55)[32] = 1;
                        gm_t5jnq73fben73 t56;
                        GM_ST(gm_tnvnsr1bfvtbd, ((uint8_t *)&t56 + 0), t55);
                        GM_ST(uint8_t, (uint8_t *)&F.l4 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l4 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l4 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&F.l4 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t5jnq73fben73, ((uint8_t *)&F.l4 + 8), t56);
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t58 = (uint8_t)(t57 == ((uint8_t)2ULL));
                    if (!t58) {
                        goto gm_lb6;
                    }
                    {
                        gm_tl874t2atnlh3 t59 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 16));
                        gm_tl874t2atnlh3 t60 = GM_CONV(gm_tl874t2atnlh3, gm_f_shrink_to_hi_5bdve33(GM_CONV(gm_cseahvg8v7p0vs, t59)));
                        gm_b16_8 t61;
                        GM_ST(void *, (uint8_t *)&t61, (void *)(gm_s9ln4rnb6talr));
                        GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(3));
                        gm_tbgd14esf0jvi t62;
                        GM_ST(uint32_t, (uint8_t *)&t62 + 12, 0);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t62 + 0), t60);
                        GM_ST(gm_b16_8, ((uint8_t *)&t62 + 16), t61);
                        gm_tnvnsr1bfvtbd t63;
                        GM_ST(uint8_t, (uint8_t *)&t63 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&t63 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&t63 + 36, 0);
                        GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t63), t62);
                        ((uint8_t *)&t63)[32] = 1;
                        gm_t5jnq73fben73 t64;
                        GM_ST(gm_tnvnsr1bfvtbd, ((uint8_t *)&t64 + 0), t63);
                        GM_ST(uint8_t, (uint8_t *)&F.l4 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l4 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l4 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&F.l4 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t5jnq73fben73, ((uint8_t *)&F.l4 + 8), t64);
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 189, 26);
            }
gm_lb3:;
            {
                void * t65 = gm_l0;
                void * t66 = (void *)((((uint8_t *)t65) + 8) + 40);
                gm_tl874t2atnlh3 t67 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 16));
                gm_b0_1 t68 = gm_f_put_amueool((void *)NULL, cx, NULL, t66, t67, &(*(gm_tl5vm0tcqvdvb *)((uint8_t *)&F.l4)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t69 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)5ULL));
            if (!t70) {
                goto gm_lb7;
            }
            void * t71 = GM_LD(void *, ((((uint8_t *)t39) + 8) + 8));
            gm_l5 = t71;
            void * t72 = gm_l0;
            void * t73 = gm_l5;
            gm_t9qkh0rsooc8d t74;
            GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)1ULL));
            gm_b0_1 t75 = gm_f_pattern_8qtr7os((void *)NULL, cx, NULL, t72, t73, t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            {
                {
                    uint8_t t76 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
                    uint8_t t77 = (uint8_t)(t76 == ((uint8_t)6ULL));
                    if (!t77) {
                        goto gm_lb10;
                    }
                    void * t78 = GM_LD(void *, ((((uint8_t *)t39) + 8) + 8));
                    gm_l6 = t78;
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)7ULL));
                    if (!t80) {
                        goto gm_lb11;
                    }
                    void * t81 = GM_LD(void *, ((((uint8_t *)t39) + 8) + 8));
                    gm_l6 = t81;
                    goto gm_lb9;
                }
gm_lb11:;
                goto gm_lb8;
            }
gm_lb9:;
            void * t82 = gm_l0;
            void * t83 = gm_l6;
            gm_t9qkh0rsooc8d t84 = gm_l2;
            gm_b0_1 t85 = gm_f_pattern_8qtr7os((void *)NULL, cx, NULL, t82, t83, t84);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t86 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
            uint8_t t87 = (uint8_t)(t86 == ((uint8_t)8ULL));
            if (!t87) {
                goto gm_lb12;
            }
            memmove(((uint8_t *)&gm_l8), ((((uint8_t *)t39) + 8) + 8), 32);
            void * t88 = GM_LD(void *, ((uint8_t *)&gm_l8));
            {
                {
                    uint8_t t89 = GM_LD(uint8_t, ((((uint8_t *)t88) + 8) + 0));
                    uint8_t t90 = (uint8_t)(t89 == ((uint8_t)6ULL));
                    if (!t90) {
                        goto gm_lb14;
                    }
                    gm_l9 = ((uint8_t)1);
                    goto gm_lb13;
                }
gm_lb14:;
                {
                    gm_l9 = ((uint8_t)0);
                    goto gm_lb13;
                }
gm_lb15:;
                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 200, 26);
            }
gm_lb13:;
            uint8_t t91 = (uint8_t)(((((uint8_t *)&gm_l8) + 8))[16] != 0);
            if (t91) {
                gm_b16_8 t92 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                gm_l10 = t92;
            } else {
                gm_b16_8 t93 = gm_f_empty_slice_r9g5q6n();
                gm_l10 = t93;
            }
            gm_l12 = ((uint64_t)0ULL);
            uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            gm_l11 = t94;
            {
                for (;;) {
                    uint64_t t95 = gm_l12;
                    uint64_t t96 = gm_l11;
                    uint8_t t97 = (t95 < t96);
                    if (!t97) {
                        goto gm_lb16;
                    }
                    {
                        {
                            {
                                uint64_t t98 = gm_l12;
                                gm_l13 = t98;
                                {
                                    {
                                        void * t99 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                        uint64_t t101 = gm_l13;
                                        {
                                            {
                                                uint8_t t102 = (uint8_t)(((((uint8_t *)t99) + (uintptr_t)t101 * 120))[32] != 0);
                                                if (t102) {
                                                    goto gm_lb24;
                                                }
                                                gm_l22 = ((uint8_t)1);
                                                goto gm_lb23;
                                            }
gm_lb24:;
                                            {
                                                gm_l22 = ((uint8_t)0);
                                                goto gm_lb23;
                                            }
gm_lb25:;
                                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 203, 36);
                                        }
gm_lb23:;
                                        uint8_t t103 = gm_l22;
                                        if (!t103) {
                                            goto gm_lb22;
                                        }
                                        uint8_t t104 = gm_l9;
                                        if (!t104) {
                                            goto gm_lb22;
                                        }
                                        gm_t9qkh0rsooc8d t105;
                                        GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)2ULL));
                                        gm_l14 = t105;
                                        goto gm_lb21;
                                    }
gm_lb22:;
                                    gm_t9qkh0rsooc8d t106;
                                    GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)1ULL));
                                    gm_l14 = t106;
                                }
gm_lb21:;
                                void * t107 = gm_l0;
                                void * t108 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t110 = gm_l13;
                                void * t111 = (void *)((((uint8_t *)t108) + (uintptr_t)t110 * 120) + 40);
                                gm_t9qkh0rsooc8d t112 = gm_l14;
                                gm_b0_1 t113 = gm_f_pattern_8qtr7os((void *)NULL, cx, NULL, t107, t111, t112);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb19;
                            }
gm_lb20:;
                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 202, 13);
                        }
gm_lb19:;
                    }
gm_lb18:;
                    uint64_t t114 = gm_l12;
                    uint64_t t115 = (uint64_t)((uint64_t)t114 + (uint64_t)((uint64_t)1ULL));
                    gm_l12 = t115;
                }
            }
gm_lb16:;
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t116 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
            uint8_t t117 = (uint8_t)(t116 == ((uint8_t)9ULL));
            if (!t117) {
                goto gm_lb26;
            }
            gm_b16_8 t118 = GM_LD(gm_b16_8, ((((uint8_t *)t39) + 8) + 8));
            gm_l15 = t118;
            gm_l17 = ((uint64_t)0ULL);
            uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
            gm_l16 = t119;
            {
                for (;;) {
                    uint64_t t120 = gm_l17;
                    uint64_t t121 = gm_l16;
                    uint8_t t122 = (t120 < t121);
                    if (!t122) {
                        goto gm_lb27;
                    }
                    {
                        {
                            {
                                uint64_t t123 = gm_l17;
                                gm_l18 = t123;
                                void * t124 = gm_l0;
                                void * t125 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t127 = gm_l18;
                                void * t128 = (void *)((((uint8_t *)t125) + (uintptr_t)t127 * 120) + 40);
                                gm_t9qkh0rsooc8d t129;
                                GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)1ULL));
                                gm_b0_1 t130 = gm_f_pattern_8qtr7os((void *)NULL, cx, NULL, t124, t128, t129);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb30;
                            }
gm_lb31:;
                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 208, 13);
                        }
gm_lb30:;
                    }
gm_lb29:;
                    uint64_t t131 = gm_l17;
                    uint64_t t132 = (uint64_t)((uint64_t)t131 + (uint64_t)((uint64_t)1ULL));
                    gm_l17 = t132;
                }
            }
gm_lb27:;
            goto gm_lb1;
        }
gm_lb26:;
        {
            uint8_t t133 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
            uint8_t t134 = (uint8_t)(t133 == ((uint8_t)2ULL));
            if (!t134) {
                goto gm_lb32;
            }
            void * t135 = GM_LD(void *, ((((uint8_t *)t39) + 8) + 8));
            gm_l19 = t135;
            void * t136 = gm_l0;
            void * t137 = gm_l19;
            gm_b0_1 t138 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t136, t137);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb32:;
        {
            uint8_t t139 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
            uint8_t t140 = (uint8_t)(t139 == ((uint8_t)4ULL));
            if (!t140) {
                goto gm_lb33;
            }
            void * t141 = GM_LD(void *, ((((uint8_t *)t39) + 8) + 8));
            gm_l20 = t141;
            void * t142 = GM_LD(void *, (((((uint8_t *)t39) + 8) + 8) + 8));
            gm_l21 = t142;
            void * t143 = gm_l0;
            void * t144 = gm_l20;
            gm_b0_1 t145 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t143, t144);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t146 = gm_l0;
            void * t147 = gm_l21;
            gm_b0_1 t148 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t146, t147);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb33:;
        {
            {
                {
                    uint8_t t149 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
                    uint8_t t150 = (uint8_t)(t149 == ((uint8_t)0ULL));
                    if (!t150) {
                        goto gm_lb36;
                    }
                    goto gm_lb35;
                }
gm_lb36:;
                {
                    uint8_t t151 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
                    uint8_t t152 = (uint8_t)(t151 == ((uint8_t)3ULL));
                    if (!t152) {
                        goto gm_lb37;
                    }
                    goto gm_lb35;
                }
gm_lb37:;
                goto gm_lb34;
            }
gm_lb35:;
            goto gm_lb1;
        }
gm_lb34:;
        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 186, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_pattern_8qtr7os_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_pattern_8qtr7os F;
    void * gm_l0; /* w */
    void * gm_l1; /* p */
    gm_t9qkh0rsooc8d gm_l2; /* ctx */
    gm_t08olq97rscn3 gm_l3; /* id */
    void * gm_l5; /* inner */
    void * gm_l6; /* inner */
    void * gm_l7; /* inner */
    gm_tagc77imt2chm gm_l8; /* pp */
    uint8_t gm_l9; /* structish */
    gm_b16_8 gm_l10; /* args */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    gm_t9qkh0rsooc8d gm_l14; /* ctx2 */
    gm_b16_8 gm_l15; /* args */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* i */
    void * gm_l19; /* e */
    void * gm_l20; /* lo */
    void * gm_l21; /* hi */
    GM_STACK_CHECK(&F, 1069u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l22;
    void * t39 = gm_l1;
    {
        {
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)1ULL));
            if (!t41) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l3), ((((uint8_t *)t39) + 8) + 8), 32);
            }
            {
                void * t42 = gm_l0;
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sjg1ri23hm753));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(5));
                gm_t9qkh0rsooc8d t44;
                GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)1ULL));
                gm_b0_1 t45 = gm_f_check_name_hf7dide_sso7d0d((void *)NULL, cx, NULL, t42, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l3)), t44, t43);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t47 = (uint8_t)(t46 == ((uint8_t)0ULL));
                    if (!t47) {
                        goto gm_lb4;
                    }
                    {
                        gm_tnvnsr1bfvtbd t48;
                        memset(&t48, 0, sizeof t48);
                        gm_t5jnq73fben73 t49;
                        GM_ST(gm_tnvnsr1bfvtbd, ((uint8_t *)&t49 + 0), t48);
                        GM_ST(uint8_t, (uint8_t *)&F.l4 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l4 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l4 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&F.l4 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t5jnq73fben73, ((uint8_t *)&F.l4 + 8), t49);
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)1ULL));
                    if (!t51) {
                        goto gm_lb5;
                    }
                    {
                        gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 16));
                        gm_b16_8 t53;
                        GM_ST(void *, (uint8_t *)&t53, (void *)(gm_sfdbfrv46lihd));
                        GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(1));
                        gm_tbgd14esf0jvi t54;
                        GM_ST(uint32_t, (uint8_t *)&t54 + 12, 0);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t54 + 0), t52);
                        GM_ST(gm_b16_8, ((uint8_t *)&t54 + 16), t53);
                        gm_tnvnsr1bfvtbd t55;
                        GM_ST(uint8_t, (uint8_t *)&t55 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&t55 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&t55 + 36, 0);
                        GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t55), t54);
                        ((uint8_t *)&t55)[32] = 1;
                        gm_t5jnq73fben73 t56;
                        GM_ST(gm_tnvnsr1bfvtbd, ((uint8_t *)&t56 + 0), t55);
                        GM_ST(uint8_t, (uint8_t *)&F.l4 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l4 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l4 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&F.l4 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t5jnq73fben73, ((uint8_t *)&F.l4 + 8), t56);
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t58 = (uint8_t)(t57 == ((uint8_t)2ULL));
                    if (!t58) {
                        goto gm_lb6;
                    }
                    {
                        gm_tl874t2atnlh3 t59 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 16));
                        gm_tl874t2atnlh3 t60 = GM_CONV(gm_tl874t2atnlh3, gm_f_shrink_to_hi_5bdve33(GM_CONV(gm_cseahvg8v7p0vs, t59)));
                        gm_b16_8 t61;
                        GM_ST(void *, (uint8_t *)&t61, (void *)(gm_s9ln4rnb6talr));
                        GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(3));
                        gm_tbgd14esf0jvi t62;
                        GM_ST(uint32_t, (uint8_t *)&t62 + 12, 0);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t62 + 0), t60);
                        GM_ST(gm_b16_8, ((uint8_t *)&t62 + 16), t61);
                        gm_tnvnsr1bfvtbd t63;
                        GM_ST(uint8_t, (uint8_t *)&t63 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&t63 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&t63 + 36, 0);
                        GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t63), t62);
                        ((uint8_t *)&t63)[32] = 1;
                        gm_t5jnq73fben73 t64;
                        GM_ST(gm_tnvnsr1bfvtbd, ((uint8_t *)&t64 + 0), t63);
                        GM_ST(uint8_t, (uint8_t *)&F.l4 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l4 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l4 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&F.l4 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t5jnq73fben73, ((uint8_t *)&F.l4 + 8), t64);
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 189, 26);
            }
gm_lb3:;
            {
                void * t65 = gm_l0;
                void * t66 = (void *)((((uint8_t *)t65) + 8) + 40);
                gm_tl874t2atnlh3 t67 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 16));
                gm_b0_1 t68 = gm_f_put_amueool_sso7d0d((void *)NULL, cx, NULL, t66, t67, &(*(gm_tl5vm0tcqvdvb *)((uint8_t *)&F.l4)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t69 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)5ULL));
            if (!t70) {
                goto gm_lb7;
            }
            void * t71 = GM_LD(void *, ((((uint8_t *)t39) + 8) + 8));
            gm_l5 = t71;
            void * t72 = gm_l0;
            void * t73 = gm_l5;
            gm_t9qkh0rsooc8d t74;
            GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)1ULL));
            gm_b0_1 t75 = gm_f_pattern_8qtr7os_sso7d0d((void *)NULL, cx, NULL, t72, t73, t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            {
                {
                    uint8_t t76 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
                    uint8_t t77 = (uint8_t)(t76 == ((uint8_t)6ULL));
                    if (!t77) {
                        goto gm_lb10;
                    }
                    void * t78 = GM_LD(void *, ((((uint8_t *)t39) + 8) + 8));
                    gm_l6 = t78;
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)7ULL));
                    if (!t80) {
                        goto gm_lb11;
                    }
                    void * t81 = GM_LD(void *, ((((uint8_t *)t39) + 8) + 8));
                    gm_l6 = t81;
                    goto gm_lb9;
                }
gm_lb11:;
                goto gm_lb8;
            }
gm_lb9:;
            void * t82 = gm_l0;
            void * t83 = gm_l6;
            gm_t9qkh0rsooc8d t84 = gm_l2;
            gm_b0_1 t85 = gm_f_pattern_8qtr7os_sso7d0d((void *)NULL, cx, NULL, t82, t83, t84);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t86 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
            uint8_t t87 = (uint8_t)(t86 == ((uint8_t)8ULL));
            if (!t87) {
                goto gm_lb12;
            }
            memmove(((uint8_t *)&gm_l8), ((((uint8_t *)t39) + 8) + 8), 32);
            void * t88 = GM_LD(void *, ((uint8_t *)&gm_l8));
            {
                {
                    uint8_t t89 = GM_LD(uint8_t, ((((uint8_t *)t88) + 8) + 0));
                    uint8_t t90 = (uint8_t)(t89 == ((uint8_t)6ULL));
                    if (!t90) {
                        goto gm_lb14;
                    }
                    gm_l9 = ((uint8_t)1);
                    goto gm_lb13;
                }
gm_lb14:;
                {
                    gm_l9 = ((uint8_t)0);
                    goto gm_lb13;
                }
gm_lb15:;
                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 200, 26);
            }
gm_lb13:;
            uint8_t t91 = (uint8_t)(((((uint8_t *)&gm_l8) + 8))[16] != 0);
            if (t91) {
                gm_b16_8 t92 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                gm_l10 = t92;
            } else {
                gm_b16_8 t93 = gm_f_empty_slice_r9g5q6n();
                gm_l10 = t93;
            }
            gm_l12 = ((uint64_t)0ULL);
            uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            gm_l11 = t94;
            {
                for (;;) {
                    uint64_t t95 = gm_l12;
                    uint64_t t96 = gm_l11;
                    uint8_t t97 = (t95 < t96);
                    if (!t97) {
                        goto gm_lb16;
                    }
                    {
                        {
                            {
                                uint64_t t98 = gm_l12;
                                gm_l13 = t98;
                                {
                                    {
                                        void * t99 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                        uint64_t t101 = gm_l13;
                                        {
                                            {
                                                uint8_t t102 = (uint8_t)(((((uint8_t *)t99) + (uintptr_t)t101 * 120))[32] != 0);
                                                if (t102) {
                                                    goto gm_lb24;
                                                }
                                                gm_l22 = ((uint8_t)1);
                                                goto gm_lb23;
                                            }
gm_lb24:;
                                            {
                                                gm_l22 = ((uint8_t)0);
                                                goto gm_lb23;
                                            }
gm_lb25:;
                                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 203, 36);
                                        }
gm_lb23:;
                                        uint8_t t103 = gm_l22;
                                        if (!t103) {
                                            goto gm_lb22;
                                        }
                                        uint8_t t104 = gm_l9;
                                        if (!t104) {
                                            goto gm_lb22;
                                        }
                                        gm_t9qkh0rsooc8d t105;
                                        GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)2ULL));
                                        gm_l14 = t105;
                                        goto gm_lb21;
                                    }
gm_lb22:;
                                    gm_t9qkh0rsooc8d t106;
                                    GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)1ULL));
                                    gm_l14 = t106;
                                }
gm_lb21:;
                                void * t107 = gm_l0;
                                void * t108 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t110 = gm_l13;
                                void * t111 = (void *)((((uint8_t *)t108) + (uintptr_t)t110 * 120) + 40);
                                gm_t9qkh0rsooc8d t112 = gm_l14;
                                gm_b0_1 t113 = gm_f_pattern_8qtr7os_sso7d0d((void *)NULL, cx, NULL, t107, t111, t112);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb19;
                            }
gm_lb20:;
                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 202, 13);
                        }
gm_lb19:;
                    }
gm_lb18:;
                    uint64_t t114 = gm_l12;
                    uint64_t t115 = (uint64_t)((uint64_t)t114 + (uint64_t)((uint64_t)1ULL));
                    gm_l12 = t115;
                }
            }
gm_lb16:;
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t116 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
            uint8_t t117 = (uint8_t)(t116 == ((uint8_t)9ULL));
            if (!t117) {
                goto gm_lb26;
            }
            gm_b16_8 t118 = GM_LD(gm_b16_8, ((((uint8_t *)t39) + 8) + 8));
            gm_l15 = t118;
            gm_l17 = ((uint64_t)0ULL);
            uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
            gm_l16 = t119;
            {
                for (;;) {
                    uint64_t t120 = gm_l17;
                    uint64_t t121 = gm_l16;
                    uint8_t t122 = (t120 < t121);
                    if (!t122) {
                        goto gm_lb27;
                    }
                    {
                        {
                            {
                                uint64_t t123 = gm_l17;
                                gm_l18 = t123;
                                void * t124 = gm_l0;
                                void * t125 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t127 = gm_l18;
                                void * t128 = (void *)((((uint8_t *)t125) + (uintptr_t)t127 * 120) + 40);
                                gm_t9qkh0rsooc8d t129;
                                GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)1ULL));
                                gm_b0_1 t130 = gm_f_pattern_8qtr7os_sso7d0d((void *)NULL, cx, NULL, t124, t128, t129);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb30;
                            }
gm_lb31:;
                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 208, 13);
                        }
gm_lb30:;
                    }
gm_lb29:;
                    uint64_t t131 = gm_l17;
                    uint64_t t132 = (uint64_t)((uint64_t)t131 + (uint64_t)((uint64_t)1ULL));
                    gm_l17 = t132;
                }
            }
gm_lb27:;
            goto gm_lb1;
        }
gm_lb26:;
        {
            uint8_t t133 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
            uint8_t t134 = (uint8_t)(t133 == ((uint8_t)2ULL));
            if (!t134) {
                goto gm_lb32;
            }
            void * t135 = GM_LD(void *, ((((uint8_t *)t39) + 8) + 8));
            gm_l19 = t135;
            void * t136 = gm_l0;
            void * t137 = gm_l19;
            gm_b0_1 t138 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t136, t137);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb32:;
        {
            uint8_t t139 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
            uint8_t t140 = (uint8_t)(t139 == ((uint8_t)4ULL));
            if (!t140) {
                goto gm_lb33;
            }
            void * t141 = GM_LD(void *, ((((uint8_t *)t39) + 8) + 8));
            gm_l20 = t141;
            void * t142 = GM_LD(void *, (((((uint8_t *)t39) + 8) + 8) + 8));
            gm_l21 = t142;
            void * t143 = gm_l0;
            void * t144 = gm_l20;
            gm_b0_1 t145 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t143, t144);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t146 = gm_l0;
            void * t147 = gm_l21;
            gm_b0_1 t148 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t146, t147);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb33:;
        {
            {
                {
                    uint8_t t149 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
                    uint8_t t150 = (uint8_t)(t149 == ((uint8_t)0ULL));
                    if (!t150) {
                        goto gm_lb36;
                    }
                    goto gm_lb35;
                }
gm_lb36:;
                {
                    uint8_t t151 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
                    uint8_t t152 = (uint8_t)(t151 == ((uint8_t)3ULL));
                    if (!t152) {
                        goto gm_lb37;
                    }
                    goto gm_lb35;
                }
gm_lb37:;
                goto gm_lb34;
            }
gm_lb35:;
            goto gm_lb1;
        }
gm_lb34:;
        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 186, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_pop_label_0jfjsf5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_pop_label_0jfjsf5 F;
    void * gm_l0; /* w */
    gm_t08olq97rscn3 gm_l2; /* l */
    gm_t16on0i8enr1i gm_l3; /* entry */
    uint32_t gm_l4; /* file */
    gm_b16_8 gm_l5; /* rest */
    uint64_t gm_l6; /* colon */
    uint64_t gm_l7; /* after */
    uint32_t gm_l8; /* end */
    GM_STACK_CHECK(&F, 822u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_tgqc207d6ne28 gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    uint8_t t5 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
    if (t5) {
        memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 32);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 232);
        gm_f_pop_h4mkmpb((void *)&gm_l10, t7);
    }
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l10))[32] != 0);
    if (t8) {
        memmove(((uint8_t *)&gm_l3), ((uint8_t *)&gm_l10), 32);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 28));
    if (t9) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 16));
    gm_l4 = t10;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    uint32_t t13 = gm_l4;
    void * t14 = gm_f_file_o15fqku(t12, t13);
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 16));
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 16) + 8));
    uint32_t t17 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 8));
    uint64_t t18 = (uintptr_t)t17;
    uint64_t t19 = (uintptr_t)t16;
    if (t18 > t19 || t19 > (uintptr_t)t16) gm_trap_slice(t18, t19, t16, gm_src10tru552hn49, 381, 13);
    uint64_t t20 = ((uintptr_t)t16) - (uintptr_t)t17;
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t15 + (uintptr_t)t17 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    gm_l5 = t21;
    gm_b16_8 t22 = gm_l5;
    gm_tf5srh4mp4b3i t23 = gm_f_index_of_hdeg351(t22, ((uint8_t)58ULL));
    gm_l11 = t23;
    uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
    if (t24) {
        uint64_t t25 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
        gm_l6 = t25;
    } else {
        gm_l6 = ((uint64_t)0ULL);
    }
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t26 = gm_l6;
            uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
            if (o28) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 384, 11);
            uint64_t t29 = r27;
            uint64_t t30 = gm_l7;
            uint64_t r31; bool o32 = __builtin_add_overflow(t29, t30, &r31);
            if (o32) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 384, 11);
            uint64_t t33 = r31;
            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t35 = (t33 < t34);
            if (!t35) {
                goto gm_lb1;
            }
            void * t36 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint64_t t38 = gm_l6;
            uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
            if (o40) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 384, 49);
            uint64_t t41 = r39;
            uint64_t t42 = gm_l7;
            uint64_t r43; bool o44 = __builtin_add_overflow(t41, t42, &r43);
            if (o44) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 384, 49);
            uint64_t t45 = r43;
            if ((uintptr_t)t45 >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)t45, t37, gm_src10tru552hn49, 384, 44);
            uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)t36) + (uintptr_t)t45 * 1));
            gm_tqs5p4n2tq19v t47;
            GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)32ULL));
            GM_ST(uint8_t, ((uint8_t *)&t47 + 1), ((uint8_t)9ULL));
            uint8_t t48 = 0;
            if (gm_eqjmccqdb90f(((uint8_t *)&t47) + 0, ((uint8_t *)&t46))) t48 = 1;
            if (gm_eqjmccqdb90f(((uint8_t *)&t47) + 1, ((uint8_t *)&t46))) t48 = 1;
            uint8_t t49 = (uint8_t)(t48);
            if (!t49) {
                goto gm_lb1;
            }
            {
                uint64_t t50 = gm_l7;
                uint64_t r51; bool o52 = __builtin_add_overflow(t50, ((uint64_t)1ULL), &r51);
                if (o52) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 384, 85);
                uint64_t t53 = r51;
                gm_l7 = t53;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint32_t t54 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 8));
    uint64_t t55 = gm_l6;
    uint64_t r56; bool o57 = __builtin_add_overflow(t55, ((uint64_t)1ULL), &r56);
    if (o57) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 385, 25);
    uint64_t t58 = r56;
    uint64_t t59 = gm_l7;
    uint64_t r60; bool o61 = __builtin_add_overflow(t58, t59, &r60);
    if (o61) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 385, 25);
    uint64_t t62 = r60;
    if (!((uint64_t)(t62) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src10tru552hn49, 385, 24);
    uint32_t t63 = (uint32_t)t62;
    uint32_t r64; bool o65 = __builtin_add_overflow(t54, t63, &r64);
    if (o65) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 385, 12);
    uint32_t t66 = r64;
    gm_l8 = t66;
    {
        gm_tl874t2atnlh3 t67 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
        gm_b16_8 t68;
        GM_ST(void *, (uint8_t *)&t68, (void *)(gm_s6vg88ce880ha));
        GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(12));
        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
        gm_tnpifv20irnph t70;
        GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t69);
        gm_b16_8 t71 = gm_f_format_jm2cnr1((void *)NULL, cx, NULL, t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
        gm_t4gut2c9fj1kt t73;
        gm_f_lint_diag_4vra4qu((void *)&t73, (void *)NULL, cx, NULL, t67, t68, t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t73;
    }
    void * t74 = (void *)((uint8_t *)&F.l9);
    gm_b16_8 t75;
    GM_ST(void *, (uint8_t *)&t75, (void *)(gm_s71j6n6s8up14));
    GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(16));
    uint32_t t76 = gm_l4;
    uint32_t t77 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 4));
    uint32_t t78 = gm_l8;
    gm_tl874t2atnlh3 t79;
    GM_ST(uint32_t, ((uint8_t *)&t79 + 0), t76);
    GM_ST(uint32_t, ((uint8_t *)&t79 + 4), t77);
    GM_ST(uint32_t, ((uint8_t *)&t79 + 8), t78);
    gm_b16_8 t80;
    GM_ST(void *, (uint8_t *)&t80, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(0));
    gm_b0_1 t81 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t74, t75, t79, t80);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t82 = gm_l0;
        gm_b0_1 t83 = gm_f_push_l0e5v4c((void *)NULL, cx, NULL, t82, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l9)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_pop_label_0jfjsf5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_pop_label_0jfjsf5 F;
    void * gm_l0; /* w */
    gm_t08olq97rscn3 gm_l2; /* l */
    gm_t16on0i8enr1i gm_l3; /* entry */
    uint32_t gm_l4; /* file */
    gm_b16_8 gm_l5; /* rest */
    uint64_t gm_l6; /* colon */
    uint64_t gm_l7; /* after */
    uint32_t gm_l8; /* end */
    GM_STACK_CHECK(&F, 822u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_tgqc207d6ne28 gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    uint8_t t5 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
    if (t5) {
        memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 32);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 232);
        gm_f_pop_h4mkmpb((void *)&gm_l10, t7);
    }
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l10))[32] != 0);
    if (t8) {
        memmove(((uint8_t *)&gm_l3), ((uint8_t *)&gm_l10), 32);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 28));
    if (t9) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 16));
    gm_l4 = t10;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    uint32_t t13 = gm_l4;
    void * t14 = gm_f_file_o15fqku(t12, t13);
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 16));
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 16) + 8));
    uint32_t t17 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 8));
    uint64_t t18 = (uintptr_t)t17;
    uint64_t t19 = (uintptr_t)t16;
    if (t18 > t19 || t19 > (uintptr_t)t16) gm_trap_slice(t18, t19, t16, gm_src10tru552hn49, 381, 13);
    uint64_t t20 = ((uintptr_t)t16) - (uintptr_t)t17;
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t15 + (uintptr_t)t17 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    gm_l5 = t21;
    gm_b16_8 t22 = gm_l5;
    gm_tf5srh4mp4b3i t23 = gm_f_index_of_hdeg351(t22, ((uint8_t)58ULL));
    gm_l11 = t23;
    uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
    if (t24) {
        uint64_t t25 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
        gm_l6 = t25;
    } else {
        gm_l6 = ((uint64_t)0ULL);
    }
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t26 = gm_l6;
            uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
            if (o28) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 384, 11);
            uint64_t t29 = r27;
            uint64_t t30 = gm_l7;
            uint64_t r31; bool o32 = __builtin_add_overflow(t29, t30, &r31);
            if (o32) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 384, 11);
            uint64_t t33 = r31;
            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t35 = (t33 < t34);
            if (!t35) {
                goto gm_lb1;
            }
            void * t36 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint64_t t38 = gm_l6;
            uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
            if (o40) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 384, 49);
            uint64_t t41 = r39;
            uint64_t t42 = gm_l7;
            uint64_t r43; bool o44 = __builtin_add_overflow(t41, t42, &r43);
            if (o44) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 384, 49);
            uint64_t t45 = r43;
            if ((uintptr_t)t45 >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)t45, t37, gm_src10tru552hn49, 384, 44);
            uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)t36) + (uintptr_t)t45 * 1));
            gm_tqs5p4n2tq19v t47;
            GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)32ULL));
            GM_ST(uint8_t, ((uint8_t *)&t47 + 1), ((uint8_t)9ULL));
            uint8_t t48 = 0;
            if (gm_eqjmccqdb90f(((uint8_t *)&t47) + 0, ((uint8_t *)&t46))) t48 = 1;
            if (gm_eqjmccqdb90f(((uint8_t *)&t47) + 1, ((uint8_t *)&t46))) t48 = 1;
            uint8_t t49 = (uint8_t)(t48);
            if (!t49) {
                goto gm_lb1;
            }
            {
                uint64_t t50 = gm_l7;
                uint64_t r51; bool o52 = __builtin_add_overflow(t50, ((uint64_t)1ULL), &r51);
                if (o52) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 384, 85);
                uint64_t t53 = r51;
                gm_l7 = t53;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint32_t t54 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 8));
    uint64_t t55 = gm_l6;
    uint64_t r56; bool o57 = __builtin_add_overflow(t55, ((uint64_t)1ULL), &r56);
    if (o57) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 385, 25);
    uint64_t t58 = r56;
    uint64_t t59 = gm_l7;
    uint64_t r60; bool o61 = __builtin_add_overflow(t58, t59, &r60);
    if (o61) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 385, 25);
    uint64_t t62 = r60;
    if (!((uint64_t)(t62) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src10tru552hn49, 385, 24);
    uint32_t t63 = (uint32_t)t62;
    uint32_t r64; bool o65 = __builtin_add_overflow(t54, t63, &r64);
    if (o65) gm_trap("integer overflow in `+`", gm_src10tru552hn49, 385, 12);
    uint32_t t66 = r64;
    gm_l8 = t66;
    {
        gm_tl874t2atnlh3 t67 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l2) + 16));
        gm_b16_8 t68;
        GM_ST(void *, (uint8_t *)&t68, (void *)(gm_s6vg88ce880ha));
        GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(12));
        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
        gm_tnpifv20irnph t70;
        GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t69);
        gm_b16_8 t71 = gm_f_format_jm2cnr1_sso7d0d((void *)NULL, cx, NULL, t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
        gm_t4gut2c9fj1kt t73;
        gm_f_lint_diag_4vra4qu_sso7d0d((void *)&t73, (void *)NULL, cx, NULL, t67, t68, t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t73;
    }
    void * t74 = (void *)((uint8_t *)&F.l9);
    gm_b16_8 t75;
    GM_ST(void *, (uint8_t *)&t75, (void *)(gm_s71j6n6s8up14));
    GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(16));
    uint32_t t76 = gm_l4;
    uint32_t t77 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 4));
    uint32_t t78 = gm_l8;
    gm_tl874t2atnlh3 t79;
    GM_ST(uint32_t, ((uint8_t *)&t79 + 0), t76);
    GM_ST(uint32_t, ((uint8_t *)&t79 + 4), t77);
    GM_ST(uint32_t, ((uint8_t *)&t79 + 8), t78);
    gm_b16_8 t80;
    GM_ST(void *, (uint8_t *)&t80, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(0));
    gm_b0_1 t81 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t74, t75, t79, t80);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t82 = gm_l0;
        gm_b0_1 t83 = gm_f_push_l0e5v4c_sso7d0d((void *)NULL, cx, NULL, t82, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l9)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_push_l0e5v4c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_push_l0e5v4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_push_label_hn6s4vp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_push_label_hn6s4vp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_shrink_to_hi_5bdve33(gm_cseahvg8v7p0vs a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_sig_fn4opan(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_sig_fn4opan F;
    void * gm_l0; /* w */
    void * gm_l1; /* sg */
    uint8_t gm_l2; /* literal */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint8_t gm_l6; /* ty_param */
    void * gm_l7; /* t */
    gm_t08olq97rscn3 gm_l8; /* i */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_t08olq97rscn3 gm_l11; /* n */
    void * gm_l12; /* t */
    void * gm_l13; /* d */
    void * gm_l14; /* r */
    GM_STACK_CHECK(&F, 529u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t22 = gm_l1;
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)t22));
    gm_l3 = t23;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t24 = gm_l4;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                void * t27 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t29 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t27) + (uintptr_t)t29 * 56), 56);
                        uint8_t t30 = gm_l2;
                        if (t30) {
                            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 16));
                            gm_l6 = t31;
                            {
                                {
                                    uint8_t t32 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 24)) != 0);
                                    if (!t32) {
                                        goto gm_lb7;
                                    }
                                    void * t33 = GM_LD(void *, (((uint8_t *)&F.l5) + 24));
                                    gm_l7 = t33;
                                    {
                                        {
                                            {
                                                void * t34 = gm_l7;
                                                uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t34) + 8) + 0));
                                                uint8_t t36 = (uint8_t)(t35 == ((uint8_t)6ULL));
                                                if (!t36) {
                                                    goto gm_lb9;
                                                }
                                                memmove(((uint8_t *)&gm_l8), ((((uint8_t *)t34) + 8) + 8), 32);
                                            }
                                            {
                                                gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                                                gm_b16_8 t38;
                                                GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s2737i1iq57nf));
                                                GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(4));
                                                gm_b16_8 t39;
                                                GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sgbumttiou4de));
                                                GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(7));
                                                gm_t6j6smj7qoctu t40;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t40 + 0), t38);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t40 + 16), t39);
                                                uint8_t t41 = 0;
                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t40) + 0, ((uint8_t *)&t37))) t41 = 1;
                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t40) + 16, ((uint8_t *)&t37))) t41 = 1;
                                                uint8_t t42 = (uint8_t)(t41);
                                                if (t42) {
                                                    gm_l6 = ((uint8_t)1);
                                                }
                                            }
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    goto gm_lb6;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            uint8_t t43 = gm_l6;
                            uint8_t t44 = (uint8_t)!t43;
                            if (t44) {
                                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                                gm_l9 = t45;
                                gm_l10 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t46 = gm_l10;
                                        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                        uint8_t t48 = (t46 < t47);
                                        if (!t48) {
                                            goto gm_lb10;
                                        }
                                        {
                                            void * t49 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                            uint64_t t51 = gm_l10;
                                            {
                                                {
                                                    {
                                                        memmove(((uint8_t *)&gm_l11), (((uint8_t *)t49) + (uintptr_t)t51 * 32), 32);
                                                    }
                                                    {
                                                        void * t52 = gm_l0;
                                                        gm_b16_8 t53;
                                                        GM_ST(void *, (uint8_t *)&t53, (void *)(gm_seqndsmrihepc));
                                                        GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(9));
                                                        gm_t9qkh0rsooc8d t54;
                                                        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)1ULL));
                                                        gm_b0_1 t55 = gm_f_check_name_hf7dide((void *)NULL, cx, NULL, t52, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l11)), t54, t53);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb13;
                                                }
gm_lb14:;
                                                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 497, 17);
                                            }
gm_lb13:;
                                        }
gm_lb12:;
                                        uint64_t t56 = gm_l10;
                                        uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
                                        gm_l10 = t57;
                                    }
                                }
gm_lb10:;
                            }
                        }
                        {
                            {
                                uint8_t t58 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 24)) != 0);
                                if (!t58) {
                                    goto gm_lb16;
                                }
                                void * t59 = GM_LD(void *, (((uint8_t *)&F.l5) + 24));
                                gm_l12 = t59;
                                void * t60 = gm_l0;
                                void * t61 = gm_l12;
                                gm_b0_1 t62 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb15;
                            }
gm_lb16:;
                        }
gm_lb15:;
                        {
                            {
                                uint8_t t63 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 32)) != 0);
                                if (!t63) {
                                    goto gm_lb18;
                                }
                                void * t64 = GM_LD(void *, (((uint8_t *)&F.l5) + 32));
                                gm_l13 = t64;
                                void * t65 = gm_l0;
                                void * t66 = gm_l13;
                                gm_b0_1 t67 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb17;
                            }
gm_lb18:;
                        }
gm_lb17:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 487, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t68 = gm_l4;
            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t69;
        }
    }
gm_lb1:;
    {
        {
            void * t70 = gm_l1;
            uint8_t t71 = (uint8_t)(GM_LD(void *, (((uint8_t *)t70) + 24)) != 0);
            if (!t71) {
                goto gm_lb20;
            }
            void * t72 = GM_LD(void *, (((uint8_t *)t70) + 24));
            gm_l14 = t72;
            void * t73 = gm_l0;
            void * t74 = gm_l14;
            gm_b0_1 t75 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t73, t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb19;
        }
gm_lb20:;
    }
gm_lb19:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_sig_fn4opan_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_sig_fn4opan F;
    void * gm_l0; /* w */
    void * gm_l1; /* sg */
    uint8_t gm_l2; /* literal */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint8_t gm_l6; /* ty_param */
    void * gm_l7; /* t */
    gm_t08olq97rscn3 gm_l8; /* i */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_t08olq97rscn3 gm_l11; /* n */
    void * gm_l12; /* t */
    void * gm_l13; /* d */
    void * gm_l14; /* r */
    GM_STACK_CHECK(&F, 529u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t22 = gm_l1;
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)t22));
    gm_l3 = t23;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t24 = gm_l4;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                void * t27 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t29 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t27) + (uintptr_t)t29 * 56), 56);
                        uint8_t t30 = gm_l2;
                        if (t30) {
                            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 16));
                            gm_l6 = t31;
                            {
                                {
                                    uint8_t t32 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 24)) != 0);
                                    if (!t32) {
                                        goto gm_lb7;
                                    }
                                    void * t33 = GM_LD(void *, (((uint8_t *)&F.l5) + 24));
                                    gm_l7 = t33;
                                    {
                                        {
                                            {
                                                void * t34 = gm_l7;
                                                uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t34) + 8) + 0));
                                                uint8_t t36 = (uint8_t)(t35 == ((uint8_t)6ULL));
                                                if (!t36) {
                                                    goto gm_lb9;
                                                }
                                                memmove(((uint8_t *)&gm_l8), ((((uint8_t *)t34) + 8) + 8), 32);
                                            }
                                            {
                                                gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                                                gm_b16_8 t38;
                                                GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s2737i1iq57nf));
                                                GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(4));
                                                gm_b16_8 t39;
                                                GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sgbumttiou4de));
                                                GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(7));
                                                gm_t6j6smj7qoctu t40;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t40 + 0), t38);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t40 + 16), t39);
                                                uint8_t t41 = 0;
                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t40) + 0, ((uint8_t *)&t37))) t41 = 1;
                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t40) + 16, ((uint8_t *)&t37))) t41 = 1;
                                                uint8_t t42 = (uint8_t)(t41);
                                                if (t42) {
                                                    gm_l6 = ((uint8_t)1);
                                                }
                                            }
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    goto gm_lb6;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            uint8_t t43 = gm_l6;
                            uint8_t t44 = (uint8_t)!t43;
                            if (t44) {
                                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                                gm_l9 = t45;
                                gm_l10 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t46 = gm_l10;
                                        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                        uint8_t t48 = (t46 < t47);
                                        if (!t48) {
                                            goto gm_lb10;
                                        }
                                        {
                                            void * t49 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                            uint64_t t51 = gm_l10;
                                            {
                                                {
                                                    {
                                                        memmove(((uint8_t *)&gm_l11), (((uint8_t *)t49) + (uintptr_t)t51 * 32), 32);
                                                    }
                                                    {
                                                        void * t52 = gm_l0;
                                                        gm_b16_8 t53;
                                                        GM_ST(void *, (uint8_t *)&t53, (void *)(gm_seqndsmrihepc));
                                                        GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(9));
                                                        gm_t9qkh0rsooc8d t54;
                                                        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)1ULL));
                                                        gm_b0_1 t55 = gm_f_check_name_hf7dide_sso7d0d((void *)NULL, cx, NULL, t52, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l11)), t54, t53);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb13;
                                                }
gm_lb14:;
                                                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 497, 17);
                                            }
gm_lb13:;
                                        }
gm_lb12:;
                                        uint64_t t56 = gm_l10;
                                        uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
                                        gm_l10 = t57;
                                    }
                                }
gm_lb10:;
                            }
                        }
                        {
                            {
                                uint8_t t58 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 24)) != 0);
                                if (!t58) {
                                    goto gm_lb16;
                                }
                                void * t59 = GM_LD(void *, (((uint8_t *)&F.l5) + 24));
                                gm_l12 = t59;
                                void * t60 = gm_l0;
                                void * t61 = gm_l12;
                                gm_b0_1 t62 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb15;
                            }
gm_lb16:;
                        }
gm_lb15:;
                        {
                            {
                                uint8_t t63 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 32)) != 0);
                                if (!t63) {
                                    goto gm_lb18;
                                }
                                void * t64 = GM_LD(void *, (((uint8_t *)&F.l5) + 32));
                                gm_l13 = t64;
                                void * t65 = gm_l0;
                                void * t66 = gm_l13;
                                gm_b0_1 t67 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb17;
                            }
gm_lb18:;
                        }
gm_lb17:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 487, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t68 = gm_l4;
            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t69;
        }
    }
gm_lb1:;
    {
        {
            void * t70 = gm_l1;
            uint8_t t71 = (uint8_t)(GM_LD(void *, (((uint8_t *)t70) + 24)) != 0);
            if (!t71) {
                goto gm_lb20;
            }
            void * t72 = GM_LD(void *, (((uint8_t *)t70) + 24));
            gm_l14 = t72;
            void * t73 = gm_l0;
            void * t74 = gm_l14;
            gm_b0_1 t75 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t73, t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb19;
        }
gm_lb20:;
    }
gm_lb19:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_stmt_j3ls0p3(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_stmt_j3ls0p3 F;
    void * gm_l0; /* w */
    void * gm_l1; /* s */
    gm_b16_8 gm_l3; /* places */
    gm_tjsp7bhdn2e8j gm_l4; /* op */
    void * gm_l5; /* value */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    void * gm_l9; /* e */
    void * gm_l10; /* body */
    void * gm_l11; /* wh */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    void * gm_l16; /* e */
    void * gm_l18; /* t */
    void * gm_l20; /* value */
    void * gm_l21; /* fallback */
    GM_STACK_CHECK(&F, 1103u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t26 = gm_l1;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)0ULL));
            if (!t28) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l2), (((((uint8_t *)t26) + 8) + 8) + 16), 64);
            void * t29 = gm_l0;
            void * t30 = (void *)((uint8_t *)&F.l2);
            gm_b0_1 t31 = gm_f_binding_stmt_80l1chq((void *)NULL, cx, NULL, t29, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)1ULL));
            if (!t33) {
                goto gm_lb3;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((((uint8_t *)t26) + 8) + 8));
            gm_l3 = t34;
            gm_tjsp7bhdn2e8j t35 = GM_LD(gm_tjsp7bhdn2e8j, (((((uint8_t *)t26) + 8) + 8) + 16));
            gm_l4 = t35;
            void * t36 = GM_LD(void *, (((((uint8_t *)t26) + 8) + 8) + 24));
            gm_l5 = t36;
            gm_l7 = ((uint64_t)0ULL);
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            gm_l6 = t37;
            {
                for (;;) {
                    uint64_t t38 = gm_l7;
                    uint64_t t39 = gm_l6;
                    uint8_t t40 = (t38 < t39);
                    if (!t40) {
                        goto gm_lb4;
                    }
                    {
                        {
                            {
                                uint64_t t41 = gm_l7;
                                gm_l8 = t41;
                                void * t42 = gm_l0;
                                void * t43 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t45 = gm_l8;
                                void * t46 = (void *)(((uint8_t *)t43) + (uintptr_t)t45 * 96);
                                gm_b0_1 t47 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t42, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 307, 13);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t48 = gm_l7;
                    uint64_t t49 = (uint64_t)((uint64_t)t48 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t49;
                }
            }
gm_lb4:;
            gm_tjsp7bhdn2e8j t50 = gm_l4;
            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&t50) + 0));
            uint8_t t52 = (uint8_t)((t51 == ((uint8_t)0ULL)));
            gm_tjsp7bhdn2e8j t53;
            GM_ST(uint8_t, (uint8_t *)&t53 + 1, 0);
            GM_ST(uint8_t, (uint8_t *)&t53 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)0ULL));
            if (t52) {
                void * t54 = gm_l0;
                gm_b16_8 t55;
                GM_ST(void *, (uint8_t *)&t55, (void *)(gm_sium1s93t7o1a));
                GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(18));
                void * t56 = gm_l5;
                gm_b0_1 t57 = gm_f_paren_at_av727r5((void *)NULL, cx, NULL, t54, t55, t56, ((uint8_t)0));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t58 = gm_l0;
            void * t59 = gm_l5;
            gm_b0_1 t60 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t58, t59);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t61 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t62 = (uint8_t)(t61 == ((uint8_t)2ULL));
            if (!t62) {
                goto gm_lb9;
            }
            void * t63 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l9 = t63;
            void * t64 = gm_l0;
            void * t65 = gm_l9;
            gm_b0_1 t66 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t64, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)3ULL));
            if (!t68) {
                goto gm_lb10;
            }
            void * t69 = GM_LD(void *, (((((uint8_t *)t26) + 8) + 8) + 8));
            gm_l10 = t69;
            void * t70 = gm_l0;
            void * t71 = gm_l10;
            gm_b0_1 t72 = gm_f_stmt_j3ls0p3((void *)NULL, cx, NULL, t70, t71);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t73 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t74 = (uint8_t)(t73 == ((uint8_t)4ULL));
            if (!t74) {
                goto gm_lb11;
            }
            void * t75 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l11 = t75;
            void * t76 = gm_l0;
            void * t77 = gm_l11;
            gm_b0_1 t78 = gm_f_when_stmt_qbi9l8v((void *)NULL, cx, NULL, t76, t77);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t80 = (uint8_t)(t79 == ((uint8_t)5ULL));
            if (!t80) {
                goto gm_lb12;
            }
            {
                memmove(((uint8_t *)&F.l12), ((((uint8_t *)t26) + 8) + 8), 112);
            }
            void * t81 = gm_l0;
            void * t82 = (void *)(((uint8_t *)&F.l12) + 40);
            gm_b0_1 t83 = gm_f_cond_e0272rd((void *)NULL, cx, NULL, t81, t82, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t84 = GM_LD(gm_b16_8, (((uint8_t *)&F.l12) + 40));
            gm_l13 = t84;
            gm_l14 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t85 = gm_l14;
                    uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                    uint8_t t87 = (t85 < t86);
                    if (!t87) {
                        goto gm_lb13;
                    }
                    {
                        void * t88 = GM_LD(void *, ((uint8_t *)&gm_l13));
                        uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                        uint64_t t90 = gm_l14;
                        {
                            {
                                memmove(((uint8_t *)&F.l15), (((uint8_t *)t88) + (uintptr_t)t90 * 80), 80);
                                {
                                    {
                                        uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&F.l15) + 0));
                                        uint8_t t92 = (uint8_t)(t91 == ((uint8_t)1ULL));
                                        if (!t92) {
                                            goto gm_lb19;
                                        }
                                        void * t93 = GM_LD(void *, (((uint8_t *)&F.l15) + 8));
                                        gm_l16 = t93;
                                        {
                                            void * t94 = gm_l16;
                                            gm_tgred596vnmpr t95 = GM_LD(gm_tgred596vnmpr, (((uint8_t *)t94) + 8));
                                            uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&t95) + 0));
                                            uint8_t t97 = (uint8_t)(t96 == ((uint8_t)3ULL));
                                            if (t97) {
                                                uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&t95) + 8));
                                                t97 = (uint8_t)(t98 == ((uint8_t)0));
                                            }
                                            uint8_t t99 = (uint8_t)(t97);
                                            gm_tgred596vnmpr t100;
                                            memset(&t100, 0, sizeof t100);
                                            GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)3ULL));
                                            GM_ST(uint8_t, ((uint8_t *)&t100 + 8), ((uint8_t)0));
                                            if (t99) {
                                                void * t101 = gm_l0;
                                                void * t102 = gm_l16;
                                                gm_tl874t2atnlh3 t103 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t102) + 80));
                                                gm_b16_8 t104;
                                                GM_ST(void *, (uint8_t *)&t104, (void *)(gm_spic2fa42u00e));
                                                GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(18));
                                                gm_b16_8 t105;
                                                GM_ST(void *, (uint8_t *)&t105, (void *)(gm_sgrap32255cto));
                                                GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(46));
                                                gm_t4gut2c9fj1kt t106;
                                                gm_f_lint_diag_4vra4qu((void *)&t106, (void *)NULL, cx, NULL, t103, t104, t105);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b0_1 t107 = gm_f_push_l0e5v4c((void *)NULL, cx, NULL, t101, &t106);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                        }
                                        goto gm_lb18;
                                    }
gm_lb19:;
                                }
gm_lb18:;
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 316, 13);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t108 = gm_l14;
                    uint64_t t109 = (uint64_t)((uint64_t)t108 + (uint64_t)((uint64_t)1ULL));
                    gm_l14 = t109;
                }
            }
gm_lb13:;
            {
                void * t110 = gm_l0;
                gm_b0_1 t111 = gm_f_push_label_hn6s4vp((void *)NULL, cx, NULL, t110, &(*(gm_t1s75i08qtptd *)((uint8_t *)&F.l12)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t112 = gm_l0;
            void * t113 = (void *)(((uint8_t *)&F.l12) + 72);
            gm_b0_1 t114 = gm_f_block_btrailr((void *)NULL, cx, NULL, t112, t113);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t115 = gm_l0;
                gm_b0_1 t116 = gm_f_pop_label_0jfjsf5((void *)NULL, cx, NULL, t115, &(*(gm_t1s75i08qtptd *)((uint8_t *)&F.l12)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t117 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t118 = (uint8_t)(t117 == ((uint8_t)6ULL));
            if (!t118) {
                goto gm_lb20;
            }
            memmove(((uint8_t *)&F.l17), ((((uint8_t *)t26) + 8) + 8), 88);
            void * t119 = gm_l0;
            void * t120 = (void *)((uint8_t *)&F.l17);
            gm_t9qkh0rsooc8d t121;
            GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)0ULL));
            gm_b0_1 t122 = gm_f_pattern_8qtr7os((void *)NULL, cx, NULL, t119, t120, t121);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint8_t t123 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l17) + 64)) != 0);
                    if (!t123) {
                        goto gm_lb22;
                    }
                    void * t124 = GM_LD(void *, (((uint8_t *)&F.l17) + 64));
                    gm_l18 = t124;
                    void * t125 = gm_l0;
                    void * t126 = gm_l18;
                    gm_b0_1 t127 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t125, t126);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb21;
                }
gm_lb22:;
            }
gm_lb21:;
            void * t128 = gm_l0;
            void * t129 = GM_LD(void *, (((uint8_t *)&F.l17) + 80));
            gm_b0_1 t130 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t128, t129);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb20:;
        {
            uint8_t t131 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t132 = (uint8_t)(t131 == ((uint8_t)7ULL));
            if (!t132) {
                goto gm_lb23;
            }
            memmove(((uint8_t *)&F.l19), ((((uint8_t *)t26) + 8) + 8), 64);
            void * t133 = GM_LD(void *, (((((uint8_t *)t26) + 8) + 8) + 64));
            gm_l20 = t133;
            void * t134 = GM_LD(void *, (((((uint8_t *)t26) + 8) + 8) + 72));
            gm_l21 = t134;
            void * t135 = gm_l0;
            void * t136 = (void *)((uint8_t *)&F.l19);
            gm_t9qkh0rsooc8d t137;
            GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)0ULL));
            gm_b0_1 t138 = gm_f_pattern_8qtr7os((void *)NULL, cx, NULL, t135, t136, t137);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t139 = gm_l0;
            void * t140 = gm_l20;
            gm_b0_1 t141 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t139, t140);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t142 = gm_l0;
            void * t143 = gm_l21;
            gm_b0_1 t144 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t142, t143);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb23:;
        {
            uint8_t t145 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t146 = (uint8_t)(t145 == ((uint8_t)8ULL));
            if (!t146) {
                goto gm_lb24;
            }
            memmove(((uint8_t *)&F.l22), ((((uint8_t *)t26) + 8) + 8), 40);
            void * t147 = gm_l0;
            void * t148 = (void *)((uint8_t *)&F.l22);
            gm_b0_1 t149 = gm_f_block_btrailr((void *)NULL, cx, NULL, t147, t148);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb24:;
        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 304, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_stmt_j3ls0p3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_stmt_j3ls0p3 F;
    void * gm_l0; /* w */
    void * gm_l1; /* s */
    gm_b16_8 gm_l3; /* places */
    gm_tjsp7bhdn2e8j gm_l4; /* op */
    void * gm_l5; /* value */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    void * gm_l9; /* e */
    void * gm_l10; /* body */
    void * gm_l11; /* wh */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    void * gm_l16; /* e */
    void * gm_l18; /* t */
    void * gm_l20; /* value */
    void * gm_l21; /* fallback */
    GM_STACK_CHECK(&F, 1103u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t26 = gm_l1;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)0ULL));
            if (!t28) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l2), (((((uint8_t *)t26) + 8) + 8) + 16), 64);
            void * t29 = gm_l0;
            void * t30 = (void *)((uint8_t *)&F.l2);
            gm_b0_1 t31 = gm_f_binding_stmt_80l1chq_sso7d0d((void *)NULL, cx, NULL, t29, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)1ULL));
            if (!t33) {
                goto gm_lb3;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((((uint8_t *)t26) + 8) + 8));
            gm_l3 = t34;
            gm_tjsp7bhdn2e8j t35 = GM_LD(gm_tjsp7bhdn2e8j, (((((uint8_t *)t26) + 8) + 8) + 16));
            gm_l4 = t35;
            void * t36 = GM_LD(void *, (((((uint8_t *)t26) + 8) + 8) + 24));
            gm_l5 = t36;
            gm_l7 = ((uint64_t)0ULL);
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            gm_l6 = t37;
            {
                for (;;) {
                    uint64_t t38 = gm_l7;
                    uint64_t t39 = gm_l6;
                    uint8_t t40 = (t38 < t39);
                    if (!t40) {
                        goto gm_lb4;
                    }
                    {
                        {
                            {
                                uint64_t t41 = gm_l7;
                                gm_l8 = t41;
                                void * t42 = gm_l0;
                                void * t43 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t45 = gm_l8;
                                void * t46 = (void *)(((uint8_t *)t43) + (uintptr_t)t45 * 96);
                                gm_b0_1 t47 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t42, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 307, 13);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t48 = gm_l7;
                    uint64_t t49 = (uint64_t)((uint64_t)t48 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t49;
                }
            }
gm_lb4:;
            gm_tjsp7bhdn2e8j t50 = gm_l4;
            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&t50) + 0));
            uint8_t t52 = (uint8_t)((t51 == ((uint8_t)0ULL)));
            gm_tjsp7bhdn2e8j t53;
            GM_ST(uint8_t, (uint8_t *)&t53 + 1, 0);
            GM_ST(uint8_t, (uint8_t *)&t53 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)0ULL));
            if (t52) {
                void * t54 = gm_l0;
                gm_b16_8 t55;
                GM_ST(void *, (uint8_t *)&t55, (void *)(gm_sium1s93t7o1a));
                GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(18));
                void * t56 = gm_l5;
                gm_b0_1 t57 = gm_f_paren_at_av727r5_sso7d0d((void *)NULL, cx, NULL, t54, t55, t56, ((uint8_t)0));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t58 = gm_l0;
            void * t59 = gm_l5;
            gm_b0_1 t60 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t58, t59);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t61 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t62 = (uint8_t)(t61 == ((uint8_t)2ULL));
            if (!t62) {
                goto gm_lb9;
            }
            void * t63 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l9 = t63;
            void * t64 = gm_l0;
            void * t65 = gm_l9;
            gm_b0_1 t66 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t64, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)3ULL));
            if (!t68) {
                goto gm_lb10;
            }
            void * t69 = GM_LD(void *, (((((uint8_t *)t26) + 8) + 8) + 8));
            gm_l10 = t69;
            void * t70 = gm_l0;
            void * t71 = gm_l10;
            gm_b0_1 t72 = gm_f_stmt_j3ls0p3_sso7d0d((void *)NULL, cx, NULL, t70, t71);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t73 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t74 = (uint8_t)(t73 == ((uint8_t)4ULL));
            if (!t74) {
                goto gm_lb11;
            }
            void * t75 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l11 = t75;
            void * t76 = gm_l0;
            void * t77 = gm_l11;
            gm_b0_1 t78 = gm_f_when_stmt_qbi9l8v_sso7d0d((void *)NULL, cx, NULL, t76, t77);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t80 = (uint8_t)(t79 == ((uint8_t)5ULL));
            if (!t80) {
                goto gm_lb12;
            }
            {
                memmove(((uint8_t *)&F.l12), ((((uint8_t *)t26) + 8) + 8), 112);
            }
            void * t81 = gm_l0;
            void * t82 = (void *)(((uint8_t *)&F.l12) + 40);
            gm_b0_1 t83 = gm_f_cond_e0272rd_sso7d0d((void *)NULL, cx, NULL, t81, t82, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t84 = GM_LD(gm_b16_8, (((uint8_t *)&F.l12) + 40));
            gm_l13 = t84;
            gm_l14 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t85 = gm_l14;
                    uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                    uint8_t t87 = (t85 < t86);
                    if (!t87) {
                        goto gm_lb13;
                    }
                    {
                        void * t88 = GM_LD(void *, ((uint8_t *)&gm_l13));
                        uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                        uint64_t t90 = gm_l14;
                        {
                            {
                                memmove(((uint8_t *)&F.l15), (((uint8_t *)t88) + (uintptr_t)t90 * 80), 80);
                                {
                                    {
                                        uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&F.l15) + 0));
                                        uint8_t t92 = (uint8_t)(t91 == ((uint8_t)1ULL));
                                        if (!t92) {
                                            goto gm_lb19;
                                        }
                                        void * t93 = GM_LD(void *, (((uint8_t *)&F.l15) + 8));
                                        gm_l16 = t93;
                                        {
                                            void * t94 = gm_l16;
                                            gm_tgred596vnmpr t95 = GM_LD(gm_tgred596vnmpr, (((uint8_t *)t94) + 8));
                                            uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&t95) + 0));
                                            uint8_t t97 = (uint8_t)(t96 == ((uint8_t)3ULL));
                                            if (t97) {
                                                uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&t95) + 8));
                                                t97 = (uint8_t)(t98 == ((uint8_t)0));
                                            }
                                            uint8_t t99 = (uint8_t)(t97);
                                            gm_tgred596vnmpr t100;
                                            memset(&t100, 0, sizeof t100);
                                            GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)3ULL));
                                            GM_ST(uint8_t, ((uint8_t *)&t100 + 8), ((uint8_t)0));
                                            if (t99) {
                                                void * t101 = gm_l0;
                                                void * t102 = gm_l16;
                                                gm_tl874t2atnlh3 t103 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t102) + 80));
                                                gm_b16_8 t104;
                                                GM_ST(void *, (uint8_t *)&t104, (void *)(gm_spic2fa42u00e));
                                                GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(18));
                                                gm_b16_8 t105;
                                                GM_ST(void *, (uint8_t *)&t105, (void *)(gm_sgrap32255cto));
                                                GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(46));
                                                gm_t4gut2c9fj1kt t106;
                                                gm_f_lint_diag_4vra4qu_sso7d0d((void *)&t106, (void *)NULL, cx, NULL, t103, t104, t105);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b0_1 t107 = gm_f_push_l0e5v4c_sso7d0d((void *)NULL, cx, NULL, t101, &t106);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                        }
                                        goto gm_lb18;
                                    }
gm_lb19:;
                                }
gm_lb18:;
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 316, 13);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t108 = gm_l14;
                    uint64_t t109 = (uint64_t)((uint64_t)t108 + (uint64_t)((uint64_t)1ULL));
                    gm_l14 = t109;
                }
            }
gm_lb13:;
            {
                void * t110 = gm_l0;
                gm_b0_1 t111 = gm_f_push_label_hn6s4vp_sso7d0d((void *)NULL, cx, NULL, t110, &(*(gm_t1s75i08qtptd *)((uint8_t *)&F.l12)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t112 = gm_l0;
            void * t113 = (void *)(((uint8_t *)&F.l12) + 72);
            gm_b0_1 t114 = gm_f_block_btrailr_sso7d0d((void *)NULL, cx, NULL, t112, t113);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t115 = gm_l0;
                gm_b0_1 t116 = gm_f_pop_label_0jfjsf5_sso7d0d((void *)NULL, cx, NULL, t115, &(*(gm_t1s75i08qtptd *)((uint8_t *)&F.l12)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t117 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t118 = (uint8_t)(t117 == ((uint8_t)6ULL));
            if (!t118) {
                goto gm_lb20;
            }
            memmove(((uint8_t *)&F.l17), ((((uint8_t *)t26) + 8) + 8), 88);
            void * t119 = gm_l0;
            void * t120 = (void *)((uint8_t *)&F.l17);
            gm_t9qkh0rsooc8d t121;
            GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)0ULL));
            gm_b0_1 t122 = gm_f_pattern_8qtr7os_sso7d0d((void *)NULL, cx, NULL, t119, t120, t121);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint8_t t123 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l17) + 64)) != 0);
                    if (!t123) {
                        goto gm_lb22;
                    }
                    void * t124 = GM_LD(void *, (((uint8_t *)&F.l17) + 64));
                    gm_l18 = t124;
                    void * t125 = gm_l0;
                    void * t126 = gm_l18;
                    gm_b0_1 t127 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t125, t126);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb21;
                }
gm_lb22:;
            }
gm_lb21:;
            void * t128 = gm_l0;
            void * t129 = GM_LD(void *, (((uint8_t *)&F.l17) + 80));
            gm_b0_1 t130 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t128, t129);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb20:;
        {
            uint8_t t131 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t132 = (uint8_t)(t131 == ((uint8_t)7ULL));
            if (!t132) {
                goto gm_lb23;
            }
            memmove(((uint8_t *)&F.l19), ((((uint8_t *)t26) + 8) + 8), 64);
            void * t133 = GM_LD(void *, (((((uint8_t *)t26) + 8) + 8) + 64));
            gm_l20 = t133;
            void * t134 = GM_LD(void *, (((((uint8_t *)t26) + 8) + 8) + 72));
            gm_l21 = t134;
            void * t135 = gm_l0;
            void * t136 = (void *)((uint8_t *)&F.l19);
            gm_t9qkh0rsooc8d t137;
            GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)0ULL));
            gm_b0_1 t138 = gm_f_pattern_8qtr7os_sso7d0d((void *)NULL, cx, NULL, t135, t136, t137);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t139 = gm_l0;
            void * t140 = gm_l20;
            gm_b0_1 t141 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t139, t140);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t142 = gm_l0;
            void * t143 = gm_l21;
            gm_b0_1 t144 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t142, t143);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb23:;
        {
            uint8_t t145 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t146 = (uint8_t)(t145 == ((uint8_t)8ULL));
            if (!t146) {
                goto gm_lb24;
            }
            memmove(((uint8_t *)&F.l22), ((((uint8_t *)t26) + 8) + 8), 40);
            void * t147 = gm_l0;
            void * t148 = (void *)((uint8_t *)&F.l22);
            gm_b0_1 t149 = gm_f_block_btrailr_sso7d0d((void *)NULL, cx, NULL, t147, t148);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb24:;
        gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 304, 5);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_text_kspioh6(void * a0, gm_cseahvg8v7p0vs a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unused_local_decl_2l8feim(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2) {
    struct gm_fr_unused_local_decl_2l8feim F;
    void * gm_l0; /* w */
    void * gm_l1; /* s */
    uint32_t gm_l2; /* end */
    gm_t08olq97rscn3 gm_l4; /* name */
    gm_b16_8 gm_l5; /* what */
    GM_STACK_CHECK(&F, 577u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    {
        {
            {
                void * t7 = gm_l1;
                uint8_t t8 = GM_LD(uint8_t, ((((uint8_t *)t7) + 8) + 0));
                uint8_t t9 = (uint8_t)(t8 == ((uint8_t)0ULL));
                if (!t9) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l3), (((((uint8_t *)t7) + 8) + 8) + 16), 64);
            }
            gm_t9qkh0rsooc8d t10 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 32));
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&t10) + 0));
            uint8_t t12 = (uint8_t)(!(t11 == ((uint8_t)0ULL)));
            gm_t9qkh0rsooc8d t13;
            GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)0ULL));
            if (t12) {
                gm_l8 = ((uint8_t)1);
            } else {
                {
                    {
                        uint8_t t14 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l3) + 24)) != 0);
                        if (t14) {
                            goto gm_lb4;
                        }
                        gm_l9 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l9 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 263, 32);
                }
gm_lb3:;
                uint8_t t15 = gm_l9;
                gm_l8 = t15;
            }
            uint8_t t16 = gm_l8;
            if (t16) {
                gm_l7 = ((uint8_t)1);
            } else {
                uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 8) + 8));
                uint8_t t18 = (!(t17 == ((uint64_t)1ULL)));
                gm_l7 = t18;
            }
            uint8_t t19 = gm_l7;
            if (t19) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                void * t20 = GM_LD(void *, (((uint8_t *)&F.l3) + 8));
                uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 8) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t21, gm_src10tru552hn49, 264, 13);
                memmove(((uint8_t *)&gm_l4), (((uint8_t *)t20) + (uintptr_t)((uint64_t)0ULL) * 32), 32);
            }
            gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sfdbfrv46lihd));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(1));
            uint8_t t24 = gm_f_starts_with_6vvt01e(t22, t23);
            if (t24) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                void * t25 = GM_LD(void *, (((uint8_t *)&F.l3) + 40));
                gm_f_declared_kind_4vgnqmf((void *)&gm_l10, t25);
            }
            uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
            if (t26) {
                gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                gm_l5 = t27;
            } else {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t28 = gm_l0;
            gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
            void * t30 = gm_l1;
            uint32_t t31 = GM_LD(uint32_t, ((((uint8_t *)t30) + 128) + 8));
            uint32_t t32 = gm_l2;
            uint8_t t33 = gm_f_mentions_4p99unq(t28, t29, t31, t32);
            if (t33) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                gm_tl874t2atnlh3 t34 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 16));
                gm_b16_8 t35;
                GM_ST(void *, (uint8_t *)&t35, (void *)(gm_spn8bpm132g2m));
                GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(18));
                gm_b16_8 t36 = gm_l5;
                gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                gm_t6j6smj7qoctu t38;
                GM_ST(gm_b16_8, ((uint8_t *)&t38 + 0), t36);
                GM_ST(gm_b16_8, ((uint8_t *)&t38 + 16), t37);
                gm_b16_8 t39 = gm_f_format_uiq3pfi((void *)NULL, cx, NULL, &t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
                gm_t4gut2c9fj1kt t41;
                gm_f_lint_diag_4vra4qu((void *)&t41, (void *)NULL, cx, NULL, t34, t35, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l6 = t41;
            }
            void * t42 = (void *)((uint8_t *)&F.l6);
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_smh4q1ndijmcf));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(38));
            gm_b0_1 t44 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t45 = gm_l0;
                gm_b0_1 t46 = gm_f_push_l0e5v4c((void *)NULL, cx, NULL, t45, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l6)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unused_local_decl_2l8feim_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2) {
    struct gm_fr_unused_local_decl_2l8feim F;
    void * gm_l0; /* w */
    void * gm_l1; /* s */
    uint32_t gm_l2; /* end */
    gm_t08olq97rscn3 gm_l4; /* name */
    gm_b16_8 gm_l5; /* what */
    GM_STACK_CHECK(&F, 577u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    {
        {
            {
                void * t7 = gm_l1;
                uint8_t t8 = GM_LD(uint8_t, ((((uint8_t *)t7) + 8) + 0));
                uint8_t t9 = (uint8_t)(t8 == ((uint8_t)0ULL));
                if (!t9) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l3), (((((uint8_t *)t7) + 8) + 8) + 16), 64);
            }
            gm_t9qkh0rsooc8d t10 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 32));
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&t10) + 0));
            uint8_t t12 = (uint8_t)(!(t11 == ((uint8_t)0ULL)));
            gm_t9qkh0rsooc8d t13;
            GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)0ULL));
            if (t12) {
                gm_l8 = ((uint8_t)1);
            } else {
                {
                    {
                        uint8_t t14 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l3) + 24)) != 0);
                        if (t14) {
                            goto gm_lb4;
                        }
                        gm_l9 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l9 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 263, 32);
                }
gm_lb3:;
                uint8_t t15 = gm_l9;
                gm_l8 = t15;
            }
            uint8_t t16 = gm_l8;
            if (t16) {
                gm_l7 = ((uint8_t)1);
            } else {
                uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 8) + 8));
                uint8_t t18 = (!(t17 == ((uint64_t)1ULL)));
                gm_l7 = t18;
            }
            uint8_t t19 = gm_l7;
            if (t19) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                void * t20 = GM_LD(void *, (((uint8_t *)&F.l3) + 8));
                uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 8) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t21, gm_src10tru552hn49, 264, 13);
                memmove(((uint8_t *)&gm_l4), (((uint8_t *)t20) + (uintptr_t)((uint64_t)0ULL) * 32), 32);
            }
            gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sfdbfrv46lihd));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(1));
            uint8_t t24 = gm_f_starts_with_6vvt01e(t22, t23);
            if (t24) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                void * t25 = GM_LD(void *, (((uint8_t *)&F.l3) + 40));
                gm_f_declared_kind_4vgnqmf((void *)&gm_l10, t25);
            }
            uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
            if (t26) {
                gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                gm_l5 = t27;
            } else {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t28 = gm_l0;
            gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
            void * t30 = gm_l1;
            uint32_t t31 = GM_LD(uint32_t, ((((uint8_t *)t30) + 128) + 8));
            uint32_t t32 = gm_l2;
            uint8_t t33 = gm_f_mentions_4p99unq(t28, t29, t31, t32);
            if (t33) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                gm_tl874t2atnlh3 t34 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 16));
                gm_b16_8 t35;
                GM_ST(void *, (uint8_t *)&t35, (void *)(gm_spn8bpm132g2m));
                GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(18));
                gm_b16_8 t36 = gm_l5;
                gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                gm_t6j6smj7qoctu t38;
                GM_ST(gm_b16_8, ((uint8_t *)&t38 + 0), t36);
                GM_ST(gm_b16_8, ((uint8_t *)&t38 + 16), t37);
                gm_b16_8 t39 = gm_f_format_uiq3pfi_sso7d0d((void *)NULL, cx, NULL, &t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
                gm_t4gut2c9fj1kt t41;
                gm_f_lint_diag_4vra4qu_sso7d0d((void *)&t41, (void *)NULL, cx, NULL, t34, t35, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l6 = t41;
            }
            void * t42 = (void *)((uint8_t *)&F.l6);
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_smh4q1ndijmcf));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(38));
            gm_b0_1 t44 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t45 = gm_l0;
                gm_b0_1 t46 = gm_f_push_l0e5v4c_sso7d0d((void *)NULL, cx, NULL, t45, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l6)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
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
inline __attribute__((aligned(4))) void gm_f_use_label_8j0qqam(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_use_label_8j0qqam F;
    void * gm_l0; /* w */
    gm_t08olq97rscn3 gm_l2; /* l */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 187u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t5 = (uint8_t)((((uint8_t *)a1))[32] != 0);
    if (t5) {
        memmove(((uint8_t *)&gm_l2), ((uint8_t *)a1), 32);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 232) + 8));
    gm_l3 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l3;
            uint8_t t9 = (t8 > ((uint64_t)0ULL));
            if (!t9) {
                goto gm_lb1;
            }
            {
                uint64_t t10 = gm_l3;
                uint64_t x13 = t10;
                uint64_t r11 = (uint64_t)(x13 - ((uint64_t)1ULL)); bool o12 = r11 > x13;
                if (o12) gm_trap("integer overflow in `-`", gm_src10tru552hn49, 395, 9);
                uint64_t t14 = r11;
                gm_l3 = t14;
                void * t15 = gm_l0;
                void * t16 = GM_LD(void *, (((uint8_t *)t15) + 232));
                uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 232) + 8));
                uint64_t t18 = gm_l3;
                if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_src10tru552hn49, 396, 12);
                gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t16) + (uintptr_t)t18 * 32));
                gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
                uint8_t t21 = (gm_eq0iqiubfm7e(((uint8_t *)&t19), ((uint8_t *)&t20)));
                if (t21) {
                    void * t22 = gm_l0;
                    void * t23 = GM_LD(void *, (((uint8_t *)t22) + 232));
                    uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t22) + 232) + 8));
                    uint64_t t25 = gm_l3;
                    if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_src10tru552hn49, 397, 13);
                    GM_ST(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t25 * 32) + 28), ((uint8_t)1));
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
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
__attribute__((aligned(4))) void gm_f_use_label_8j0qqam_c(void * a0, gm_t1s75i08qtptd a1) { gm_f_use_label_8j0qqam(a0, &a1); }
inline __attribute__((aligned(4))) gm_b0_1 gm_f_walk_file_do4uq8b(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_walk_file_do4uq8b F;
    void * gm_l0; /* w */
    void * gm_l1; /* file */
    gm_b16_8 gm_l2; /* tokens */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t7 = gm_l0;
    gm_b16_8 t8 = gm_l2;
    GM_ST(gm_b16_8, (((uint8_t *)t7) + 272), t8);
    gm_l4 = ((uint64_t)0ULL);
    void * t9 = gm_l1;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
    gm_l3 = t10;
    {
        for (;;) {
            uint64_t t11 = gm_l4;
            uint64_t t12 = gm_l3;
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l4;
                        gm_l5 = t14;
                        void * t15 = gm_l0;
                        void * t16 = gm_l1;
                        void * t17 = GM_LD(void *, ((uint8_t *)t16));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t16) + 8));
                        uint64_t t19 = gm_l5;
                        if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_src10tru552hn49, 80, 42);
                        void * t20 = (void *)(((uint8_t *)t17) + (uintptr_t)t19 * 160);
                        gm_b0_1 t21 = gm_f_item_a3ennq0((void *)NULL, cx, NULL, t15, t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 80, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t22 = gm_l4;
            uint64_t t23 = (uint64_t)((uint64_t)t22 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t23;
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_walk_file_do4uq8b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_walk_file_do4uq8b F;
    void * gm_l0; /* w */
    void * gm_l1; /* file */
    gm_b16_8 gm_l2; /* tokens */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t7 = gm_l0;
    gm_b16_8 t8 = gm_l2;
    GM_ST(gm_b16_8, (((uint8_t *)t7) + 272), t8);
    gm_l4 = ((uint64_t)0ULL);
    void * t9 = gm_l1;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
    gm_l3 = t10;
    {
        for (;;) {
            uint64_t t11 = gm_l4;
            uint64_t t12 = gm_l3;
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l4;
                        gm_l5 = t14;
                        void * t15 = gm_l0;
                        void * t16 = gm_l1;
                        void * t17 = GM_LD(void *, ((uint8_t *)t16));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t16) + 8));
                        uint64_t t19 = gm_l5;
                        if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_src10tru552hn49, 80, 42);
                        void * t20 = (void *)(((uint8_t *)t17) + (uintptr_t)t19 * 160);
                        gm_b0_1 t21 = gm_f_item_a3ennq0_sso7d0d((void *)NULL, cx, NULL, t15, t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 80, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t22 = gm_l4;
            uint64_t t23 = (uint64_t)((uint64_t)t22 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t23;
        }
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
extern __attribute__((aligned(4))) void gm_f_walk_tech5q5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) void gm_f_walk_tech5q5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_when_stmt_qbi9l8v(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_when_stmt_qbi9l8v F;
    void * gm_l0; /* w */
    void * gm_l1; /* wh */
    void * gm_l4; /* inner */
    GM_STACK_CHECK(&F, 161u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    void * t8 = (void *)((((uint8_t *)t7) + 8) + 104);
    void * t9 = gm_l1;
    gm_tl874t2atnlh3 t10 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t9) + 104));
    gm_b0_1 t11 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t8, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t12 = gm_l0;
    void * t13 = gm_l1;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    gm_b0_1 t15 = gm_f_expr_3limf78((void *)NULL, cx, NULL, t12, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t16 = gm_l0;
    void * t17 = gm_l1;
    void * t18 = (void *)(((uint8_t *)t17) + 8);
    gm_b0_1 t19 = gm_f_block_btrailr((void *)NULL, cx, NULL, t16, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            void * t20 = gm_l1;
            uint8_t t21 = (uint8_t)(((((uint8_t *)t20) + 48))[48] != 0);
            if (!t21) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l2), (((uint8_t *)t20) + 48), 48);
            {
                {
                    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t23 = (uint8_t)(t22 == ((uint8_t)0ULL));
                    if (!t23) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&F.l3), (((uint8_t *)&F.l2) + 8), 40);
                    void * t24 = gm_l0;
                    void * t25 = (void *)((uint8_t *)&F.l3);
                    gm_b0_1 t26 = gm_f_block_btrailr((void *)NULL, cx, NULL, t24, t25);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)1ULL));
                    if (!t28) {
                        goto gm_lb5;
                    }
                    void * t29 = GM_LD(void *, (((uint8_t *)&F.l2) + 8));
                    gm_l4 = t29;
                    void * t30 = gm_l0;
                    void * t31 = gm_l4;
                    gm_b0_1 t32 = gm_f_when_stmt_qbi9l8v((void *)NULL, cx, NULL, t30, t31);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 346, 9);
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_when_stmt_qbi9l8v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_when_stmt_qbi9l8v F;
    void * gm_l0; /* w */
    void * gm_l1; /* wh */
    void * gm_l4; /* inner */
    GM_STACK_CHECK(&F, 161u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    void * t8 = (void *)((((uint8_t *)t7) + 8) + 104);
    void * t9 = gm_l1;
    gm_tl874t2atnlh3 t10 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t9) + 104));
    gm_b0_1 t11 = gm_f_push_0mk7udh_sso7d0d((void *)NULL, cx, NULL, t8, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t12 = gm_l0;
    void * t13 = gm_l1;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    gm_b0_1 t15 = gm_f_expr_3limf78_sso7d0d((void *)NULL, cx, NULL, t12, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t16 = gm_l0;
    void * t17 = gm_l1;
    void * t18 = (void *)(((uint8_t *)t17) + 8);
    gm_b0_1 t19 = gm_f_block_btrailr_sso7d0d((void *)NULL, cx, NULL, t16, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            void * t20 = gm_l1;
            uint8_t t21 = (uint8_t)(((((uint8_t *)t20) + 48))[48] != 0);
            if (!t21) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l2), (((uint8_t *)t20) + 48), 48);
            {
                {
                    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t23 = (uint8_t)(t22 == ((uint8_t)0ULL));
                    if (!t23) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&F.l3), (((uint8_t *)&F.l2) + 8), 40);
                    void * t24 = gm_l0;
                    void * t25 = (void *)((uint8_t *)&F.l3);
                    gm_b0_1 t26 = gm_f_block_btrailr_sso7d0d((void *)NULL, cx, NULL, t24, t25);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)1ULL));
                    if (!t28) {
                        goto gm_lb5;
                    }
                    void * t29 = GM_LD(void *, (((uint8_t *)&F.l2) + 8));
                    gm_l4 = t29;
                    void * t30 = gm_l0;
                    void * t31 = gm_l4;
                    gm_b0_1 t32 = gm_f_when_stmt_qbi9l8v_sso7d0d((void *)NULL, cx, NULL, t30, t31);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_src10tru552hn49, 346, 9);
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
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
